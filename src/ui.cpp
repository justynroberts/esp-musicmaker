// MIT License - Copyright (c) fintonlabs.com
#include "ui.h"
#include <Arduino.h>
#include <Preferences.h>
#include "beats.h"
#include "board.h"
#include "chordview.h"
#include "generate.h"
#include "harmony.h"
#include "library.h"
#include "logo.h"
#include "blemidi.h"
#include "midiout.h"
#include "player.h"
#include "presets.h"
#include "screen.h"
#include "sensors.h"
#include "seq.h"
#include "synth.h"

static Preferences prefs;
static bool dirty = true;
static uint32_t splashUntil = 0;  // the logo shows until then, or until a touch

enum Screen : uint8_t { PLAY, SEQ, SEQ_SETUP, MENU, SOUNDS, SONGS, GENERATE, BEAT, PATTERNS, PATTERN_EDIT, FILES, KEY_PICKER, ABOUT,
                        SETTINGS, CLOCK, STAGE };
static Screen screen = PLAY, home = PLAY;  // home: PLAY or SEQ, whichever was used last

// PLAY and SEQ share two layouts under a bar of words:
//   pads - a wide display, then seven big chord pads and an eighth that swaps them for the chord types
//   keys - a small display, round chord-type buttons beside it, and seven tall keys: for two hands
static bool pads = true;
static constexpr int BAR_H = 28, PADS_Y = 86, KEYS_Y = 142, GRID_X = 139, TYPE_PAD = 7;
static Rect barRect(int i, int n) { return {i * SCREEN_W / n, 0, SCREEN_W / n, BAR_H}; }
static Rect padRect(int i) { return {2 + (i % 4) * 80, PADS_Y + (i / 4) * 78, 77, 75}; }
static Rect smallPadRect(int i) { return {2 + i * 60, PADS_Y + 78, 57, 75}; }
static Rect gridRect(int col, int row) { return {GRID_X + col * 45, 29 + row * 55, 45, 55}; }
static Rect pianoRect(int i) { return {2 + i * 317 / 7, KEYS_Y, 43, 98}; }
static Rect blackRect(int i) { return {pianoRect(i).x + 23, 84, 43, 54}; }
static Rect chordRect(int i) { return pads ? padRect(i) : pianoRect(i); }
static Rect stepRect(int i) {
  if (pads) return {2 + i * 40, 31, 37, 50};
  return {3 + (i % 4) * 34, 31 + (i / 4) * 54, 31, 51};
}
static Rect tileRect(int i) { return {2 + (i % 4) * 80, 31 + (i / 4) * 105, 77, 102}; }
static Rect menuRect(int i) { return {2 + (i % 4) * 80, 31 + (i / 4) * 70, 77, 67}; }
// The pattern editor shows half a bar at a time, so that the cells are big enough to hit
static constexpr int CELLS_SHOWN = 8, CELLS_X = 40, CELLS_Y = 34, CELL_W = 35, CELL_H = 34;
static Rect cellRect(int lane, int col) { return {CELLS_X + col * CELL_W, CELLS_Y + lane * CELL_H, CELL_W - 2, CELL_H - 2}; }
static Rect songRect(int i) { return {2 + (i % 2) * 160, 31 + (i / 2) * 70, 156, 67}; }
static Rect fileRect(int i) { return {2 + (i % 4) * 80, 31 + (i / 4) * 58, 77, 55}; }
static Rect midiRect(int i) { return {2 + i * 160, 207, 156, 31}; }
static Rect beatTempoRect(int i) { return {2 + i * 80, 31, 77, 51}; }  // minus, the number, plus, tap
static Rect ideaRect(int i, int count) { return {2 + (i % 4) * 80, 31 + (i / 4) * 53, 77, count > 4 ? 50 : 103}; }
static Rect styleRect(int i) { return {2 + i * 80, 139, 77, 36}; }
static constexpr Rect NEW_BUTTON = {2, 180, 237, 58}, COUNT_BUTTON = {242, 180, 77, 58};
static Rect tempoRect(int i) { return {142 + i * 90, 44, 86, 80}; }
static Rect beatsRect(int i) { return {104 + i * 54, 143, 51, 45}; }
static Rect slotRect(int i) { return {104 + i * 54, 193, 51, 45}; }
static Rect qualityRect(int i) { return {2 + i * 160, 31, 156, 48}; }
static constexpr Rect SETTINGS_BUTTON = {164, 160, 146, 44};
static Rect settingRect(int i) { return {2 + (i % 2) * 160, 31 + (i / 2) * 70, 156, 67}; }
static Rect controlRect(int i) { return {2 + i * 80, 174, 77, 64}; }  // under the sounds: volume -, volume, +, effect
static constexpr Rect CHAIN_BUTTON = {2, 193, 98, 45};
static Rect setTimeRect(int i) { return {182 + (i % 2) * 70, 142 + (i / 2) * 50, 66, 46}; }  // hour - +, minute - +
static constexpr int FILES_PER_PAGE = 12;

static const uint8_t WHITE_KEYS[7] = {0, 2, 4, 5, 7, 9, 11};
static bool hasBlackAfter(int i) { return i != 2 && i != 6; }

static const char* TYPE_NAMES[] = {"dim", "min", "maj", "sus"};
static const char* EXT_NAMES[] = {"6", "m7", "M7", "9"};
static const char* SOUND_NAMES[] = {"warm", "keys", "pluck", "saw", "pad", "organ", "bell", "chip"};
static const char* BEATS_NAMES[] = {"1/2", "1", "2", "4"};
static const uint8_t STEP_EIGHTHS[] = {1, 2, 4, 8};

static constexpr int SLOTS = 4, PREVIEW = 4, IDEA = 5;  // A to D, then the progression being tried out, and the generated one
static Sequence songs[SLOTS + 2];
static uint8_t slot = 0;
static Sequence& song() { return songs[slot]; }
static Key& key() { return song().key; }

// How a chord is played: one of the three plain ways, a ready-made pattern, or one of your own
static constexpr int PLAIN = PATTERNED, MINE = PLAIN + PATTERNS_MADE, MINE_COUNT = 8, WAYS = MINE + MINE_COUNT;
// More than fit on one screen: a page of 12 ways, or 8 beats, at a time
static constexpr int WAYS_PAGE = 12, BEATS_PAGE = 8;
static int wayPage = 0, beatPage = 0;
static int pagesOf(int n, int per) { return (n + per - 1) / per; }
static Pattern mine[MINE_COUNT];
static int way = CHORD;
static int halfShown = 0;
static PlayMode modeOf(int w) { return w < PLAIN ? PlayMode(w) : PATTERNED; }
static const Pattern* patternOf(int w) { return w < PLAIN ? nullptr : w < MINE ? &PATTERN_LIST[w - PLAIN].pattern : &mine[w - MINE]; }
static std::string wayName(int w) {
  static const char* NAMES[] = {"chord", "strum", "arp"};
  return w < PLAIN ? NAMES[w] : w < MINE ? PATTERN_LIST[w - PLAIN].name : "mine " + std::to_string(w - MINE + 1);
}
static void chooseWay(int w) { way = w; playerSetMode(modeOf(w), patternOf(w)); }
static Sound sound = WARM;
static ChordType latchedType = AUTO;
static uint8_t latchedExts = 0;
static int floorNote = FLOOR_DEFAULT;
static int degree = -1;  // chord being played by hand
static Chord shown;      // last chord, stays on screen after release
static Key shownKey;
static Voicing shownVoicing;
static bool hasShown = false;
static bool motion = true;
static bool chain = false;      // at the end of each loop, go on to the next song that has chords
static bool tiltOn = false;
static float tiltRef = 0;       // where the board was when tilt was switched on
static bool bluetooth = false;
static int volume = VOLUME_DEFAULT;
static Fx fx = DRY;
static const char* FX_NAMES[] = {"dry", "room", "echo", "room echo"};
static const char* TEMPO_NAMES[] = {"send tempo", "follow tempo", "tempo off"};

// Pads you have set to chords of your own, as steps so that they move with the key; .kind EMPTY = the pad's own chord
static Step padSet[7];
static Step lastStep;           // the chord heard last, as a step: what holding the display and tapping a pad puts there
static Step padStep(int i) {
  if (padSet[i].kind == PLAY_CHORD) return padSet[i];
  Step st;
  st.kind = PLAY_CHORD;
  st.degree = i;
  return st;
}
// The pad's chord, changed by any type or extension buttons held or latched
static Step padPlays(int i, ChordType type, uint8_t exts) {
  Step st = padStep(i);
  if (type != AUTO) st.type = type;
  st.exts |= exts;
  return st;
}
static SeqClock seqClock;
static bool drumsOnly = false;       // the clock is running a beat with no chords, to play along to
static bool songRunning() { return seqClock.running && !drumsOnly; }
static int playing = 0;             // the song the clock is in; catches up with `slot` when the loop comes round
static int seqDegree = -1;          // chord the sequence is sounding
static bool seqInterrupted = true;  // silent since the last step, so a hold must strike its chord again
static int cursor = -1;             // step that the next chord goes into
static const void* confirming = nullptr;  // what a second tap would overwrite
static const char CLEAR = 0, REPLACE = 0, WIPE = 0;
static uint32_t tempoTouched = 0;   // the pendulum swings for a few seconds after a tempo change

static int group = 0, groupPage = 0, preset = -1;
static const char* STYLE_NAMES[] = {"pop", "soul", "dream", "film"};
static Style style = POP;
static int ideaCount = 4;
static uint8_t keeping = 0;  // a bit for each step of the idea that stays when new chords are made
static Store store = BOARD;
enum FileAction : uint8_t { LOAD, SAVE, DELETE_ };
static FileAction fileAction = LOAD;
static bool storeOk = false;
static bool midiAsPlayed = false;  // MIDI files get the strum or arpeggio, rather than plain chords
static bool choosingMidi() { return store == CARD && storeOk && fileAction == SAVE; }
static int page = 0;
static Sequence listing[FILES_PER_PAGE];

static uint32_t lateUs = 0, stepsFired = 0, drawUs = 0, frameUs = 0, frames = 0;
static uint32_t unsavedSince = 0;  // 0 = all saved

enum Zone : uint8_t { Z_NONE, Z_TYPE, Z_EXT, Z_CHORD, Z_PAGE, Z_STEP, Z_TEMPO, Z_SOUND, Z_CELL, Z_DISPLAY, Z_TIME };
struct Finger {
  bool down = false, seen = false, usedInChord = false;
  Zone zone = Z_NONE;
  int idx = 0, yRef = 0;
  int cell = 0, reach = 0;  // in the pattern editor: where the note starts, and where the finger is
  uint32_t since = 0, order = 0;
};
static Finger fingers[16];
static Finger* recorder = nullptr;  // the finger whose chord is going into the cursor step
static bool recorded = false;
static uint32_t orderCount = 0;
static constexpr uint32_t TAP_MS = 300;
static constexpr int VOICING_PX = 20;

static bool held(Zone z) {
  for (auto& f : fingers) if (f.down && f.zone == z) return true;
  return false;
}
static bool typePageLatched = false;
static bool typePage() { return pads && (typePageLatched || held(Z_PAGE)); }

static ChordType activeType() {
  const Finger* newest = nullptr;
  for (auto& f : fingers) if (f.down && f.zone == Z_TYPE && (!newest || f.order > newest->order)) newest = &f;
  return newest ? ChordType(newest->idx + 1) : latchedType;
}
static uint8_t activeExts() {
  uint8_t e = latchedExts;
  for (auto& f : fingers) if (f.down && f.zone == Z_EXT) e |= 1 << f.idx;
  return e;
}

