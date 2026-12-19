// MIT License - Copyright (c) fintonlabs.com
#include "midiout.h"
#include <Arduino.h>
#include <esp_timer.h>
#include "USB.h"
#include "USBMIDI.h"
#include "blemidi.h"

static USBMIDI usbMidi;  // constructed before USB starts, so the board enumerates as serial + MIDI
static constexpr uint8_t CHORDS = 1, BASS = 2, DRUMS = 10;
static constexpr uint8_t DRUM_NOTE[DRUM_COUNT] = {36, 38, 39, 42, 46, 37};  // kick, snare, clap, closed and open hat, rim
static constexpr float FULL = .20f;  // the player's chord level, sent as velocity 80
static bool enabled = true, bassSplit = false;
static TempoMode tempoMode = TEMPO_SEND;
static uint8_t heldOn[128];  // the channel a note went out on, 0 = not held
static uint32_t drumOffAt[DRUM_COUNT];  // millis, 0 = not sounding

// The USB driver hangs if two tasks write to it at once: here the clock and loop()'s serial console. So every message
// goes through this queue to one sender, which writes only while holding usbLock; loop() holds it for everything but
// the redraw, so the clock waits a millisecond or two at worst rather than the 45 ms of a redraw. The sender also reads
// what comes in, which touches USB just as much.
SemaphoreHandle_t usbLock;
static QueueHandle_t outbox, inbox;

// What USB did, for finding out why it stops: events with their time, and how many packets went or were refused
static struct { uint32_t at; uint8_t what; } usbEvents[16];
static volatile int usbEventCount = 0;
static volatile uint32_t sentOk = 0, sentFailed = 0, lastFailAt = 0;
static void noteEvent(uint8_t what) { const int i = usbEventCount++ % 16; usbEvents[i] = {millis(), what}; }
static void onUsb(void*, esp_event_base_t base, int32_t id, void*) { noteEvent(base == ARDUINO_USB_EVENTS ? id : 10 + id); }

void midiUsbReport() {
  static const char* NAMES[] = {"started", "stopped", "suspend", "resume"};
  Serial.printf("usb: up %lus, midi sent %lu, refused %lu (last %lus ago), mounted %d, suspended %d\n", millis() / 1000,
                (unsigned long)sentOk, (unsigned long)sentFailed, lastFailAt ? (millis() - lastFailAt) / 1000 : 0,
                tud_mounted(), tud_suspended());
  const int n = usbEventCount;
  for (int k = max(0, n - 16); k < n; k++) {
    const auto& e = usbEvents[k % 16];
    if (e.what < 4) Serial.printf("  %lus %s\n", e.at / 1000, NAMES[e.what]);
    else Serial.printf("  %lus serial event %d\n", e.at / 1000, e.what - 10);
  }
}

