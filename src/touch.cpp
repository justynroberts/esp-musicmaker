// MIT License - Copyright (c) fintonlabs.com
#include "touch.h"
#include <Arduino.h>
#include <Wire.h>
#include "board.h"

static constexpr uint8_t ADDR = 0x58;
static constexpr uint32_t CMD_READ = 0xD0070000, CMD_INFO = 0xD0030000, CMD_CLEAR = 0xD00002AB;
static volatile bool pending = false;
static void IRAM_ATTR onInt() { pending = true; }

static bool send(uint32_t cmd) {
  Wire.beginTransmission(ADDR);
  for (int s = 24; s >= 0; s -= 8) Wire.write(uint8_t(cmd >> s));
  return Wire.endTransmission() == 0;
}
static bool query(uint32_t cmd, uint8_t* buf, size_t len) {
  if (!send(cmd)) return false;
  return Wire.requestFrom(ADDR, len) == len && Wire.readBytes(buf, len) == len;
}

bool touchBegin() {
  pinMode(TP_RST, OUTPUT);
  digitalWrite(TP_RST, LOW);
  delay(10);
  digitalWrite(TP_RST, HIGH);
  delay(50);
  Wire.begin(TP_SDA, TP_SCL, 400000);
  Wire.setTimeOut(20);
  pinMode(TP_INT, INPUT_PULLUP);
  uint8_t b[50];
  for (int i = 0; i < 10; i++, delay(20)) {
    if (query(CMD_INFO, b, sizeof b) && b[2] == 0xCA && b[3] == 0xCA) {
      Serial.printf("touch: CST3530 %dx%d\n", b[28] | b[29] << 8, b[30] | b[31] << 8);
      attachInterrupt(digitalPinToInterrupt(TP_INT), onInt, FALLING);
      return true;
    }
  }
  return false;
}

int touchRead(TouchPoint out[MAX_TOUCH]) {
  if (!pending) return -1;
  pending = false;
  uint8_t b[32];
  bool ok = query(CMD_READ, b, sizeof b);
  send(CMD_CLEAR);
  if (!ok || b[2] != 0xFF) return -1;
  int n = b[3] & 0x0F, keys = b[3] >> 4;
  if (n > MAX_TOUCH || (keys + n) * 5 + 4 > (int)sizeof b) return -1;
  uint16_t sum = 0x55;
  for (int i = 0; i < (keys + n) * 5; i++) sum += b[4 + i];
  if (n && sum != (b[0] | b[1] << 8)) return -1;
  int count = 0;
  for (int i = 0; i < n; i++) {
    const uint8_t* p = b + 4 + (keys + i) * 5;
    if (p[4] >> 4 == 0) continue;  // lifted
    int tx = p[0] | (p[3] & 0x0F) << 8, ty = p[1] | (p[3] & 0xF0) << 4;
    // panel is portrait; the UI runs at rotation 1
    out[count++] = {uint8_t(p[4] & 0x0F), int16_t(ty), int16_t(SCREEN_H - 1 - tx)};
  }
  return count;
}
