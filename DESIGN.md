<!-- MIT License - Copyright (c) fintonlabs.com -->
# Design

A pocket chord machine on a 2.8" 320x240 touchscreen, after the Telepathic Instruments Orchid. The look was asked for as
"think teenage engineering": hardware-like keys, line graphics on black, and a little movement that means something.

**Palette** (`src/screen.h`). Black ground, warm off-white keycaps, charcoal controls. Volt `#b8f706` means sounding or
switched on. Amber `#ff8a1c` means an extension (6, m7, M7, 9), both on its button and on its note in the display. Both come
from the FintonLabs logo: the goggles and the eyes.

**Typeface.** Saira Semi Condensed (SIL OFL, in `assets/`), squared and narrow, at three sizes. It is fully hinted, so stems
land on whole pixels and stay sharp. Interface words are lower case; chord
names keep their case, because M7 and m7 differ.

**The recognisable idea: the chord as a shape.** Its notes are joined up on a ring of twelve. Each kind of chord has its own
outline, changing chord morphs one into the next, and the sides vibrate like strings when notes are struck. On the stage
the shape fills the screen and glows, each struck note sends out a ripple, a change leaves a brief trail, the ring swells on
each beat, and the sound itself runs along the bottom as an oscilloscope. All of it stops with motion off.

**Keys are shaded by mood.** Major is pale, minor grey, diminished dark, so the key's pattern shows at a glance.

**Layouts.** *Pads*: seven 77x75 px pads, and an eighth that swaps them for the chord types (tap to switch, or hold).
*Keys*: tall keys with round chord-type buttons beside them, for playing with two hands. The sequencer works in both.

**Beats are drawn as their patterns**, a row of sixteenths for each drum, so they can be told apart before they're heard.
**Chord patterns are drawn as a piano roll**, both on their tiles and in the editor: a bar for each note, as long as it lasts.
**Generated chords** are tiles to tap: pale means kept, and the rest change with "new chords".

**Motion.** The ring, the column being played in a beat, the progress line on the playing step, and the tempo pendulum, which only swings while something plays
or just after a change. Menu > about > settings > motion turns it all off.

**Your own pads** carry an amber dot. Holding the display turns it into the instruction ("tap a pad to put D on it"), so
the gesture explains itself while it is being made.

**Settings** are six big toggles, each with a line saying what it does or what it is doing ("connected", "120 bpm
coming in"). **The clock** is a face of sixty dots with two hands and a volt second dot, beside the time in figures; menu's
bar carries the time and battery, and opens it.

**House identity.** The logo shows at start-up (a touch skips it), and on menu > about with "Made by FintonLabs". The dog is the
about tile.

**How it differs from its neighbours.** Finder was lilac on neutral black; bluetooth-hat was neutral with no accent.