static int sizeOf(uint8_t status) { return status >= 0xF8 ? 1 : (status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0 ? 2 : 3; }

static void sender(void*) {
  midiEventPacket_t p;
  uint8_t ble[48];
  for (;;) {
    bool got = xQueueReceive(outbox, &p, pdMS_TO_TICKS(1));  // wakes every millisecond to read clock in
    int n = 0;
    xSemaphoreTake(usbLock, portMAX_DELAY);
    while (got) {
      if (usbMidi.writePacket(&p)) sentOk++; else { sentFailed++; lastFailAt = millis(); }
      const int size = sizeOf(p.byte1);
      if (n + size <= int(sizeof ble)) { ble[n++] = p.byte1; if (size > 1) ble[n++] = p.byte2; if (size > 2) ble[n++] = p.byte3; }
      got = n < int(sizeof ble) - 3 && xQueueReceive(outbox, &p, 0);
    }
    midiEventPacket_t in;
    while (usbMidi.readPacket(&in))
      if (in.byte1 >= 0xF8) { const MidiIn m{in.byte1, uint32_t(micros())}; xQueueSend(inbox, &m, 0); }
    xSemaphoreGive(usbLock);
    bleMidiSend(ble, n);
    bleMidiFlush();
  }
}

void midiBegin() {
  USB.onEvent(onUsb);
  Serial.onEvent(onUsb);
  usbLock = xSemaphoreCreateMutex();
  outbox = xQueueCreate(64, sizeof(midiEventPacket_t));
  inbox = xQueueCreate(64, sizeof(MidiIn));
  xTaskCreatePinnedToCore(sender, "midiout", 4096, nullptr, 3, nullptr, 1);  // above loop(), so it runs during redraws
}

static void send(uint8_t status, uint8_t a = 0, uint8_t b = 0) {
  midiEventPacket_t p = {uint8_t(status >= 0xF0 ? 0x0F : status >> 4), status, a, b};
  if (outbox) xQueueSend(outbox, &p, 0);  // full means nothing is listening; drop it
}
static void noteOn(uint8_t note, uint8_t vel, uint8_t ch) { send(0x90 | (ch - 1), note, vel); }
static void noteOff(uint8_t note, uint8_t ch) { send(0x80 | (ch - 1), note, 0); }

static uint8_t velocity(float level, float full) { return uint8_t(constrain(int(level / full * 80 + .5f), 1, 127)); }

void midiNoteOn(uint8_t note, float level, bool bass) {
  if (!enabled || note > 127) return;
  if (heldOn[note]) noteOff(note, heldOn[note]);
  const uint8_t ch = bass && bassSplit ? BASS : CHORDS;
  noteOn(note, velocity(level, bass ? FULL * 1.3f : FULL), ch);
  heldOn[note] = ch;
}

void midiNoteOff(uint8_t note) {
  if (note > 127 || !heldOn[note]) return;
  noteOff(note, heldOn[note]);
  heldOn[note] = 0;
}

void midiDrum(Drum d, float level) {
  if (!enabled || d >= DRUM_COUNT) return;
  if (drumOffAt[d]) noteOff(DRUM_NOTE[d], DRUMS);
  noteOn(DRUM_NOTE[d], velocity(level, .5f), DRUMS);  // a full kick is .5
  drumOffAt[d] = millis() | 1;
}

void midiControl(uint8_t cc, uint8_t value) { if (enabled) send(0xB0 | (CHORDS - 1), cc & 127, value & 127); }

void midiTick() {
  const uint32_t now = millis();
  for (int d = 0; d < DRUM_COUNT; d++)
    if (drumOffAt[d] && now - drumOffAt[d] >= 40) { noteOff(DRUM_NOTE[d], DRUMS); drumOffAt[d] = 0; }
}

static void allOff() {
  for (int n = 0; n < 128; n++) midiNoteOff(n);
  for (int d = 0; d < DRUM_COUNT; d++) if (drumOffAt[d]) { noteOff(DRUM_NOTE[d], DRUMS); drumOffAt[d] = 0; }
}

void midiSetEnabled(bool on) {
  if (!on) allOff();
  enabled = on;
}
bool midiEnabled() { return enabled; }

void midiSetBassSplit(bool on) {
  if (on != bassSplit) allOff();  // a note-off must go to the channel its note-on did
  bassSplit = on;
}
bool midiBassSplit() { return bassSplit; }

// Clock: 24 a beat, from a periodic timer rather than loop(), which a redraw can hold up for 45 ms. The timer's callback
// only queues the tick; tempo and start restart the timer from loop().
static esp_timer_handle_t clockTimer;
static int clockBpm;
static bool sending() { return enabled && tempoMode == TEMPO_SEND; }

static void clockTick(void*) { if (sending()) send(0xF8); }

static void restartClock() {  // the next tick is one period from now
  if (!clockTimer) {
    esp_timer_create_args_t args = {};
    args.callback = clockTick;
    args.dispatch_method = ESP_TIMER_TASK;
    args.name = "midiclock";
    args.skip_unhandled_events = true;
    if (esp_timer_create(&args, &clockTimer) != ESP_OK) { clockTimer = nullptr; return; }
  }
  esp_timer_stop(clockTimer);  // harmless if it was not running
  esp_timer_start_periodic(clockTimer, 2500000u / clockBpm);  // 60 s / 24
}

void midiClockTempo(int bpm) {
  if (bpm == clockBpm || bpm <= 0) return;
  clockBpm = bpm;
  restartClock();
}

void midiClockStart(uint32_t) {
  if (!clockBpm) return;
  if (sending()) { send(0xFA); send(0xF8); }  // the first tick after start is the first beat
  restartClock();
}

void midiClockStop() { if (sending()) send(0xFC); }

void midiSetTempoMode(TempoMode m) { tempoMode = TempoMode(m % TEMPO_MODES); }
TempoMode midiTempoMode() { return tempoMode; }

bool midiReceive(MidiIn& m) { return inbox && xQueueReceive(inbox, &m, 0); }
