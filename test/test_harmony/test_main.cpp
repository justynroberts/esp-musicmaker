// MIT License - Copyright (c) fintonlabs.com
#include <unity.h>
#include <initializer_list>
#include "harmony.h"
void setUp() {}
void tearDown() {}
static const Key C{0, false}, Am{9, true}, Eb{3, false};

static void expectNotes(const Voicing& v, std::initializer_list<int> want) {
  TEST_ASSERT_EQUAL(want.size(), v.count);
  int i = 0;
  for (int n : want) TEST_ASSERT_EQUAL(n, v.notes[i++]);
}
static void name(const char* want, const Key& k, int deg, ChordType t, int e) {
  TEST_ASSERT_EQUAL_STRING(want, chordName(buildChord(k, deg, t, e), k).c_str());
}
void test_auto_follows_key() {
  const char* maj[] = {"C", "Dm", "Em", "F", "G", "Am", "Bdim"};
  const char* min[] = {"Am", "Bdim", "C", "Dm", "Em", "F", "G"};
  for (int i = 0; i < 7; i++) { name(maj[i], C, i, AUTO, 0); name(min[i], Am, i, AUTO, 0); }
}
void test_names() {
  name("Cmaj7", C, 0, MAJ, EXT_M7);
  name("G7", C, 4, AUTO, EXT_m7);
  name("Dm9", C, 1, AUTO, EXT_m7 | EXT_9);
  name("Cadd9", C, 0, AUTO, EXT_9);
  name("C6/9", C, 0, AUTO, EXT_6 | EXT_9);
  name("Bm7b5", C, 6, AUTO, EXT_m7);
  name("Bdim7", C, 6, AUTO, EXT_6);
  name("G7sus4", C, 4, SUS, EXT_m7);
  name("Bb", Eb, 4, AUTO, 0);
  name("GmM7", C, 4, MIN, EXT_M7);
}
void test_voicing() {
  Chord c = buildChord(C, 0, AUTO, 0);
  expectNotes(voice(c, 60), {60, 64, 67});
  expectNotes(voice(c, 55), {55, 60, 64});
  TEST_ASSERT_EQUAL(36, voice(c, 60).bass);
  expectNotes(voice(buildChord(C, 0, MAJ, EXT_M7), 60), {60, 64, 67, 71});
}
void test_steps_are_inversions_and_reversible() {
  Chord c = buildChord(C, 0, AUTO, 0);
  int f = stepFloor(c, 60, 1);
  expectNotes(voice(c, f), {64, 67, 72});
  expectNotes(voice(c, stepFloor(c, f, -1)), {60, 64, 67});
}
void test_floor_stays_in_range() {
  for (int d = 0; d < 7; d++) for (int dir : {-1, 1}) {
    Chord c = buildChord(C, d, AUTO, 0);
    int f = FLOOR_DEFAULT;
    for (int i = 0; i < 40; i++) f = stepFloor(c, f, dir);
    TEST_ASSERT_TRUE(f >= FLOOR_MIN && f <= FLOOR_MAX);
  }
}
int main() {
  UNITY_BEGIN();
  RUN_TEST(test_auto_follows_key);
  RUN_TEST(test_names);
  RUN_TEST(test_voicing);
  RUN_TEST(test_steps_are_inversions_and_reversible);
  RUN_TEST(test_floor_stays_in_range);
  return UNITY_END();
}
