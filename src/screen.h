// MIT License - Copyright (c) fintonlabs.com
// The panel, the off-screen frame everything is drawn into, the typeface and the palette.
#pragma once
#include <string>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

struct Picture { int w, h; const uint16_t* pixels; };

struct Rect {
  int x, y, w, h;
  bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// Pale keycaps on black. Volt = sounding or switched on; amber = an extension (6, m7, M7, 9). Both are from the logo.
constexpr uint32_t BLACK_ = 0x0a0a0aU, CAP = 0x2a2a29U, RULE = 0x4a4947U, MUTED = 0x9c9992U, PAPER = 0xf1eee6U,
                   INK = 0x161513U, KEY_LIGHT = 0xe9e6ddU, KEY_MID = 0xb3b0a8U, KEY_DARK = 0x72706bU,
                   VOLT = 0xb8f706U, VOLT_DIM = 0x7fae0eU, VOLT_PALE = 0xf0ffc4U, AMBER = 0xff8a1cU;

extern LGFX_Sprite frame;
extern lgfx::VLWfont small, medium, large;

bool screenBegin();
void screenPush();
void screenPush(const Rect& r);

enum Align : uint8_t { LEFT, CENTRE };
int textWidth(const std::string& s, const lgfx::VLWfont& font);
void text(const std::string& s, int x, int cy, const lgfx::VLWfont& font, uint32_t color, Align a = CENTRE);

// Antialiased, with fractional positions so slow movement stays smooth. They honour the frame's clip rectangle.
// opacity below 1 lets what is underneath show through: for glows and fading trails.
void line(float x0, float y0, float x1, float y1, float width, uint32_t color, float opacity = 1);
void dot(float x, float y, float r, uint32_t color, float opacity = 1);
void picture(const Picture& p, int x, int y);
void ring(float x, float y, float r, float width, uint32_t color, float opacity = 1);
