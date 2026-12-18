// MIT License - Copyright (c) fintonlabs.com
// Live MIDI out over USB: chords on channel 1, drums on channel 10 (General MIDI notes), and MIDI clock at the
// tempo of the song, with start and stop as it plays.
#pragma once
#include <cstdint>
#include "beats.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
void midiBegin();
extern SemaphoreHandle_t usbLock;  // hold it to use Serial: USB must not be written from two tasks at once
void midiNoteOn(uint8_t note, float level);  // level as the synth takes it
void midiNoteOff(uint8_t note);
void midiDrum(Drum d, float level);
void midiTick();                           // ends drum hits
void midiSetEnabled(bool on);              // off sends note-offs for anything still held
bool midiEnabled();
void midiClockTempo(int bpm);              // cheap to call often: only a change does anything
void midiClockStart(uint32_t at);          // as the song starts; the clock restarts its count from there
void midiClockStop();