static void changed() { unsavedSince = millis() | 1; }

static void show(const Chord& c, const Key& k, int floor) {
  shown = c;
  shownKey = k;
  shownVoicing = voice(c, floor);
  chordViewSet(c, shownVoicing, motion && hasShown);
  hasShown = dirty = true;
}

static void sound_(bool retrigger) {
  dirty = true;
  if (degree < 0) return;
  lastStep = padPlays(degree, activeType(), activeExts());
  lastStep.floor = floorNote;
  show(chordOf(key(), lastStep), key(), floorNote);
  for (auto& f : fingers) if (f.down && (f.zone == Z_TYPE || f.zone == Z_EXT)) f.usedInChord = true;
  seqDegree = -1;  // playing by hand takes over from the sequence until its next step
  seqInterrupted = true;
  playerSet(shownVoicing, retrigger);
}

// Presses and slides are recorded, releases are not: lifting M7 just before the key must not lose the M7.
static void record() {
  if (!recorder || cursor < 0 || screen != SEQ || degree < 0) return;
  song().steps[cursor] = lastStep;
  recorded = true;
  changed();
}
static void advance() { cursor = songRunning() || cursor + 1 >= SEQ_STEPS ? -1 : cursor + 1; dirty = true; }
static void finishRecording() {
  if (recorded) advance();
  recorded = false;
  recorder = nullptr;
}

static void stopPlaying() {
  if (degree < 0) return;
  degree = -1;
  playerRelease();
}

static void useTempo() {
  const int bpm = songs[seqClock.running ? playing : slot].bpm;
  playerSetTempo(bpm);
  synthSetTempo(bpm);
}

// Following another app's MIDI clock: its ticks place each sixteenth; our own timing is only the fallback
static bool extRunning = false;
static uint32_t extLast = 0, extPeriod = 0, extSeenAt = 0, extSixteenthAt = 0;  // extPeriod: between clock ticks, us
static int extClocks = 0, extSixteenths = 0, fired = 0;
static bool startedFresh = false;  // the first step since starting: chaining waits for the loop to come round
static bool extPresent() { return midiTempoMode() == TEMPO_FOLLOW && extSeenAt && millis() - extSeenAt < 500; }

static void seqStop() {
  extRunning = false;
  seqClock.stop();
  midiClockStop();
  playerClock(-1);
  drumsOnly = false;
  if (degree < 0) playerRelease();
  seqDegree = -1;
  preset = -1;
  playing = slot;
  useTempo();
}
static void seqStart(int which, bool justDrums = false) {
  if (!songs[which].length()) justDrums = true;
  if (justDrums && !songs[which].beat) return;
  uiSave();  // not while playing: flash writes can stall the audio
  if (!justDrums) cursor = -1;
  playing = which;
  seqInterrupted = true;
  drumsOnly = justDrums;
  startedFresh = true;
  const uint32_t now = micros();
  seqClock.start(now);
  extClocks = extSixteenths = fired = 0;
  extRunning = extPresent();
  useTempo();
  midiClockTempo(songs[which].bpm);
  midiClockStart(now);
}
static void seqToggle() { if (seqClock.running) seqStop(); else seqStart(slot); }

static void go(Screen s) {
  finishRecording();
  stopPlaying();
  if (held(Z_SOUND) || held(Z_STEP)) { playerRelease(); seqDegree = -1; }
  for (auto& f : fingers) f.zone = Z_NONE;  // fingers still down belong to the old screen
  if (playing >= SLOTS || s == FILES) seqStop();
  preset = -1;
  screen = s;
  confirming = nullptr;
  if (s == PATTERNS) wayPage = way / WAYS_PAGE;
  if (s == BEAT) beatPage = song().beat / BEATS_PAGE;
  typePageLatched = false;
  if (s == PLAY || s == SEQ) home = s;
  if (s == SEQ) cursor = song().length() || songRunning() ? -1 : 0;
}

static void chooseSlot(int i) {
  if (!songs[i].length()) {  // a blank one carries on in the same key and tempo
    songs[i].key = key();
    songs[i].bpm = song().bpm;
    songs[i].eighths = song().eighths;
    songs[i].beat = song().beat;
  }
  slot = i;
  if (!songRunning()) playing = slot;
  useTempo();
  hasShown = false;
  changed();
}

// Put a song into the current slot if that is empty, else the first empty one. With all four full, ask first.
static bool adopt(const Sequence& q, const void* what) {
  int to = -1;
  if (!song().length()) to = slot;
  for (int i = 0; i < SLOTS && to < 0; i++) if (!songs[i].length()) to = i;
  if (to < 0) {
    if (confirming != what) { confirming = what; return false; }
    to = slot;
  }
  songs[to] = q;
  chooseSlot(to);
  if (playing >= SLOTS) playing = to;  // it's the same music, so it just carries on
  go(SEQ);
  return true;
}

static int nextSong(int from) {
  for (int k = 1; k <= SLOTS; k++) if (songs[(from + k) % SLOTS].length()) return (from + k) % SLOTS;
  return from;
}

static void seqStep() {
  if (seqClock.step == 0 && playing < SLOTS) {
    if (chain && !startedFresh && slot == playing) { slot = nextSong(playing); hasShown = false; }
    playing = slot;
    useTempo();
  }
  startedFresh = false;
  const Sequence& q = songs[playing];
  stepsFired++;
  dirty = true;
  if (degree >= 0) return;  // being played by hand
  const int i = q.chordAt(seqClock.step);
  if (i < 0) { playerRelease(); seqDegree = -1; seqInterrupted = true; return; }
  if (q.steps[seqClock.step].kind == HOLD && !seqInterrupted) return;
  const Step& st = q.steps[i];
  show(chordOf(q.key, st), q.key, st.floor);
  lastStep = st;
  seqDegree = st.degree;
  seqInterrupted = false;
  playerSet(shownVoicing, true);
}

static void nudgeTempo(int by) {
  song().bpm = constrain(song().bpm + by, BPM_MIN, BPM_MAX);
  tempoTouched = millis() | 1;
  useTempo();
  changed();
  dirty = true;
}

static void pressedSeqBar(int i) {
  Sequence& q = song();
  if (i == 0) return go(MENU);
  if (i == 1) return seqToggle();
  if (i == 5) return go(SEQ_SETUP);
  if (cursor < 0) return;
  finishRecording();
  if (cursor < 0) return;
  if (i == 4) {
    if (q.steps[cursor].kind == EMPTY && cursor) cursor--;  // just past the end, so act as a backspace
    q.remove(cursor);
  } else {
    q.steps[cursor] = Step();
    q.steps[cursor].kind = i == 3 && q.chordAt(cursor - 1) >= 0 ? HOLD : REST;
    advance();
  }
  changed();
}

static void pressedStep(Finger& f, int i) {
  finishRecording();
  cursor = cursor == i ? -1 : i;
  const Step& st = song().steps[i];
  if (cursor < 0 || songRunning() || degree >= 0 || st.kind != PLAY_CHORD) return;
  f.zone = Z_STEP;  // hear it while the finger is down
  show(chordOf(key(), st), key(), st.floor);
  lastStep = st;
  seqDegree = st.degree;
  playerSet(shownVoicing, true);
}

static void pressedSetup(Finger& f, int x, int y) {
  const bool sure = confirming == &CLEAR;
  confirming = nullptr;
  for (int i = 0; i < 2; i++) if (tempoRect(i).has(x, y)) { f.zone = Z_TEMPO; f.idx = i ? 1 : -1; nudgeTempo(f.idx); }
  for (int i = 0; i < 4; i++) {
    if (beatsRect(i).has(x, y)) { song().eighths = STEP_EIGHTHS[i]; changed(); }
    if (slotRect(i).has(x, y)) chooseSlot(i);
  }
  if (barRect(3, 4).has(x, y) && song().length()) {
    if (sure) { for (auto& st : song().steps) st = Step(); changed(); }
    else confirming = &CLEAR;
  }
  if (CHAIN_BUTTON.has(x, y)) { chain = !chain; changed(); }
  if (barRect(0, 4).has(x, y)) go(SEQ);
  if (barRect(1, 4).has(x, y) || barRect(2, 4).has(x, y)) go(BEAT);
}

static void tapTempo() {
  static uint32_t first = 0, last = 0;
  static int taps = 0;
  const uint32_t now = millis();
  if (!taps || now - last > 1600) { first = now; taps = 0; }
  last = now;
  if (++taps >= 3) nudgeTempo(lroundf(60000.f * (taps - 1) / (now - first)) - song().bpm);
}

static void pressedBeat(Finger& f, int x, int y) {
  if (y < BAR_H) {
    const int i = x * 6 / SCREEN_W;
    if (i == 0) go(home);
    if (i == 1) seqToggle();
    if (i == 2 || i == 3) beatPage = (beatPage + 1) % pagesOf(BEATS, BEATS_PAGE);
    return;
  }
  for (int i = 0; i < 3; i += 2) if (beatTempoRect(i).has(x, y)) { f.zone = Z_TEMPO; f.idx = i - 1; nudgeTempo(f.idx); }
  if (beatTempoRect(3).has(x, y)) tapTempo();
  for (int i = beatPage * BEATS_PAGE; i < min(BEATS, (beatPage + 1) * BEATS_PAGE); i++) if (padRect(i % BEATS_PAGE).has(x, y)) {
    song().beat = i;
    changed();
    if (!seqClock.running) seqStart(slot, true);  // just the drums, which carry on so that you can play over them
    else if (!i && drumsOnly) seqStop();
  }
}

// Loops the first chord of the key, to hear a pattern with. Like the other previews, it stops when you leave.
static void tryPattern() {
  if (seqClock.running) seqStop();
  Sequence& q = songs[PREVIEW];
  q = Sequence(song());
  parseSteps("1", q);
  q.eighths = 8;
  seqStart(PREVIEW);
}

static int freeMine() { for (int i = 0; i < MINE_COUNT; i++) if (mine[i].empty()) return i; return -1; }

static void editPattern(int w) {
  const bool trying = playing == PREVIEW && seqClock.running;
  chooseWay(w);
  go(PATTERN_EDIT);
  halfShown = 0;
  if (trying) tryPattern();
}

static void pressedPatterns(Finger& f, int x, int y) {
  if (y < BAR_H) {
    const int i = x * 6 / SCREEN_W;
    if (i == 0) return go(home);
    if (i == 1) { if (seqClock.running) seqStop(); else if (song().length()) seqStart(slot); else tryPattern(); }
    if (i == 2 || i == 3) wayPage = (wayPage + 1) % pagesOf(WAYS, WAYS_PAGE);
    if (i >= 4 && way >= MINE) return editPattern(way);
    if (i >= 4 && way >= PLAIN && freeMine() >= 0) {  // change a copy
      const int to = freeMine();
      mine[to] = *patternOf(way);
      changed();
      editPattern(MINE + to);
    }
    return;
  }
  for (int i = wayPage * WAYS_PAGE; i < min(WAYS, (wayPage + 1) * WAYS_PAGE); i++) if (menuRect(i % WAYS_PAGE).has(x, y)) {
    const bool blank = i >= MINE && mine[i - MINE].empty();
    changed();
    if (blank) return editPattern(i);
    chooseWay(i);
    if (!seqClock.running) return tryPattern();
    if (!drumsOnly) return;  // you can hear it already
    f.zone = Z_SOUND;
    show(buildChord(key(), 0, AUTO, 0), key(), floorNote);
    playerSet(shownVoicing, true);
  }
}

