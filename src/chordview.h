// MIT License - Copyright (c) fintonlabs.com
// The chord as a shape: its notes joined up on a ring of twelve, C at the top. Sides vibrate when notes are struck.
#pragma once
#include "harmony.h"
void chordViewSet(const Chord& c, const Voicing& v, bool animate);
void chordViewDraw(int cx, int cy, int r, bool sounding, bool animate);
bool chordViewMoving(bool sounding);  // false once everything has settled
// The whole screen: the chord's shape large and glowing, note names round the ring, ripples where notes are struck, a
// trail as it changes, and the sound itself as an oscilloscope along the bottom.
struct StageInfo {
  std::string name, suffix, top, right;  // the chord, then what goes in the top corners
  bool running;                          // a song or beat is playing
  int step, steps;                       // the step playing, of how many; steps 0 for a beat alone
  float beat;                            // how far through the beat, 0 to 1
  Key key;
  int spell;                             // the chord's spelling, for the note names
};
void chordStageDraw(const StageInfo& info, bool sounding, bool animate);
// C2 to B6, upwards or left to right
void voicingDraw(int x, int y, int length, bool upright, const Chord& c, const Voicing& v, bool sounding);
