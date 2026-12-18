// MIT License - Copyright (c) fintonlabs.com
// Makes up chord progressions: which chord tends to follow which, then how each style colours them.
#pragma once
#include "seq.h"
enum Style : uint8_t { POP, SOUL, DREAM, FILM, STYLE_COUNT };
// Fills the first `count` steps, in q's key. Steps whose bit is set in `keep` stay, and the new ones are chosen to fit
// between them. Tempo, beat and step length are left alone. The same seed gives the same chords.
void generate(Sequence& q, Style style, int count, uint8_t keep, uint32_t seed);
