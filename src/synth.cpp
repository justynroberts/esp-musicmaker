// MIT License - Copyright (c) fintonlabs.com
// Small polyphonic synth rendered on core 0; the UI only ever posts events to it.
#include "synth.h"
#include <Arduino.h>
#include <driver/i2s_std.h>
#include <cmath>
#include "board.h"

static constexpr int RATE = 44100, BLOCK = 128, VOICES = 14, TABLE = 2048;
static float sineTable[TABLE];
static inline float sine(float phase) { return sineTable[int(phase * TABLE) & (TABLE - 1)]; }

enum EvType : uint8_t { EV_ON, EV_OFF, EV_ALL_OFF, EV_SOUND, EV_DRUM, EV_FX, EV_VOLUME, EV_TONE, EV_TEMPO };
struct Event { EvType type; uint8_t value; float level; };
static QueueHandle_t events;
static i2s_chan_handle_t tx;

struct Voice {
  bool active = false, held = false;
  uint8_t note = 0;
  Sound sound = WARM;
  uint32_t age = 0;
  float level, inc, p1, p2, p3, amp, mod, lp1, lp2;
  bool attacking;
};
static Voice voices[VOICES];
static Sound sound = WARM;
static uint32_t clockTick = 0;
static volatile uint32_t worstUs = 0;
static volatile float peak = 0;

static inline float blep(float t, float dt) {
  if (t < dt) { t /= dt; return t + t - t * t - 1; }
  if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
  return 0;
}
static inline float saw(float& p, float inc) {
  float v = 2 * p - 1 - blep(p, inc);
  p += inc;
  if (p >= 1) p -= 1;
  return v;
}
static inline void advance(float& p, float inc) { p += inc; p -= int(p); }
static float perBlock(float seconds) { return expf(-float(BLOCK) / (RATE * seconds)); }

static void noteOn(uint8_t note, float level) {
  Voice* v = nullptr;
  for (auto& c : voices) if (c.active && c.note == note) v = &c;
  if (!v) for (auto& c : voices) if (!c.active) { v = &c; break; }
  if (!v) for (auto& c : voices) if (!v || (v->held && !c.held) || (v->held == c.held && c.age < v->age)) v = &c;
  if (!v->active) { v->p1 = 0; v->p2 = sound == CHIP ? .25f : .37f; v->p3 = .71f; v->amp = 0; v->lp1 = v->lp2 = 0; }
  v->active = v->held = v->attacking = true;
  v->note = note; v->level = level; v->sound = sound; v->age = ++clockTick; v->mod = 1;
  v->inc = 440.0f * powf(2, (note - 69) / 12.0f) / RATE;
}

