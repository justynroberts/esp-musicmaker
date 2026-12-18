// MIT License - Copyright (c) fintonlabs.com
#include "library.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <SD.h>
#include "board.h"
#include "midifile.h"

static SPIClass cardBus(HSPI);  // the screen has the other one

static fs::FS& files(Store s) { return s == CARD ? static_cast<fs::FS&>(SD) : static_cast<fs::FS&>(LittleFS); }
static String path(int n, const char* type = "txt") { char p[24]; snprintf(p, sizeof p, "/chords/%02d.%s", n + 1, type); return p; }

int libraryPlaces(Store s) { return s == CARD ? 96 : 24; }

bool libraryOpen(Store s) {
  if (s == BOARD) {
    static bool ok = LittleFS.begin(true, "/littlefs", 5, "spiffs");  // "spiffs" is only the partition's name
    if (ok && !LittleFS.exists("/chords")) LittleFS.mkdir("/chords");
    return ok;
  }
  SD.end();
  cardBus.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, cardBus, 20000000)) return false;
  return SD.exists("/chords") || SD.mkdir("/chords");
}

bool libraryLoad(Store s, int n, Sequence& q) {
  if (!files(s).exists(path(n))) return false;
  File f = files(s).open(path(n));
  if (!f) return false;
  char text[256];
  const size_t got = f.readBytes(text, sizeof text - 1);
  f.close();
  return fromText(std::string(text, got), q);
}

static bool write(fs::FS& fs, const String& to, const std::string& data) {
  File f = fs.open(to, FILE_WRITE);
  if (!f) return false;
  const bool ok = f.write((const uint8_t*)data.data(), data.size()) == data.size();
  f.close();
  return ok;
}

bool librarySave(Store s, int n, const Sequence& q, PlayMode midiMode, const Pattern* pattern) {
  return write(files(s), path(n), toText(q)) && (s != CARD || write(files(s), path(n, "mid"), toMidi(q, midiMode, pattern)));
}

bool libraryRemove(Store s, int n) {
  if (s == CARD) files(s).remove(path(n, "mid"));
  return files(s).remove(path(n));
}

void libraryDump() {
  File dir = SD.open("/chords");
  while (File f = dir ? dir.openNextFile() : File()) {
    Serial.printf("FILE %s %u ", f.name(), (unsigned)f.size());
    while (f.available()) Serial.printf("%02x", f.read());
    Serial.println();
  }
  Serial.println("END");
}
