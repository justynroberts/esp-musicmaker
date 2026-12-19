// MIT License - Copyright (c) fintonlabs.com
// How a held chord is played over a bar: a row of sixteenths for the whole chord, each of its notes, and the bass.
#pragma once
#include <bitset>
#include "harmony.h"

enum Lane : uint8_t { WHOLE, NOTE_4, NOTE_3, NOTE_2, NOTE_1, BASS_LANE, LANES };
constexpr int CELLS = 16;
using Notes = std::bitset<128>;

struct Pattern {
  char cells[LANES][CELLS + 1] = {};  // x strikes, - holds, anything else is silent
  char at(int lane, int cell) const { const char c = cells[lane][cell % CELLS]; return c == 'x' || c == '-' ? c : '.'; }
  bool empty() const;
  // The notes that sound during a sixteenth, and which of them are struck as it begins. A note that isn't already sounding
  // when it should be (the chord has just changed, say) needs striking too. `lanes` is a bit for each lane to include.
  void notes(const Voicing& v, int cell, uint8_t lanes, Notes& sound, Notes& strike) const;

  int noteEnd(int lane, int start) const;          // last cell of the note struck at `start`
  void setNote(int lane, int start, int end);      // strikes at `start`, held to `end`, over whatever was there
  void tap(int lane, int cell);                    // adds a note, removes one, joins it to the one before, or cuts one short
};

std::string toText(const Pattern& p);
bool fromText(const std::string& s, Pattern& p);

struct NamedPattern { const char* name; Pattern pattern; };
constexpr int PATTERNS_MADE = 10;  // new ones go at the end: a saved choice is an index into this list
static const NamedPattern PATTERN_LIST[PATTERNS_MADE] = {
    {"pulse", {{"x.x.x.x.x.x.x.x.", "", "", "", "", "x-------x-------"}}},
    {"offbeat", {{"..x-..x-..x-..x-", "", "", "", "", "x-..x-..x-..x-.."}}},
    {"piano", {{"x-.x-.x-..x-.x-.", "", "", "", "", "x-----x---x-----"}}},
    {"drift", {{"", "..........x-----", "......x---------", "...x------------", "x---------------", "x---------------"}}},
    {"trance", {{"x.xx.xx.x.xx.xx.", "", "", "", "", "..x-..x-..x-..x-"}}},
    {"house piano", {{"......x.........", ".x.x....x..x..x.", ".x.x....x..x..x.", ".x.x....x..x..x.", ".x.x....x..x..x.", "x.....x...x..x.."}}},
    {"stabs", {{"x..x..x...x..x..", "", "", "", "", "x.......x......."}}},
    {"skank", {{"..x...x...x...x.", "", "", "", "", "x-----..x-----.."}}},
    {"ballad", {{"", "......x-......x-", "....x---....x---", "..x-----..x-----", "x-------x-------", "x---------------"}}},
    {"gallop", {{"x.xxx.xxx.xxx.xx", "", "", "", "", "x---x---x---x---"}}},
};