static void pressedPatternEdit(Finger& f, int x, int y) {
  Pattern& p = mine[way - MINE];
  const bool sure = confirming == &WIPE;
  confirming = nullptr;
  if (y < BAR_H) {
    const int i = x * 6 / SCREEN_W;
    if (i == 0) {
      if (p.empty()) chooseWay(CHORD);  // it would only be silent
      return go(PATTERNS);
    }
    if (i == 1) { if (seqClock.running) seqStop(); else if (song().length()) seqStart(slot); else tryPattern(); }
    if (i == 2 || i == 3) halfShown = i - 2;
    if (i >= 4 && !p.empty()) {
      if (sure) { p = Pattern(); changed(); }
      else confirming = &WIPE;
    }
    return;
  }
  if (x < CELLS_X) return;
  const int lane = constrain((y - CELLS_Y) / CELL_H, 0, LANES - 1);
  f.idx = lane;
  f.cell = f.reach = constrain((x - CELLS_X) / CELL_W, 0, CELLS_SHOWN - 1) + halfShown * CELLS_SHOWN;
  const char was = p.at(lane, f.cell);
  if (was != '-') f.zone = Z_CELL;  // dragging changes how long it lasts
  if (was == 'x') return;           // a tap does something too, but that has to wait for the finger to lift
  p.tap(lane, f.cell);
  f.usedInChord = true;
  changed();
}

static void newIdea() {
  generate(songs[IDEA], style, ideaCount, keeping, esp_random());
  confirming = nullptr;
}
static void openGenerator() {
  go(GENERATE);
  if (drumsOnly) seqStop();
  Sequence& q = songs[IDEA];
  const bool fits = q.length() && q.key.minor == key().minor;
  const Sequence was = q;
  q = Sequence(song());  // in the current song's key, tempo and beat
  for (int i = 0; i < SEQ_STEPS; i++) q.steps[i] = was.steps[i];
  if (!fits) { keeping = 0; newIdea(); }
}

static void pressedGenerate(int x, int y) {
  if (y < BAR_H) {
    const int i = x * 6 / SCREEN_W;
    if (i == 0) return go(MENU);
    if (i == 1) { if (seqClock.running) seqStop(); else seqStart(IDEA); }
    if (i >= 4) adopt(Sequence(songs[IDEA]), &REPLACE);
    return;
  }
  for (int i = 0; i < ideaCount; i++) if (ideaRect(i, ideaCount).has(x, y)) keeping ^= 1 << i;
  bool fresh = NEW_BUTTON.has(x, y);
  for (int i = 0; i < STYLE_COUNT; i++) if (styleRect(i).has(x, y)) { style = Style(i); fresh = true; }
  if (COUNT_BUTTON.has(x, y)) {
    ideaCount = 12 - ideaCount;
    const uint8_t chosen = keeping & 15;
    keeping = 15;  // the first four stay either way
    newIdea();
    keeping = chosen;
  }
  if (!fresh) return;
  newIdea();
  if (seqClock.running) seqStop();
  seqStart(IDEA);
}

static void readListing() {
  for (int i = 0; i < FILES_PER_PAGE; i++) {
    listing[i] = Sequence();
    if (storeOk) libraryLoad(store, page * FILES_PER_PAGE + i, listing[i]);
  }
}

static void pressedMenu(int i) {
  if (i < 2) { pads = i == 0; changed(); go(PLAY); }
  if (i == 2) go(SEQ);
  if (i == 3) go(SEQ_SETUP);
  if (i == 4) go(SONGS);
  if (i == 5) openGenerator();
  if (i == 6) go(PATTERNS);
  if (i == 7) go(BEAT);
  if (i == 8) go(SOUNDS);
  if (i == 9) {
    go(FILES);
    store = libraryOpen(CARD) ? CARD : BOARD;
    storeOk = store == CARD || libraryOpen(BOARD);
    fileAction = LOAD;
    page = 0;
    readListing();
  }
  if (i == 10) go(KEY_PICKER);
  if (i == 11) go(ABOUT);
}

static void pressedSounds(Finger& f, int x, int y) {
  if (y < BAR_H) return go(home);
  if (controlRect(0).has(x, y) || controlRect(2).has(x, y)) {
    volume = constrain(volume + (controlRect(2).has(x, y) ? 1 : -1), 0, VOLUME_MAX);
    synthSetVolume(volume);
    return changed();
  }
  if (controlRect(3).has(x, y)) {
    fx = Fx((fx + 1) % FX_COUNT);
    synthSetFx(fx);
    return changed();
  }
  for (int i = 0; i < SOUND_COUNT; i++) if (menuRect(i).has(x, y)) {
    sound = Sound(i);
    synthSetSound(sound);
    changed();
    if (songRunning()) return;  // you can hear it already
    f.zone = Z_SOUND;
    show(buildChord(key(), 0, AUTO, 0), key(), floorNote);
    playerSet(shownVoicing, true);
  }
}

static void pressedSongs(int x, int y) {
  if (y < BAR_H) {
    const int i = x * 6 / SCREEN_W;
    if (i == 0) return go(MENU);
    if (i >= 1 && i <= 3) {  // a new group opens at its first page; its own name again turns the page
      groupPage = group == i - 1 ? (groupPage + 1) % PRESET_PAGES : 0;
      group = i - 1;
      confirming = nullptr;
      if (playing == PREVIEW) seqStop();
    }
    if (i >= 4 && preset >= 0) adopt(Sequence(songs[PREVIEW]), &REPLACE);
    return;
  }
  for (int i = 0; i < PRESETS_PAGE; i++) if (songRect(i).has(x, y)) {
    confirming = nullptr;
    const int p = group * PRESETS_PER_GROUP + groupPage * PRESETS_PAGE + i;
    if (preset == p) return seqStop();
    if (seqClock.running) seqStop();
    preset = p;
    songs[PREVIEW] = PRESETS[p].build(key().tonic);
    songs[PREVIEW].beat = song().beat;
    seqStart(PREVIEW);
  }
}

static void pressedFiles(int x, int y) {
  if (y < BAR_H) {
    const int i = x * 7 / SCREEN_W, pages = libraryPlaces(store) / FILES_PER_PAGE;
    confirming = nullptr;
    if (i == 0) return go(MENU);
    if (i <= 3) fileAction = FileAction(i - 1);
    if (i == 4) {
      store = store == CARD ? BOARD : CARD;
      page = 0;
      storeOk = libraryOpen(store);
    }
    if (i == 5) page = (page + pages - 1) % pages;
    if (i == 6) page = (page + 1) % pages;
    if (i >= 4) readListing();
    return;
  }
  for (int i = 0; i < 2; i++) if (choosingMidi() && midiRect(i).has(x, y)) { midiAsPlayed = i; changed(); }
  for (int i = 0; i < FILES_PER_PAGE; i++) if (fileRect(i).has(x, y) && storeOk) {
    Sequence& q = listing[i];
    if (fileAction == LOAD) { if (q.length()) adopt(Sequence(q), &q); return; }
    if (fileAction == SAVE ? !song().length() : !q.length()) return;
    if (q.length() && confirming != &q) { confirming = &q; return; }
    confirming = nullptr;
    const int n = page * FILES_PER_PAGE + i;
    storeOk = fileAction == SAVE ? librarySave(store, n, song(), midiAsPlayed ? modeOf(way) : CHORD, patternOf(way)) : libraryRemove(store, n);
    readListing();  // shows what is really there
  }
}

static void pressedKeyPicker(int x, int y) {
  if (y < BAR_H) return go(home);
  for (int i = 0; i < 2; i++) if (qualityRect(i).has(x, y)) key().minor = i;
  for (int i = 0; i < 7; i++) {
    if (pianoRect(i).has(x, y)) key().tonic = WHITE_KEYS[i];
    if (hasBlackAfter(i) && blackRect(i).has(x, y)) key().tonic = WHITE_KEYS[i] + 1;
  }
  hasShown = false;
  changed();
}

static void setTilt(bool on) {
  tiltOn = on;
  tiltRef = tiltReading();
  if (!on) { synthSetTone(1); midiControl(1, 127); }  // open again, here and in anything following CC 1
}

static void pressedSettings(int x, int y) {
  if (y < BAR_H) return go(ABOUT);
  if (settingRect(0).has(x, y)) midiSetEnabled(!midiEnabled());
  if (settingRect(1).has(x, y)) {
    midiSetTempoMode(TempoMode((midiTempoMode() + 1) % TEMPO_MODES));
    extSeenAt = 0;
  }
  if (settingRect(2).has(x, y)) midiSetBassSplit(!midiBassSplit());
  if (settingRect(3).has(x, y)) { bluetooth = !bluetooth; bleMidiEnable(bluetooth); }
  if (settingRect(4).has(x, y)) setTilt(!tiltOn);
  if (settingRect(5).has(x, y)) motion = !motion;
  changed();
}

static void nudgeTime(int which) {  // 0 hour down, 1 hour up, 2 minute down, 3 minute up
  Clock c;
  if (!clockRead(c) && c.year < 2025) c = {2026, 1, 1, 12, 0, 0};
  const int by = which % 2 ? 1 : -1;
  if (which < 2) c.hour = (c.hour + 24 + by) % 24;
  else c.minute = (c.minute + 60 + by) % 60;
  c.second = 0;
  clockWrite(c);
}

static void pressedClock(Finger& f, int x, int y) {
  if (y < BAR_H) return go(MENU);
  for (int i = 0; i < 4; i++) if (setTimeRect(i).has(x, y)) { f.zone = Z_TIME; f.idx = i; nudgeTime(i); }
}

// Holding the display and tapping a pad puts the chord heard last onto it. Tapping it again flattens the root,
// again sharpens it, and once more gives the pad back its own chord.
static void assignPad(int i) {
  for (auto& f : fingers) if (f.down && f.zone == Z_DISPLAY) f.usedInChord = true;  // so lifting it doesn't open the stage
  if (lastStep.kind != PLAY_CHORD) return;
  Step want = lastStep;
  want.shift = 0;
  Step& p = padSet[i];
  const bool same = p.kind == PLAY_CHORD && p.degree == want.degree && p.type == want.type && p.exts == want.exts;
  if (!same) { p = lastStep; }
  else if (p.shift == 0) p.shift = -1;
  else if (p.shift < 0) p.shift = 1;
  else p = Step();
  changed();
}

static bool displayHeld() { return screen == PLAY && held(Z_DISPLAY); }
static bool inDisplay(int x, int y) {
  if (y < BAR_H) return false;
  return pads ? y < PADS_Y - 2 : x < GRID_X && y < KEYS_Y - 2;
}

static void pressChord(Finger& f, int i, int y) {
  if (displayHeld()) return assignPad(i);
  finishRecording();
  f.zone = Z_CHORD;
  f.idx = i;
  f.yRef = y;
  degree = i;
  recorder = &f;
  sound_(true);
  record();
}
static void pressModifier(Finger& f, Zone z, int i) {
  f.zone = z;
  f.idx = i;
  for (auto& o : fingers) if (o.down && o.zone == Z_PAGE) o.usedInChord = true;  // so letting go closes the page
  sound_(false);
  record();
}

static void pressedPads(Finger& f, int x, int y) {
  const int col = constrain(x / 80, 0, 3), i = col + (y >= padRect(4).y - 1 ? 4 : 0);
  if (i == TYPE_PAD && displayHeld()) { for (auto& p : padSet) p = Step(); changed(); return; }  // all back as they were
  if (i == TYPE_PAD) f.zone = Z_PAGE;
  else if (!typePage()) pressChord(f, i, y);
  else if (i < 4) pressModifier(f, Z_TYPE, i);
  else pressModifier(f, Z_EXT, constrain(x / 60, 0, 3));
}

