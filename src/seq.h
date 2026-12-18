// MIT License - Copyright (c) fintonlabs.com
// Chord sequences and their clock. No Arduino, and time is passed in, so it runs in the native tests.
#pragma once
#include "harmony.h"

constexpr int SEQ_STEPS = 8;
constexpr int BPM_MIN = 40, BPM_MAX = 240;

enum StepKind : uint8_t { EMPTY, REST, HOLD, PLAY_CHORD };

// Holds a scale degree rather than a root, so changing key transposes the sequence.
struct Step {
  StepKind kind = EMPTY;
  uint8_t degree = 0;
  ChordType type = AUTO;
  uint8_t exts = 0;
  uint8_t floor = FLOOR_DEFAULT;
  int8_t shift = 0;  // -1 flat or 1 sharp: a root off the scale
};
Chord chordOf(const Key& key, const Step& st);

// A whole idea: the steps and everything needed to play them back the same way.
struct Sequence {
  Step steps[SEQ_STEPS];
  Key key;
  uint8_t bpm = 110;
  uint8_t eighths = 4;  // length of a step
  uint8_t beat = 0;     // into BEAT_LIST; 0 is no drums
  int length() const;         // up to the last step that isn't empty: that is where it loops
  int chordAt(int i) const;   // the step whose chord sounds during step i (looks back through holds), or -1
  void remove(int i);         // closes the gap
};

// Steps as text: a degree 1-7 (b or # before it moves the root a semitone), then optionally a type (d m M s), extensions (6, 7 = m7, j = M7, 9) and @lowest-note.
// "-" holds, "r" rests, "." is empty. In A minor, "1 6 2d7 5M7@60 -" is Am F Bm7b5 E7, with the E7 held for two steps.
// A saved file has the key, tempo and step length above the steps, and the beat's name below them if it has one.
bool parseSteps(const char* s, Sequence& q);
std::string toText(const Sequence& q);              // the saved file
std::string stepText(const Step& st);               // one step, as in the steps line
bool fromText(const std::string& s, Sequence& q);  // leaves q alone unless the text is sound

uint32_t sixteenthMicros(int bpm);

// Ticks in sixteenths, so that chords and drums share one clock.
struct SeqClock {
  bool running = false;
  int step = -1, sub = 0;  // sub: sixteenths into the step
  uint32_t next = 0;  // micros; wraps safely
  void start(uint32_t now);
  void stop();
  // True when a sixteenth has begun; it begins a step too if sub is 0. `length` is read at every step, so a sequence can
  // be edited while it plays. `swing` is how late the off sixteenths are, in percent.
  bool tick(uint32_t now, int length, int subsPerStep, uint32_t sixteenthUs, int swing = 0);
};
