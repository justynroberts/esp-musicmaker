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

// Each group is three pages of six. Tapping a group's name again turns its page.
constexpr int PRESET_GROUPS = 3, PRESETS_PAGE = 6, PRESET_PAGES = 3, PRESETS_PER_GROUP = PRESETS_PAGE * PRESET_PAGES;
static const char* const PRESET_GROUP_NAMES[PRESET_GROUPS] = {"film", "dance", "pop"};
static const Preset PRESETS[PRESET_GROUPS * PRESETS_PER_GROUP] = {
    {"epic trailer", true, 90, 8, "1 6 3 7"},
    {"wonder", false, 80, 8, "1 2M 4 1"},         // the bright, lifted II
    {"farewell", false, 70, 8, "4 4m 1 -"},       // major IV falling to minor iv
    {"dread", true, 66, 8, "1 6 4 5M"},
    {"noir", true, 80, 8, "179 47 2d7 5M7"},
    {"canon", false, 72, 4, "1 5 6 3 4 1 4 5"},
    {"hero", false, 100, 8, "1 b7 4 1"},          // the rock-and-brass bVII
    {"victory", false, 110, 4, "b6 b7 1 -"},       // bVI bVII I, the game-level fanfare
    {"sinister", true, 70, 8, "1 b2 1 -"},         // the Phrygian bII
    {"floating", false, 72, 8, "1j 2M 1j 2M"},     // Lydian: major II over the tonic
    {"mediants", false, 84, 8, "1 b6 1 b3"},       // chromatic mediants, the space-opera sound
    {"time lapse", true, 66, 8, "1 5 7 4M"},       // minor with the Dorian major IV
    {"pastoral", false, 80, 8, "1 4 1 5"},
    {"elegy", true, 64, 8, "1 4 6 5M"},
    {"ascent", false, 76, 8, "4 5 6 1"},           // climbing to the relative minor, then home
    {"picardy", true, 70, 8, "1 4 5M 1M"},         // a minor piece that ends major
    {"tritone", true, 60, 8, "1 #4d 1 #4d"},       // the horror interval
    {"lullaby", false, 68, 8, "1 3 4 4m"},

    {"festival", true, 128, 8, "6 3 7 1"},
    {"trance", true, 138, 8, "6 7 1 -"},
    {"house", true, 122, 8, "17 47 77 3j"},
    {"deep house", true, 120, 8, "179 - 479 -"},
    {"garage", true, 132, 8, "6j 57 17 179"},
    {"disco", true, 117, 8, "47 77 3j 6j 2d7 5M7 17 -"},  // round the circle of fifths
    {"euphoria", true, 138, 8, "6 4 1 7"},
    {"progressive", true, 126, 8, "1 3 7 6"},
    {"french touch", false, 123, 8, "27 5 1j 67"},
    {"two step", true, 134, 8, "17 47 57 47"},
    {"liquid", false, 174, 8, "4j 37 67 27"},      // drum and bass, all sevenths
    {"warehouse", true, 130, 8, "19 - 69 -"},
    {"italo", true, 120, 8, "1 7 6 7"},
    {"eurodance", true, 140, 8, "1 6 7 5"},
    {"balearic", false, 112, 8, "1j 4j 1j 4j"},
    {"nu disco", false, 118, 8, "1j 67 27 57"},
    {"future bass", false, 150, 8, "4j 19 5 67"},
    {"afro house", true, 122, 8, "17 47 17 7"},

    {"four chords", false, 100, 8, "1 5 6 4"},
    {"doo-wop", false, 108, 4, "1 6 4 5"},
    {"ballad", false, 76, 8, "6 4 1 5"},
    {"royal road", false, 120, 8, "4j 57 37 6"},
    {"andalusian", true, 110, 4, "1 7 6 5M"},
    {"two five one", false, 120, 8, "27 57 1j -"},
    {"blues", false, 120, 8, "17 - 47 17 57 47 17 57"},  // twelve-bar, folded into eight
    {"optimist", false, 104, 8, "4 1 5 6"},
    {"major three", false, 92, 8, "1 3M 4 4m"},    // the major III and the minor iv
    {"amen", false, 84, 8, "1 4 1 -"},              // the plagal cadence
    {"twist", false, 132, 4, "1 4 5 4"},
    {"neo soul", false, 96, 8, "4j 3M7 67 5m7"},    // IVmaj7 III7 vi7 v7
    {"dark pop", true, 100, 8, "1 4 7 3"},
    {"gospel", false, 76, 4, "1 17 4 4m 1 6 27 57"},
    {"country", false, 116, 4, "1 - 4 1 5 - 1 -"},
    {"riff rock", false, 126, 8, "1 b3 4 1"},
    {"turnaround", false, 112, 4, "1 6 27 57"},
    {"city pop", false, 104, 8, "4j 37 67 1j"},
};
