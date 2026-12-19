// MIT License - Copyright (c) fintonlabs.com
#include <unity.h>
#include "beats.h"
#include "generate.h"
#include "midifile.h"
#include "presets.h"
#include "seq.h"
void setUp() {}
void tearDown() {}

static Sequence make(const char* pattern) {  // digit = chord on that degree, r = rest, - = hold, . = empty
  Sequence s;
  for (int i = 0; pattern[i]; i++) {
    const char c = pattern[i];
    s.steps[i].kind = c == 'r' ? REST : c == '-' ? HOLD : c == '.' ? EMPTY : PLAY_CHORD;
    if (c >= '0' && c <= '6') s.steps[i].degree = c - '0';
  }
  return s;
}
void test_length_is_last_used_step() {
  TEST_ASSERT_EQUAL(0, make("").length());
  TEST_ASSERT_EQUAL(4, make("0345").length());
  TEST_ASSERT_EQUAL(4, make("034r").length());
  TEST_ASSERT_EQUAL(6, make("0..3.5").length());
  TEST_ASSERT_EQUAL(8, make("01234560").length());
}
void test_holds_look_back() {
  Sequence s = make("0--r-3.-");
  const int want[] = {0, 0, 0, -1, -1, 5, -1, -1};
  for (int i = 0; i < 8; i++) TEST_ASSERT_EQUAL(want[i], s.chordAt(i));
  TEST_ASSERT_EQUAL(-1, make("-").chordAt(0));
}
void test_remove_closes_gap() {
  Sequence s = make("01234560");
  s.remove(1);
  TEST_ASSERT_EQUAL(7, s.length());
  TEST_ASSERT_EQUAL(2, s.steps[1].degree);
  s.remove(7);
  TEST_ASSERT_EQUAL(7, s.length());
}
void test_clock_loops_without_drift_across_wrap() {
  SeqClock c;
  const uint32_t us = sixteenthMicros(120), t0 = 0xFFFFFFFFu - 700000;  // micros() wraps during this
  TEST_ASSERT_EQUAL(125000, us);
  c.start(t0);
  int fired = 0;
  for (uint32_t t = 0; t <= 32 * us; t += 1300) if (c.tick(t0 + t, 3, 4, us)) {
    TEST_ASSERT_EQUAL(fired / 4 % 3, c.step);
    TEST_ASSERT_EQUAL(fired++ % 4, c.sub);
  }
  TEST_ASSERT_EQUAL(32, fired);
  TEST_ASSERT_EQUAL_UINT32(t0 + 32 * us, c.next);
}
void test_clock_survives_edits_and_stalls() {
  SeqClock c;
  c.start(0);
  for (int i = 0; i < 12; i++) c.tick(i * 100, 8, 2, 100);
  TEST_ASSERT_EQUAL(5, c.step);
  TEST_ASSERT_TRUE(c.tick(1200, 4, 2, 100));  // shortened underneath it
  TEST_ASSERT_EQUAL(0, c.step);
  TEST_ASSERT_TRUE(c.tick(5000, 4, 2, 100));
  TEST_ASSERT_FALSE(c.tick(5050, 4, 2, 100));  // no burst of catching up
  TEST_ASSERT_FALSE(c.tick(5200, 0, 2, 100));  // emptied underneath it
  TEST_ASSERT_FALSE(c.running);
}
void test_swing_delays_only_the_off_sixteenths() {
  SeqClock c;
  c.start(0);
  std::string at;
  for (uint32_t t = 0; t < 600; t++) if (c.tick(t, 4, 2, 100, 30)) at += std::to_string(t) + " ";
  TEST_ASSERT_EQUAL_STRING("0 130 200 330 400 530 ", at.c_str());
}
static void chords(const char* want, const Sequence& q) {
  std::string got;
  for (int i = 0; i < q.length(); i++) {
    const Step& st = q.steps[i];
    got += st.kind == PLAY_CHORD ? chordName(chordOf(q.key, st), q.key) : st.kind == HOLD ? "-" : "r";
    got += ' ';
  }
  TEST_ASSERT_EQUAL_STRING(want, got.c_str());
}
void test_text_round_trip() {
  Sequence a, b;
  TEST_ASSERT_TRUE(parseSteps("1 6j 2d7 5M7@60 - r . 4s69", a));
  a.key = {9, true}; a.bpm = 87; a.eighths = 8;
  chords("Am Fmaj7 Bm7b5 E7 - r r D6/9sus4 ", a);
  TEST_ASSERT_TRUE(fromText(toText(a), b));
  TEST_ASSERT_EQUAL_STRING(toText(a).c_str(), toText(b).c_str());
  TEST_ASSERT_EQUAL(60, b.steps[3].floor);
  TEST_ASSERT_EQUAL(87, b.bpm);
  TEST_ASSERT_TRUE(b.key.minor);
  TEST_ASSERT_TRUE(fromText(toText(Sequence()), b));
  TEST_ASSERT_EQUAL(0, b.length());
}
void test_borrowed_chords() {
  Sequence q;
  q.key = {0, false};
  TEST_ASSERT_TRUE(parseSteps("b7 #4d 1 b3m7", q));
  TEST_ASSERT_EQUAL_STRING("Bb", chordName(chordOf(q.key, q.steps[0]), q.key).c_str());
  TEST_ASSERT_EQUAL_STRING("F#dim", chordName(chordOf(q.key, q.steps[1]), q.key).c_str());
  TEST_ASSERT_EQUAL_STRING("C", chordName(chordOf(q.key, q.steps[2]), q.key).c_str());
  TEST_ASSERT_EQUAL_STRING("Ebm7", chordName(chordOf(q.key, q.steps[3]), q.key).c_str());
  Sequence back;
  TEST_ASSERT_TRUE(fromText(toText(q), back));
  TEST_ASSERT_EQUAL(-1, back.steps[0].shift);
  TEST_ASSERT_EQUAL(1, back.steps[1].shift);
  TEST_ASSERT_EQUAL(0, back.steps[2].shift);
  TEST_ASSERT_FALSE(parseSteps("b", q));
  TEST_ASSERT_FALSE(parseSteps("#8", q));
}

