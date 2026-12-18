// MIT License - Copyright (c) fintonlabs.com
#include "generate.h"

// How often each chord (column, 1 to 7) follows each other one (row)
static const uint8_t FOLLOWS[2][7][7] = {
    {{0, 3, 2, 6, 6, 6, 1}, {2, 0, 1, 3, 8, 1, 1}, {1, 2, 0, 6, 1, 7, 1}, {5, 3, 1, 0, 7, 2, 1},  // major
     {7, 1, 1, 4, 0, 6, 1}, {2, 5, 3, 8, 4, 0, 1}, {8, 1, 3, 1, 1, 2, 0}},
    {{0, 1, 3, 5, 4, 7, 6}, {1, 0, 1, 1, 8, 1, 1}, {2, 1, 0, 4, 1, 6, 5}, {5, 2, 2, 0, 5, 3, 4},  // minor
     {8, 1, 1, 2, 0, 5, 1}, {3, 2, 5, 4, 3, 0, 7}, {6, 1, 6, 2, 1, 5, 0}},
};
static const uint8_t STARTS[2][7] = {{10, 2, 0, 4, 0, 5, 0}, {12, 0, 1, 2, 0, 4, 0}};
// How much each style likes each chord. The diminished one (7 in major, 2 in minor) is left to soul.
static const uint8_t LIKES[STYLE_COUNT][2][7] = {
    {{4, 2, 1, 4, 4, 4, 0}, {4, 0, 3, 3, 2, 4, 4}},
    {{4, 6, 3, 4, 5, 4, 1}, {4, 4, 2, 5, 5, 3, 3}},
    {{4, 3, 3, 5, 1, 4, 0}, {4, 0, 4, 4, 1, 5, 4}},
    {{4, 3, 3, 4, 2, 4, 0}, {5, 0, 3, 4, 3, 5, 3}},
};

static uint32_t state;
static uint32_t below(uint32_t n) {
  state ^= state << 13; state ^= state >> 17; state ^= state << 5;
  return (state >> 4) % n;
}
static bool chance(int percent) { return int(below(100)) < percent; }

static void colour(Step& st, Style style, bool minor, int next) {
  const int n = st.degree + 1, to = next + 1;
  st.type = AUTO;
  st.exts = 0;
  if (style == SOUL) {
    st.exts = (minor ? n == 3 || n == 6 : n == 1 || n == 4) ? EXT_M7 : EXT_m7;
    if (minor && n == 5) st.type = MAJ;
    else if ((minor ? n == 1 || n == 4 || n == 6 : n != 3 && n != 7) && chance(50)) st.exts |= EXT_9;
  } else if (style == DREAM) {
    if (n == 5 || (minor && n == 7)) { if (chance(60)) st.type = SUS; else st.exts = minor ? 0 : EXT_6; }
    else if (minor ? n == 3 || n == 6 : n == 1 || n == 4) st.exts = chance(50) ? EXT_M7 | EXT_9 : EXT_M7;
    else if (minor || n != 3) st.exts = chance(50) ? EXT_m7 | EXT_9 : EXT_9;
    else st.exts = EXT_m7;
  } else if (minor) {
    if (n == 5 && (to == 1 || style == FILM)) st.type = chance(70) ? MAJ : AUTO;  // the pull home
    if (n == 4 && style == FILM && chance(30)) st.type = MAJ;
  } else if (style == FILM) {
    if (n == 4 && to == 1 && chance(60)) st.type = MIN;
    if (n == 2 && chance(60)) st.type = MAJ;
    if (n == 3 && (to == 6 || to == 4) && chance(60)) st.type = MAJ;
  }
  if (style == FILM && n == 1 && chance(30)) st.exts = EXT_9;
}

void generate(Sequence& q, Style style, int count, uint8_t keep, uint32_t seed) {
  state = seed * 2654435761u ^ 0x9e3779b9u;
  if (!state) state = 1;
  for (int i = 0; i < 4; i++) below(2);

  int at[SEQ_STEPS], chords = 0;  // the steps that hold a chord, rather than holding one over
  bool kept[SEQ_STEPS] = {};
  for (int i = 0; i < SEQ_STEPS; i++) {
    Step& st = q.steps[i];
    if (i >= count) { st = Step(); continue; }
    kept[i] = keep >> i & 1 && (st.kind == PLAY_CHORD || (st.kind == HOLD && i));
    if (!kept[i]) {
      st = Step();
      st.kind = count > 4 && i % 2 && chance(30) ? HOLD : PLAY_CHORD;
    }
    if (st.kind == PLAY_CHORD) at[chords++] = i;
  }

  const bool minor = q.key.minor;
  int uses[7] = {};
  for (int c = 0; c < chords; c++) if (kept[at[c]]) uses[q.steps[at[c]].degree]++;
  for (int c = 0; c < chords; c++) {
    if (kept[at[c]]) continue;
    const int after = (c + 1) % chords;  // the last chord leads back to the first
    const int prev = c ? q.steps[at[c - 1]].degree : kept[at[chords - 1]] ? q.steps[at[chords - 1]].degree : -1;
    const int next = after != c && (after < c || kept[at[after]]) ? q.steps[at[after]].degree : -1;
    uint32_t weight[7], total = 0;
    for (int d = 0; d < 7; d++) {
      weight[d] = LIKES[style][minor][d] * 64u / (1 + uses[d] * uses[d]);
      if (!c) weight[d] *= STARTS[minor][d] * 2 + (prev >= 0 || next >= 0);  // anything may start, if it must fit a kept chord
      if (prev >= 0) weight[d] *= FOLLOWS[minor][prev][d];
      if (next >= 0) weight[d] *= FOLLOWS[minor][d][next];
      total += weight[d];
    }
    uint32_t pick = below(total);
    int d = 0;
    while (pick >= weight[d]) pick -= weight[d++];
    q.steps[at[c]].degree = d;
    uses[d]++;
  }
  for (int c = 0; c < chords; c++) if (!kept[at[c]]) colour(q.steps[at[c]], style, minor, q.steps[at[(c + 1) % chords]].degree);
}
