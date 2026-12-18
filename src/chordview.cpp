// MIT License - Copyright (c) fintonlabs.com
#include "chordview.h"
#include <Arduino.h>
#include "player.h"
#include "board.h"
#include "screen.h"
#include "synth.h"

static int count = 0;
static float angle[MAX_NOTES], target[MAX_NOTES];
static uint8_t note[MAX_NOTES];
static bool ext[MAX_NOTES];
static uint32_t lastFrame = 0;

static float nearest(float a, float to) { return to + TWO_PI * roundf((a - to) / TWO_PI); }  // same place, shortest way round

static bool isExtension(const Chord& c, int n) {
  const int i = (n - c.root + 120) % 12;
  return i == 2 || i >= 9;
}

void chordViewSet(const Chord& c, const Voicing& v, bool animate) {
  float old[MAX_NOTES];
  const int had = count;
  memcpy(old, angle, sizeof old);
  count = v.count;
  for (int i = 0; i < count; i++) {
    note[i] = v.notes[i];
    ext[i] = isExtension(c, note[i]);
    target[i] = (note[i] % 12) * TWO_PI / 12 - HALF_PI;
    angle[i] = animate && had ? nearest(old[i * had / count], target[i]) : target[i];
  }
}

static uint32_t sinceStruck() {
  uint32_t best = UINT32_MAX;
  for (int i = 0; i < count; i++) best = min(best, min(playerStruckMs(note[i]), playerStruckMs(note[i] + 12)));
  return best;
}

bool chordViewMoving(bool sounding) {
  for (int i = 0; i < count; i++) if (fabsf(angle[i] - target[i]) > .01f) return true;
  return sounding && sinceStruck() < 2500;
}

void chordViewDraw(int cx, int cy, int r, bool sounding, bool animate) {
  const uint32_t now = millis();
  const float ease = animate ? 1 - expf(-float(min<uint32_t>(now - lastFrame, 100)) / 55) : 1;
  lastFrame = now;
  for (int i = 0; i < 12; i++) {
    const float a = i * TWO_PI / 12 - HALF_PI;
    dot(cx + cosf(a) * r, cy + sinf(a) * r, 1.2f, RULE);
  }
  float x[MAX_NOTES], y[MAX_NOTES];
  for (int i = 0; i < count; i++) {
    angle[i] += (target[i] - angle[i]) * ease;
    if (fabsf(target[i] - angle[i]) < .01f) angle[i] = target[i];
    x[i] = cx + cosf(angle[i]) * r;
    y[i] = cy + sinf(angle[i]) * r;
  }
  const float swing = animate && sounding ? 4.5f * expf(-float(sinceStruck()) / 600) : 0;
  for (int i = 0; i < count; i++) {
    const int j = (i + 1) % count;
    const float dx = x[j] - x[i], dy = y[j] - y[i], len = max(sqrtf(dx * dx + dy * dy), 1.f);
    const float bend = swing * min(1.f, len / r) * sinf(now * .055f + i * 2.1f);
    const int parts = fabsf(bend) < .2f ? 1 : 8;
    float px = x[i], py = y[i];
    for (int k = 1; k <= parts; k++) {
      const float t = float(k) / parts, off = parts == 1 ? 0 : bend * sinf(t * PI);
      const float qx = x[i] + dx * t - dy / len * off, qy = y[i] + dy * t + dx / len * off;
      line(px, py, qx, qy, 1.6f, sounding ? PAPER : MUTED);
      px = qx; py = qy;
    }
  }
  for (int i = 0; i < count; i++) {
    const uint32_t struck = min(playerStruckMs(note[i]), playerStruckMs(note[i] + 12));
    const float pop = animate && sounding ? 3 * expf(-float(struck) / 160) : 0;
    if (animate && sounding && struck < 500) ring(x[i], y[i], 4 + struck * .03f, 1.4f, ext[i] ? AMBER : VOLT, 1 - struck / 500.f);
    dot(x[i], y[i], 3.4f + pop, !sounding ? MUTED : ext[i] ? AMBER : VOLT);
  }
}

static constexpr int TRAIL = 5;
static float trailX[TRAIL][MAX_NOTES], trailY[TRAIL][MAX_NOTES];
static int trailCount[TRAIL];

// What doesn't move: the ring, its names and the corners. Drawn again only when one of them changes.
static LGFX_Sprite* backdrop;
static std::string backdropKey;

