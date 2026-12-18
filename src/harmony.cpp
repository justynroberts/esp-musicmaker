// MIT License - Copyright (c) fintonlabs.com
#include "harmony.h"

static const uint8_t MAJOR[7] = {0, 2, 4, 5, 7, 9, 11};
static const uint8_t MINOR[7] = {0, 2, 3, 5, 7, 8, 10};

static uint16_t pitchMask(const Chord& c) {
  uint16_t m = 1;
  switch (c.type) {
    case DIM: m |= 1 << 3 | 1 << 6; break;
    case MIN: m |= 1 << 3 | 1 << 7; break;
    case SUS: m |= 1 << 5 | 1 << 7; break;
    default:  m |= 1 << 4 | 1 << 7; break;
  }
  if (c.exts & EXT_6)  m |= 1 << 9;
  if (c.exts & EXT_m7) m |= 1 << 10;
  if (c.exts & EXT_M7) m |= 1 << 11;
  if (c.exts & EXT_9)  m |= 1 << 2;
  return m;
}

static bool hasNote(const Chord& c, int midi) { return pitchMask(c) >> ((midi - c.root + 120) % 12) & 1; }

Chord buildChord(const Key& key, int degree, ChordType type, uint8_t exts, int shift) {
  const uint8_t* s = key.minor ? MINOR : MAJOR;
  Chord c;
  c.root = (key.tonic + s[degree % 7] + 12 + shift) % 12;
  c.exts = exts;
  c.type = type;
  c.spell = shift;
  if (type == AUTO && shift) c.type = MAJ;
  else if (type == AUTO) {
    int third = (s[(degree + 2) % 7] - s[degree % 7] + 12) % 12;
    int fifth = (s[(degree + 4) % 7] - s[degree % 7] + 12) % 12;
    c.type = fifth == 6 ? DIM : third == 3 ? MIN : MAJ;
  }
  return c;
}

Voicing voice(const Chord& c, int floor) {
  Voicing v;
  int want = __builtin_popcount(pitchMask(c));
  if (want > MAX_NOTES) want = MAX_NOTES;
  for (int n = floor; v.count < want && n < 128; n++)
    if (hasNote(c, n)) v.notes[v.count++] = n;
  v.bass = 36 + c.root;
  return v;
}

int stepFloor(const Chord& c, int floor, int dir) {
  int n = floor;
  if (dir > 0) {
    while (!hasNote(c, n)) n++;  // current lowest note...
    n++;                         // ...drops out, so the next tone joins on top
  } else {
    do n--; while (!hasNote(c, n));
  }
  return n < FLOOR_MIN || n > FLOOR_MAX ? floor : n;
}

static bool usesFlats(const Key& key) {
  int major = (key.tonic + (key.minor ? 3 : 0)) % 12;
  return major == 5 || major == 10 || major == 3 || major == 8 || major == 1;
}

std::string noteName(int pc, const Key& key, int spell) {
  static const char* SHARP[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  static const char* FLAT[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
  return (spell ? spell < 0 : usesFlats(key)) ? FLAT[pc % 12] : SHARP[pc % 12];
}
std::string rootName(const Chord& c, const Key& key) { return noteName(c.root, key, c.spell); }

std::string keyName(const Key& key) { return noteName(key.tonic, key) + (key.minor ? " min" : " maj"); }

std::string chordName(const Chord& c, const Key& key) {
  const bool six = c.exts & EXT_6, b7 = c.exts & EXT_m7, M7 = c.exts & EXT_M7, nine = c.exts & EXT_9;
  std::string s = rootName(c, key);
  if (c.type == DIM && b7 && !M7) {
    s += nine ? "m9b5" : "m7b5";
    return six ? s + "/6" : s;
  }
  if (c.type == DIM && six && !M7) return s + (nine ? "dim9" : "dim7");
  if (c.type == MIN) s += "m";
  if (c.type == DIM) s += "dim";
  if (M7) s += c.type == MIN || c.type == DIM ? (nine ? "M9" : "M7") : (nine ? "maj9" : "maj7");
  else if (b7) s += nine ? "9" : "7";
  if (M7 && b7) s += "+7";
  if (six) s += (b7 || M7) ? "/13" : nine ? "6/9" : "6";
  if (c.type == SUS) s += "sus4";
  if (nine && !b7 && !M7 && !six) s += "add9";
  return s;
}
