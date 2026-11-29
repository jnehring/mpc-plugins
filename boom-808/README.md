# Boom 808

An instrument for Akai MPC standalone hardware, by Jan Nehring. A monophonic synthesizer for modern 808 basses: pick one of twelve Types, shape it with eight knobs, and play. Overlapping notes slide into each other, so 808 slides come straight from the sequence without pitch automation. The idea is in [spec/concept-note.md](spec/concept-note.md), the screen design in [spec/ui-mockup.html](spec/ui-mockup.html).

## Sound

One voice, last note wins:

- **Oscillator:** a sine, plus a second harmonic and a second oscillator (triangle, square or a detuned saw) depending on the Type.
- **Punch:** each hit starts up to two octaves higher and falls to the note in 10–60 ms. That is the kick in an 808.
- **Click:** a 6 ms transient (sine burst plus noise) so the attack cuts through a mix.
- **Drive:** saturation with a curve per Type (soft, tape, tube, asymmetric tube, fuzz, hard clip, wavefolder, bitcrush), at twice the sample rate against aliasing.
- **Sub:** a clean sine of the same pitch runs beside the driven signal, so the fundamental stays when the drive is high.
- **Tone:** a lowpass after the drive.
- **Amplitude:** 1.5 ms attack, then Decay while the note is held (or Hold: no fade), then Release after note off.
- **Duck**, **Volume**, and a limiter at −1 dBFS that keeps the plugin below full scale whatever the settings.

Playing:

- **Slides:** with Glide Mode Legato, a note that overlaps the previous one glides there in the Glide time without a new attack. Releasing it while the old one is still held glides back. Glide is linear in semitones.
- **Always:** every note glides from the previous pitch, also when the notes do not overlap (each still gets a new attack). **Off:** no glide at all.
- **Glide Sync:** the glide time as a note value at the MPC's tempo (1/64 … 1/4).
- A new hit restarts the oscillator at the same phase, so every hit has the same punch. If the previous note still sounds, it fades out over 3 ms first.
- Pitch bend (range 1–24 semitones), velocity on level and drive (Velocity sets how much).

## The Types

Choosing a Type loads its values for Drive, Tone, Punch, Click, Decay, Glide and Sub, and crossfades the character over 30 ms. Tune, Volume and everything on the MORE and DUCK pages stay. A loaded project or preset keeps its own knob values.

| # | Type | Character | Drive | Tone | Punch | Click | Decay | Glide | Sub |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | Clean | pure sine, soft curve | 0 % | 2.0 kHz | 25 % | 5 % | Hold | 80 ms | 60 % |
| 2 | Deep | sine with some triangle, tape | 15 % | 1.5 kHz | 30 % | 10 % | Hold | 120 ms | 70 % |
| 3 | Reese | sine plus a saw 14 cents sharp, tape | 25 % | 2.5 kHz | 20 % | 10 % | Hold | 120 ms | 60 % |
| 4 | Punch | strong, fast pitch sweep, tube | 30 % | 4.0 kHz | 70 % | 30 % | 0.8 s | 60 ms | 50 % |
| 5 | Knock | hard click, asymmetric tube | 45 % | 5.0 kHz | 55 % | 60 % | 0.5 s | 40 ms | 40 % |
| 6 | Pluck | short and tight, tape | 20 % | 5.0 kHz | 60 % | 40 % | 0.25 s | 30 ms | 40 % |
| 7 | Dirty | sine plus 2nd harmonic, tape (default) | 35 % | 4.0 kHz | 40 % | 20 % | Hold | 80 ms | 50 % |
| 8 | Square | sine plus square, tube | 30 % | 3.0 kHz | 35 % | 15 % | Hold | 80 ms | 50 % |
| 9 | Drill | bright click, hard clip, long slides | 55 % | 8.0 kHz | 50 % | 45 % | Hold | 150 ms | 45 % |
| 10 | Fuzz | asymmetric fuzz | 70 % | 6.0 kHz | 40 % | 20 % | Hold | 80 ms | 55 % |
| 11 | Growl | wavefolder | 60 % | 3.0 kHz | 35 % | 15 % | Hold | 90 ms | 50 % |
| 12 | Crushed | five-step bitcrush | 50 % | 7.0 kHz | 40 % | 25 % | Hold | 70 ms | 50 % |

The same twelve sounds are the plugin's built-in programs (the MPC's preset list).

## Duck

An instrument on the MPC hears neither the kick's audio nor the MIDI of other tracks, so the duck has two sources:

- **Beat:** on every quarter note of the MPC's song position. Only while the MPC plays.
- **Note:** on a MIDI note on the 808's own track (default C0, MIDI 24). That note makes no sound. Copy the kick's notes onto the 808 track and move them to C0.

Depth sets how far the 808 drops (100 % = silent), Time how long it takes to come back (20–500 ms). The drop takes 2 ms and holds for 8 ms.

## Parameters