static void pressed(Finger& f, int x, int y) {
  dirty = true;
  switch (screen) {
    case SEQ_SETUP: return pressedSetup(f, x, y);
    case SOUNDS: return pressedSounds(f, x, y);
    case SONGS: return pressedSongs(x, y);
    case GENERATE: return pressedGenerate(x, y);
    case BEAT: return pressedBeat(f, x, y);
    case PATTERNS: return pressedPatterns(f, x, y);
    case PATTERN_EDIT: return pressedPatternEdit(f, x, y);
    case FILES: return pressedFiles(x, y);
    case KEY_PICKER: return pressedKeyPicker(x, y);
    case MENU:
      if (y < BAR_H) return go(x > 200 ? CLOCK : home);
      for (int i = 0; i < 12; i++) if (menuRect(i).has(x, y)) return pressedMenu(i);
      return;
    case ABOUT: return go(SETTINGS_BUTTON.has(x, y) ? SETTINGS : MENU);
    case SETTINGS: return pressedSettings(x, y);
    case CLOCK: return pressedClock(f, x, y);
    case STAGE: return go(PLAY);
    default: break;
  }
  if (y < BAR_H) {
    if (screen == SEQ) return pressedSeqBar(constrain(x * 6 / SCREEN_W, 0, 5));
    switch (constrain(x * 5 / SCREEN_W, 0, 4)) {
      case 0: return go(MENU);
      case 1: return go(KEY_PICKER);
      case 2: return go(PATTERNS);
      case 3: return go(SOUNDS);
      default: return seqToggle();
    }
  }
  if (screen == PLAY && inDisplay(x, y)) { f.zone = Z_DISPLAY; return; }
  if (pads && y >= PADS_Y - 2) return pressedPads(f, x, y);
  if (!pads && y >= KEYS_Y - 2) return pressChord(f, constrain(x * 7 / SCREEN_W, 0, 6), y);
  if (!pads && x >= GRID_X) return pressModifier(f, y < gridRect(0, 1).y ? Z_TYPE : Z_EXT, constrain((x - GRID_X) / 45, 0, 3));
  if (screen == SEQ) pressedStep(f, pads ? constrain(x / 40, 0, 7) : constrain(x / 34, 0, 3) + (y >= stepRect(4).y - 1 ? 4 : 0));
}

static void moved(Finger& f, int x, int y) {
  if (f.zone == Z_CELL) {
    const int to = max(constrain((x - CELLS_X) / CELL_W, 0, CELLS_SHOWN - 1) + halfShown * CELLS_SHOWN, f.cell);
    if (to == f.reach) return;
    f.reach = to;
    f.usedInChord = true;
    mine[way - MINE].setNote(f.idx, f.cell, to);
    dirty = true;
    return changed();
  }
  if (f.zone != Z_CHORD) return;
  // slide sideways onto another chord, with a margin so a fingertip roll doesn't change it
  const Rect r = chordRect(f.idx);
  if (x < r.x - 10 || x > r.x + r.w + 10) {
    f.idx = pads ? min(constrain(x / 80, 0, 3) + f.idx / 4 * 4, 6) : constrain(x * 7 / SCREEN_W, 0, 6);
    if (degree != f.idx) {
      f.yRef = y;
      degree = f.idx;
      sound_(false);
      if (recorder == &f) record();
    }
  }
  while (degree == f.idx && abs(f.yRef - y) >= VOICING_PX) {
    const int dir = f.yRef > y ? 1 : -1;
    f.yRef -= dir * VOICING_PX;
    floorNote = stepFloor(shown, floorNote, dir);
    sound_(false);
    if (recorder == &f) record();
  }
}

static void released(Finger& f) {
  dirty = true;
  if (recorder == &f) finishRecording();
  const bool tap = !f.usedInChord && millis() - f.since < TAP_MS;
  if (f.zone == Z_TYPE) {
    if (tap) latchedType = latchedType == f.idx + 1 ? AUTO : ChordType(f.idx + 1);
    sound_(false);
  } else if (f.zone == Z_EXT) {
    if (tap) latchedExts ^= 1 << f.idx;
    sound_(false);
  } else if (f.zone == Z_CELL) {
    if (!f.usedInChord) { mine[way - MINE].tap(f.idx, f.cell); changed(); }
  } else if (f.zone == Z_DISPLAY) {
    if (tap && screen == PLAY) go(STAGE);
  } else if (f.zone == Z_PAGE) {
    typePageLatched = tap && !typePageLatched;
  } else if (f.zone == Z_STEP || f.zone == Z_SOUND) {
    if (!songRunning() && degree < 0) { seqDegree = -1; playerRelease(); }
  } else if (f.zone == Z_CHORD) {
    const Finger* next = nullptr;
    for (auto& o : fingers) if (o.down && o.zone == Z_CHORD && (!next || o.order > next->order)) next = &o;
    if (!next) stopPlaying();
    else if (next->idx != degree) { degree = next->idx; sound_(false); }
  }
  f = Finger();
}

void uiTouches(const TouchPoint* pts, int count) {
  for (auto& f : fingers) f.seen = false;
  for (int i = 0; i < count; i++) fingers[pts[i].id & 15].seen = true;
  for (auto& f : fingers) if (f.down && !f.seen) { f.down = false; released(f); }
  for (int i = 0; i < count; i++) {
    Finger& f = fingers[pts[i].id & 15];
    if (f.down) { moved(f, pts[i].x, pts[i].y); continue; }
    f = Finger();
    f.down = f.seen = true;
    f.since = millis();
    f.order = ++orderCount;
    if (splashUntil) { splashUntil = 0; dirty = true; continue; }
    pressed(f, pts[i].x, pts[i].y);
  }
}

static int playingSubs() { return drumsOnly ? 16 : songs[playing].eighths * 2; }

static void extSixteenth(uint32_t at) {
  extSixteenths++;
  extSixteenthAt = at;
  if (fired >= extSixteenths) return;  // the fallback got there first: let the count catch up
  const Sequence& q = songs[playing];
  const bool off = seqClock.step >= 0 && seqClock.sub % 2 == 0;  // the next one is an off sixteenth
  seqClock.next = at + (off ? sixteenthMicros(q.bpm) * BEAT_LIST[q.beat].swing / 100 : 0);
}

static void followClock(uint32_t now) {
  MidiIn m;
  while (midiReceive(m)) {
    if (midiTempoMode() != TEMPO_FOLLOW) continue;
    if (m.status == 0xF8) {
      const uint32_t gap = m.at - extLast;
      if (extLast && gap > 4000 && gap < 60000) extPeriod = extPeriod ? (extPeriod * 7 + gap) / 8 : gap;
      extLast = m.at;
      extSeenAt = millis() | 1;
      if (extRunning && extClocks++ % 6 == 0) extSixteenth(m.at);
    } else if (m.status == 0xFA || m.status == 0xFB) {
      if (seqClock.running) seqStop();
      extSeenAt = millis() | 1;
      seqStart(slot);
      if (seqClock.running) { extRunning = true; seqClock.next = now + 2000000; }  // the first tick after start is the downbeat
      dirty = true;
    } else if (m.status == 0xFC) {
      if (seqClock.running) seqStop();
      dirty = true;
    }
  }
  if (extPresent() && extPeriod) {  // the song takes the other app's tempo, while it is following
    const int bpm = constrain(int(2500000.f / extPeriod + .5f), BPM_MIN, BPM_MAX);
    Sequence& q = songs[seqClock.running ? playing : slot];
    if (abs(bpm - q.bpm) >= 1) { q.bpm = bpm; useTempo(); dirty = true; }
  }
}
static int playingSixteenth() { return seqClock.step * playingSubs() + seqClock.sub; }

static void hitDrums() {
  static const float LEVELS[DRUM_COUNT] = {.5f, .34f, .36f, .13f, .13f, .26f};
  for (int d = 0; d < DRUM_COUNT; d++)
    if (const int loud = BEAT_LIST[songs[playing].beat].at(d, playingSixteenth())) {
      synthDrum(Drum(d), LEVELS[d] * (loud == 2 ? 1 : .45f));
      midiDrum(Drum(d), LEVELS[d] * (loud == 2 ? 1 : .45f));
    }
}

void uiTick() {
  const uint32_t now = micros();
  followClock(now);
  const uint32_t due = seqClock.next;
  const bool was = seqClock.running;
  const Sequence& q = songs[playing];
  midiClockTempo(songs[was ? playing : slot].bpm);
  if (seqClock.tick(now, drumsOnly ? 2 : q.length(), playingSubs(), sixteenthMicros(q.bpm), BEAT_LIST[q.beat].swing)) {
    lateUs = max(lateUs, now - due);
    if (extRunning) {  // wait for the clock to place the next one; this is only the fallback if it stops coming
      fired++;
      if (extPeriod) seqClock.next = now + extPeriod * 9;
    }
    playerClock(playingSixteenth());
    if (!seqClock.sub && !drumsOnly) seqStep();
    hitDrums();
  } else if (was && !seqClock.running) {  // the sequence was emptied while it played
    seqStop();
    dirty = true;
  }
  static uint32_t repeatAt = 0;
  for (auto& f : fingers)
    if (f.down && (f.zone == Z_TEMPO || f.zone == Z_TIME) && millis() - f.since > 400 && millis() - repeatAt > (f.zone == Z_TIME ? 120 : 60)) {
      repeatAt = millis();
      if (f.zone == Z_TIME) { nudgeTime(f.idx); dirty = true; } else nudgeTempo(f.idx);
    }
  if (tiltOn) {  // tilting either way from where it was closes the filter. CC 1 follows the same way: 127 open, 0 closed
    static int sent = -1;
    const float amount = constrain((fabsf(tiltReading() - tiltRef) - 4) / 30, 0.f, 1.f);
    const int level = lroundf(amount * 64);
    if (level != sent) { sent = level; synthSetTone(1 - amount); midiControl(1, uint8_t(lroundf((1 - amount) * 127))); }
  }
  static uint32_t clockShown = 0;
  if ((screen == CLOCK || screen == MENU) && millis() - clockShown >= 1000) { clockShown = millis(); dirty = true; }
  if (unsavedSince && !seqClock.running && degree < 0 && seqDegree < 0 && millis() - unsavedSince > 1000) uiSave();
}

void uiSave() {
  if (!unsavedSince) return;
  unsavedSince = 0;
  prefs.putBool("pads", pads);
  prefs.putUChar("mode", way);
  for (int i = 0; i < MINE_COUNT; i++) prefs.putString((String("mine") + i).c_str(), toText(mine[i]).c_str());
  prefs.putUChar("sound", sound);
  prefs.putBool("motion", motion);
  prefs.putBool("midiOut", midiEnabled());
  prefs.putBool("bassSplit", midiBassSplit());
  prefs.putUChar("tempoMode", midiTempoMode());
  prefs.putBool("ble", bluetooth);
  prefs.putBool("tilt", tiltOn);
  prefs.putBool("chain", chain);
  prefs.putUChar("volume", volume);
  prefs.putUChar("fx", fx);
  std::string padText;
  for (auto& p : padSet) padText += stepText(p) + " ";
  prefs.putString("padset", padText.c_str());
  prefs.putBool("midiPlayed", midiAsPlayed);
  prefs.putUChar("slot", slot);
  for (int i = 0; i < SLOTS; i++) prefs.putString((String("song") + i).c_str(), toText(songs[i]).c_str());
}

