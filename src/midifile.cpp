// MIT License - Copyright (c) fintonlabs.com
#include "midifile.h"
#include <algorithm>
#include <vector>
#include "beats.h"

static constexpr int QUARTER = 480, EIGHTH = QUARTER / 2, VELOCITY = 96;

static std::string number(uint32_t v, int bytes) {
  std::string s;
  while (bytes--) s += char(v >> bytes * 8);
  return s;
}
static std::string delta(uint32_t v) {
  std::string s(1, char(v & 127));
  while (v >>= 7) s.insert(s.begin(), char(v & 127 | 128));
  return s;
}
static std::string meta(int type, const std::string& data) { return std::string("\x00\xff", 2) + char(type) + delta(data.size()) + data; }
static std::string chunk(const char* id, const std::string& data) { return id + number(data.size(), 4) + data; }

struct Note { uint32_t start, end; uint8_t pitch, velocity = VELOCITY; };

static void addChord(std::vector<Note>& notes, const Voicing& v, uint32_t start, uint32_t end, PlayMode mode, int bpm) {
  if (mode == ARP) {  // up through the chord, then the lowest note an octave up
    int i = 0;
    for (uint32_t t = start; t < end; t += EIGHTH, i = (i + 1) % (v.count + 1))
      notes.push_back({t, std::min(t + EIGHTH, end), uint8_t(i < v.count ? v.notes[i] : v.notes[0] + 12)});
    return;
  }
  for (int i = 0; i < v.count; i++) {
    const uint32_t t = start + (mode == STRUM ? uint64_t(i) * STRUM_US * bpm * QUARTER / 60000000 : 0);
    if (t < end) notes.push_back({t, end, v.notes[i]});  // a short step cuts a strum off
  }
}

static std::string track(const char* name, int channel, const std::vector<Note>& notes, uint32_t end) {
  struct Event { uint32_t at; uint8_t pitch, velocity; };  // velocity 0 = off
  std::vector<Event> events;
  for (auto& n : notes) { events.push_back({n.start, n.pitch, n.velocity}); events.push_back({n.end, n.pitch, 0}); }
  std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.at != b.at ? a.at < b.at : !a.velocity && b.velocity; });

  std::string s = meta(3, name);
  uint32_t now = 0;
  for (auto& e : events) {
    s += delta(e.at - now) + char((e.velocity ? 0x90 : 0x80) | channel) + char(e.pitch) + char(e.velocity);
    now = e.at;
  }
  return chunk("MTrk", s + delta(end - now) + std::string("\xff\x2f\x00", 3));  // ends on the bar even after a rest, so it loops
}

static uint32_t sixteenthAt(const Sequence& q, int i) {
  const uint32_t length = EIGHTH / 2;
  return i * length + (i % 2 ? length * BEAT_LIST[q.beat].swing / 100 : 0);
}

static std::string patternTrack(const Sequence& q, const char* name, int channel, uint8_t lanes, const Pattern& p) {
  const int subs = q.eighths * 2, cells = q.length() * subs;
  std::vector<Note> notes;
  int32_t since[128];
  for (auto& s : since) s = -1;
  for (int i = 0; i <= cells; i++) {
    const uint32_t now = sixteenthAt(q, i);
    const int step = i < cells ? q.chordAt(i / subs) : -1;
    Notes sound, strike;
    if (step >= 0) {
      const Step& st = q.steps[step];
      p.notes(voice(buildChord(q.key, st.degree, st.type, st.exts), st.floor), i, lanes, sound, strike);
    }
    for (int n = 0; n < 128; n++) {
      if (since[n] >= 0 && (!sound[n] || strike[n])) { notes.push_back({uint32_t(since[n]), now, uint8_t(n)}); since[n] = -1; }
      if (sound[n] && since[n] < 0) since[n] = now;
    }
  }
  return track(name, channel, notes, q.length() * q.eighths * EIGHTH);
}

static std::string drumTrack(const Sequence& q) {
  static const uint8_t PITCHES[DRUM_COUNT] = {36, 38, 39, 42, 46, 37};  // General MIDI
  const Beat& beat = BEAT_LIST[q.beat];
  std::vector<Note> notes;
  for (int i = 0; i < q.length() * q.eighths * 2; i++)
    for (int d = 0; d < DRUM_COUNT; d++)
      if (const int loud = beat.at(d, i)) {
        const uint32_t start = sixteenthAt(q, i);
        notes.push_back({start, start + EIGHTH / 4, PITCHES[d], uint8_t(loud == 2 ? 110 : 60)});
      }
  return track("Drums", 9, notes, q.length() * q.eighths * EIGHTH);
}

static std::string noteTrack(const Sequence& q, const char* name, int channel, bool bass, PlayMode mode) {
  const uint32_t step = q.eighths * EIGHTH;
  const int length = q.length();
  std::vector<Note> notes;
  for (int i = 0; i < length;) {
    const Step& st = q.steps[i];
    const uint32_t start = i++ * step;
    if (st.kind != PLAY_CHORD) continue;
    while (i < length && q.steps[i].kind == HOLD) i++;
    const Voicing v = voice(buildChord(q.key, st.degree, st.type, st.exts), st.floor);
    if (bass) notes.push_back({start, i * step, v.bass});
    else addChord(notes, v, start, i * step, mode, q.bpm);
  }
  return track(name, channel, notes, length * step);
}

std::string toMidi(const Sequence& q, PlayMode mode, const Pattern* pattern) {
  // sharps (or, negative, flats) of each major key; a minor key borrows those of the major three semitones up
  static const int8_t SHARPS[12] = {0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5};
  const int sharps = SHARPS[(q.key.tonic + (q.key.minor ? 3 : 0)) % 12];
  const std::string song = meta(0x51, number(60000000 / q.bpm, 3)) + meta(0x58, std::string("\x04\x02\x18\x08", 4)) +
                           meta(0x59, std::string(1, char(sharps)) + char(q.key.minor)) + std::string("\x00\xff\x2f\x00", 4);
  return chunk("MThd", number(1, 2) + number(q.beat ? 4 : 3, 2) + number(QUARTER, 2)) + chunk("MTrk", song) +
         (mode == PATTERNED && pattern
              ? patternTrack(q, "Chords", 0, 255 & ~(1 << BASS_LANE), *pattern) + patternTrack(q, "Bass", 1, 1 << BASS_LANE, *pattern)
              : noteTrack(q, "Chords", 0, false, mode) + noteTrack(q, "Bass", 1, true, mode)) + (q.beat ? drumTrack(q) : "");
}
