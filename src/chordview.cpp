// MIT License - Copyright (c) fintonlabs.com
#include "chordview.h"
#include <Arduino.h>
#include "player.h"
#include "screen.h"

static int count = 0;
static float angle[MAX_NOTES], target[MAX_NOTES];
static uint8_t note[MAX_NOTES];
static bool ext[MAX_NOTES];
static uint32_t lastFrame = 0;

static float nearest(float a, float to) { return to + TWO_PI * roundf((a - to) / TWO_PI); }  // same place, shortest way round

static bool isExtension(const Chord& c, int n) {
  const int i = (n - c.root + 120) % 12;
  return i == 2 || i >= 9;
}

void chordViewSet(const Chord& c, const Voicing& v, bool animate) {
  float old[MAX_NOTES];
  const int had = count;
  memcpy(old, angle, sizeof old);
  count = v.count;
  for (int i = 0; i < count; i++) {
    note[i] = v.notes[i];
    ext[i] = isExtension(c, note[i]);
    target[i] = (note[i] % 12) * TWO_PI / 12 - HALF_PI;
    angle[i] = animate && had ? nearest(old[i * had / count], target[i]) : target[i];
  }
}

static uint32_t sinceStruck() {
  uint32_t best = UINT32_MAX;
  for (int i = 0; i < count; i++) best = min(best, min(playerStruckMs(note[i]), playerStruckMs(note[i] + 12)));
  return best;
}

bool chordViewMoving(bool sounding) {
  for (int i = 0; i < count; i++) if (fabsf(angle[i] - target[i]) > .01f) return true;
  return sounding && sinceStruck() < 2500;
}

void chordViewDraw(int cx, int cy, int r, bool sounding, bool animate) {
  const uint32_t now = millis();
  const float ease = animate ? 1 - expf(-float(min<uint32_t>(now - lastFrame, 100)) / 55) : 1;
  lastFrame = now;
  for (int i = 0; i < 12; i++) {
    const float a = i * TWO_PI / 12 - HALF_PI;
    dot(cx + cosf(a) * r, cy + sinf(a) * r, 1.2f, RULE);
  }
  float x[MAX_NOTES], y[MAX_NOTES];
  for (int i = 0; i < count; i++) {
    angle[i] += (target[i] - angle[i]) * ease;
    if (fabsf(target[i] - angle[i]) < .01f) angle[i] = target[i];
    x[i] = cx + cosf(angle[i]) * r;
    y[i] = cy + sinf(angle[i]) * r;
  }
  const float swing = animate && sounding ? 4.5f * expf(-float(sinceStruck()) / 600) : 0;
  for (int i = 0; i < count; i++) {
    const int j = (i + 1) % count;
    const float dx = x[j] - x[i], dy = y[j] - y[i], len = max(sqrtf(dx * dx + dy * dy), 1.f);
    const float bend = swing * min(1.f, len / r) * sinf(now * .055f + i * 2.1f);
    const int parts = fabsf(bend) < .2f ? 1 : 8;
    float px = x[i], py = y[i];
    for (int k = 1; k <= parts; k++) {
      const float t = float(k) / parts, off = parts == 1 ? 0 : bend * sinf(t * PI);
      const float qx = x[i] + dx * t - dy / len * off, qy = y[i] + dy * t + dx / len * off;
      line(px, py, qx, qy, 1.6f, sounding ? PAPER : MUTED);
      px = qx; py = qy;
    }
  }
  for (int i = 0; i < count; i++) {
    const uint32_t struck = min(playerStruckMs(note[i]), playerStruckMs(note[i] + 12));
    const float pop = animate && sounding ? 3 * expf(-float(struck) / 160) : 0;
    dot(x[i], y[i], 3.4f + pop, !sounding ? MUTED : ext[i] ? AMBER : VOLT);
  }
}

void voicingDraw(int x, int y, int length, bool upright, const Chord& c, const Voicing& v, bool sounding) {
  const float step = float(length) / 60;
  auto tick = [=](int n, float from, float to, float width, uint32_t color) {
    const float at = (n - 36 + .5f) * step;
    if (upright) line(x + from, y + length - at, x + to, y + length - at, width, color);
    else line(x + at, y + from, x + at, y + to, width, color);
  };
  for (int n = 36; n < 96; n += 12) tick(n, 4, 8, 1, RULE);
  auto mark = [&](int n) { tick(n, 1, 12, 1.8f, !sounding ? MUTED : isExtension(c, n) ? AMBER : VOLT); };
  mark(v.bass);
  for (int i = 0; i < v.count; i++) mark(v.notes[i]);
}
