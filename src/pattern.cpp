// MIT License - Copyright (c) fintonlabs.com
#include "pattern.h"

bool Pattern::empty() const {
  for (int l = 0; l < LANES; l++) for (int i = 0; i < CELLS; i++) if (at(l, i) != '.') return false;
  return true;
}

void Pattern::notes(const Voicing& v, int cell, uint8_t lanes, Notes& sound, Notes& strike) const {
  sound.reset();
  strike.reset();
  for (int l = 0; l < LANES; l++) {
    const char c = at(l, cell);
    if (c == '.' || !(lanes >> l & 1) || !v.count) continue;
    const auto add = [&](int n) { sound.set(n & 127); if (c == 'x') strike.set(n & 127); };
    if (l == WHOLE) for (int i = 0; i < v.count; i++) add(v.notes[i]);
    else if (l == BASS_LANE) add(v.bass);
    else { const int i = NOTE_1 - l; add(v.notes[i % v.count] + i / v.count * 12); }  // a triad's fourth note is its first, an octave up
  }
}

int Pattern::noteEnd(int lane, int start) const {
  while (start + 1 < CELLS && at(lane, start + 1) == '-') start++;
  return start;
}

void Pattern::setNote(int lane, int start, int end) {
  char* c = cells[lane];
  for (int i = start + 1, last = noteEnd(lane, start); i <= last; i++) c[i] = '.';
  c[start] = 'x';
  const int tail = noteEnd(lane, end);  // what's left of a note that this one covers the start of
  for (int i = start + 1; i <= tail; i++) c[i] = i <= end ? '-' : '.';
}

void Pattern::tap(int lane, int cell) {
  char* c = cells[lane];
  const char was = at(lane, cell);
  if (was == '.') { c[cell] = 'x'; return; }
  if (was == 'x' && cell && at(lane, cell - 1) != '.') { c[cell] = '-'; return; }
  for (int i = cell, last = noteEnd(lane, cell); i <= last; i++) c[i] = '.';
}

std::string toText(const Pattern& p) {
  std::string s;
  for (int l = 0; l < LANES; l++) for (int i = 0; i < CELLS; i++) s += p.at(l, i);
  return s;
}

bool fromText(const std::string& s, Pattern& p) {
  if (s.size() != LANES * CELLS || s.find_first_not_of("x-.") != std::string::npos) return false;
  for (int l = 0; l < LANES; l++) for (int i = 0; i < CELLS; i++) p.cells[l][i] = s[l * CELLS + i];
  return true;
}