void uiStats() {
  Serial.printf("seq %s step %d, fired %lu, worst late %luus, draw %luus, %lu frames of %luus, %s\n",
                seqClock.running ? "running" : "stopped", seqClock.step, (unsigned long)stepsFired, (unsigned long)lateUs,
                (unsigned long)drawUs, (unsigned long)frames, (unsigned long)frameUs, unsavedSince ? "unsaved" : "saved");
  for (int i = 0; i < SLOTS; i++) Serial.printf("%c%s %s", 'A' + i, i == slot ? "*" : ":", toText(songs[i]).c_str());
  stepsFired = lateUs = drawUs = frames = frameUs = 0;
}

// --- drawing ---

static int midX(const Rect& r) { return r.x + r.w / 2; }
static int midY(const Rect& r) { return r.y + r.h / 2; }

static void cap(const Rect& r, const std::string& s, bool on) {
  frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, on ? VOLT : CAP);
  text(s, midX(r), midY(r), textWidth(s, medium) < r.w - 8 ? medium : small, on ? INK : PAPER);
}

// A key with a lip along the bottom edge; pressed, it sinks and the lip goes
static void keycap(const Rect& r, uint32_t face, bool down, uint32_t lit = VOLT) {
  if (down) { frame.fillSmoothRoundRect(r.x, r.y + 3, r.w, r.h - 3, 6, lit); return; }
  const uint32_t lip = (face >> 1 & 0x7f7f7f) + (face >> 3 & 0x1f1f1f);
  frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, lip);
  frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h - 5, 6, face);
}

static void roundButton(const Rect& r, const char* s, bool on, bool locked, uint32_t color) {
  const int x = midX(r), y = r.y + 25;
  frame.fillSmoothCircle(x, y, 20, on ? color : CAP);
  text(s, x, y, medium, on ? INK : PAPER);
  if (locked) dot(x, y + 25, 2, color);  // tapped on, rather than held
}

static void barText(int i, int n, const std::string& s, uint32_t color = PAPER) { text(s, midX(barRect(i, n)), 14, small, color); }
static void drawMenuIcon() { for (int i = -1; i <= 1; i++) line(18, 14 + i * 5, 32, 14 + i * 5, 1.8f, PAPER); }
static void drawBack() {
  line(18, 14, 32, 14, 1.8f, PAPER);
  line(18, 14, 23, 9, 1.8f, PAPER);
  line(18, 14, 23, 19, 1.8f, PAPER);
}
static void drawPlayStop(int x, bool enabled) {
  if (seqClock.running) frame.fillSmoothRoundRect(x - 5, 9, 11, 11, 2, VOLT);
  else frame.fillTriangle(x - 4, 8, x - 4, 20, x + 7, 14, enabled ? PAPER : RULE);
}

static std::string suffixOf(const Chord& c, const Key& k) { return chordName(c, k).substr(rootName(c, k).size()); }

static float stepProgress() { return constrain((seqClock.sub + 1 - int32_t(seqClock.next - micros()) / float(sixteenthMicros(songs[playing].bpm))) / playingSubs(), 0.f, 1.f); }

// Each sound as a little waveform: its shape, and how it fades
static void drawWave(float x, float y, float w, float h, Sound s, float width, uint32_t color) {
  static const float FADE[] = {0, 1.6f, 4, .4f, 0, 0, 2.4f, 0};
  const int points = w;
  float px = x, py = y;
  for (int i = 0; i <= points; i++) {
    const float t = float(i) / points, cycles = t * (s == BELL ? 5 : 3), p = cycles - int(cycles);
    float v = sinf(cycles * TWO_PI);
    if (s == SAW) v = 1 - 2 * p;
    if (s == PLUCK) v = p < .5f ? 4 * p - 1 : 3 - 4 * p;
    if (s == CHIP) v = p < .5f ? 1 : -1;
    if (s == ORGAN) v = (v + .7f * sinf(cycles * 2 * TWO_PI)) / 1.4f;
    if (s == PAD) v *= sinf(t * PI);
    v *= expf(-t * FADE[s]);
    const float qx = x + t * w, qy = y - v * h;
    if (i) line(px, py, qx, qy, width, color);
    px = qx; py = qy;
  }
}
static void drawPlainIcon(int x, int y, int w, float k, uint32_t c) {
  if (w == CHORD) for (int i = -1; i <= 1; i++) line(x, y + i * 4 * k, x + 12 * k, y + i * 4 * k, 1.4f * k, c);
  if (w == STRUM) for (int i = 0; i < 3; i++) line(x + i * 3 * k, y + (4 - i * 4) * k, x + (8 + i * 3) * k, y + (4 - i * 4) * k, 1.4f * k, c);
  if (w == ARP) for (int i = 0; i < 4; i++) dot(x + (1 + i * 4) * k, y + (4 - i * 3) * k, 1.5f * k, c);
}

static void drawPlayBar() {
  drawMenuIcon();
  barText(1, 5, keyName(key()));
  if (way < PLAIN) {
    drawPlainIcon(131, 14, way, 1, MUTED);
    text(wayName(way), 149, 14, small, PAPER, LEFT);
  } else {
    barText(2, 5, wayName(way));
  }
  drawWave(196, 14, 16, 5, sound, 1.3f, MUTED);
  text(SOUND_NAMES[sound], 218, 14, small, PAPER, LEFT);
  drawPlayStop(290, song().length() || song().beat);
}

static bool sounding() { return degree >= 0 || seqDegree >= 0; }

static void drawStage() {
  StageInfo info;
  info.key = shownKey;
  info.spell = shown.spell;
  if (hasShown) { info.name = rootName(shown, shownKey); info.suffix = suffixOf(shown, shownKey); }
  else info.name = "";
  info.top = keyName(key()) + "   " + SOUND_NAMES[sound];
  info.right = std::string("song ") + char('A' + slot) + "  " + std::to_string(songs[seqClock.running ? playing : slot].bpm);
  info.running = seqClock.running;
  info.step = songRunning() ? seqClock.step : -1;
  info.steps = songRunning() ? songs[playing].length() : 0;
  const float beats = seqClock.running ? (seqClock.step + stepProgress()) * playingSubs() / 4 : 0;
  info.beat = beats - floorf(beats);
  chordStageDraw(info, sounding(), motion);
}

static void drawChordView() {
  if (displayHeld()) {
    const std::string name = lastStep.kind == PLAY_CHORD ? chordName(chordOf(key(), lastStep), key()) : "";
    const int x = pads ? 160 : 68;
    if (name.empty()) { text("play a chord first", x, pads ? 56 : 84, small, MUTED); return; }
    text("tap a pad to put", x, pads ? 44 : 60, small, MUTED);
    text(name + (pads ? " on it" : ""), x, pads ? 66 : 86, medium, VOLT);
    if (!pads) text("on it", x, 108, small, MUTED);
    return;
  }
  const int cx = pads ? 31 : 58, cy = pads ? 56 : 70, r = pads ? 21 : 34;
  if (!hasShown) {
    for (int i = 0; i < 12; i++) dot(cx + cosf(i * TWO_PI / 12) * r, cy + sinf(i * TWO_PI / 12) * r, 1.2f, RULE);
    if (pads) text("play a chord", 66, 56, medium, MUTED, LEFT);
    return;
  }
  chordViewDraw(cx, cy, r, sounding(), motion);
  const std::string root = rootName(shown, shownKey), suffix = suffixOf(shown, shownKey);
  const int x = pads ? 66 : 5, y = pads ? 56 : 124, right = pads ? 184 : 119;
  text(root, x, y, large, PAPER, LEFT);
  const int sx = x + 3 + textWidth(root, large);
  text(suffix, sx, y + 6, sx + textWidth(suffix, medium) < right ? medium : small, PAPER, LEFT);
  if (pads) voicingDraw(188, 50, 128, false, shown, shownVoicing, sounding());
  else voicingDraw(121, 32, 104, true, shown, shownVoicing, sounding());
}

static void drawSeqBar() {
  drawMenuIcon();
  drawPlayStop(80, song().length() || song().beat);
  static const char* EDITS[] = {"rest", "hold", "del"};
  for (int i = 0; i < 3; i++) barText(2 + i, 6, EDITS[i], cursor >= 0 ? PAPER : RULE);
  barText(5, 6, std::string(1, 'A' + slot) + " " + std::to_string(song().bpm));
}

static void drawSteps() {
  const Sequence& q = song();
  const int length = q.length();
  for (int i = 0; i < SEQ_STEPS; i++) {
    const Rect r = stepRect(i);
    const Step& st = q.steps[i];
    const bool on = songRunning() && playing == slot && seqClock.step == i;
    const uint32_t ink = on ? INK : PAPER;
    if (i == cursor) {
      frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 5, PAPER);
      frame.fillSmoothRoundRect(r.x + 2, r.y + 2, r.w - 4, r.h - 4, 3, on ? VOLT : i < length ? CAP : BLACK_);
    } else if (on || i < length) {
      frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 5, on ? VOLT : CAP);
    }
    const int x = midX(r), y = midY(r);
    if (st.kind == PLAY_CHORD) {
      const Chord c = chordOf(q.key, st);
      const std::string suffix = suffixOf(c, q.key);
      text(rootName(c, q.key), x, y - 8, medium, ink);
      if (textWidth(suffix, small) <= r.w) text(suffix, x, y + 9, small, ink);  // rare stacks don't fit
    } else if (st.kind == HOLD) {
      line(r.x + 5, y, r.x + r.w - 6, y, 2, ink);
    } else if (st.kind == REST) {
      ring(x, y, 4, 1.6f, on ? INK : MUTED);
    } else {
      dot(x, y, 1.6f, on ? INK : RULE);
    }
    if (on && motion) line(r.x + 5, r.y + r.h - 5, r.x + 5 + (r.w - 11) * stepProgress(), r.y + r.h - 5, 2, INK);
  }
}

static bool pendulumSwings() { return motion && (seqClock.running || (tempoTouched && millis() - tempoTouched < 4000)); }
static void drawPendulum() {
  const float beat = seqClock.running ? (seqClock.step + stepProgress()) * playingSubs() / 4
                                      : (millis() - tempoTouched) * song().bpm / 60000.f;
  const float a = pendulumSwings() ? .62f * cosf(beat * PI) : 0;
  const float x = 68 + sinf(a) * 62, y = 30 + cosf(a) * 62;
  line(68, 30, x, y, 1.6f, MUTED);
  dot(x, y, 7, pendulumSwings() ? VOLT : PAPER);
  text(std::to_string(song().bpm), 68, 124, large, PAPER);
}

// Which page of how many, in the middle of the bar, with an arrow: tapping there turns the page
static void drawPager(int page, int pages) {
  const std::string t = std::to_string(page + 1) + " / " + std::to_string(pages);
  const int w = textWidth(t, small), x = 160 - (w + 14) / 2;
  text(t, x, 14, small, PAPER, LEFT);
  const float ax = x + w + 8;
  line(ax, 10, ax + 4, 14, 1.6f, VOLT);
  line(ax + 4, 14, ax, 18, 1.6f, VOLT);
}

