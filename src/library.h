// MIT License - Copyright (c) fintonlabs.com
// Saved sequences, one small text file each: a few dozen in the board's own flash, many more on an SD card.
// On a card each song also gets a MIDI file beside it, for opening in a DAW.
#pragma once
#include "player.h"
#include "seq.h"
enum Store : uint8_t { BOARD, CARD };
bool libraryOpen(Store s);  // false if there is no card. Call again to notice a card put in or taken out
int libraryPlaces(Store s);
bool libraryLoad(Store s, int n, Sequence& q);
bool librarySave(Store s, int n, const Sequence& q, PlayMode midiMode, const Pattern* pattern);  // how the MIDI file plays the chords
bool libraryRemove(Store s, int n);
void libraryDump();  // everything on the card's /chords, as hex, for the debug console