static void renderVoice(Voice& v, float* out) {
  float attack, decay, sustain, release, modDecay;
  switch (v.sound) {
    case KEYS:  attack = .002f; decay = 1.4f; sustain = 0;    release = .18f; modDecay = .35f; break;
    case PLUCK: attack = .002f; decay = .45f; sustain = 0;    release = .25f; modDecay = .10f; break;
    case SAW:   attack = .004f; decay = .6f;  sustain = .8f;  release = .16f; modDecay = .30f; break;
    case PAD:   attack = .45f;  decay = 1.0f; sustain = .9f;  release = .70f; modDecay = 2.5f; break;
    case ORGAN: attack = .006f; decay = .1f;  sustain = 1;    release = .04f; modDecay = .05f; break;
    case BELL:  attack = .001f; decay = 1.8f; sustain = 0;    release = .70f; modDecay = .70f; break;
    case CHIP:  attack = .001f; decay = .12f; sustain = .55f; release = .05f; modDecay = .10f; break;
    default:    attack = .012f; decay = .8f;  sustain = .75f; release = .30f; modDecay = .60f; break;
  }
  const float start = v.amp;
  float target;
  if (!v.held) target = v.amp * perBlock(release);
  else if (v.attacking) {
    target = v.amp + BLOCK / (RATE * attack);
    if (target >= 1) { target = 1; v.attacking = false; }
  } else target = sustain + (v.amp - sustain) * perBlock(decay);
  const float step = (target - start) / BLOCK;
  v.mod *= perBlock(modDecay);
  const float hz = v.inc * RATE;
  float amp = start;

  if (v.sound == ORGAN) {
    for (int i = 0; i < BLOCK; i++, amp += step) {
      out[i] += (sine(v.p1) + .6f * sine(v.p2) + .4f * sine(v.p3)) * .6f * amp * v.level;
      advance(v.p1, v.inc); advance(v.p2, v.inc * 2); advance(v.p3, v.inc * 3);
    }
  } else if (v.sound == CHIP) {
    for (int i = 0; i < BLOCK; i++, amp += step) out[i] += (saw(v.p1, v.inc) - saw(v.p2, v.inc)) * .4f * amp * v.level;
  } else if (v.sound == SAW || v.sound == PAD) {
    const bool pad = v.sound == PAD;
    const float spread = pad ? .004f : .007f;
    const float cutoff = min(12000.f, pad ? hz * 2 + 500 + 900 * (1 - v.mod) : hz * 3 + 3000 + 4000 * v.mod);
    const float k = 1 - expf(-2 * float(M_PI) * cutoff / RATE);
    const float i1 = v.inc * (1 + spread), i2 = v.inc * (1 - spread);
    for (int i = 0; i < BLOCK; i++, amp += step) {
      v.lp1 += k * ((saw(v.p1, i1) + saw(v.p2, i2) + saw(v.p3, v.inc)) * .34f - v.lp1);
      v.lp2 += k * (v.lp1 - v.lp2);
      out[i] += v.lp2 * amp * v.level;
    }
  } else if (v.sound == KEYS || v.sound == BELL) {
    const bool bell = v.sound == BELL;
    const float index = bell ? .45f * v.mod : .05f + .28f * v.mod, tine = bell ? 0 : .05f * v.mod * v.mod;
    const float ratio = bell ? 3.5f : 1;
    for (int i = 0; i < BLOCK; i++, amp += step) {
      float m = sine(v.p2) * index;
      out[i] += (sine(v.p1 + m + 1) + sine(v.p3) * tine) * amp * v.level;
      advance(v.p1, v.inc); advance(v.p2, v.inc * ratio); advance(v.p3, v.inc * 7);
    }
  } else {
    const bool pluck = v.sound == PLUCK;
    float cutoff = pluck ? hz * 1.5f + 5200 * v.mod : hz * 2 + 700 + 1500 * v.mod;
    if (cutoff > 12000) cutoff = 12000;
    const float k = 1 - expf(-2 * float(M_PI) * cutoff / RATE);
    const float i1 = v.inc * 1.0025f, i2 = v.inc * (pluck ? 1.0f : .9975f);
    for (int i = 0; i < BLOCK; i++, amp += step) {
      float s = pluck ? (saw(v.p1, v.inc) - saw(v.p2, i2)) * .6f : (saw(v.p1, i1) + saw(v.p2, i2)) * .45f;
      v.lp1 += k * (s - v.lp1);
      v.lp2 += k * (v.lp1 - v.lp2);
      out[i] += v.lp2 * amp * v.level;
    }
  }
  v.amp = target;
  if (!v.attacking && target < .0008f) v.active = false;
}

// One voice for each drum. `body` is the tone and `air` the noise; each fades at its own rate.
struct DrumVoice { float level = 0, body = 0, air = 0, phase = 0, last = 0, last2 = 0; int age = 0; };
static DrumVoice drums[DRUM_COUNT];

static inline float noise() {
  static uint32_t s = 0x2545f491;
  s ^= s << 13; s ^= s >> 17; s ^= s << 5;
  return int32_t(s) * (1 / 2147483648.f);
}
static float perSample(float seconds) { return expf(-1 / (RATE * seconds)); }

static void hitDrum(Drum d, float level) {
  DrumVoice& v = drums[d];
  v.level = level; v.body = v.air = 1; v.phase = 0; v.age = 0;
  if (d == HAT) drums[OPEN_HAT].air = min(drums[OPEN_HAT].air, .05f);  // closing it cuts the open one short
}

static void renderDrum(Drum d, float* out) {
  DrumVoice& v = drums[d];
  if (v.body < .001f && v.air < .001f) return;
  static const float BODY[] = {.13f, .06f, .001f, .001f, .001f, .012f}, AIR[] = {.004f, .075f, .07f, .022f, .13f, .004f};
  static const float bodyFade[] = {perSample(BODY[0]), perSample(BODY[1]), perSample(BODY[2]), perSample(BODY[3]), perSample(BODY[4]), perSample(BODY[5])};
  static const float airFade[] = {perSample(AIR[0]), perSample(AIR[1]), perSample(AIR[2]), perSample(AIR[3]), perSample(AIR[4]), perSample(AIR[5])};
  const float hz = d == KICK ? 52 + 190 * expf(-v.age / (RATE * .022f)) : d == SNARE ? 190 : 1650;
  for (int i = 0; i < BLOCK; i++, v.age++) {
    const float n = noise();
    float s = 0;
    switch (d) {
      case KICK: s = sine(v.phase) * v.body * 1.3f + n * v.air * .3f; break;
      case SNARE: s = sine(v.phase) * v.body * .6f + (n - v.last) * v.air * .5f; break;
      case CLAP:  // three quick slaps, then the room
        if (v.age < 1323 && v.age % 441 == 0) v.air = 1;
        v.last2 += .25f * (n - v.last2);
        s = (v.last2 - v.last) * v.air * (v.age < 1323 ? 1 - v.age % 441 / 500.f : 1) * 2.4f;
        v.last += .06f * (v.last2 - v.last);
        break;
      case RIM: s = (sine(v.phase) + .5f * sine(v.phase * .31f)) * v.body + n * v.air * .2f; break;
      default: s = (n - 2 * v.last + v.last2) * v.air * .4f; v.last2 = v.last; break;  // bright noise
    }
    if (d != CLAP) v.last = n;
    out[i] += s * v.level;
    v.body *= bodyFade[d];
    v.air *= airFade[d];
    v.phase += hz / RATE;
    if (d != RIM && v.phase >= 1) v.phase -= 1;  // the rim's second tone needs the whole count, and is soon over
  }
}

