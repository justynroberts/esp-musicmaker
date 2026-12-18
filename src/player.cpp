// MIT License - Copyright (c) fintonlabs.com
#include "player.h"
#include <Arduino.h>
#include "midiout.h"
#include "synth.h"

static constexpr float CHORD_LEVEL = .20f, BASS_LEVEL = .26f;

static PlayMode mode = CHORD;
static Voicing current;
static bool sounding = false;
static uint32_t arpUs = 272727;
static uint32_t dueAt[128];  // 0 = nothing queued
static bool on[128];
static uint32_t struckAt[128];  // millis
static int arpStep = 0, arpNote = -1;
static uint32_t arpNext = 0;
static const Pattern* pattern = nullptr;
static int cell = 0;
static uint32_t cellNext = 0;
static bool follows = false, cellDue = false, chordDue = false;  // follows: the clock is the song's, not our own

static void start(uint8_t n, float level) { synthNoteOn(n, level); midiNoteOn(n, level, n == current.bass); struckAt[n] = millis() | 1; on[n] = true; dueAt[n] = 0; }
static void stop(uint8_t n) { if (on[n]) { synthNoteOff(n); midiNoteOff(n); } on[n] = false; dueAt[n] = 0; }
static bool wanted(int n) {
  if (n == current.bass) return true;
  if (mode == ARP) return n == arpNote;
  for (int i = 0; i < current.count; i++) if (current.notes[i] == n) return true;
  return false;
}

void playerSet(const Voicing& v, bool retrigger) {
  const uint32_t now = micros();
  const bool fresh = retrigger || !sounding;
  current = v;
  sounding = true;
  if (mode == PATTERNED) {  // playerTick does the rest, once the clock has caught up
    chordDue = true;
    if (fresh && !follows) { cell = 0; cellDue = true; cellNext = now + arpUs / 2; }
    return;
  }
  if (mode == ARP && fresh) { arpStep = 0; arpNext = now; arpNote = -1; }
  for (int n = 0; n < 128; n++) if ((on[n] || dueAt[n]) && (fresh || !wanted(n))) stop(n);
  if (!on[v.bass]) start(v.bass, BASS_LEVEL);
  if (mode == ARP) return;
  for (int i = 0; i < v.count; i++) {
    uint8_t n = v.notes[i];
    if (on[n] || dueAt[n]) continue;
    if (mode == STRUM && fresh && i) dueAt[n] = (now + i * STRUM_US) | 1;  // never the 0 that means empty
    else start(n, CHORD_LEVEL);
  }
}

void playerRelease() {
  sounding = false;
  for (int n = 0; n < 128; n++) if (on[n] || dueAt[n]) stop(n);
}

void playerSetMode(PlayMode m, const Pattern* p) {
  const bool was = sounding;
  playerRelease();
  mode = m == PATTERNED && !p ? CHORD : m;
  pattern = p;
  if (was) playerSet(Voicing(current), true);
}

void playerClock(int sixteenth) {
  follows = sixteenth >= 0;
  if (follows) { cell = sixteenth % CELLS; cellDue = true; }
  else cellNext = micros() + arpUs / 2;
}

static void patternTick(uint32_t now) {
  if (!follows && int32_t(now - cellNext) >= 0) { cell = (cell + 1) % CELLS; cellDue = true; cellNext += arpUs / 2; }
  if (!cellDue && !chordDue) return;
  Notes sound, strike;
  pattern->notes(current, cell, 255, sound, strike);
  if (!cellDue) strike.reset();  // only the chord changed, so notes in common carry on
  cellDue = chordDue = false;
  const float level = pattern->at(WHOLE, cell) == '.' ? CHORD_LEVEL * 1.4f : CHORD_LEVEL;
  for (int n = 0; n < 128; n++) if (on[n] && (!sound[n] || strike[n])) stop(n);
  for (int n = 0; n < 128; n++) if (sound[n] && !on[n]) start(n, n == current.bass ? BASS_LEVEL : level);
}

void playerSetTempo(int bpm) { arpUs = 30000000u / bpm; }

void playerTick() {
  if (!sounding) return;
  const uint32_t now = micros();
  if (mode == PATTERNED) return patternTick(now);
  for (int i = 0; i < current.count; i++) {
    uint8_t n = current.notes[i];
    if (dueAt[n] && int32_t(now - dueAt[n]) >= 0) start(n, CHORD_LEVEL);
  }
  if (mode == ARP && int32_t(now - arpNext) >= 0) {
    if (arpNote >= 0 && arpNote != current.bass) stop(arpNote);
    const int span = current.count + 1;  // up through the chord, then the lowest note an octave up
    const int i = arpStep++ % span;
    arpNote = i < current.count ? current.notes[i] : current.notes[0] + 12;
    start(arpNote, CHORD_LEVEL * 1.4f);
    arpNext += arpUs;
  }
}

uint32_t playerQuietFor() {
  int32_t quiet = INT32_MAX;
  if (!sounding) return quiet;
  const uint32_t now = micros();
  if (mode == PATTERNED) return cellDue || chordDue ? 0 : follows ? quiet : max(int32_t(cellNext - now), int32_t(0));
  if (mode == ARP) quiet = int32_t(arpNext - now);
  for (int i = 0; i < current.count; i++)
    if (const uint32_t due = dueAt[current.notes[i]]) quiet = min(quiet, int32_t(due - now));
  return max(quiet, int32_t(0));
}

uint32_t playerStruckMs(int note) { return struckAt[note & 127] ? millis() - struckAt[note & 127] : UINT32_MAX; }