// The pattern as a grid, a row for each drum it uses, with the sixteenth being played picked out
static void drawBeatTile(int b) {
  const Beat& beat = BEAT_LIST[b];
  const Rect r = padRect(b % BEATS_PAGE);
  const bool on = song().beat == b;
  frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, on ? VOLT : CAP);
  text(beat.name, midX(r), r.y + 60, small, on ? INK : PAPER);
  const bool live = on && motion && seqClock.running && playing == slot;
  const int now = live ? playingSixteenth() % beat.length() : 0, bar = now / 16 * 16;
  int rows = 0, y = r.y + 12;
  for (auto* h : beat.hits) rows += h != nullptr;
  if (!rows) { line(midX(r) - 8, r.y + 28, midX(r) + 8, r.y + 28, 2, on ? INK : MUTED); return; }
  y += (4 - rows) * 5;
  for (int d = 0; d < DRUM_COUNT; d++) {
    if (!beat.hits[d]) continue;
    for (int i = 0; i < 16; i++) {
      const int loud = beat.at(d, bar + i), x = r.x + 8 + i * 4, size = loud ? 3 : 1;
      if (live && bar + i == now) frame.fillRect(x - 1, y - 3, 5, 9, VOLT_PALE);
      frame.fillRect(x + (size == 1), y + (size == 1), size, size,
                     on ? (loud == 2 ? INK : loud ? 0x4a6600U : VOLT_DIM) : loud == 2 ? PAPER : loud ? MUTED : RULE);
    }
    y += 9;
  }
}

static int patternCell() { return playingSixteenth() % CELLS; }

// How a chord is played, as a tile: a line for each note, as long as it lasts
static void drawWayTile(int w) {
  const Rect r = menuRect(w % WAYS_PAGE);
  const bool on = way == w;
  const uint32_t c = on ? INK : PAPER;
  const Pattern* p = patternOf(w);
  if (w >= MINE && p->empty()) {
    frame.drawRoundRect(r.x, r.y, r.w, r.h, 6, RULE);
    line(midX(r) - 7, r.y + 25, midX(r) + 7, r.y + 25, 2, MUTED);
    line(midX(r), r.y + 18, midX(r), r.y + 32, 2, MUTED);
  } else {
    frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, on ? VOLT : CAP);
    if (!p) drawPlainIcon(midX(r) - 12, r.y + 25, w, 2, c);
  }
  text(wayName(w), midX(r), r.y + 54, small, c);
  if (!p) return;
  const int now = on && motion && seqClock.running && !drumsOnly ? patternCell() : -1;
  if (now >= 0) frame.fillRect(r.x + 7 + now * 4, r.y + 7, 3, 37, VOLT_PALE);
  for (int l = 0; l < LANES; l++)
    for (int i = 0; i < CELLS; i++)
      if (p->at(l, i) == 'x') frame.fillRect(r.x + 7 + i * 4, r.y + 8 + l * 6, (p->noteEnd(l, i) - i) * 4 + 3, l == WHOLE ? 5 : 3, c);
}

static Rect playheadRect() { return {0, BAR_H, SCREEN_W, CELLS_Y - BAR_H - 1}; }
static void drawPlayhead() {
  if (!seqClock.running) return;
  const int col = patternCell() - halfShown * CELLS_SHOWN;
  if (col >= 0 && col < CELLS_SHOWN) frame.fillRect(cellRect(0, col).x, BAR_H + 1, CELL_W - 2, 3, VOLT);
}

// The display: the only part that animates
static Rect viewRect() {
  if (screen == PATTERNS) return menuRect(way % WAYS_PAGE);
  if (screen == PATTERN_EDIT) return playheadRect();
  if (screen == STAGE) return {0, 0, SCREEN_W, SCREEN_H};
  if (screen == BEAT) return padRect(song().beat % BEATS_PAGE);
  if (pads && screen != SEQ_SETUP) return {0, BAR_H, SCREEN_W, PADS_Y - BAR_H - 2};
  return {0, BAR_H, GRID_X - 2, KEYS_Y - BAR_H - 2};
}
static void drawView() {
  if (screen == PLAY) drawChordView();
  if (screen == SEQ) drawSteps();
  if (screen == SEQ_SETUP) drawPendulum();
  if (screen == BEAT && song().beat / BEATS_PAGE == beatPage) drawBeatTile(song().beat);
  if (screen == PATTERNS && way / WAYS_PAGE == wayPage) drawWayTile(way);
  if (screen == PATTERN_EDIT) drawPlayhead();
  if (screen == STAGE) drawStage();
}
static bool viewMoving() {
  if (!motion) return false;
  if (screen == PLAY) return hasShown && chordViewMoving(sounding());
  if (screen == STAGE) return sounding() || seqClock.running || chordViewMoving(false);
  if (screen == SEQ) return songRunning() && playing == slot;
  if (screen == PATTERNS) return songRunning() && way >= PLAIN && way / WAYS_PAGE == wayPage;  // only if it's on this page
  if (screen == PATTERN_EDIT) return seqClock.running;
  if (screen == BEAT) return seqClock.running && song().beat && playing == slot && song().beat / BEATS_PAGE == beatPage;
  return screen == SEQ_SETUP && (seqClock.running || (tempoTouched && millis() - tempoTouched < 4200));
}

static uint32_t shade(ChordType t) { return t == MIN ? KEY_MID : t == DIM ? KEY_DARK : KEY_LIGHT; }  // darker = sadder

static void drawTypePad() {
  const Rect r = padRect(TYPE_PAD);
  keycap(r, CAP, typePage(), PAPER);
  const uint32_t ink = typePage() ? INK : PAPER;
  std::string set;
  if (activeType() != AUTO) set = TYPE_NAMES[activeType() - 1];
  for (int i = 0; i < 4; i++) if (activeExts() >> i & 1) set += (set.empty() ? "" : " ") + std::string(EXT_NAMES[i]);
  text(typePage() ? "done" : "type", midX(r), r.y + (set.empty() ? 35 : 24), medium, ink);
  if (!set.empty()) text(textWidth(set, small) < r.w - 4 ? set : "lots", midX(r), r.y + 48, small,
                         typePage() ? INK : activeType() != AUTO ? VOLT : AMBER);
}

static void drawPads() {
  const ChordType type = activeType();
  const uint8_t exts = activeExts();
  drawTypePad();
  if (typePage()) {
    for (int i = 0; i < 4; i++) {
      const bool on = type == i + 1, ext = exts >> i & 1;
      Rect r = padRect(i);
      keycap(r, CAP, on);
      text(TYPE_NAMES[i], midX(r), midY(r) - 2, medium, on ? INK : PAPER);
      r = smallPadRect(i);
      keycap(r, CAP, ext, AMBER);
      text(EXT_NAMES[i], midX(r), midY(r) - 2, medium, ext ? INK : PAPER);
    }
    return;
  }
  for (int i = 0; i < 7; i++) {
    const Rect r = padRect(i);
    const bool on = degree == i || (seqDegree == i && playing == slot);
    const Chord c = chordOf(key(), padPlays(i, type, exts));
    const std::string suffix = suffixOf(c, key());
    const int sink = on ? 3 : 0;
    keycap(r, shade(c.type), on);
    if (padSet[i].kind == PLAY_CHORD) dot(r.x + r.w - 10, r.y + 10 + sink, 3, on ? INK : AMBER);  // one of yours
    text(rootName(c, key()), r.x + 9, r.y + 24 + sink, large, INK, LEFT);
    text(suffix, r.x + 9, r.y + 54 + sink, textWidth(suffix, medium) < r.w - 12 ? medium : small, INK, LEFT);
  }
}

static void drawKeys() {
  const ChordType type = activeType();
  const uint8_t exts = activeExts();
  for (int i = 0; i < 4; i++) {
    roundButton(gridRect(i, 0), TYPE_NAMES[i], type == i + 1, latchedType == i + 1, VOLT);
    roundButton(gridRect(i, 1), EXT_NAMES[i], exts >> i & 1, latchedExts >> i & 1, AMBER);
  }
  for (int i = 0; i < 7; i++) {
    const Rect r = pianoRect(i);
    const bool on = degree == i || (seqDegree == i && playing == slot);
    const Chord c = chordOf(key(), padPlays(i, type, exts));
    const std::string suffix = suffixOf(c, key());
    const int sink = on ? 3 : 0;
    keycap(r, shade(c.type), on);
    if (padSet[i].kind == PLAY_CHORD) dot(midX(r), r.y + 10 + sink, 3, on ? INK : AMBER);
    text(rootName(c, key()), midX(r), r.y + 30 + sink, medium, INK);
    if (textWidth(suffix, small) <= r.w - 2) text(suffix, midX(r), r.y + 74 + sink, small, INK);  // else see the display
  }
}

static void drawMenu() {
  static const char* NAMES[] = {"pads", "keys", "sequence", "setup", "songs", "ideas", "pattern", "beat", "sounds", "files", "key", "about"};
  drawBack();
  Clock c;
  char t[24];
  const int pc = batteryPercent();
  if (clockRead(c)) snprintf(t, sizeof t, "%d:%02d", c.hour, c.minute); else snprintf(t, sizeof t, "set time");
  text(t, 236, 14, small, PAPER);
  if (pc >= 0) text(std::to_string(pc) + "%", 292, 14, small, pc < 15 ? AMBER : MUTED);
  text(std::string("song ") + char('A' + slot), 120, 14, small, MUTED);
  const int here = home == SEQ ? 2 : pads ? 0 : 1;
  for (int i = 0; i < 12; i++) {
    const Rect r = menuRect(i);
    const bool on = i == here;
    const uint32_t c = on ? INK : PAPER, a = on ? INK : VOLT;
    const int x = midX(r), y = r.y + 25;
    frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, on ? VOLT : CAP);
    text(NAMES[i], x, r.y + 55, small, c);
    switch (i) {
      case 0: for (int k = 0; k < 6; k++) frame.fillSmoothRoundRect(x - 20 + k % 3 * 14, y - 13 + k / 3 * 14, 12, 12, 2, k == 1 ? a : c); break;
      case 1: for (int k = 0; k < 5; k++) frame.fillSmoothRoundRect(x - 22 + k * 9, y - 15, 7, 30, 2, k == 3 ? a : c); break;
      case 2: for (int k = 0; k < 4; k++) dot(x - 18 + k * 12, y + (k % 2 ? 7 : -7), 4, k == 2 ? a : c);
              line(x - 18, y - 7, x - 6, y + 7, 1.4f, c); line(x - 6, y + 7, x + 6, y - 7, 1.4f, c); line(x + 6, y - 7, x + 18, y + 7, 1.4f, c);
              dot(x + 6, y - 7, 4, a); break;
      case 3: for (int k = 0; k < 3; k++) { line(x - 17, y - 10 + k * 10, x + 17, y - 10 + k * 10, 1.8f, c); dot(x - 8 + k * 8, y - 10 + k * 10, 4, a); } break;
      case 6: for (int k = 0; k < 4; k++) { const int at = x - 20 + k * 11; frame.fillSmoothRoundRect(at, y - 13, 6, 12, 2, k == 1 ? a : c); frame.fillSmoothRoundRect(at + 4, y + 4, 6, 8, 2, c); } break;
      case 4: ring(x, y, 17, 1.8f, c); ring(x, y, 9, 1.4f, c); dot(x, y, 3.5f, a); break;
      case 5: frame.fillSmoothRoundRect(x - 16, y - 16, 33, 33, 6, c);
              for (int k = 0; k < 5; k++) dot(x + (k % 2 ? 8 : -8) * (k < 4), y + (k < 2 ? -8 : 8) * (k < 4), k == 4 ? 4 : 2.8f, k == 4 ? a : CAP); break;
      case 7: line(x - 8, y - 16, x + 8, y - 16, 1.8f, c); line(x - 8, y - 16, x - 15, y + 16, 1.8f, c); line(x + 8, y - 16, x + 15, y + 16, 1.8f, c);
              line(x - 15, y + 16, x + 15, y + 16, 1.8f, c); line(x, y + 10, x + 12, y - 11, 2, a); dot(x + 8, y - 4, 3.5f, a); break;
      case 8: drawWave(x - 24, y, 48, 13, WARM, 2, a); break;
      case 9: for (int k = 0; k < 3; k++) line(x - 17, y - 10 + k * 10, x + 17, y - 10 + k * 10, 6, k == 1 ? a : c); break;
      case 10: text(noteName(key().tonic, key()) + (key().minor ? "m" : ""), x, y, large, a); break;
      case 11: picture(HEAD, x - HEAD.w / 2, r.y + 8); break;
    }
  }
}