static void drawBackdrop(const StageInfo& info, bool sounding, float cx, float cy, float r) {
  frame.fillScreen(BLACK_);  // drawn into the frame with the usual helpers, then kept
  ring(cx, cy, r, 1, RULE);
  for (int i = 0; i < 12; i++) {
    const float a = i * TWO_PI / 12 - HALF_PI;
    bool in = false;
    for (int k = 0; k < count; k++) in |= note[k] % 12 == i;
    dot(cx + cosf(a) * r, cy + sinf(a) * r, in ? 2 : 1.4f, in ? PAPER : RULE);
    text(noteName(i, info.key, info.spell), cx + cosf(a) * (r + 14), cy + sinf(a) * (r + 14), small, in && sounding ? PAPER : RULE);
  }
  text(info.top, 8, 14, small, MUTED, LEFT);
  text(info.right, 312 - textWidth(info.right, small), 14, small, MUTED, LEFT);
  for (int x = 10; x <= 310; x += 2) frame.drawPixel(x, 225, RULE);
  memcpy(backdrop->getBuffer(), frame.getBuffer(), SCREEN_W * SCREEN_H * 2);
}

// The wave straight into the frame, a column at a time: 600 antialiased segments cost 20 ms, this well under one
static void drawScope(bool sounding) {
  static float wave[300];
  synthScope(wave, 300);
  uint16_t* buf = (uint16_t*)frame.getBuffer();
  const uint16_t core = __builtin_bswap16(lgfx::color565(sounding ? 0xb8 : 0x9c, sounding ? 0xf7 : 0x99, sounding ? 0x06 : 0x92));
  const uint16_t glow = __builtin_bswap16(lgfx::color565(0x2e, 0x3e, 0x02));
  for (int pass = 0; pass < 2; pass++)  // a little smoothing: the buzz of a saw otherwise turns the line to fuzz
    for (int i = 1; i < 299; i++) wave[i] = (wave[i - 1] + 2 * wave[i] + wave[i + 1]) * .25f;
  static float level = .1f;  // follows the loudness, quickly up and slowly down, so quiet and loud both fill the strip
  float most = 0;
  for (int i = 0; i < 300; i++) most = max(most, fabsf(wave[i]));
  level = most > level ? most : level + (max(most, .02f) - level) * .25f;
  const float scale = 11 / level;
  int last = 225 - constrain(int(wave[0] * scale), -12, 12);
  for (int i = 1; i < 300; i++) {
    const int y = 225 - constrain(int(wave[i] * scale), -12, 12), x = 10 + i;
    const int top = min(last, y), bottom = max(last, y);
    for (int v = top - 2; v <= bottom + 2; v++) buf[v * SCREEN_W + x] = v < top || v > bottom ? glow : core;
    last = y;
  }
}

