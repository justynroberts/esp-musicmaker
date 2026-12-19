// MIT License - Copyright (c) fintonlabs.com
// Live MIDI over USB and Bluetooth: chords on channel 1 (bass on 2 if split), drums on channel 10 (General MIDI
// notes), MIDI clock out at the song's tempo, or clock in to follow another app's.
#pragma once
#include <cstdint>
#include "beats.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
void midiBegin();
void midiUsbReport();  // console "usb": uptime, MIDI sent and refused, recent USB events
extern SemaphoreHandle_t usbLock;  // hold it to use Serial: USB must not be written from two tasks at once
void midiNoteOn(uint8_t note, float level, bool bass);  // level as the synth takes it
void midiNoteOff(uint8_t note);
void midiDrum(Drum d, float level);
void midiControl(uint8_t cc, uint8_t value);  // on the chords' channel
void midiTick();                           // ends drum hits
void midiSetEnabled(bool on);              // off sends note-offs for anything still held
bool midiEnabled();
void midiSetBassSplit(bool on);            // bass on channel 2
bool midiBassSplit();
enum TempoMode : uint8_t { TEMPO_SEND, TEMPO_FOLLOW, TEMPO_OFF, TEMPO_MODES };
void midiSetTempoMode(TempoMode m);
TempoMode midiTempoMode();
void midiClockTempo(int bpm);              // cheap to call often: only a change does anything
void midiClockStart(uint32_t at);          // as the song starts; the clock restarts its count from there
void midiClockStop();
struct MidiIn { uint8_t status; uint32_t at; };  // clock, start, continue or stop from outside, and when (micros)
bool midiReceive(MidiIn& m);
