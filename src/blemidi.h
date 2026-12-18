// MIT License - Copyright (c) fintonlabs.com
// MIDI over Bluetooth LE, the standard service that macOS, iOS and Windows know, under the name "FintonLabs Chords".
#pragma once
#include <cstdint>
void bleMidiEnable(bool on);   // the first time on starts Bluetooth, which then stays up until a restart
bool bleMidiConnected();
// MIDI messages back to back (running status not used), queued for the next packet. Only from the MIDI sender task,
// which calls bleMidiFlush every millisecond.
void bleMidiSend(const uint8_t* bytes, int n);
void bleMidiFlush();
