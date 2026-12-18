// MIT License - Copyright (c) fintonlabs.com
#include "sensors.h"
#include <Arduino.h>
#include <Wire.h>
#include <cmath>
#include "board.h"

static constexpr uint8_t IMU = 0x6B, RTC = 0x51;
static bool imuOk = false, rtcOk = false;
static float volts = 0, tilt = 0;

static bool put(uint8_t dev, uint8_t reg, uint8_t v) {
  Wire1.beginTransmission(dev);
  Wire1.write(reg);
  Wire1.write(v);
  return Wire1.endTransmission() == 0;
}
static bool get(uint8_t dev, uint8_t reg, uint8_t* buf, int n) {
  Wire1.beginTransmission(dev);
  Wire1.write(reg);
  if (Wire1.endTransmission(false) != 0) return false;
  return Wire1.requestFrom(dev, uint8_t(n)) == n && Wire1.readBytes(buf, n) == size_t(n);
}

bool sensorsBegin() {
  Wire1.begin(IMU_SDA, IMU_SCL, 400000);
  Wire1.setTimeOut(10);
  uint8_t id = 0;
  // QMI8658: auto-increment, accelerometer at +-4 g and 125 Hz, then switch it on
  imuOk = get(IMU, 0x00, &id, 1) && id == 0x05 && put(IMU, 0x02, 0x40) && put(IMU, 0x03, 0x16) && put(IMU, 0x08, 0x01);
  uint8_t ctl = 0;
  rtcOk = get(RTC, 0x00, &ctl, 1);
  if (rtcOk && (ctl & 0x20)) put(RTC, 0x00, ctl & ~0x20);  // make sure it is running
  analogReadResolution(12);
  return imuOk && rtcOk;
}

int batteryPercent() {
  if (volts <= 0) return -1;
  return constrain(int((volts - 3.4f) / (4.15f - 3.4f) * 100 + .5f), 0, 100);
}
float batteryVolts() { return volts; }
float tiltReading() { return tilt; }

static uint8_t bcd(int v) { return uint8_t(v / 10 << 4 | v % 10); }
static int unbcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }

bool clockRead(Clock& c) {
  uint8_t b[7];
  if (!rtcOk || !get(RTC, 0x04, b, 7)) return false;
  c = {2000 + unbcd(b[6]), unbcd(b[5] & 0x1f), unbcd(b[3] & 0x3f), unbcd(b[2] & 0x3f), unbcd(b[1] & 0x7f), unbcd(b[0] & 0x7f)};
  return !(b[0] & 0x80);  // the oscillator stopped at some point: the time is not to be trusted
}

bool clockWrite(const Clock& c) {
  if (!rtcOk) return false;
  Wire1.beginTransmission(RTC);
  Wire1.write(0x04);
  for (int v : {c.second, c.minute, c.hour, c.day, 0, c.month, c.year - 2000}) Wire1.write(bcd(v));
  return Wire1.endTransmission() == 0;
}

void sensorsTick() {
  static uint32_t batteryAt = 0, tiltAt = 0;
  const uint32_t now = millis();
  if (!batteryAt || now - batteryAt > 5000) {  // the divider gives a third: 200k over 100k
    batteryAt = now;
    const float v = analogReadMilliVolts(BAT_ADC) * 3 / 1000.f;
    volts = volts <= 0 ? v : volts * .8f + v * .2f;
  }
  if (imuOk && now - tiltAt >= 20) {
    tiltAt = now;
    uint8_t b[6];
    if (!get(IMU, 0x35, b, 6)) return;
    const float ax = int16_t(b[0] | b[1] << 8), ay = int16_t(b[2] | b[3] << 8), az = int16_t(b[4] | b[5] << 8);
    const float pitch = atan2f(ay, sqrtf(ax * ax + az * az)) * 57.3f;
    tilt += (pitch - tilt) * .25f;
  }
}
