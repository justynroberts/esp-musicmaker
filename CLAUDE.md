# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Firmware for a pocket chord machine (inspired by the Telepathic Instruments Orchid) on a **Waveshare
ESP32-S3-Touch-LCD-2.8 V2**. The directory name is historical: it began as an attempt to hack a TF26Pro desk clock.

## Commands

```bash
pio run                                   # build (env: board)
pio run -t upload                         # flash over USB-C
pio test -e native                        # chord and sequence tests, on the Mac, no board needed
pio test -e native -f test_seq            # one test suite
```

The "No such option: --ng" message from esp-idf-size during a build is harmless.

`tools/console.py PORT step...` (needs `pyserial`) drives the firmware's debug console. It can fake multitouch and take
screenshots, so UI changes can be checked without anyone touching the board:

```bash
python tools/console.py /dev/cu.usbmodem7C0C5F4900901 reset "t 1 25 190 2 120 60" shot:/tmp/a.png "t" stats
```

`t id x y [id x y ...]` is the complete set of fingers down; `t` alone lifts them all. Screenshots come from the sprite in
memory, so they cannot reveal panel faults such as swapped colours or wrong rotation. Taking one blocks the loop for a
fraction of a second, so ignore the "worst late" figure from `stats` after a `shot`. If someone is using the board, its
real touches mix with the fake ones (the log shows real ones as `fingers`). `scope` prints what the stage's oscilloscope shows. `card` dumps the files on the SD card, once the
files screen has been opened.

Flashing restarts the board, and edits made while something plays are only saved once it stops. Run `stats` first and flash
when it says `stopped` and `saved`. The user's songs live in NVS: to test things that overwrite them, read 0x5000 bytes at
0x9000 with esptool beforehand and write them back after.

`src/fonts.h` and `src/logo.h` are generated: run `tools/makefonts.py` (needs `freetype-py`) or `tools/makelogo.py` (needs
`pillow`) from the project root.

Restore the factory firmware (the backup is gitignored, and is the only copy):

```bash
esptool --port /dev/cu.usbmodem1101 write-flash 0x0 backup/factory-16mb.bin
```

## Architecture

Input flows one way: `touch` -> `ui` -> `harmony` -> `player` -> `synth`. `screen` (panel, fonts, palette, antialiased
shapes) and `chordview` (the animated ring) only draw.

- **The stage** (tap the chord display on the play screen; any touch goes back) is the ring full screen, drawn every frame. A
  frame costs about 22 ms to draw plus 16 ms to push the whole screen, so `roomFor` asks 42 ms for it. What doesn't move (ring,
  note names, corners) is kept in a second PSRAM sprite and copied in; it is redrawn only when its text or notes change.
  The oscilloscope reads `synthScope`, taken before the volume so it shows even when turned down.
- `line`, `dot` and `ring` take an opacity, and only visit pixels near the shape: a long diagonal costs its length, not its box.

- `harmony`, `seq`, `midifile`, `generate`, `pattern`, `beats.h` and `presets.h` are pure C++ with no Arduino headers, because the native tests compile them. Keep it so.
- **Voicing is a floor, not an inversion number.** A chord is the lowest run of its tones at or above `floorNote`. The floor
  persists between chords, which is what makes changes voice-lead smoothly; sliding a finger on a key moves the floor.
- `player` owns note on/off state. `playerSet(v, false)` only touches notes that changed, so revoicing a held chord does
  not re-attack the common tones. USB MIDI output belongs here, beside the synth calls.
- `synth` renders on core 0 in its own task. Everything else runs in `loop()` on core 1 and only posts events to its queue.
- **A `Sequence` is a whole song**: steps plus key, tempo, step length and beat. `songs[0..3]` are A to D, `songs[4]` is the
  preset being previewed and `songs[5]` the generated idea. The app's current key *is* the current song's key. Steps store scale degrees, so changing key
  transposes. Saved files, settings and presets all use the one text notation described in `seq.h`.
- **One clock ticks in sixteenths** for both chords and drums; a step is `eighths * 2` of them. Drums restart with the loop, so
  the pattern position is always `step * subs + sub`, and `midifile` counts the same way. With `drumsOnly` the clock runs a beat
  without touching the chords: use `songRunning()`, not `seqClock.running`, to ask whether a song is playing.
- `generate` picks each chord by what tends to follow the one before and lead to the one after, so kept chords are fitted around.
- **Patterns** (`PATTERNED` mode) are six lanes of sixteenths. `Pattern::notes` is the only place that says what sounds when;
  `player` and `midifile` both use it. `playerClock` keeps them to the song's or beat's bars; with neither running, the player
  counts for itself from the moment the chord is pressed. `playerSet` only flags the new chord and `playerTick` acts on it, so
  that the clock has moved on first. The way of playing (`way` in `ui`) is a setting of the board, not part of a song.
- **Patterns and beats are indexes**: a song stores its beat as an index into `BEAT_LIST`, and the saved way as an index
  into plain ways, then `PATTERN_LIST`, then your own. Add new ones at the end of their list. The `ways` pref records how
  many ready-made patterns there were, so your own move along when more are added. Both screens show a page at a time
  (12 ways, 8 beats); the middle of the bar turns the page.
