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
enum Fx : uint8_t { DRY, ROOM, ECHO, ROOM_ECHO, FX_COUNT };
void synthSetFx(Fx f);
void synthSetVolume(int v);    // 0 to VOLUME_MAX
constexpr int VOLUME_MAX = 10, VOLUME_DEFAULT = 8;
void synthSetTone(float t);    // 1 is open, 0 is dark: the tilt filter
void synthSetTempo(int bpm);   // the echo repeats on the dotted eighth
struct SynthStats { uint32_t worstUs, budgetUs; float peak; };
SynthStats synthStats();  // since the last call