static void drawStepper(const Rect& r, bool plus) {
  keycap(r, KEY_LIGHT, false);
  const int x = midX(r), y = midY(r) - 2;
  line(x - 9, y, x + 9, y, 2.4f, INK);
  if (plus) line(x, y - 9, x, y + 9, 2.4f, INK);
}

static void drawSounds() {
  drawBack();
  for (int i = 0; i < SOUND_COUNT; i++) {
    const Rect r = menuRect(i);
    const bool on = sound == i;
    frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, on ? VOLT : CAP);
    drawWave(r.x + 12, r.y + 25, r.w - 24, 12, Sound(i), 2, on ? INK : PAPER);
    text(SOUND_NAMES[i], midX(r), r.y + 52, medium, on ? INK : PAPER);
  }
  drawStepper(controlRect(0), false);
  drawStepper(controlRect(2), true);
  const Rect v = controlRect(1);
  text(std::to_string(volume), midX(v), v.y + 24, large, PAPER);
  text("volume", midX(v), v.y + 52, small, MUTED);
  const Rect e = controlRect(3);
  frame.fillSmoothRoundRect(e.x, e.y, e.w, e.h, 6, fx ? AMBER : CAP);
  text(FX_NAMES[fx], midX(e), e.y + 24, textWidth(FX_NAMES[fx], medium) < e.w - 6 ? medium : small, fx ? INK : PAPER);
  text("effect", midX(e), e.y + 48, small, fx ? INK : MUTED);
}

// As many chord names as fit, starting at step i and leaving i at the first that didn't
static std::string chordList(const Sequence& q, int& i, int width) {
  std::string s;
  for (; i < q.length(); i++) {
    const Step& st = q.steps[i];
    if (st.kind != PLAY_CHORD) continue;
    const std::string more = s + (s.empty() ? "" : "  ") + chordName(chordOf(q.key, st), q.key);
    if (textWidth(more, small) > width) break;
    s = more;
  }
  return s;
}

static void drawSongs() {
  drawMenuIcon();
  for (int i = 0; i < PRESET_GROUPS; i++) barText(1 + i, 6, PRESET_GROUP_NAMES[i], group == i ? VOLT : PAPER);
  for (int d = 0; d < PRESET_PAGES; d++)  // which page of the open group, under its name
    dot(midX(barRect(1 + group, 6)) + (d - 1) * 8, 25, 1.6f, d == groupPage ? VOLT : MUTED);
  text(confirming == &REPLACE ? std::string("replace ") + char('A' + slot) + "?" : "use this", 266, 14, small,
       preset < 0 ? RULE : confirming == &REPLACE ? VOLT : PAPER);
  for (int i = 0; i < PRESETS_PAGE; i++) {
    const int p = group * PRESETS_PER_GROUP + groupPage * PRESETS_PAGE + i;
    const Rect r = songRect(i);
    const bool on = preset == p;
    const Sequence q = PRESETS[p].build(key().tonic);
    frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, on ? VOLT : CAP);
    text(PRESETS[p].name, r.x + 10, r.y + 23, medium, on ? INK : PAPER, LEFT);
    int from = 0;
    text(chordList(q, from, r.w - 18), r.x + 10, r.y + 47, small, on ? INK : MUTED, LEFT);
  }
}


static void drawBeats() {
  drawBack();
  drawPlayStop(80, song().length() || song().beat);
  text(std::string("song ") + char('A' + slot), 290, 14, small, MUTED);
  drawStepper(beatTempoRect(0), false);
  drawStepper(beatTempoRect(2), true);
  text(std::to_string(song().bpm), midX(beatTempoRect(1)), midY(beatTempoRect(1)), large, PAPER);
  const Rect tap = beatTempoRect(3);
  keycap(tap, KEY_LIGHT, false);
  text("tap", midX(tap), midY(tap) - 2, medium, INK);
  for (int i = beatPage * BEATS_PAGE; i < min(BEATS, (beatPage + 1) * BEATS_PAGE); i++) drawBeatTile(i);
  drawPager(beatPage, pagesOf(BEATS, BEATS_PAGE));
}

static void drawPatterns() {
  drawBack();
  drawPlayStop(80, true);
  const bool canEdit = way >= MINE || (way >= PLAIN && freeMine() >= 0);
  text(way >= MINE || way < PLAIN ? "edit" : "edit a copy", 266, 14, small, canEdit ? PAPER : RULE);
  for (int i = wayPage * WAYS_PAGE; i < min(WAYS, (wayPage + 1) * WAYS_PAGE); i++) drawWayTile(i);
  drawPager(wayPage, pagesOf(WAYS, WAYS_PAGE));
}

static void drawPatternEdit() {
  static const char* LANE_NAMES[] = {"all", "4", "3", "2", "1", "bass"};
  const Pattern& p = mine[way - MINE];
  drawBack();
  drawPlayStop(80, true);
  barText(2, 6, "1 - 2", halfShown ? PAPER : VOLT);
  barText(3, 6, "3 - 4", halfShown ? VOLT : PAPER);
  text(confirming == &WIPE ? "sure?" : "clear", 266, 14, small, confirming == &WIPE ? VOLT : p.empty() ? RULE : PAPER);
  for (int l = 0; l < LANES; l++) {
    text(LANE_NAMES[l], 19, midY(cellRect(l, 0)), small, PAPER);
    for (int i = 0; i < CELLS_SHOWN; i++) {
      const Rect r = cellRect(l, i);
      frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 4, i % 4 ? 0x1b1b1aU : CAP);  // the beats stand out
    }
    for (int i = 0; i < CELLS_SHOWN; i++) {
      const int cell = halfShown * CELLS_SHOWN + i;
      const bool strikes = p.at(l, cell) == 'x', carriesOn = !i && p.at(l, cell) == '-';  // from the other half
      if (!strikes && !carriesOn) continue;
      const int last = min(p.noteEnd(l, cell), halfShown * CELLS_SHOWN + CELLS_SHOWN - 1);
      const Rect r = cellRect(l, i);
      const int w = (last - cell) * CELL_W + r.w;
      frame.fillSmoothRoundRect(r.x, r.y, w, r.h, 4, VOLT);
      if (strikes) line(r.x + 7, r.y + 8, r.x + 7, r.y + r.h - 9, 2.4f, INK);
      else frame.fillRect(r.x - 1, r.y, 6, r.h, VOLT);
    }
  }
}

static void drawGenerate() {
  const Sequence& q = songs[IDEA];
  drawMenuIcon();
  drawPlayStop(80, true);
  text("tap to keep", 155, 14, small, MUTED);
  text(confirming == &REPLACE ? std::string("replace ") + char('A' + slot) + "?" : "use this", 266, 14, small, confirming == &REPLACE ? VOLT : PAPER);
  for (int i = 0; i < ideaCount; i++) {
    const Rect r = ideaRect(i, ideaCount);
    const Step& st = q.steps[i];
    const bool kept = keeping >> i & 1, on = seqClock.running && playing == IDEA && seqClock.step == i;
    const uint32_t ink = on || kept ? INK : PAPER;
    frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, on ? VOLT : kept ? KEY_LIGHT : CAP);
    if (kept) dot(r.x + r.w - 9, r.y + 9, 3, on ? INK : VOLT);
    if (st.kind == HOLD) { line(r.x + 10, midY(r), r.x + r.w - 11, midY(r), 2, ink); continue; }
    const Chord c = chordOf(q.key, st);
    const std::string root = rootName(c, q.key), suffix = suffixOf(c, q.key);
    if (ideaCount > 4) {
      const lgfx::VLWfont& font = textWidth(root + suffix, medium) < r.w - 10 ? medium : small;
      text(root + suffix, midX(r), midY(r), font, ink);
    } else {
      text(root, midX(r), midY(r) - 14, large, ink);
      text(suffix, midX(r), midY(r) + 18, textWidth(suffix, medium) < r.w - 8 ? medium : small, ink);
    }
  }
  for (int i = 0; i < STYLE_COUNT; i++) cap(styleRect(i), STYLE_NAMES[i], style == i);
  keycap(NEW_BUTTON, KEY_LIGHT, false);
  text("new chords", midX(NEW_BUTTON), midY(NEW_BUTTON) - 2, medium, INK);
  frame.fillSmoothRoundRect(COUNT_BUTTON.x, COUNT_BUTTON.y, COUNT_BUTTON.w, COUNT_BUTTON.h, 6, CAP);
  text(std::to_string(ideaCount), midX(COUNT_BUTTON), COUNT_BUTTON.y + 21, medium, PAPER);
  text("steps", midX(COUNT_BUTTON), COUNT_BUTTON.y + 42, small, MUTED);
}

static void drawFiles() {
  drawMenuIcon();
  static const char* ACTIONS[] = {"load", "save", "del"};
  for (int i = 0; i < 3; i++) barText(1 + i, 7, ACTIONS[i], fileAction == i ? VOLT : PAPER);
  barText(4, 7, store == CARD ? "card" : "board");
  for (int i = 5; i < 7; i++) {
    const int x = midX(barRect(i, 7)), d = i == 5 ? -4 : 4;
    line(x + d, 14, x - d, 8, 1.8f, PAPER);
    line(x + d, 14, x - d, 20, 1.8f, PAPER);
  }
  if (!storeOk) {
    text(store == CARD ? "No SD card" : "Storage not working", 160, 118, medium, PAPER);
    if (store == CARD) text("Put one in (FAT32), then tap card twice", 160, 144, small, MUTED);
    return;
  }
  for (int i = 0; i < FILES_PER_PAGE; i++) {
    const Rect r = fileRect(i);
    const Sequence& q = listing[i];
    const bool used = q.length(), sure = confirming == &q;
    if (used) frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, sure ? VOLT : CAP);
    else if (fileAction == SAVE) frame.drawRoundRect(r.x, r.y, r.w, r.h, 6, RULE);
    const uint32_t c = sure ? INK : used ? PAPER : RULE;
    text(std::to_string(page * FILES_PER_PAGE + i + 1), r.x + 8, r.y + 13, small, sure ? INK : MUTED, LEFT);
    if (sure) { text(fileAction == DELETE_ ? "delete?" : "replace?", midX(r), r.y + 34, small, c); continue; }
    int from = 0;
    for (int row = 0; row < 2; row++) text(chordList(q, from, r.w - 12), r.x + 8, r.y + 28 + row * 16, small, c, LEFT);
  }
  if (choosingMidi()) {
    const std::string played = way == CHORD ? "midi as played" : way >= PLAIN ? "midi with pattern" : "midi with " + wayName(way);
    for (int i = 0; i < 2; i++) {
      const Rect r = midiRect(i);
      const bool on = midiAsPlayed == i;
      frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, on ? PAPER : CAP);
      text(i ? played : "midi as chords", midX(r), midY(r), small, on ? INK : PAPER);
    }
  } else {
    text("page " + std::to_string(page + 1) + " of " + std::to_string(libraryPlaces(store) / FILES_PER_PAGE), 160, 222, small, MUTED);
  }
}