// Effects after the mix: a small Schroeder reverb, a dotted-eighth echo, the tilt filter and the volume.
static Fx fx = DRY;
static float gain = 1, toneK = 1, toneTarget = 1, tone1 = 0, tone2 = 0;
static constexpr int COMBS = 4, ALLPASSES = 2, ECHO_MAX = RATE * 6 / 5;
static constexpr int COMB_LEN[COMBS] = {1116, 1188, 1277, 1356}, ALLPASS_LEN[ALLPASSES] = {556, 441};
static float combBuf[COMBS][1356], allpassBuf[ALLPASSES][556], combLow[COMBS];
static int combAt[COMBS], allpassAt[ALLPASSES];
static int16_t* echoBuf;  // in PSRAM
static int echoAt = 0, echoLen = RATE / 2, echoClearing = 0;  // the old echo is wiped a slice a block, not all at once

static inline float reverb(float x) {
  float out = 0;
  for (int c = 0; c < COMBS; c++) {
    float& slot = combBuf[c][combAt[c]];
    combLow[c] += .3f * (slot - combLow[c]);  // damped: the room's walls soak up the highs
    out += slot;
    slot = x + combLow[c] * .78f;
    if (++combAt[c] >= COMB_LEN[c]) combAt[c] = 0;
  }
  out *= .25f;
  for (int a = 0; a < ALLPASSES; a++) {
    float& slot = allpassBuf[a][allpassAt[a]];
    const float y = slot - out;
    slot = out + slot * .5f;
    out = y;
    if (++allpassAt[a] >= ALLPASS_LEN[a]) allpassAt[a] = 0;
  }
  return out;
}

static constexpr int SCOPE = 1024;  // half rate: 46 ms
static float scopeBuf[SCOPE];
static volatile int scopeAt = 0;

static void effects(float* mix) {
  if (echoClearing > 0 && echoBuf) {  // 2 kB a block: a whole memset of PSRAM takes 6 ms, twice the block
    const int n = min(echoClearing, 1024);
    memset(echoBuf + ECHO_MAX - echoClearing, 0, n * sizeof(int16_t));
    echoClearing -= n;
  }
  const bool room = fx == ROOM || fx == ROOM_ECHO, echo = (fx == ECHO || fx == ROOM_ECHO) && echoBuf && !echoClearing;
  toneK += (toneTarget - toneK) * .05f;  // per block, so a sweep is smooth
  const bool filtered = toneK < .995f;
  for (int i = 0; i < BLOCK; i++) {
    float x = mix[i];
    if (echo) {
      int at = echoAt - echoLen;
      if (at < 0) at += ECHO_MAX;
      const float back = echoBuf[at] * (1 / 16384.f);
      x += back * .45f;
      echoBuf[echoAt] = int16_t(constrain((mix[i] + back * .4f) * 16384, -32767.f, 32767.f));
      if (++echoAt >= ECHO_MAX) echoAt = 0;
    }
    if (room) x += reverb(x) * .35f;
    if (filtered) { tone1 += toneK * (x - tone1); tone2 += toneK * (tone1 - tone2); x = tone2; }
    if (i & 1) { scopeBuf[scopeAt] = x; scopeAt = (scopeAt + 1) % SCOPE; }  // before the volume, so turned down still shows
    mix[i] = x * gain;
  }
}

void synthScope(float* out, int n) {
  n = constrain(n, 1, 600);
  const int end = scopeAt, span = SCOPE - n - 8;
  int start = (end - n + SCOPE) % SCOPE;
  for (int back = 0; back < span - 200 && back < 400; back++) {  // the latest rising zero crossing that leaves n after it
    const int i = (end - n - back + SCOPE * 2) % SCOPE, j = (i + SCOPE - 1) % SCOPE;
    if (scopeBuf[j] < 0 && scopeBuf[i] >= 0) { start = i; break; }
  }
  for (int k = 0; k < n; k++) out[k] = scopeBuf[(start + k) % SCOPE];
}

