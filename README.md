# FM1-xchord

A chord and scale MIDI controller for the M-VAVE FM-1: every key plays a chord (or, in NOTES mode, a note)
over USB-MIDI and Bluetooth LE MIDI to whatever synth listens. Since 0.4 it has a 16-step sequencer and a small
preview sound of its own (OFF by default). It comes two ways, built from one shared core:

- **standalone firmware** (`xchord-0.4.4.fwsc`): the whole FM-1 firmware, with its own USB-MIDI and Optimist's
  Bluetooth LE MIDI (peripheral by default, central selectable);
- **fm1-dock add-on** (`xchord.dock`): a module for [fm1-dock](https://github.com/joakimeriksson/fm1-dock) 1.0.1 or
  later, which sends its MIDI to USB and to the dock's Bluetooth.

Both are on the [Releases](../../releases) page. Manual: https://xrcstrecords.github.io/fm1-xchord/ (source in
`docs/`). **Try it in the browser**: https://xrcstrecords.github.io/fm1-xchord/try.html (the real firmware in
[fm1-emu](https://github.com/joakimeriksson/fm1-emu)).

Licence GPL-3.0-only (`LICENSE`): it reuses GPL code (see "Origins").

## Install

- **Standalone**: the web installer at https://xrcstrecords.github.io/fm1-xchord/install.html (Chrome or Edge,
  USB data cable), or with the FM-1 on USB `uv run --with mido --with python-rtmidi tools/fm1_install.py
  xchord-0.4.4.fwsc`. Saves are written only on FM-1 units with the original flash chip (JEDEC 85 60 14);
  tested on a real FM-1 and in the FM-1 emulator. The way back to the stock firmware is M-VAVE's own updater.
