// MIT License - Copyright (c) fintonlabs.com
#pragma once
#include <cstdint>
#include "beats.h"
enum Sound : uint8_t { WARM, KEYS, PLUCK, SAW, PAD, ORGAN, BELL, CHIP, SOUND_COUNT };
bool synthBegin();
void synthNoteOn(uint8_t note, float level);
void synthNoteOff(uint8_t note);
void synthAllOff();
void synthDrum(Drum d, float level);
void synthSetSound(Sound s);
struct SynthStats { uint32_t worstUs, budgetUs; float peak; };
SynthStats synthStats();  // since the last call