static void audioTask(void*) {
  static float mix[BLOCK];
  static int16_t pcm[BLOCK * 2];
  for (;;) {
    uint32_t t0 = micros();
    Event e;
    while (xQueueReceive(events, &e, 0)) switch (e.type) {
      case EV_ON: noteOn(e.value, e.level); break;
      case EV_OFF: for (auto& v : voices) if (v.active && v.note == e.value) { v.held = false; v.attacking = false; } break;
      case EV_ALL_OFF: for (auto& v : voices) { v.held = false; v.attacking = false; } break;
      case EV_SOUND: sound = Sound(e.value); break;
      case EV_DRUM: hitDrum(Drum(e.value), e.level); break;
      case EV_FX:
        fx = Fx(e.value);
        echoClearing = ECHO_MAX;  // no old echoes when it comes back on
        memset(combBuf, 0, sizeof combBuf);
        memset(allpassBuf, 0, sizeof allpassBuf);
        break;
      case EV_VOLUME: gain = e.level; break;
      case EV_TONE: toneTarget = e.level; break;
      case EV_TEMPO: echoLen = constrain(int(RATE * 45.f / e.level), 1000, ECHO_MAX - 1); break;  // three sixteenths
    }
    memset(mix, 0, sizeof mix);
    for (auto& v : voices) if (v.active) renderVoice(v, mix);
    for (int d = 0; d < DRUM_COUNT; d++) renderDrum(Drum(d), mix);
    effects(mix);
    float pk = peak;
    for (int i = 0; i < BLOCK; i++) {
      float x = constrain(mix[i] * .9f, -3.f, 3.f);
      x = x * (27 + x * x) / (27 + 9 * x * x);  // soft clip
      if (fabsf(x) > pk) pk = fabsf(x);
      pcm[i * 2] = pcm[i * 2 + 1] = int16_t(x * 30000);
    }
    peak = pk;
    uint32_t us = micros() - t0;
    if (us > worstUs) worstUs = us;
    size_t written;
    i2s_channel_write(tx, pcm, sizeof pcm, &written, portMAX_DELAY);
  }
}

bool synthBegin() {
  for (int i = 0; i < TABLE; i++) sineTable[i] = sinf(2 * float(M_PI) * i / TABLE);
  events = xQueueCreate(64, sizeof(Event));
  echoBuf = (int16_t*)heap_caps_calloc(ECHO_MAX, sizeof(int16_t), MALLOC_CAP_SPIRAM);
  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan.dma_desc_num = 4;
  chan.dma_frame_num = BLOCK;
  chan.auto_clear = true;
  if (i2s_new_channel(&chan, &tx, nullptr) != ESP_OK) return false;
  i2s_std_config_t cfg = {};
  cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE);
  cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  cfg.gpio_cfg.bclk = gpio_num_t(I2S_BCK);
  cfg.gpio_cfg.ws = gpio_num_t(I2S_LRCK);
  cfg.gpio_cfg.dout = gpio_num_t(I2S_DATA);
  cfg.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(tx, &cfg) != ESP_OK || i2s_channel_enable(tx) != ESP_OK) return false;
  return xTaskCreatePinnedToCore(audioTask, "audio", 8192, nullptr, 20, nullptr, 0) == pdPASS;
}

static void post(Event e) { xQueueSend(events, &e, pdMS_TO_TICKS(5)); }
void synthNoteOn(uint8_t note, float level) { post({EV_ON, note, level}); }
void synthNoteOff(uint8_t note) { post({EV_OFF, note, 0}); }
void synthAllOff() { post({EV_ALL_OFF, 0, 0}); }
void synthDrum(Drum d, float level) { post({EV_DRUM, d, level}); }
void synthSetSound(Sound s) { post({EV_SOUND, s, 0}); }
void synthSetFx(Fx f) { post({EV_FX, f, 0}); }
void synthSetVolume(int v) { const float g = float(constrain(v, 0, VOLUME_MAX)) / VOLUME_DEFAULT; post({EV_VOLUME, 0, g * g}); }
// A one-pole coefficient from 250 Hz (0) up to wide open (1)
void synthSetTone(float t) { t = constrain(t, 0.f, 1.f); post({EV_TONE, 0, t >= .99f ? 1 : 1 - expf(-2 * float(M_PI) * 250 * powf(64, t) / RATE)}); }
void synthSetTempo(int bpm) { post({EV_TEMPO, 0, float(bpm)}); }
SynthStats synthStats() {
  SynthStats s{worstUs, uint32_t(1000000ull * BLOCK / RATE), peak};
  worstUs = 0; peak = 0;
  return s;
}
