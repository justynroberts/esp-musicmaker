// MIT License - Copyright (c) fintonlabs.com
// The battery, the motion sensor (QMI8658) and the clock chip (PCF85063), all on the board.
#pragma once
#include <cstdint>
bool sensorsBegin();
int batteryPercent();           // -1 until the first reading
float batteryVolts();
float tiltReading();            // forwards and back, in degrees, smoothed; 0 with no sensor
struct Clock { int year, month, day, hour, minute, second; };
bool clockRead(Clock& c);
bool clockWrite(const Clock& c);
void sensorsTick();             // reads the battery and the tilt now and then
