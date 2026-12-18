// MIT License - Copyright (c) fintonlabs.com
// The chord as a shape: its notes joined up on a ring of twelve, C at the top. Sides vibrate when notes are struck.
#pragma once
#include "harmony.h"
void chordViewSet(const Chord& c, const Voicing& v, bool animate);
void chordViewDraw(int cx, int cy, int r, bool sounding, bool animate);
bool chordViewMoving(bool sounding);  // false once everything has settled
// C2 to B6, upwards or left to right
void voicingDraw(int x, int y, int length, bool upright, const Chord& c, const Voicing& v, bool sounding);
