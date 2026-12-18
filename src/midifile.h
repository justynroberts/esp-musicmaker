// MIT License - Copyright (c) fintonlabs.com
// A sequence as a standard MIDI file: tempo and key, then a track of chords, one of bass notes, and one of drums if it has a beat.
#pragma once
#include "player.h"
#include "seq.h"
// CHORD writes block chords; the other modes write the notes as the player would play them.
std::string toMidi(const Sequence& q, PlayMode mode = CHORD, const Pattern* pattern = nullptr);