- **fm1-dock add-on**: install fm1-dock from [its page](https://joakimeriksson.github.io/fm1-dock/), then drop
  `xchord.dock` on that page's console ("Choose .dock…"), or run `tools/dock.py deploy xchord.dock` from the
  fm1-dock repository. Hold HOME on the FM-1 and pick XCHORD.

## Playing

The FM-1 has 27 keys, F3 to G5 (`firmware/hal/fm1_input.h`: note keys 0..26): 16 white, 11 black. ARP steps
through three modes: **scale → white-key → notes → scale**. The keys play on every page.

The screen shows the chord's name with its scale degree, the roman numeral cased by the chord's quality: in D
minor `Dm7 (i)`, `Gm (iv)`, `Edim (ii°)`, `F (III)`; augmented `Caug (III+)`; the blues' b5 `D#dim (bv°)`.

### Scale mode (default)

The keys in the chosen scale light up (at the LIGHT level, below; the root bright); keys outside it stay dark
and send nothing. Each lit key plays the diatonic chord built on its own pitch. Every key keeps its own chord
settings:

- **complexity**: triad, 6, 7, 9, 11, add11;
- **inversion**: root, 1st, 2nd, 3rd (the chord tone in the bass; a triad stops at the 2nd);
- **octave**: -3 .. +3 (0.4.2; -2 .. +2 before);
- **sus**: none, sus2, sus4.

They are edited on the EDIT page (SEL, below).

### White-key mode

The white keys play the scale's diatonic chords in order from the lowest key, whatever the scale:
**F3 = I**, G3 = ii, A3 = iii, B3 = IV, C4 = V, D4 = vi, E4 = vii°, **F4 = I** an octave up, ... E5 = vii°,
**F5 = I** two octaves up, G5 = ii (C major's names; the case follows the scale). F3's chord sounds where 0.1's
C4 = I did: the tonic in C4 .. F4 for the roots C .. F, F#3 .. B3 for F# .. B (C major: F3 plays C4 E4 G4).
With A minor chosen, F3 plays Am, G3 Bdim, and so on. The I keys (F3, F4, F5) light brighter. The black keys
are modifiers and never sound:

| black key | modifier | | black key | modifier |
| --- | --- | --- | --- | --- |
| F#3 | triad (again: the 6) | | F#4 | 1st inversion |
| G#3 | 7 | | G#4 | 2nd inversion |
| A#3 | 9 | | A#4 | 3rd inversion |
| C#4 | 11 | | C#5 | octave down |
| D#4 | add11 | | D#5 | octave up |
| | | | F#5 | clear all the key's modifiers |

The inversions are direct: F#4 sets the 1st, G#4 the 2nd, A#4 the 3rd; the one the key already has, pressed
again, puts it back in root position. Sus is not on a black key: set it in EDIT (K4).

Modifiers stick to the white key ("lockable"):

- hold a white key and press modifiers: the result is stored on that key at once (a sounding chord takes
  the new shape). Example: hold F3, press C#5 (octave down) and A#3 (9): F3 is now **Cmaj9, octave -1**, every
  time, until changed;
- press modifiers first, then a white key: the same (they were armed: they light up, the screen says
  `NEXT: 9 OCT-1`), stored on the first white key pressed after them. An inversion tapped twice arms root
  position (`NEXT: ROOT`); an armed inversion the key already has puts it in root position;
- F#5 alone with something armed disarms it; alone otherwise it arms "clear" for the next white key; with a
  white key held it clears that key.

The modifier keys also show, dimly, the settings of the last white key played.

### Notes mode

As scale mode, but every lit key sends its own note alone: no chords, no per-key settings, no modifiers (a
black key in the scale plays its note). Only the global octave (OCT- / OCT+) applies. The screen shows the
note and its degree: `F (3)`, the blues' `D# (b5)`.

Since 0.3, two or more keys pressed together show the chord they make instead, named in the current scale
and root, with its degree as in the chord modes (MIDI out is unchanged: every key still sends only its own
note). In D minor: D F A = `Dm (i)`, F A C E = `Fmaj7 (III)`, A C E with C lowest = `Am/C (v)`, D A =
`D5 (i)`.

- The lowest note is the bass; a chord over another bass note is a slash chord (`Am/C`, `D5/A`). Notes
  doubled in octaves count once; one note in octaves shows as a single note (`D (1)`).
- Chords known: major, `m`, `dim`, `aug`, `sus2`, `sus4`, `5`, `(b5)`; `7`, `maj7`, `m7`, `m7b5`, `dim7`,
  `mMaj7`, `7sus4`, `6`, `m6`, `add9`, `madd9`, `add11`, `madd11`, `7#5`, `maj7#5`, `7b5`; `9`, `maj9`, `m9`,
  `9sus4`, `7b9`, `7#9`, `6add9`, `11`, `m11`, `maj11`; and `7`, `maj7`, `m7`, `9`, `maj9`, `m9` without
  their fifth.
- When the same notes name two chords, the one whose root is the bass wins (C E G A with C lowest = `C6`,
  with A lowest = `Am7`); with neither root in the bass, the first in the list above (`Am7/E`, `Gsus4/D`).
  Symmetric chords (aug, dim7) take the bass as the root.
- The degree is the root's in the scale, its case from the chord's own third (upper major, lower minor; no
  third: the scale's triad there), `°` for a minor third with a flat fifth, `+` for a major third with a
  sharp fifth. A root outside the scale gets an accidental: sharp of the degree below when that degree is
  lower than in the major scale (D minor's `B (#VI)`, `C#dim7 (#vii°)`), otherwise flat of the degree above
  (C major's `A# (bVII)`, `D# (bIII)`, `C# (bII)`). Note names stay sharps, as everywhere on the screen.
- A set no chord matches (a cluster, a second, a third, a tritone) shows its note names from the bass up:
  `D F`, `C C# D`, no degree.
- The chord stays on the screen after the keys are let go, until the next key is pressed; a single key
  shows the single-note display again.

### Pages

| page | how | K1 .. K4 | screen |
| --- | --- | --- | --- |
| PERFORMANCE | HOME (a tap; the start page) | send the CC bank's 4 CCs on the channel | the bank and its 4 CC numbers and values |
| PERFORMANCE bank B | HOME again there (again: bank A) | bank B's CCs | HOME lit |
| EDIT | SEL (a press; SEL again: back to PERFORMANCE) | the selected key's complexity, inversion, octave, sus | `EDIT D4`, the key's chord, its settings |
| CC EDIT | ENV: bank A; ENV again: bank B; again A | the CC number each knob sends (0..127); nothing is sent | `CC EDIT  BANK A`, the 4 numbers big |
| SETUP | FX | MIDI channel; LIGHT 1..4; STRUM 0..60 ms (left of 0: downwards); SCREEN HIGH / SOFT | |
| VELOCITY | FX again | KEYS / FIXED / RANDOM; the fixed velocity; random's min; max | |
| SOUND | FX again | SOUND OFF / EPIANO / DUBSTAB / PAD; SYNC INT / EXT; BPM 40..240; SEQ CC (the steps' CC number, default 1) | |
| SEQ SETUP | FX again (0.4.2) | K1 AUDITION ON / OFF (a held step's K1 sounds the new chord; default ON) | |
| BLUETOOTH | FX again (standalone) | K1 off / peripheral / central | the radio's state |
| SEQUENCER | SEQ (again: back to PERFORMANCE) | with a step held: its chord or note, length, velocity, CC value | the 16 steps as columns (below) |

FX from the last setup page, or HOME, returns to PERFORMANCE (0.3 had these pages on SEQ). In EDIT a key pressed is selected and sounds while
held (so you hear the chord you edit); keys outside the scale and black modifier keys are not selected (the
modifiers keep working on every page). The CC banks' defaults: A = CC 1, 74, 71, 11 (mod wheel, cutoff,
resonance, expression), B = CC 7, 10, 91, 93 (volume, pan, reverb, chorus). In the dock, HOME held 1.5 s
still opens the dock's module list (a tap is HOME; a hold toggles nothing).

### Buttons and knobs

| control | does |
| --- | --- |
| SELECT | the preset slot 1..16 (below) |
| ALGORITHM | the root (C .. B) |
| PRESETS | the scale (16, below) |
| ARP | scale / white-key / notes mode |
| LFO | HOLD (0.3: PLAY): chords keep sounding after the keys are let go, until the next chord played alone (keys pressed together add up); LFO lit while on |
| PLAY | the sequencer: INT start / stop (lit while it runs); EXT arm / disarm (dim while armed and waiting, lit while it runs) |
| REC | all notes off (the sequencer keeps running) |
| EDIT / GLO | MIDI channel down / up (1..16, no wrap); the old channel's notes end first, `CH 5` big on the screen; saved like SETUP's channel |
| OCT- / OCT+ | every chord an octave down / up (-3 .. +3, 0.4.2). Past MIDI's 0..127 a chord drops the notes that do not fit; a single note (NOTES mode, a note step) folds back by octaves |
| SAVE | the state into the current preset slot |
| HOME, SEL, ENV, FX, SEQ | the pages (above) |

### Sequencer

SEQ opens the SEQUENCER page. Since 0.4.2 the 16 **white keys**, **F3 G3 A3 B3 C4 D4 E4 F4 G4 A4 B4 C5 D5 E5 F5
G5**, are steps 1..16 (16th notes at the tempo), and the 11 **black keys** are always modifiers of the step held.
Nothing plays live on this page. The white keys' lights: empty (off) the glow, set (on) the in-scale level, the
playing step lit; while a step is held, every step its length covers is lit (from it up, round the loop; INF:
all 16), and the black keys show its modifiers dimly, as in white-key mode.

- **Tap** a step (press and let go, nothing else pressed): on / off. An off step keeps its contents.
- **Hold** a step (it sounds while held, when stopped and AUDITION is on) and turn; the step turns on and the
  screen shows the value turned, big, until the step is let go or another knob turns:
  - **K1** the item: the scale's 7 diatonic chords (I .. vii, built as white-key mode builds them, from the same
    register: C major's I = C4 E4 G4), then the scale's single notes over two octaves from that tonic (C4 ..
    C6 in C major). The screen shows `Dm (ii)` or `E (3)`. The pentatonics and the blues take their parent
    scale's chords; a list shortened by a scale change plays its last item. With **AUDITION** on (the default;
    FX's SEQ SETUP page, K1) every K1 change sounds the new chord or note (the previous one ends first) while
    the step stays held or for its length, whichever ends first; while the sequencer runs too, beside its notes.
  - **K2** the length (`LENGTH: 8`): 1..16 steps, then **INF** (`LENGTH: INF`: it starts on its first pass and
    sounds until the sequencer stops; later passes leave it alone).
  - **K3** the velocity (`VEL: 100`), 1..127; **K4** a CC value sent with the step (`CC 1: 64`; left of 0:
    `CC: OFF`, the default) on the SEQ CC number (SOUND page, default 1, the mod wheel).
  - The **black keys** modify the held step's chord exactly as in white-key mode: F#3 triad / 6, G#3 7, A#3 9,
    C#4 11, D#4 add11, F#4 / G#4 / A#4 the inversions, C#5 / D#5 the octave (-3 .. +3; a note step: only the
    octave), F#5 clears. The screen shows the chord again.
  - **Another step pressed** while one is held is its **end**: the held step's length = end - start + 1, round
    the loop (hold 1, press 8: 8 sixteenths; hold 13, press 2: 6). That end step is not toggled. **Tapped twice**
    within 0.4 s: **INF**. The screen shows `LENGTH: 8` / `LENGTH: INF`. Steps **pressed together** (within 60
    ms) are held together instead: the knobs and black keys edit all of them, and an end step sets the length
    of each.
- **PLAY** starts and stops it. A step's notes end exactly its length later (before the notes that start on
  that tick), so a 16-step note ties into the next pass; stop ends every note. The strum applies to a step's
  chord. The notes go out on the MIDI channel like the keys'.
- **SYNC** (SOUND page): **INT** runs at BPM 40..240 (default 120); **EXT** follows MIDI clock in (24 per
  quarter, 6 a step) from USB, the TRS jack (standalone) or Bluetooth: PLAY arms it, MIDI Start runs it from
  step 1 on the first clock after Start, Continue from where it stopped, Stop stops it (it stays armed). A
  clock with no Start after arming does not start it. Changing SYNC stops it.
- Timing (0.4.1): in the standalone the sequencer runs in the 10 kHz timer interrupt (the tempo and the strum
  every ms, the MIDI clock as it arrives, at 2 kHz), and its notes go straight into the USB-MIDI queue that
  interrupt drains, so no screen update delays a step. In the dock (whose host sends MIDI only from its main
  loop) the screen is drawn a band a call, so the host's loop, and with it the sequencer and the MIDI clock in,
  never waits for a whole frame. In fm1-emu, with a full redraw every frame, the steps' spread is 3 us (INT and
  EXT) in the standalone (0.4: 599 / 16 us) and 53 / 15 us in the dock (0.4: 50 / 14 us).
- The screen: the step held (else the one playing) big with its notes (or the value just turned, `LENGTH: 8`),
  `INT 120 BPM  PLAYING` / `EXT  ARMED`, a yellow strip over the columns the held step's length covers,
  and the 16 steps as columns, from the bottom up: the trigger (**red**, filled), the length (**yellow**, a wide
  bar, 5 px for one step, INF full with a white cap), the velocity (**green**), the CC value (**blue**). An off
  step shows only its trigger's outline (the beats' brighter), no bars. The playing column is shaded grey, the
  held ones framed white. Both screen schemes (HIGH, SOFT) use these colours, SOFT a little muted.

The sequence is part of the preset (SAVE stores it, SELECT recalls it; a 0.3 slot comes with an empty one) and
is autosaved with the slots. The autosave waits for the sequencer to stop (a flash write stalls the main loop).

### Sound

SOUND (OFF by default) previews on the FM-1's own output whatever xchord sends: the keys, the chords, the
sequencer (MIDI out is unchanged). MASTER is the volume. Three patches, eight voices (the oldest stolen):
**EPIANO** a two-operator FM tine whose brightness decays faster than its level; **DUBSTAB** two detuned saws
through a resonant low-pass whose cutoff falls fast, a short decay and a 250 ms echo; **PAD** two detuned saws,
a gentle low-pass, a 0.7 s attack and a 0.9 s release. Integer synthesis, no samples (`core/xc_synth.c`, ~2 KB
of code). Level (0.4.1): a triad at full velocity, MASTER full, peaks at -6 dBFS in every patch; more voices go
into a soft limiter (straight to -6 dBFS, then bent towards full scale, never past it): eight voices at full
velocity peak at -2.4 (EPIANO), -3.9 (DUBSTAB) and -2.7 dBFS (PAD). In fm1-emu's 240 MHz model eight voices
take ~5 % (PAD, EPIANO) to ~8 % (DUBSTAB, with its echo) of the CPU; nothing when SOUND is OFF.

### Presets

A preset is a playing state: mode, scale, root, every key's chord settings (scale mode), every white key's
modifiers, both CC banks' numbers and (0.4) the sequence. There are 16 slots. SELECT turns through them (`PRESET 3: D MINOR`): a
saved slot replaces the state (every note off first); an empty slot keeps the state as it is (`PRESET 5:
EMPTY`), so SAVE puts it there. **SAVE** writes the state into the current slot only. The top line shows the
slot, `P3`, with a `*` while the state differs from what the slot holds.

The 2 s autosave (once nothing sounds and the sequencer is stopped) keeps the global settings (channel,
velocity, light, strum, screen, the CC values, the current slot, sound, sync, BPM, SEQ CC) and the state being
played (its sequence too), so a power cycle comes back as it was; it never changes a preset slot. A 0.1 save
becomes slot 1; a 0.2 / 0.3 save is taken whole (its slots with empty sequences) and written again as 0.4's.

### Velocity

The keys of the two bottom rows (F3 .. C5, 20 keys) sense the force: Velo's sensing (Charles Vestal), as CS-1
and fm1-dock carry it, in the standalone too since 0.2. VELOCITY's modes: **KEYS** (the default: the key's own;
the top row C#5 .. G5 senses none and plays the FIXED value), **FIXED** 1..127 (default 100), **RANDOM**
between min and max (1..127; min pushes max up, max pushes min down; one value per chord).

### Lights

The key LEDs have four levels: off; the glow (~1/24 of lit: the modifier keys' info, the buttons); the in-scale
keys at LIGHT 1..4 (1 the glow's 4 us pulse, 2 a 12 us pulse ~1/8, 3 lit one scan frame in three ~1/3 = the
default, 4 one frame in two ~1/2); lit (the root, what sounds, armed modifiers, the selected key in EDIT). In
the dock this needs the host's `led_level` (fm1-dock `port-xchord`); an older host shows the in-scale keys at
the glow, as 0.1.

### Screen

SCREEN HIGH (the default): black, white and bright yellow text, no grey that must be read, the chord name in a
large bold block font, a thicker key map. SOFT: 0.1's greys and amber. The LCD backlight is a plain on / off
line (PA2, active low), on at full in both builds: it cannot go brighter, so there is no brightness setting.

### Scales

Major, natural minor, dorian, phrygian, lydian, mixolydian, locrian, harmonic minor, melodic minor, harmonic
major, phrygian dominant, Hungarian minor, double harmonic, major pentatonic, minor pentatonic, blues. Chords
stack every other note of a 7-note scale: the pentatonics and the blues take the chords (and the degrees) of
their parent scale (major / natural minor), so in C major pentatonic D plays Dm (ii); the blues' b5 plays a
diminished chord.

MIDI: note-on / off on the channel (default 1). A note shared by two sounding chords is sent once and ends with
the last of them. Mode, scale, root, preset and channel changes end every note and send CC 123 (all notes off).

## Layout

| path | what |
| --- | --- |
| `core/xchord.[ch]` | the core, platform-free: scales, chords, names and degrees, key map, per-key settings, modifiers, NOTES, velocity, presets, HOLD, strum, the sequencer (INT / EXT clock), MIDI events, LED states, the packed flash record |
| `core/xc_app.[ch]` | the app, platform-free too: pages, buttons, knobs, preset slots, screen (240 x 240 in bands of up to 96 rows, two colour schemes), lights, autosave; a platform gives it an `xc_plat_t` |
| `core/xc_synth.[ch]` | the preview sound (0.4): 8 integer voices, EPIANO / DUBSTAB / PAD, fed by a lock-free ring from the main loop, rendered in the audio interrupt |
| `tests/core_test.c` | host tests of both |
| `firmware/` | the standalone firmware: AMBx's platform (HAL, loader, USB, storage, updater), fm1-dock's key scan (`hal/fm1_input.h`, `fm1_adc.h`, `fm1_cc.h`) and Velo's sensing (`src/sense.c`, `gen/sense_tables.h`), Optimist's BLE stack, `src/main.c` + `src/app/xc_main.c` around the core |
| `tools/build.py`, `tools/build_fw.sh` | AMBx's build and packaging (JieLi toolchain in colima's Docker) |
| `tests/emu_test.py` | the standalone package in fm1-emu (keys in, USB-MIDI out, velocity, LED levels, presets, save over a reboot, the 0.1 move, BLE start; 0.4: the sequencer's timing, EXT clock over USB, the sound and its CPU time) |
| `dock/` | the fm1-dock module glue (`xchord_module.c`, `module.cfg`, `take.py`) |

## Building and testing

```sh
sh tests/run_tests.sh                          # host tests
sh tools/build_fw.sh 0.4.2                       # build/xchord-0.4.2.fwsc (needs colima, ~/.jieli/toolchain, the SDK files)
python3 -I tests/emu_test.py build/xchord-0.4.2.fwsc    # fm1-emu (FM1_LIVE), Pillow for the screenshots
```

The standalone's flash map: the settings (220 bytes), then the 16 preset slots and the sequence played, packed
(2,936 bytes: a keyset in 2 bytes, a step in 5), in one object at **0xFE000** (one sector, 3,156 of 3,840 bytes;
no B copy; unpacked, 0.4's slots would need 5,248). 0.2 .. 0.3's record (216 + 2,944 unpacked) is read and
written again as 0.4's. The panel calibration shared with AMBx at 0xDC000 / 0xDD000 (OCT- + OCT+ held at
power-on), the updater's staging at 0xE0000, stock's radio calibration at 0xE8000 (read only). 0xFE000 is the
one sector no other firmware here writes: AMBx keeps its project at 0xFC000 / 0xFD000, the dock never writes
at or above 0xFC000, stock's USR ends at 0xFBFFF and key_mac is 0xFF000; only Felucca 1.0.3+ (as a boot
firmware) keeps copy B of its FM6 user patches there (copy A at 0x9F000). 0.1 saved at 0xDE000 / 0xDF000,
inside the dock's deploy area 1: 0.2 reads a 0.1 save there once (into slot 1) and never writes there. Package
identity FM-1_451MNNPP (0.4.4 = FM-1_45100404; up to 0.4.3 FM-1_8XXYYZZ). Install it with `uv run --with mido --with python-rtmidi
tools/fm1_install.py build/xchord-0.4.4.fwsc`.

Dock module: copy `dock/` into an fm1-dock checkout as `modules/xchord/`, then `modules/xchord/take.py <path to
this repository>` copies the core and the glue in; the dock's build makes `build/modules/xchord.dock`; its `tests/emu_test.py`
has the XCHORD cases. Settings in the module's record (220 bytes; 0.2 .. 0.3's 216 and 0.1's 196 are taken),
the preset slots and the sequence in the module's first bank (2,936 bytes packed; 0.3's 2,944 unpacked are
taken). The sound goes through the module's render() (the host applies MASTER); MIDI clock comes in through its
midi(). Deploy with `tools/dock.py deploy build/modules/xchord.dock`.

## Origins

| what | from | licence |
| --- | --- | --- |
| `firmware/hal/`, `firmware/loader/`, `firmware/src/{libc,lcd,gfx,usb,storage,ota,midi_uart}.c`, `firmware/src/app/panel.c`, `tools/` | AMBx (the author's fork of [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal), on [Felucca](https://github.com/hugelton/Felucca)'s platform (Leo Kuroshita, Hügelton Instruments) by way of [X0X](https://github.com/charlesvestal/fm1-x0x) and FoMni | GPL-3.0-only |
| `firmware/hal/fm1_input.h`, `fm1_adc.h`, `fm1_cc.h` (0.2) | fm1-dock's (Felucca 1.0's scan, Velo's analog rows, the glow / backlight / frame-gated LED layers) | GPL-3.0-only |
| `firmware/src/sense.c`, `firmware/gen/sense_tables.h` (0.2) | Velo's key sensing ([charlesvestal/fm1-velocity](https://github.com/charlesvestal/fm1-velocity)) as [CS-1](https://github.com/twochannels/CS-1) 4e0ebe3 carries it, by way of fm1-dock, unchanged | GPL-3.0-only |
| `firmware/src/app/xc_main.c` | adapted from AMBx's `main_fm1.c` | GPL-3.0-only |
| `firmware/src/ble/ble_*`, `rf_share.h`, `firmware/hal/fm1_ble*.h` | [Optimist](https://github.com/w0ts/optimist) (w0ts), commit d4733276, unchanged (`firmware/src/ble/README.md`) | GPL-3.0-only OR MPL-2.0, used as GPL-3.0-only |
| `firmware/src/ble/amb_ble.[ch]`, `ble_modes.h`, `xc_bt.c`, `firmware/app_ble.ld` | AMBx's glue around Optimist (name changed to "xchord") | GPL-3.0-only |
| `firmware/hal/ble_rf_tables_v15.h` | the radio's start-up tables Optimist captured from M-VAVE's stock V15 | Apache-2.0 |
| `dock/xchord_module.c` | written for [fm1-dock](https://github.com/joakimeriksson/fm1-dock)'s module API (`hb_module.h`) | GPL-3.0-only |
| `core/`, `tests/`, `dock/` | FM1-xchord | GPL-3.0-only |
| `assets/fonts/` | Barlow Semi Condensed, Terminus | SIL OFL 1.1 |
| `docs/install/fm1install.js`, `ports.js`, `docs/dock.js` | [fm1-dock](https://github.com/joakimeriksson/fm1-dock)'s web installer (Joakim Eriksson), unchanged | GPL-3.0-only |
| `docs/install/fm1ota.js` | [Felucca](https://github.com/hugelton/Felucca)'s update over WebMIDI (Leo Kuroshita, Hügelton Instruments), as fm1-dock carries it | GPL-3.0-only |

The JieLi AC79 SDK files the packager needs (`uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin`) are read from an SDK
checkout at build time; none are in this tree.
