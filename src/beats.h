// MIT License - Copyright (c) fintonlabs.com
// Drum patterns, a character per sixteenth: x loud, o soft. One or two bars long.
#pragma once
#include <cstdint>
#include <cstring>

enum Drum : uint8_t { KICK, SNARE, CLAP, HAT, OPEN_HAT, RIM, DRUM_COUNT };

struct Beat {
  const char* name;
  uint8_t swing;  // how late the off sixteenths are, in percent of a sixteenth
  const char* hits[DRUM_COUNT];
  int length() const { return hits[KICK] ? strlen(hits[KICK]) : 16; }
  // 0 = silent, 1 = soft, 2 = loud
  int at(int drum, int sixteenth) const {
    if (!hits[drum]) return 0;
    const char c = hits[drum][sixteenth % length()];
    return c == 'x' ? 2 : c == 'o' ? 1 : 0;
  }
};

constexpr int BEATS = 8;
static const Beat BEAT_LIST[BEATS] = {
    {"off", 0, {}},
    {"pop", 0, {"x-------x-x-----", "----x-------x---", nullptr, "x-o-x-o-x-o-x-o-"}},
    {"house", 0, {"x---x---x---x---", nullptr, "----x-------x---", "o--oo--oo--oo--o", "--x---x---x---x-"}},
    {"garage", 30, {"x---------x-----", "----x-------x---", nullptr, "--xo--x---xo--x-", nullptr, "-------o-o-----o"}},
    {"hip hop", 20, {"x------x--x-----", "----x----o--x---", nullptr, "x-o-x-ox-ox-x-o-"}},
    {"trap", 0, {"x-----x---------x-x-------x-----", nullptr, "--------x---------------x-------",
                 "x-o-x-o-x-ooo-o-x-o-x-o-x-o-xooo", "--------------x-----------------"}},
    {"slow", 0, {"x---------------x-----x-------o-", nullptr, nullptr, "x---o---x---o---x---o---x---o---", nullptr,
                 "--------x---------------x-------"}},
    {"bossa", 0, {"x--ox--ox--ox--o", nullptr, nullptr, "o-o-o-o-o-o-o-o-", nullptr, "x--x--x---x--x--"}},
};
