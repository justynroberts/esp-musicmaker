// MIT License - Copyright (c) fintonlabs.com
#include "screen.h"
#include <Arduino.h>
#include "board.h"
#include "fonts.h"

class Panel : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 panel;
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM light;
 public:
  Panel() {
    auto b = bus.config();
    b.spi_host = SPI2_HOST; b.freq_write = 80000000; b.spi_3wire = false; b.use_lock = true;
    b.dma_channel = SPI_DMA_CH_AUTO;
    b.pin_sclk = LCD_SCLK; b.pin_mosi = LCD_MOSI; b.pin_miso = -1; b.pin_dc = LCD_DC;
    bus.config(b);
    panel.setBus(&bus);
    auto p = panel.config();
    p.pin_cs = LCD_CS; p.pin_rst = LCD_RST; p.pin_busy = -1;
    p.panel_width = 240; p.panel_height = 320;
    p.readable = false; p.invert = true; p.rgb_order = false;  // false = blue first. Screenshots look right either way
    p.bus_shared = false;
    panel.config(p);
    auto l = light.config();
    l.pin_bl = LCD_BL; l.freq = 20000; l.pwm_channel = 7; l.invert = false;
    light.config(l);
    panel.setLight(&light);
    setPanel(&panel);
  }
};

static Panel lcd;
LGFX_Sprite frame(&lcd);
lgfx::VLWfont small, medium, large;

bool screenBegin() {
  static lgfx::PointerWrapper data[3] = {{FONT_SMALL, sizeof FONT_SMALL}, {FONT_MEDIUM, sizeof FONT_MEDIUM}, {FONT_LARGE, sizeof FONT_LARGE}};
  if (!small.loadFont(&data[0]) || !medium.loadFont(&data[1]) || !large.loadFont(&data[2])) return false;
  if (!lcd.init()) return false;
  lcd.setRotation(1);
  lcd.fillScreen(BLACK_);
  frame.setColorDepth(16);
  frame.setPsram(true);
  if (!frame.createSprite(SCREEN_W, SCREEN_H)) return false;
  lcd.setBrightness(180);
  return true;
}

void screenPush() { frame.pushSprite(0, 0); }
void screenPush(const Rect& r) {
  lcd.setClipRect(r.x, r.y, r.w, r.h);
  frame.pushSprite(0, 0);
  lcd.clearClipRect();
}

void picture(const Picture& p, int x, int y) { frame.pushImage(x, y, p.w, p.h, (const lgfx::rgb565_t*)p.pixels); }

int textWidth(const std::string& s, const lgfx::VLWfont& font) { return frame.textWidth(s.c_str(), &font); }
void text(const std::string& s, int x, int cy, const lgfx::VLWfont& font, uint32_t color, Align a) {
  frame.setTextColor(color);
  frame.setTextDatum(a == LEFT ? lgfx::baseline_left : lgfx::baseline_center);
  frame.drawString(s.c_str(), x, cy + (font.ascent + 1) / 2, &font);  // ascent is the height of the capitals
}

// Blend every pixel near a shape by how far its centre is inside the edge. `spans` narrows each row to where the shape
// can be (up to two runs), so a long diagonal costs its length rather than its whole bounding box.
template <typename Distance, typename Spans>
static void shade(float x0, float y0, float x1, float y1, uint32_t color, float opacity, Distance outside, Spans spans) {
  const int most = constrain(int(opacity * 32 + .5f), 0, 32);
  if (!most) return;
  int32_t cx, cy, cw, ch;
  frame.getClipRect(&cx, &cy, &cw, &ch);
  const int left = max<int>(cx, floorf(x0)), right = min<int>(cx + cw - 1, ceilf(x1));
  const int top = max<int>(cy, floorf(y0)), bottom = min<int>(cy + ch - 1, ceilf(y1));
  const int r = color >> 19 & 31, g = color >> 10 & 63, b = color >> 3 & 31;
  uint16_t* buffer = (uint16_t*)frame.getBuffer();
  for (int y = top; y <= bottom; y++) {
    float from[2] = {float(left), 0}, to[2] = {float(right), -1};
    const int runs = spans(float(y), from, to);
    for (int k = 0; k < runs; k++) {
      const int a0 = max(left, int(floorf(from[k]))), a1 = min(right, int(ceilf(to[k])));
      uint16_t* p = buffer + y * SCREEN_W + a0;
      for (int x = a0; x <= a1; x++, p++) {
        const float d = outside(float(x), float(y));
        if (d >= .5f) continue;
        const int a = (d <= -.5f ? 32 : int((.5f - d) * 32)) * most >> 5;
        const uint16_t old = __builtin_bswap16(*p);
        const int R = old >> 11, G = old >> 5 & 63, B = old & 31;
        *p = __builtin_bswap16((R + ((r - R) * a >> 5)) << 11 | (G + ((g - G) * a >> 5)) << 5 | (B + ((b - B) * a >> 5)));
      }
    }
  }
}

void line(float x0, float y0, float x1, float y1, float width, uint32_t color, float opacity) {
  const float h = width / 2, dx = x1 - x0, dy = y1 - y0, inv = 1 / max(dx * dx + dy * dy, 1e-6f);
  const float len = sqrtf(dx * dx + dy * dy), reach = (h + 1) * len, far2 = (h + .5f) * (h + .5f), near2 = (h - .5f) * (h - .5f);
  shade(min(x0, x1) - h - 1, min(y0, y1) - h - 1, max(x0, x1) + h + 1, max(y0, y1) + h + 1, color, opacity,
        [=](float x, float y) {
          const float t = constrain(((x - x0) * dx + (y - y0) * dy) * inv, 0.f, 1.f);
          const float ex = x - x0 - t * dx, ey = y - y0 - t * dy, d2 = ex * ex + ey * ey;
          if (d2 >= far2) return 1.f;                // clear of it
          if (h > .5f && d2 <= near2) return -1.f;   // well inside
          return sqrtf(d2) - h;
        },
        [=](float y, float* from, float* to) {
          if (fabsf(dy) < .5f) return 1;  // near level: the bounding box is already tight
          // within reach of the infinite line: |(x - x0) dy - (y - y0) dx| <= (h + 1) len
          const float mid = x0 + (y - y0) * dx / dy, half = reach / fabsf(dy);
          from[0] = max(from[0], mid - half);
          to[0] = min(to[0], mid + half);
          return 1;
        });
}
void dot(float x, float y, float r, uint32_t color, float opacity) { line(x, y, x, y, r * 2, color, opacity); }
void ring(float cx, float cy, float r, float width, uint32_t color, float opacity) {
  const float outer = r + width / 2 + 1, inner = r - width / 2 - 1;
  shade(cx - outer, cy - outer, cx + outer, cy + outer, color, opacity,
        [=](float x, float y) { return fabsf(sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy)) - r) - width / 2; },
        [=](float y, float* from, float* to) {
          const float v = y - cy;
          if (fabsf(v) > outer) return 0;
          const float o = sqrtf(outer * outer - v * v);
          if (inner <= 0 || fabsf(v) >= inner) { from[0] = cx - o; to[0] = cx + o; return 1; }
          const float i = sqrtf(inner * inner - v * v);
          from[0] = cx - o; to[0] = cx - i; from[1] = cx + i; to[1] = cx + o;
          return 2;
        });
}