void chordStageDraw(const StageInfo& info, bool sounding, bool animate) {
  const float cx = 160, cy = 116, r = 76;
  const uint32_t now = millis();
  const float ease = animate ? 1 - expf(-float(min<uint32_t>(now - lastFrame, 100)) / 70) : 1;
  lastFrame = now;

  if (!backdrop) {
    backdrop = new LGFX_Sprite();
    backdrop->setColorDepth(16);
    backdrop->setPsram(true);
    if (!backdrop->createSprite(SCREEN_W, SCREEN_H)) { delete backdrop; backdrop = nullptr; }
  }
  std::string key = info.top + "|" + info.right + "|" + char(sounding) + char(info.spell + 2) + char(info.key.tonic) + char(info.key.minor);
  for (int k = 0; k < count; k++) key += char(note[k] % 12);
  if (backdrop && key != backdropKey) { drawBackdrop(info, sounding, cx, cy, r); backdropKey = key; }
  else if (backdrop) memcpy(frame.getBuffer(), backdrop->getBuffer(), SCREEN_W * SCREEN_H * 2);
  else frame.fillScreen(BLACK_);

  // the beat: the ring breathes on each one while something plays
  const float pulse = info.running && animate ? expf(-info.beat * 5) : 0;
  if (pulse > .02f) ring(cx, cy, r + 3, 3, VOLT, pulse * .35f);

  // where the notes are now, easing towards where they're going
  float x[MAX_NOTES], y[MAX_NOTES];
  bool moving = false;
  for (int i = 0; i < count; i++) {
    angle[i] += (target[i] - angle[i]) * ease;
    if (fabsf(target[i] - angle[i]) < .005f) angle[i] = target[i]; else moving = true;
    x[i] = cx + cosf(angle[i]) * r;
    y[i] = cy + sinf(angle[i]) * r;
  }
  // the trail: where the shape was a frame or two ago, fading
  if (animate) {
    for (int t = TRAIL - 1; t > 0; t--) { memcpy(trailX[t], trailX[t - 1], sizeof trailX[t]); memcpy(trailY[t], trailY[t - 1], sizeof trailY[t]); trailCount[t] = trailCount[t - 1]; }
    memcpy(trailX[0], x, sizeof x); memcpy(trailY[0], y, sizeof y); trailCount[0] = moving ? count : 0;
    for (int t = 2; t >= 1; t--)
      for (int i = 0; i < trailCount[t]; i++) {
        const int j = (i + 1) % trailCount[t];
        line(trailX[t][i], trailY[t][i], trailX[t][j], trailY[t][j], 1.5f, VOLT, .3f * (3 - t) / 3);
      }
  }

  const float swing = animate && sounding ? 5 * expf(-float(sinceStruck()) / 700) : 0;
  const uint32_t edge = sounding ? VOLT : MUTED;
  for (int pass = 0; pass < 2; pass++) {  // a glow, then the line itself
    if (pass == 0 && !sounding) continue;
    const float width = pass == 0 ? 7 : 2.2f, opacity = pass == 0 ? .22f : 1;
    for (int i = 0; i < count; i++) {
      const int j = (i + 1) % count;
      const float dx = x[j] - x[i], dy = y[j] - y[i], len = max(sqrtf(dx * dx + dy * dy), 1.f);
      const float bend = swing * min(1.f, len / r) * sinf(now * .05f + i * 2.1f);
      const int parts = fabsf(bend) < .2f ? 1 : 6;
      float px = x[i], py = y[i];
      for (int k = 1; k <= parts; k++) {
        const float t = float(k) / parts, off = parts == 1 ? 0 : bend * sinf(t * PI);
        const float qx = x[i] + dx * t - dy / len * off, qy = y[i] + dy * t + dx / len * off;
        line(px, py, qx, qy, width, pass == 1 ? edge : VOLT, opacity);
        px = qx; py = qy;
      }
    }
  }
  for (int i = 0; i < count; i++) {
    const uint32_t struck = min(playerStruckMs(note[i]), playerStruckMs(note[i] + 12));
    const uint32_t c = !sounding ? MUTED : ext[i] ? AMBER : VOLT;
    if (animate && sounding && struck < 900) {  // a ripple from each note as it's struck
      const float t = struck / 900.f;
      ring(x[i], y[i], 6 + t * 30, 2 * (1 - t) + .6f, c, (1 - t) * .8f);
    }
    const float pop = animate && sounding ? 4 * expf(-float(struck) / 180) : 0;
    if (sounding) dot(x[i], y[i], 8 + pop, c, .18f);
    dot(x[i], y[i], 4.5f + pop * .6f, c);
  }

  // the name in the middle, and the song's steps along the top
  if (!info.name.empty()) {
    const int w = textWidth(info.name, large), sw = textWidth(info.suffix, medium);
    text(info.name, cx - (w + sw + 2) / 2, cy - 4, large, sounding ? PAPER : MUTED, LEFT);
    text(info.suffix, cx - (w + sw + 2) / 2 + w + 2, cy + 3, medium, sounding ? PAPER : MUTED, LEFT);
  }
  if (info.running && info.steps > 0)
    for (int i = 0; i < info.steps; i++) {
      const float sx = 160 + (i - (info.steps - 1) / 2.f) * 12;
      if (i == info.step) frame.fillSmoothRoundRect(sx - 4, 9, 9, 9, 2, VOLT);
      else dot(sx, 14, 1.8f, RULE);
    }
  drawScope(sounding);
}

void voicingDraw(int x, int y, int length, bool upright, const Chord& c, const Voicing& v, bool sounding) {
  const float step = float(length) / 60;
  auto tick = [=](int n, float from, float to, float width, uint32_t color) {
    const float at = (n - 36 + .5f) * step;
    if (upright) line(x + from, y + length - at, x + to, y + length - at, width, color);
    else line(x + at, y + from, x + at, y + to, width, color);
  };
  for (int n = 36; n < 96; n += 12) tick(n, 4, 8, 1, RULE);
  auto mark = [&](int n) { tick(n, 1, 12, 1.8f, !sounding ? MUTED : isExtension(c, n) ? AMBER : VOLT); };
  mark(v.bass);
  for (int i = 0; i < v.count; i++) mark(v.notes[i]);
}
