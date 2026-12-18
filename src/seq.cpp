// MIT License - Copyright (c) fintonlabs.com
#include "seq.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "beats.h"

int Sequence::length() const {
  int n = SEQ_STEPS;
  while (n && steps[n - 1].kind == EMPTY) n--;
  return n;
}

int Sequence::chordAt(int i) const {
  while (i > 0 && steps[i].kind == HOLD) i--;
  return i >= 0 && steps[i].kind == PLAY_CHORD ? i : -1;
}

void Sequence::remove(int i) {
  for (; i < SEQ_STEPS - 1; i++) steps[i] = steps[i + 1];
  steps[SEQ_STEPS - 1] = Step();
}

Chord chordOf(const Key& key, const Step& st) { return buildChord(key, st.degree, st.type, st.exts, st.shift); }

static const char TYPE_LETTERS[] = "admMs";  // indexed by ChordType; AUTO is never written
static const char EXT_LETTERS[] = "67j9";

bool parseSteps(const char* s, Sequence& q) {
  Step steps[SEQ_STEPS];
  int n = 0;
  while (*s) {
    if (*s == ' ') { s++; continue; }
    if (n == SEQ_STEPS) return false;
    Step& st = steps[n++];
    const char c = *s++;
    if (c == '-') st.kind = HOLD;
    else if (c == 'r') st.kind = REST;
    else if (c == '.') st.kind = EMPTY;
    else if ((c >= '1' && c <= '7') || ((c == 'b' || c == '#') && *s >= '1' && *s <= '7')) {
      st.kind = PLAY_CHORD;
      if (c == 'b' || c == '#') st.shift = c == 'b' ? -1 : 1;
      st.degree = (c >= '1' && c <= '7' ? c : *s++) - '1';
      const char* t = *s ? strchr(TYPE_LETTERS + 1, *s) : nullptr;
      if (t) { st.type = ChordType(t - TYPE_LETTERS); s++; }
      for (const char* e; *s && (e = strchr(EXT_LETTERS, *s)); s++) st.exts |= 1 << (e - EXT_LETTERS);
      if (*s == '@') {
        char* end;
        const long floor = strtol(s + 1, &end, 10);
        if (end == s + 1 || floor < FLOOR_MIN || floor > FLOOR_MAX) return false;
        st.floor = floor;
        s = end;
      }
    } else return false;
    if (*s && *s != ' ') return false;
  }
  for (int i = 0; i < SEQ_STEPS; i++) q.steps[i] = steps[i];
  return true;
}

std::string stepText(const Step& st) {
  if (st.kind != PLAY_CHORD) return st.kind == HOLD ? "-" : st.kind == REST ? "r" : ".";
  std::string s;
  if (st.shift) s += st.shift < 0 ? 'b' : '#';
  s += char('1' + st.degree);
  if (st.type != AUTO) s += TYPE_LETTERS[st.type];
  for (int e = 0; e < 4; e++) if (st.exts >> e & 1) s += EXT_LETTERS[e];
  return s + '@' + std::to_string(st.floor);
}

std::string toText(const Sequence& q) {
  std::string s = "chords 1\nkey " + std::to_string(q.key.tonic) + (q.key.minor ? " minor" : " major") +
                  "\nbpm " + std::to_string(q.bpm) + "\neighths " + std::to_string(q.eighths) + "\nsteps";
  for (int i = 0; i < q.length(); i++) s += ' ' + stepText(q.steps[i]);
  s += "\n";
  if (q.beat) s += std::string("beat ") + BEAT_LIST[q.beat].name + "\n";
  return s;
}

bool fromText(const std::string& s, Sequence& q) {
  int tonic, bpm, eighths;
  char scale[8], steps[121] = "";
  if (sscanf(s.c_str(), "chords 1 key %d %7s bpm %d eighths %d steps%120[^\r\n]", &tonic, scale, &bpm, &eighths, steps) < 4) return false;
  const bool minor = !strcmp(scale, "minor");
  if (tonic < 0 || tonic > 11 || (!minor && strcmp(scale, "major")) || bpm < BPM_MIN || bpm > BPM_MAX) return false;
  if (eighths != 1 && eighths != 2 && eighths != 4 && eighths != 8) return false;
  Sequence r;
  if (!parseSteps(steps, r)) return false;
  r.key = {uint8_t(tonic), minor};
  r.bpm = bpm;
  r.eighths = eighths;
  if (const char* beat = strstr(s.c_str(), "\nbeat "))  // one this version doesn't know is no reason to lose the chords
    for (int i = 1; i < BEATS; i++) {
      const size_t n = strlen(BEAT_LIST[i].name);
      if (!strncmp(beat + 6, BEAT_LIST[i].name, n) && !strchr("abcdefghijklmnopqrstuvwxyz ", beat[6 + n] ? beat[6 + n] : '\n')) r.beat = i;
    }
  q = r;
  return true;
}

uint32_t sixteenthMicros(int bpm) { return 15000000u / bpm; }

void SeqClock::start(uint32_t now) { running = true; step = -1; sub = 0; next = now; }
void SeqClock::stop() { running = false; step = -1; sub = 0; }

bool SeqClock::tick(uint32_t now, int length, int subsPerStep, uint32_t sixteenthUs, int swing) {
  if (!running) return false;
  if (length <= 0) { stop(); return false; }
  if (int32_t(now - next) < 0) return false;
  if (step < 0 || ++sub >= subsPerStep) {
    sub = 0;
    step = step + 1 >= length ? 0 : step + 1;
  }
  const uint32_t late = sixteenthUs * swing / 100, lasts = sub % 2 ? sixteenthUs - late : sixteenthUs + late;
  next += lasts;
  if (int32_t(now - next) >= 0) next = now + lasts;  // stalled: carry on from here, don't rush to catch up
  return true;
}