- MIDI files hold plain chords unless the user picks "as played" (strum, arpeggio or pattern) when saving to a card.
- `uiTick` runs the sequence clock and must come before `playerTick`, so a new step restarts the arpeggio.
- **Borrowed chords**: a `Step` has a `shift` (-1/+1) that moves its root off the scale (`b7`, `#4` in the notation), and
  `Chord::spell` makes such roots read Bb rather than A#. Use `chordOf(key, step)`, not `buildChord`, for anything from a step.
- **Custom pads** (`padSet` in `ui`, saved as `padset`) are steps too, so they move with the key. Holding the display and
  tapping a pad stores `lastStep` there; tapping again flattens, sharpens, then restores. Holding the display and tapping the
  type pad resets them all.
- **Following clock in** (`followClock` in `ui`): each sixth tick from outside places the next sixteenth by setting
  `seqClock.next`; the clock's own timing is only a fallback 1.5 sixteenths on, with `fired`/`extSixteenths` stopping a
  double step. `roomFor` uses the predicted tick, and draws nothing between an outside Start and its first tick.
- **Chain** moves `slot` to the next song with chords each time the loop comes round, unless you picked another song.
- `synth` effects run after the mix: a small Schroeder reverb, a dotted-eighth echo in PSRAM, the tilt filter and volume.
  The echo buffer is cleared a slice per block: one `memset` of it takes 6 ms, twice the block.
- `sensors`: battery on GPIO 8 through a 200k/100k divider (x3), QMI8658 at 0x6B and PCF85063 at 0x51 on `Wire1` (GPIO
  11/10). `time YYYY MM DD hh mm ss` on the console sets the clock chip; `sensors` prints all three.
- **Timing depends on drawing staying out of the way.** A full redraw blocks the loop for about 35-45 ms and an animation
  frame about 10 ms, so `uiDraw` waits unless the next step or note is far enough off (`roomFor`).
- **Never write flash while sound is playing**: it stalls the audio. Settings go through `changed()`, which defers the write
  until everything is quiet; opening the files screen stops the sequence.
- `ui` redraws a full-screen PSRAM sprite whenever `dirty` is set. Chord buttons latch on a short tap, unless a chord was
  sounding while they were held, in which case they were momentary.

## USB

The firmware runs TinyUSB (`ARDUINO_USB_MODE=0`), so one cable carries a serial port and a MIDI device, both named
**FintonLabs Chords**. The serial port is `/dev/cu.usbmodem7C0C5F4900901` (named after the chip's serial number); in the ROM
bootloader the chip's own USB serial appears instead, as `/dev/cu.usbmodem1101`. The console's `reboot` restarts the
board, and `console.py`'s `reset` uses it.

- `midiout` sends live MIDI: chords from `player`'s `start`/`stop` on channel 1 (bass on 2 if split), drums from
  `hitDrums` on channel 10 as General MIDI notes, each ended 40 ms later by `midiTick`, tilt as CC 1 (127 level, falling as the filter closes, like the internal sound), and MIDI clock (24 a
  beat, always running at the current song's tempo) with Start and Stop as songs play, unless set to follow or off. It
  reads clock in too. Its switches are on menu > about > settings.
- `blemidi` is the standard BLE MIDI service through Arduino's BLE library (NimBLE on core 0, beside the audio). Packets go
  through `ble_gatts_notify_custom` directly, only once the other side has subscribed, and a batch is kept until one is
  accepted: Arduino's `notify()` drops what the stack has no room for without saying so, which lost most messages.
  Bluetooth takes 68 KB of heap and, while connected, pushes the worst audio block to about 2.4 ms of 2.9.
- **USB must never be written from two tasks at once**: it hangs the board's USB for good (no ports, no reboot), which
  took three BOOT-button recoveries to learn. The clock runs from an `esp_timer` so redraws cannot delay it, so all MIDI goes
  through one sender task that writes only while holding `usbLock`. `loop()` holds `usbLock` for everything except
  `uiDraw()`. Anything new that uses `Serial` must run inside that window, never from another task or the draw.
- **Flashing:** `pio run -t upload` cannot reset this firmware into the bootloader. Open the app port at 1200 baud to
  get there, then flash the bootloader port:
  ```bash
  python -c "import serial,time; s=serial.Serial('/dev/cu.usbmodem7C0C5F4900901',1200); time.sleep(.3); s.close()"
  pio run -t upload --upload-port /dev/cu.usbmodem1101
  ```
  If the board then stays in the bootloader, `esptool --port /dev/cu.usbmodem1101 --after watchdog-reset chip-id` starts
  the app. After a flash macOS can be left with the board half enumerated (no ports, device `!registered`): replug it. If
  the firmware hangs USB, hold BOOT while plugging in.

## Hardware notes

- Pins are in `src/board.h`. Touch is on its own I2C bus (GPIO 1/3); the RTC and motion sensor are on GPIO 10/11.
- V2 boards use a CST3530 touch chip at 0x58 (V1 has a CST328). It takes 32-bit commands, reports up to five fingers, and is
  read on its interrupt rather than polled. Waveshare's older demo zip only covers the V1 chip.
- The panel needs `invert = true` and `rgb_order = false` (blue first) in LovyanGFX.
- GPIO 7 must be held high to stay on when running from a battery.
- The SD slot is on its own SPI bus. `Card Failed` in the log just means there is no card. The first visit to the files
  screen on a blank board formats its storage, which takes about 14 s.
- The chip has Bluetooth LE only, so no Bluetooth speakers. GPIO 15 and 18 are the documented spare pins.
