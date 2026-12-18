// MIT License - Copyright (c) fintonlabs.com
// Chord progressions that turn up again and again in film scores, dance music and pop. Notation: see parseSteps.
#pragma once
#include "seq.h"

struct Preset {
  const char* name;
  bool minor;
  uint8_t bpm, eighths;
  const char* steps;
  Sequence build(uint8_t tonic) const {
    Sequence q;
    parseSteps(steps, q);
    q.key = {tonic, minor};
    q.bpm = bpm;
    q.eighths = eighths;
    return q;
  }
};

constexpr int PRESET_GROUPS = 3, PRESETS_PER_GROUP = 6;
static const char* const PRESET_GROUP_NAMES[PRESET_GROUPS] = {"film", "dance", "pop"};
static const Preset PRESETS[PRESET_GROUPS * PRESETS_PER_GROUP] = {
    {"epic trailer", true, 90, 8, "1 6 3 7"},
    {"wonder", false, 80, 8, "1 2M 4 1"},         // the bright, lifted II
    {"farewell", false, 70, 8, "4 4m 1 -"},       // major IV falling to minor iv
    {"dread", true, 66, 8, "1 6 4 5M"},
    {"noir", true, 80, 8, "179 47 2d7 5M7"},
    {"canon", false, 72, 4, "1 5 6 3 4 1 4 5"},

    {"festival", true, 128, 8, "6 3 7 1"},
    {"trance", true, 138, 8, "6 7 1 -"},
    {"house", true, 122, 8, "17 47 77 3j"},
    {"deep house", true, 120, 8, "179 - 479 -"},
    {"garage", true, 132, 8, "6j 57 17 179"},
    {"disco", true, 117, 8, "47 77 3j 6j 2d7 5M7 17 -"},  // round the circle of fifths

    {"four chords", false, 100, 8, "1 5 6 4"},
    {"doo-wop", false, 108, 4, "1 6 4 5"},
    {"ballad", false, 76, 8, "6 4 1 5"},
    {"royal road", false, 120, 8, "4j 57 37 6"},
    {"andalusian", true, 110, 4, "1 7 6 5M"},
    {"two five one", false, 120, 8, "27 57 1j -"},
};
