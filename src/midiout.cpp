// MIT License - Copyright (c) fintonlabs.com
#include "midiout.h"
#include <Arduino.h>
#include <esp_timer.h>
#include "USB.h"
#include "USBMIDI.h"

static USBMIDI usbMidi;  // constructed before USB starts, so the board enumerates as serial + MIDI

// The USB driver hangs if two tasks write to it at once: here the clock and loop()'s serial console. So every message
// goes through this queue to one sender, which writes only while holding usbLock; loop() holds it for everything but
// the redraw, so the clock waits a millisecond or two at worst rather than the 45 ms of a redraw.
SemaphoreHandle_t usbLock;
static QueueHandle_t outbox;
static void sender(void*) {
  midiEventPacket_t p;
  for (;;) {
    if (!xQueueReceive(outbox, &p, portMAX_DELAY)) continue;
    xSemaphoreTake(usbLock, portMAX_DELAY);
    do usbMidi.writePacket(&p); while (xQueueReceive(outbox, &p, 0));
    xSemaphoreGive(usbLock);
  }
}

void midiBegin() {
  usbLock = xSemaphoreCreateMutex();
  outbox = xQueueCreate(64, sizeof(midiEventPacket_t));
  xTaskCreatePinnedToCore(sender, "midiout", 3072, nullptr, 3, nullptr, 1);  // above loop(), so it runs during redraws
}

static void send(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  midiEventPacket_t p = {a, b, c, d};
  if (outbox) xQueueSend(outbox, &p, 0);  // full means nothing is listening; drop it
}
static void noteOn(uint8_t note, uint8_t vel, uint8_t ch) { send(0x09, uint8_t(0x90 | (ch - 1)), note, vel); }
static void noteOff(uint8_t note, uint8_t ch) { send(0x08, uint8_t(0x80 | (ch - 1)), note, 0); }
static constexpr uint8_t CHORDS = 1, DRUMS = 10;
static constexpr uint8_t DRUM_NOTE[DRUM_COUNT] = {36, 38, 39, 42, 46, 37};  // kick, snare, clap, closed and open hat, rim
static constexpr float FULL = .20f;  // the player's chord level, sent as velocity 80
static bool enabled = true;
static bool held[128];
static uint32_t drumOffAt[DRUM_COUNT];  // millis, 0 = not sounding

static uint8_t velocity(float level, float full) { return uint8_t(constrain(int(level / full * 80 + .5f), 1, 127)); }

void midiNoteOn(uint8_t note, float level) {
  if (!enabled || note > 127) return;
  if (held[note]) noteOff(note, CHORDS);
  noteOn(note, velocity(level, FULL), CHORDS);
  held[note] = true;
}

void midiNoteOff(uint8_t note) {
  if (note > 127 || !held[note]) return;
  noteOff(note, CHORDS);
  held[note] = false;
}

void midiDrum(Drum d, float level) {
  if (!enabled || d >= DRUM_COUNT) return;
  if (drumOffAt[d]) noteOff(DRUM_NOTE[d], DRUMS);
  noteOn(DRUM_NOTE[d], velocity(level, .5f), DRUMS);  // a full kick is .5
  drumOffAt[d] = millis() | 1;
}

void midiTick() {
  const uint32_t now = millis();
  for (int d = 0; d < DRUM_COUNT; d++)
    if (drumOffAt[d] && now - drumOffAt[d] >= 40) { noteOff(DRUM_NOTE[d], DRUMS); drumOffAt[d] = 0; }
}

void midiSetEnabled(bool on) {
  if (!on) {
    for (int n = 0; n < 128; n++) midiNoteOff(n);
    for (int d = 0; d < DRUM_COUNT; d++) if (drumOffAt[d]) { noteOff(DRUM_NOTE[d], DRUMS); drumOffAt[d] = 0; }
  }
  enabled = on;
}

bool midiEnabled() { return enabled; }

// Clock: 24 a beat, from a periodic timer rather than loop(), which a redraw can hold up for 45 ms. The timer's callback
// only queues the tick; tempo and start restart the timer from loop().
static esp_timer_handle_t clockTimer;
static int clockBpm;

static void realtime(uint8_t status) { send(0x0F, status, 0, 0); }  // cable 0, single-byte message

static void clockTick(void*) { if (enabled) realtime(0xF8); }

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
  if (enabled) { realtime(0xFA); realtime(0xF8); }  // the first tick after start is the first beat
  restartClock();
}

void midiClockStop() { if (enabled) realtime(0xFC); }