| # | Name | Range, default | Page, Q-Link |
| --- | --- | --- | --- |
| 0 | Volume | −24 … +6 dB, 0 | BOOM, PLAY 4 |
| 1 | Type | the twelve Types, Dirty | BOOM headline, Q-Link 5 |
| 2 | Drive | 0 … 100 % | BOOM, SOUND 1 |
| 3 | Tone | 200 Hz … 12 kHz | BOOM, SOUND 2 |
| 4 | Punch | 0 … 100 % | BOOM, SOUND 3 |
| 5 | Click | 0 … 100 % | BOOM, SOUND 4 |
| 6 | Decay | 0.1 … 10 s, then Hold | BOOM, PLAY 1 |
| 7 | Glide | 0 … 500 ms (0 = Off) | BOOM, PLAY 2 |
| 8 | Tune | −12 … +12 st, 0 | BOOM, PLAY 3 |
| 9 | Glide Mode | Legato, Always, Off; Legato | MORE, SLIDE 1 |
| 10 | Glide Sync | Off, 1/64 … 1/4; Off | MORE, SLIDE 2 |
| 11 | Bend Range | 1 … 24 st, 12 | MORE, SLIDE 3 |
| 12 | Release | 5 ms … 2 s, 60 ms | MORE, SLIDE 4 |
| 13 | Octave | −2 … +2, 0 | MORE, VOICE 1 |
| 14 | Velocity | 0 … 100 %, 50 | MORE, VOICE 2 |
| 15 | Sub | 0 … 100 % | MORE, VOICE 3 |
| 16 | Duck Source | Off, Beat, Note; Off | DUCK 1 |
| 17 | Duck Depth | 0 … 100 %, 60 | DUCK 2 |
| 18 | Duck Time | 20 … 500 ms, 120 | DUCK 3 |
| 19 | Duck Note | C-2 … G8, C0 | DUCK 4 |

Values without a default come from the Type. The parameter order, ids and the order of the Types are fixed: projects save them. New parameters are only ever appended.

## Touch screen

Three pages on the function keys, all text in English and no help texts on screen:

- **BOOM:** the Type in large letters with a picture of its first 150 ms. One tap on the name replaces the knobs with twelve Type tiles. Tap a tile to choose (the grid stays open, so you can play and compare), tap the name again to go back. Below: the rows SOUND and PLAY.
- **MORE:** SLIDE (Glide Mode as three buttons, Glide Sync, Bend Range, Release) and VOICE (Octave, Velocity, Sub).
- **DUCK:** Source as three buttons, Depth, Time, and Note while Source is Note.

Each row is one Q-Link group: the top row of knobs turns the first row on screen, the second row of knobs the second. Double-tap a knob for the large editor.

The skin is hand-written: `tools/make_skin.py` draws every image (the Type pictures come from the same sketch of the synthesis as the mockup) and writes `skins/TUI.json` and `skins/Q-Links.json`. The knob and fader film strips are the SDK's UI kit rendered in the Boom 808 amber. After changing the script:

```
python3 tools/make_skin.py
python3 ../mpc-plugin-builder-sdk/tools/build.py .
```

`build.py` warns that the Q-Link rectangles of the BOOM page cut through the Type tiles. The tiles and the knob rows are never on screen at the same time, so the warning does not apply.

## Build and test

The SDK sits next to this folder (`../mpc-plugin-builder-sdk`).

```
python3 ../mpc-plugin-builder-sdk/tools/build.py .
../mpc-plugin-builder-sdk/.sdk-tools/host_sim build/native/boom-808.dylib test --wav build/host_sim.wav
tests/run.sh
```

- `build.py` compiles the native test library plus the arm32 (MPC Live II and other 32-bit MPCs) and arm64 libraries, copies the skin from `skins/`, and validates the output folder `build/Jan Nehring - VST - Boom 808/`.
- `host_sim` plays notes with default settings and checks block sizes, parameter sweeps, the state round trip, all-notes-off, levels and timing.
- `tests/run.sh` checks every Type (level, no clipping, finite), pitch with Tune and Octave, the punch sweep, slides up and back without a new attack, the three Glide Modes, Glide Sync, pitch bend, that a Type change loads its knobs and a loaded project keeps its own, Hold, Pluck's decay and the release, both duck sources, the limiter with everything at maximum, identical output for blocks of 32 and 512 frames, and fast knob and Type changes while playing. It writes a two-bar 808 line with slides for every Type to `build/tests/type_NN_<Type>.wav`.

## CPU

On a desktop Mac the plugin takes about 0.1–0.2 % of one core while playing (Growl, the most expensive curve). One voice at twice the sample rate is light; it has not been measured on an MPC yet.

## Not yet checked on hardware

- Whether the MPC shows the knob values that the plugin sets itself when the Type changes (the plugin tells the host through `audioMasterAutomate`). If it does not, the knobs update when the page is opened again, and the built-in programs give the same sounds.
- The screen itself: positions and fonts are taken over from DJ Effects, but this skin has not been seen on an MPC.

## Install

Copy `build/Jan Nehring - VST - Boom 808/` into a folder named `VST2 Plugins` at the root of a drive, or install over the network with `../mpc-plugin-builder-sdk/tools/mpc_remote.py <ip> update .` (needs developer mode). The MPC needs MPC OS 3.10.1 or later, with Preferences → Enhancements (Beta) → Enable Enhancements and External Plugin Support turned on. Restart the MPC, then choose Boom 808 under External Plugins as the plugin of a plugin track. It does not run on the MPC Sample, which loads only effects.

## Licence

MIT. All DSP is written for this plugin or comes from the SDK's `framework/dsp` (MIT): biquad filters, smoothers, noise.
