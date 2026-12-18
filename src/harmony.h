// MIT License - Copyright (c) fintonlabs.com
// Chord logic only: no Arduino, so it runs in the native tests.
#pragma once
#include <cstdint>
#include <string>

enum ChordType : uint8_t { AUTO, DIM, MIN, MAJ, SUS };
enum Ext : uint8_t { EXT_6 = 1, EXT_m7 = 2, EXT_M7 = 4, EXT_9 = 8 };

struct Key {
  uint8_t tonic = 0;  // pitch class, 0 = C
  bool minor = false;
};

struct Chord {
  uint8_t root = 0;        // pitch class
  ChordType type = MAJ;    // never AUTO once built
  uint8_t exts = 0;
};

constexpr int MAX_NOTES = 7;
struct Voicing {
  uint8_t notes[MAX_NOTES] = {};
  int count = 0;
  uint8_t bass = 0;
};

constexpr int FLOOR_DEFAULT = 55, FLOOR_MIN = 43, FLOOR_MAX = 76;

Chord buildChord(const Key& key, int degree, ChordType type, uint8_t exts);
// Every chord is voiced as the lowest run of chord tones at or above `floor`. Keeping the floor
// still between chords gives smooth voice leading; moving it walks through the inversions.
Voicing voice(const Chord& c, int floor);
int stepFloor(const Chord& c, int floor, int dir);
std::string chordName(const Chord& c, const Key& key);
std::string noteName(int pc, const Key& key);
std::string keyName(const Key& key);