static void drawKeyPicker() {
  drawBack();
  text(keyName(key()), 290, 14, small, PAPER);
  cap(qualityRect(0), "major", !key().minor);
  cap(qualityRect(1), "minor", key().minor);
  for (int i = 0; i < 7; i++) {
    Rect r = pianoRect(i);
    keycap(r, KEY_LIGHT, key().tonic == WHITE_KEYS[i]);
    text(noteName(WHITE_KEYS[i], key()), midX(r), r.y + 74, medium, INK);
    if (!hasBlackAfter(i)) continue;
    r = blackRect(i);
    const bool on = key().tonic == WHITE_KEYS[i] + 1;
    keycap(r, CAP, on);
    text(noteName(WHITE_KEYS[i] + 1, key()), midX(r), midY(r), medium, on ? INK : PAPER);
  }
}

static void drawSetup() {
  drawBack();
  barText(3, 4, confirming == &CLEAR ? "sure?" : std::string("clear ") + char('A' + slot),
          confirming == &CLEAR ? VOLT : song().length() ? PAPER : RULE);
  for (int i = 0; i < 2; i++) drawStepper(tempoRect(i), i);
  text(std::string("beat: ") + BEAT_LIST[song().beat].name, 160, 14, small, PAPER);
  text("beats a step", 6, midY(beatsRect(0)), small, PAPER, LEFT);
  cap(CHAIN_BUTTON, "chain", chain);
  for (int i = 0; i < 4; i++) {
    cap(beatsRect(i), BEATS_NAMES[i], song().eighths == STEP_EIGHTHS[i]);
    cap(slotRect(i), std::string(1, 'A' + i), slot == i);
    if (songs[i].length()) dot(midX(slotRect(i)), slotRect(i).y + 38, 2, slot == i ? INK : MUTED);
  }
}

static void drawAbout() {
  drawBack();
  picture(LOGO_SMALL, 10, 62);
  text("Made by", 164, 64, medium, PAPER, LEFT);
  text("FintonLabs", 164, 88, medium, PAPER, LEFT);
  text("fintonlabs.com", 164, 112, small, MUTED, LEFT);
  text("version 0.9", 164, 130, small, MUTED, LEFT);
  cap(SETTINGS_BUTTON, "settings", false);
}

static void drawSettings() {
  drawBack();
  text("settings", 160, 14, small, PAPER);
  const bool on[6] = {midiEnabled(), midiTempoMode() != TEMPO_OFF, midiBassSplit(), bluetooth, tiltOn, motion};
  const std::string names[6] = {midiEnabled() ? "midi out on" : "midi out off", TEMPO_NAMES[midiTempoMode()],
                                midiBassSplit() ? "bass on ch 2" : "bass on ch 1", bluetooth ? "bluetooth on" : "bluetooth off",
                                tiltOn ? "tilt on" : "tilt off", motion ? "motion on" : "motion off"};
  std::string notes[6] = {"usb and bluetooth", "clock and start/stop", "chords stay on ch 1",
                          bluetooth ? (bleMidiConnected() ? "connected" : "waiting") : "midi, no cable", "tilt to close the filter",
                          "animation"};
  if (midiTempoMode() == TEMPO_FOLLOW) notes[1] = extPresent() ? std::to_string(lroundf(2500000.f / max(extPeriod, uint32_t(1)))) + " bpm coming in" : "nothing coming in";
  for (int i = 0; i < 6; i++) {
    const Rect r = settingRect(i);
    frame.fillSmoothRoundRect(r.x, r.y, r.w, r.h, 6, on[i] ? VOLT : CAP);
    text(names[i], midX(r), r.y + 25, medium, on[i] ? INK : PAPER);
    text(notes[i], midX(r), r.y + 49, small, on[i] ? INK : MUTED);
  }
}

// A face with hands, and the time in figures beside it, with buttons to set it
static void drawClock() {
  drawBack();
  Clock c;
  const bool set = clockRead(c);
  if (!set) c = {2026, 1, 1, 0, 0, 0};
  const int cx = 88, cy = 134, r = 82;
  for (int i = 0; i < 60; i++) {
    const float a = i * TWO_PI / 60;
    dot(cx + sinf(a) * r, cy - cosf(a) * r, i % 5 ? 1 : 2.6f, i % 15 ? RULE : PAPER);
  }
  const float m = (c.minute + c.second / 60.f) * TWO_PI / 60, h = (c.hour % 12 + c.minute / 60.f) * TWO_PI / 12;
  line(cx, cy, cx + sinf(h) * r * .5f, cy - cosf(h) * r * .5f, 5, PAPER);
  line(cx, cy, cx + sinf(m) * r * .8f, cy - cosf(m) * r * .8f, 3, PAPER);
  const float s = c.second * TWO_PI / 60;
  dot(cx + sinf(s) * (r - 9), cy - cosf(s) * (r - 9), 3.5f, VOLT);
  dot(cx, cy, 4, VOLT);
  char t[16];
  snprintf(t, sizeof t, "%d:%02d", c.hour, c.minute);
  text(set ? t : "--:--", 250, 62, large, PAPER);
  static const char* MONTHS[] = {"jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"};
  snprintf(t, sizeof t, "%d %s %d", c.day, MONTHS[constrain(c.month, 1, 12) - 1], c.year);
  text(set ? t : "not set", 250, 94, small, MUTED);
  const int pc = batteryPercent();
  char b[32];
  snprintf(b, sizeof b, "battery %d%%  %.2fv", max(pc, 0), batteryVolts());
  text(b, 250, 116, small, pc >= 0 && pc < 15 ? AMBER : MUTED);
  static const char* SET[] = {"h -", "h +", "m -", "m +"};
  for (int i = 0; i < 4; i++) {
    const Rect k = setTimeRect(i);
    keycap(k, KEY_LIGHT, false);
    text(SET[i], midX(k), midY(k) - 2, medium, INK);
  }
}

static void drawAll() {
  frame.fillScreen(BLACK_);
  switch (screen) {
    case PLAY: drawPlayBar(); break;
    case SEQ: drawSeqBar(); break;
    case SEQ_SETUP: drawSetup(); break;
    case MENU: drawMenu(); break;
    case SOUNDS: drawSounds(); break;
    case SONGS: drawSongs(); break;
    case GENERATE: drawGenerate(); break;
    case BEAT: drawBeats(); break;
    case PATTERNS: drawPatterns(); break;
    case PATTERN_EDIT: drawPatternEdit(); break;
    case FILES: drawFiles(); break;
    case KEY_PICKER: drawKeyPicker(); break;
    case ABOUT: drawAbout(); break;
    case SETTINGS: drawSettings(); break;
    case CLOCK: drawClock(); break;
    case STAGE: break;  // all of it is the view
  }
  if (screen == PLAY || screen == SEQ) { if (pads) drawPads(); else drawKeys(); }
  drawView();
}

bool uiBegin() {
  prefs.begin("chords");
  pads = prefs.getBool("pads", true);
  for (int i = 0; i < MINE_COUNT; i++) {
    const String name = String("mine") + i;
    if (prefs.isKey(name.c_str())) fromText(prefs.getString(name.c_str()).c_str(), mine[i]);
  }
  way = prefs.getUChar("mode", CHORD);
  const int madeThen = prefs.isKey("ways") ? prefs.getUChar("ways") : 5;  // yours come after the ready-made ones,
  if (way >= PLAIN + madeThen) way += PATTERNS_MADE - madeThen;            // so they move when more are added
  if (madeThen != PATTERNS_MADE) { prefs.putUChar("mode", way); prefs.putUChar("ways", PATTERNS_MADE); }  // both, or it moves twice
  way %= WAYS;
  sound = Sound(prefs.getUChar("sound", WARM) % SOUND_COUNT);
  motion = prefs.getBool("motion", true);
  midiSetEnabled(prefs.getBool("midiOut", true));
  midiSetBassSplit(prefs.getBool("bassSplit", false));
  midiSetTempoMode(TempoMode(prefs.getUChar("tempoMode", TEMPO_SEND)));
  bluetooth = prefs.getBool("ble", false);
  if (bluetooth) bleMidiEnable(true);
  setTilt(prefs.getBool("tilt", false));
  chain = prefs.getBool("chain", false);
  volume = constrain(int(prefs.getUChar("volume", VOLUME_DEFAULT)), 0, VOLUME_MAX);
  synthSetVolume(volume);
  fx = Fx(prefs.getUChar("fx", DRY) % FX_COUNT);
  synthSetFx(fx);
  if (prefs.isKey("padset")) {
    Sequence held;
    if (parseSteps(prefs.getString("padset").c_str(), held)) for (int i = 0; i < 7; i++) padSet[i] = held.steps[i];
  }
  midiAsPlayed = prefs.getBool("midiPlayed", false);
  slot = prefs.getUChar("slot", 0) % SLOTS;
  for (int i = 0; i < SLOTS; i++) {
    const String name = String("song") + i;
    if (prefs.isKey(name.c_str())) fromText(prefs.getString(name.c_str()).c_str(), songs[i]);
    else songs[i].key = {uint8_t(prefs.getUChar("tonic", 0) % 12), prefs.getBool("minor", false)};  // as set in version 0.1
  }
  playing = slot;
  chooseWay(way);
  synthSetSound(sound);
  useTempo();
  if (!screenBegin()) return false;
  frame.fillScreen(BLACK_);
  picture(LOGO, (SCREEN_W - LOGO.w) / 2, (SCREEN_H - LOGO.h) / 2);
  screenPush();
  splashUntil = millis() + 1800;
  return true;
}

// Drawing blocks this core, so only start when the next note is far enough off
static bool roomFor(int32_t us) {
  if (extRunning && !extSixteenths) return false;  // started from outside: the downbeat is the next clock tick
  uint32_t next = seqClock.next;
  if (extRunning && extPeriod && int32_t(extSixteenthAt + extPeriod * 6 - next) < 0) next = extSixteenthAt + extPeriod * 6;
  return (!seqClock.running || int32_t(next - micros()) > us) && playerQuietFor() > uint32_t(us);
}

void uiDraw() {
  static uint32_t lastFrame = 0;
  const uint32_t began = micros();
  if (splashUntil) {
    if (int32_t(millis() - splashUntil) < 0) return;
    splashUntil = 0;
  }
  if (dirty) {
    if (!roomFor(50000)) return;
    dirty = false;
    drawAll();
    screenPush();
    drawUs = max(drawUs, micros() - began);
  } else if (millis() - lastFrame >= 30 && viewMoving() && roomFor(screen == STAGE ? 42000 : 15000)) {
    const Rect v = viewRect();
    frame.setClipRect(v.x, v.y, v.w, v.h);
    if (screen != STAGE) frame.fillRect(v.x, v.y, v.w, v.h, BLACK_);  // the stage lays its own backdrop
    drawView();
    frame.clearClipRect();
    screenPush(v);
    frames++;
    frameUs = max(frameUs, micros() - began);
  } else {
    return;
  }
  lastFrame = millis();
}

void uiScreenshot() {
  const uint8_t* p = (const uint8_t*)frame.getBuffer();
  Serial.printf("SHOT %d\n", SCREEN_W * SCREEN_H * 2);
  for (int i = 0; i < SCREEN_W * SCREEN_H * 2; i += 512) { Serial.write(p + i, 512); Serial.flush(); }
}