void test_bad_text_is_refused() {
  Sequence q = make("012");
  for (const char* bad : {"", "hello", "chords 1\nkey 12 major\nbpm 100\neighths 4\nsteps 1", "chords 1\nkey 0 major\nbpm 999\neighths 4\nsteps 1",
                          "chords 1\nkey 0 major\nbpm 100\neighths 0\nsteps 1", "chords 1\nkey 0 major\nbpm 100\neighths 4\nsteps 8",
                          "chords 1\nkey 0 major\nbpm 100\neighths 4\nsteps 1@200", "chords 1\nkey 0 major\nbpm 100\neighths 4\nsteps 1 1 1 1 1 1 1 1 1"})
    TEST_ASSERT_FALSE_MESSAGE(fromText(bad, q), bad);
  TEST_ASSERT_EQUAL(3, q.length());
}
void test_presets_are_the_chords_they_claim() {
  for (auto& p : PRESETS) {
    TEST_ASSERT_NOT_NULL_MESSAGE(p.name, "a group is short of presets");
    Sequence q = p.build(0);
    TEST_ASSERT_TRUE_MESSAGE(q.length() >= 4, p.name);
  }
  chords("Am F C G ", PRESETS[0].build(9));
  chords("C Dm7 G7 Cmaj7 ", [] { Sequence q; parseSteps("1 27 57 1j", q); return q; }());
  chords("C Bb F C ", PRESETS[6].build(0));                     // hero: bVII
  chords("Ab Bb C - ", PRESETS[7].build(0));                    // victory: bVI bVII I
  chords("Am Bb Am - ", PRESETS[8].build(9));                   // sinister: Phrygian bII
  chords("Am D#dim Am D#dim ", PRESETS[16].build(9));           // tritone
  chords("Fmaj7 E7 Am7 Gm7 ", PRESETS[2 * PRESETS_PER_GROUP + 11].build(0));  // neo soul
  chords("C C7 F Fm C Am Dm7 G7 ", PRESETS[2 * PRESETS_PER_GROUP + 13].build(0));  // gospel
  chords("Dm7 G7 Cmaj7 Fmaj7 Bm7b5 E7 Am7 - ", PRESETS[PRESETS_PER_GROUP + 5].build(9));
}
void test_midi_bytes() {
  Sequence q;
  parseSteps("1 - r", q);  // C major held for two steps, then a rest
  const uint8_t want[] = {
      'M','T','h','d', 0,0,0,6, 0,1, 0,3, 1,0xE0,
      'M','T','r','k', 0,0,0,25, 0,0xFF,0x51,3,0x08,0x52,0xAE, 0,0xFF,0x58,4,4,2,24,8, 0,0xFF,0x59,2,0,0, 0,0xFF,0x2F,0,
      'M','T','r','k', 0,0,0,40, 0,0xFF,3,6,'C','h','o','r','d','s', 0,0x90,55,96, 0,0x90,60,96, 0,0x90,64,96,
      0x8F,0x00,0x80,55,0, 0,0x80,60,0, 0,0x80,64,0, 0x87,0x40,0xFF,0x2F,0,
      'M','T','r','k', 0,0,0,22, 0,0xFF,3,4,'B','a','s','s', 0,0x91,36,96, 0x8F,0x00,0x81,36,0, 0x87,0x40,0xFF,0x2F,0};
  const std::string got = toMidi(q);
  TEST_ASSERT_EQUAL(sizeof want, got.size());
  TEST_ASSERT_EQUAL_HEX8_ARRAY(want, (const uint8_t*)got.data(), sizeof want);
}
static std::string pitches(const std::string& midi) {  // "start:pitch" of every note on channel 1, in ticks
  std::string out;
  size_t p = midi.find("Chords") + 6;
  uint32_t now = 0;
  for (;;) {
    uint32_t d = 0;
    uint8_t b;
    do { b = midi[p++]; d = d << 7 | (b & 127); } while (b & 128);
    now += d;
    const uint8_t status = midi[p];
    if (status == 0xFF) return out + "end:" + std::to_string(now);
    if (status == 0x90) out += std::to_string(now) + ":" + std::to_string(midi[p + 1]) + " ";
    p += 3;
  }
}
void test_midi_as_played() {
  Sequence q;
  parseSteps("1 4", q);  // at 110 bpm, two beats each
  TEST_ASSERT_EQUAL_STRING("0:55 0:60 0:64 960:57 960:60 960:65 end:1920", pitches(toMidi(q)).c_str());
  TEST_ASSERT_EQUAL_STRING("0:55 33:60 66:64 960:57 993:60 1026:65 end:1920", pitches(toMidi(q, STRUM)).c_str());
  TEST_ASSERT_EQUAL_STRING("0:55 240:60 480:64 720:67 960:57 1200:60 1440:65 1680:69 end:1920", pitches(toMidi(q, ARP)).c_str());
  parseSteps("1 - r", q);
  TEST_ASSERT_EQUAL_STRING("0:55 240:60 480:64 720:67 960:55 1200:60 1440:64 1680:67 end:2880", pitches(toMidi(q, ARP)).c_str());
  parseSteps("16j79", q);
  q.eighths = 1; q.bpm = 240;  // too short a step for the whole strum, just as when it's played
  TEST_ASSERT_EQUAL_STRING("0:55 72:57 145:58 218:59 end:240", pitches(toMidi(q, STRUM)).c_str());
}
void test_beats() {
  for (auto& b : BEAT_LIST) for (auto* h : b.hits) if (h) TEST_ASSERT_EQUAL_MESSAGE(b.length(), strlen(h), b.name);
  for (int i = 0; i < BEATS; i++) {
    Sequence a = make("01"), b;
    a.beat = i;
    TEST_ASSERT_TRUE(fromText(toText(a), b));
    TEST_ASSERT_EQUAL_MESSAGE(i, b.beat, BEAT_LIST[i].name);
    TEST_ASSERT_EQUAL(2, b.length());
  }
  Sequence q;
  TEST_ASSERT_TRUE(fromText("chords 1\nkey 0 major\nbpm 100\neighths 4\nsteps 1 4\nbeat polka\n", q));
  TEST_ASSERT_EQUAL(0, q.beat);
  TEST_ASSERT_TRUE(fromText("chords 1\r\nkey 0 major\r\nbpm 100\r\neighths 4\r\nsteps 1 4\r\nbeat hip hop\r\n", q));
  TEST_ASSERT_EQUAL_STRING("hip hop", BEAT_LIST[q.beat].name);
}
void test_midi_drums() {
  Sequence q = make("0");
  q.eighths = 2;
  q.beat = 4;  // hip hop for a beat of four sixteenths, swung
  const std::string m = toMidi(q), drums = m.substr(m.find("Drums") + 5);
  const uint8_t want[] = {0,0x99,36,110, 0,0x99,42,110, 60,0x89,36,0, 0,0x89,42,0, 0x81,0x34,0x99,42,60, 60,0x89,42,0, 0x81,0x34,0xFF,0x2F,0};
  TEST_ASSERT_EQUAL(4, m[11]);
  TEST_ASSERT_EQUAL(sizeof want, drums.size());
  TEST_ASSERT_EQUAL_HEX8_ARRAY(want, (const uint8_t*)drums.data(), sizeof want);
}
void test_generated_chords_make_sense() {
  for (int style = 0; style < STYLE_COUNT; style++) for (int minor = 0; minor < 2; minor++) for (int count : {4, 8}) {
    std::string first;
    int different = 0;
    for (uint32_t seed = 0; seed < 2000; seed++) {
      Sequence q, back;
      q.key = {9, bool(minor)}; q.bpm = 99; q.beat = 2;
      generate(q, Style(style), count, 0, seed);
      const std::string t = toText(q);
      TEST_ASSERT_EQUAL(count, q.length());
      TEST_ASSERT_TRUE(fromText(t, back));
      TEST_ASSERT_EQUAL_STRING(t.c_str(), toText(back).c_str());
      TEST_ASSERT_TRUE(q.bpm == 99 && q.beat == 2 && q.eighths == 4);
      int prev = q.steps[q.chordAt(count - 1)].degree;
      for (int i = 0; i < count; i++) {
        const Step& st = q.steps[i];
        if (st.kind == HOLD && i) continue;
        TEST_ASSERT_EQUAL(PLAY_CHORD, st.kind);
        TEST_ASSERT_NOT_EQUAL_MESSAGE(prev, st.degree, t.c_str());  // also from the last chord round to the first
        prev = st.degree;
        if (style != SOUL) TEST_ASSERT_NOT_EQUAL(DIM, buildChord(q.key, st.degree, st.type, st.exts).type);
      }
      if (seed && t != first) different++;
      first = t;
    }
    TEST_ASSERT_GREATER_THAN(1900, different);
  }
}
void test_generating_around_kept_chords() {
  for (uint32_t seed = 0; seed < 2000; seed++) {
    Sequence q;
    parseSteps("7 4m - 4 5 - 2 7", q);  // awkward on purpose
    const uint8_t keep = seed * 37;
    const Sequence was = q;
    generate(q, Style(seed % STYLE_COUNT), 8, keep, seed);
    TEST_ASSERT_EQUAL(8, q.length());
    for (int i = 0; i < 8; i++) {
      if (!(keep >> i & 1)) continue;
      TEST_ASSERT_EQUAL(was.steps[i].kind, q.steps[i].kind);
      TEST_ASSERT_EQUAL(was.steps[i].degree, q.steps[i].degree);
      TEST_ASSERT_EQUAL(was.steps[i].type, q.steps[i].type);
    }
    generate(q, POP, 4, keep, seed);
    TEST_ASSERT_EQUAL(4, q.length());
  }
}
static std::string lane(const Pattern& p, int l) { return toText(p).substr(l * CELLS, CELLS); }
void test_editing_a_pattern() {
  Pattern p;
  TEST_ASSERT_TRUE(p.empty());
  p.tap(WHOLE, 2);
  p.setNote(WHOLE, 2, 6);   // dragged out
  TEST_ASSERT_EQUAL_STRING("..x----.........", lane(p, WHOLE).c_str());
  p.setNote(WHOLE, 2, 4);   // and back
  TEST_ASSERT_EQUAL_STRING("..x--...........", lane(p, WHOLE).c_str());
  p.setNote(WHOLE, 6, 9);
  p.setNote(WHOLE, 2, 7);   // over the start of another, whose tail goes too
  TEST_ASSERT_EQUAL_STRING("..x-----........", lane(p, WHOLE).c_str());
  p.tap(WHOLE, 8);          // right after it: a new note...
  TEST_ASSERT_EQUAL_STRING("..x-----x.......", lane(p, WHOLE).c_str());
  p.tap(WHOLE, 8);          // ...joined on
  TEST_ASSERT_EQUAL_STRING("..x------.......", lane(p, WHOLE).c_str());
  p.tap(WHOLE, 5);          // cut short
  TEST_ASSERT_EQUAL_STRING("..x--...........", lane(p, WHOLE).c_str());
  p.tap(WHOLE, 2);
  TEST_ASSERT_TRUE(p.empty());
  p.setNote(BASS_LANE, 0, 15);
  Pattern back;
  TEST_ASSERT_TRUE(fromText(toText(p), back));
  TEST_ASSERT_EQUAL_STRING("x---------------", lane(back, BASS_LANE).c_str());
  TEST_ASSERT_FALSE(fromText("x--", back));
  TEST_ASSERT_FALSE(fromText(std::string(96, 'q'), back));
}
void test_made_patterns_are_sound() {
  for (auto& n : PATTERN_LIST) for (int l = 0; l < LANES; l++) {
    const size_t used = strlen(n.pattern.cells[l]);
    TEST_ASSERT_TRUE_MESSAGE(used == 0 || used == CELLS, n.name);
    for (int i = 0; i < CELLS; i++) if (n.pattern.at(l, i) == '-') TEST_ASSERT_TRUE_MESSAGE(i && n.pattern.at(l, i - 1) != '.', n.name);
  }
}
void test_midi_patterns() {
  Sequence q;
  parseSteps("1 4", q);  // two beats each: the pattern's bar runs on across the change
  TEST_ASSERT_EQUAL_STRING("240:55 240:60 240:64 720:55 720:60 720:64 1200:57 1200:60 1200:65 1680:57 1680:60 1680:65 end:1920",
                           pitches(toMidi(q, PATTERNED, &PATTERN_LIST[1].pattern)).c_str());
  // drift holds its notes, so on the change only the ones that differ are struck; C is common to both chords
  TEST_ASSERT_EQUAL_STRING("0:55 360:60 720:64 960:57 960:65 1200:69 end:1920", pitches(toMidi(q, PATTERNED, &PATTERN_LIST[3].pattern)).c_str());
  parseSteps("1 r", q);
  q.beat = 3;  // garage swings the chords as well
  TEST_ASSERT_EQUAL_STRING("0:55 396:60 720:64 end:1920", pitches(toMidi(q, PATTERNED, &PATTERN_LIST[3].pattern)).c_str());
}
int main() {
  UNITY_BEGIN();
  RUN_TEST(test_length_is_last_used_step);
  RUN_TEST(test_holds_look_back);
  RUN_TEST(test_remove_closes_gap);
  RUN_TEST(test_clock_loops_without_drift_across_wrap);
  RUN_TEST(test_clock_survives_edits_and_stalls);
  RUN_TEST(test_text_round_trip);
  RUN_TEST(test_bad_text_is_refused);
  RUN_TEST(test_borrowed_chords);
  RUN_TEST(test_presets_are_the_chords_they_claim);
  RUN_TEST(test_midi_bytes);
  RUN_TEST(test_midi_as_played);
  RUN_TEST(test_swing_delays_only_the_off_sixteenths);
  RUN_TEST(test_beats);
  RUN_TEST(test_midi_drums);
  RUN_TEST(test_generated_chords_make_sense);
  RUN_TEST(test_generating_around_kept_chords);
  RUN_TEST(test_editing_a_pattern);
  RUN_TEST(test_made_patterns_are_sound);
  RUN_TEST(test_midi_patterns);
  return UNITY_END();
}
