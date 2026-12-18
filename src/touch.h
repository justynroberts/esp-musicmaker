// MIT License - Copyright (c) fintonlabs.com
// CST3530 multitouch. Protocol from Waveshare's Apache-2.0 esp_lcd_touch_cst3530 component.
#pragma once
#include <cstdint>
struct TouchPoint { uint8_t id; int16_t x, y; };
constexpr int MAX_TOUCH = 5;
bool touchBegin();
// Returns the finger count when the chip has a new report, or -1 when nothing changed.
int touchRead(TouchPoint out[MAX_TOUCH]);
