// MIT License - Copyright (c) fintonlabs.com
// Turns chords into note events: block chords, strums, an arpeggio or a rhythmic pattern.
#pragma once
#include "pattern.h"
enum PlayMode : uint8_t { CHORD, STRUM, ARP, PATTERNED, MODE_COUNT };
constexpr uint32_t STRUM_US = 38000;       // between the notes of a strum
void playerSet(const Voicing& v, bool retrigger);  // retrigger=false only moves the notes that changed
void playerRelease();
void playerSetMode(PlayMode m, const Pattern* p = nullptr);  // p is read as it plays, so it can be edited meanwhile
void playerSetTempo(int bpm);             // the arpeggio runs in eighths
void playerClock(int sixteenth);          // where the song or beat is, so patterns keep to its bars; -1 when it stops
void playerTick();
uint32_t playerQuietFor();                // micros until the next queued note, so drawing can stay out of its way
uint32_t playerStruckMs(int note);        // since this note last started, for the display
