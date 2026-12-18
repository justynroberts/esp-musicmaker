// MIT License - Copyright (c) fintonlabs.com
#pragma once
#include "touch.h"
bool uiBegin();
void uiTouches(const TouchPoint* pts, int count);
void uiTick();        // runs the sequence; call before playerTick so a new step restarts the arpeggio
void uiSave();        // settings and sequences, if anything changed
void uiStats();
void uiDraw();        // redraws only when something changed
void uiScreenshot();  // raw RGB565 over serial
