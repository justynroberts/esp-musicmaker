// MIT License - Copyright (c) fintonlabs.com
#include <Arduino.h>
#include "tusb.h"
#include "board.h"
#include "library.h"
#include "midiout.h"
#include "player.h"
#include "sensors.h"
#include "synth.h"
#include "touch.h"
#include "ui.h"

static bool touchLog = true;

// Debug console: "t id x y [id x y ...]" fakes the full set of fingers, "t" alone lifts them,
// "shot" dumps the screen, "stats" prints audio load, "log" toggles touch logging,
// "card" dumps the saved files (open the files screen first, to mount it), "reboot" restarts,
// "time 2026 12 18 14 05 00" sets the clock chip, "sensors" prints the battery, tilt and time.
static void command(String s) {
  s.trim();
  if (s == "shot") return uiScreenshot();
  if (s == "card") return libraryDump();
  if (s == "log") { touchLog = !touchLog; return; }
  if (s.startsWith("time ")) {
    Clock c;
    if (sscanf(s.c_str() + 5, "%d %d %d %d %d %d", &c.year, &c.month, &c.day, &c.hour, &c.minute, &c.second) == 6)
      Serial.println(clockWrite(c) ? "time set" : "time NOT set");
    return;
  }
  if (s == "scope") {  // what the stage's oscilloscope is showing
    static float w[300];
    synthScope(w, 300);
    for (int i = 0; i < 300; i++) Serial.printf("%.3f%c", w[i], i % 20 == 19 ? '\n' : ' ');
    return;
  }
  if (s == "sensors") {
    Clock c;
    const bool ok = clockRead(c);
    Serial.printf("battery %.2fV %d%%, tilt %.1f, time %04d-%02d-%02d %02d:%02d:%02d%s\n", batteryVolts(), batteryPercent(),
                  tiltReading(), c.year, c.month, c.day, c.hour, c.minute, c.second, ok ? "" : " (not set)");
    return;
  }
  if (s == "reboot") {  // leave the bus first: restarting while still attached can leave the Mac holding a dead device
    Serial.flush();
    delay(50);
    tud_disconnect();
    delay(300);
    ESP.restart();
  }
  if (s == "usb") {
    static const char* WHY[] = {"unknown", "power on", "external", "software", "panic", "interrupt watchdog", "task watchdog",
                                "watchdog", "deep sleep", "brownout", "sdio"};
    const int r = esp_reset_reason();
    Serial.printf("last start: %s\n", r < 11 ? WHY[r] : "other");
    return midiUsbReport();
  }
  if (s == "stats") {
    SynthStats st = synthStats();
    Serial.printf("audio worst %luus of %luus, peak %.2f, heap %lu, psram %lu\n", (unsigned long)st.worstUs,
                  (unsigned long)st.budgetUs, st.peak, (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getFreePsram());
    uiStats();
    return;
  }
  if (s[0] == 't') {
    TouchPoint p[MAX_TOUCH];
    int n = 0, id, x, y, used;
    const char* c = s.c_str() + 1;
    while (n < MAX_TOUCH && sscanf(c, "%d %d %d%n", &id, &x, &y, &used) == 3) {
      p[n++] = {uint8_t(id), int16_t(x), int16_t(y)};
      c += used;
    }
    uiTouches(p, n);
  }
}

static void powerButton() {  // on battery, hold for 2 s to switch off
  static uint32_t since = 0;
  static bool armed = false;
  if (digitalRead(PWR_KEY)) { armed = true; since = 0; return; }
  if (!armed) return;  // still held from switching on
  if (!since) since = millis();
  if (millis() - since <= 2000) return;
  uiSave();
  digitalWrite(PWR_HOLD, LOW);
}

void setup() {
  pinMode(PWR_KEY, INPUT);
  pinMode(PWR_HOLD, OUTPUT);
  digitalWrite(PWR_HOLD, HIGH);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(20);
  midiBegin();  // nothing is sent before loop() starts, so setup() can print freely
  Serial.printf("sensors: %s\n", sensorsBegin() ? "ok" : "NOT ALL FOUND");
  for (int i = 0; i < 12; i++) { sensorsTick(); delay(21); }  // a settled tilt reading, before the UI takes it as level
  Serial.printf("audio: %s\n", synthBegin() ? "ok" : "FAILED");
  Serial.printf("screen: %s\n", uiBegin() ? "ok" : "FAILED");
  if (!touchBegin()) Serial.println("touch: CST3530 NOT FOUND");
}

void loop() {
  xSemaphoreTake(usbLock, portMAX_DELAY);
  TouchPoint p[MAX_TOUCH];
  int n = touchRead(p);
  if (n >= 0) {
    static int last = 0;
    if (touchLog && n != last) {
      Serial.printf("fingers %d:", n);
      for (int i = 0; i < n; i++) Serial.printf(" #%d(%d,%d)", p[i].id, p[i].x, p[i].y);
      Serial.println();
    }
    last = n;
    uiTouches(p, n);
  }
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { command(line); line = ""; } else if (line.length() < 120) line += c;
  }
  uiTick();
  playerTick();
  midiTick();
  sensorsTick();
  powerButton();
  xSemaphoreGive(usbLock);  // drawing never prints, and the MIDI sender gets its turn
  uiDraw();
  delay(1);
}
