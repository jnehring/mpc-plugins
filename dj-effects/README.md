# DJ Effects

![The DJ Effects screen in Dub Echo](spec/ui-preview.png)

An insert effect for Akai MPC standalone hardware, by Jan Nehring. One Macro knob takes the effect from neutral (centre) to extreme (either end); Mode picks which of eleven effects sits on that knob. Left and right of the centre are two directions of the same effect. The idea is in [spec/concept-note.md](spec/concept-note.md).

## How every mode behaves

- **Centre (±3 %):** nothing new is added. Once echo or reverb tails have died away, the audio passes through bit for bit.
- **Back to the centre:** echoes and reverbs ring out; everything else returns to the dry signal within about 0.1 s.
- **Mode change:** 50 ms crossfade from the old mode to the new one; the new mode starts from a clean state.
- The knob is smoothed (25 ms). Jumping from one end to the other does not click, except in modes that chop or quantise on purpose (Gate, Crush, Roll).

## The modes

| # | Mode | Left (−) | Right (+) | Character | Beat |
| --- | --- | --- | --- | --- | --- |
| 1 | DJ Filter | 24 dB/oct lowpass closes, 21 kHz → 80 Hz | 24 dB/oct highpass opens, 20 Hz → 8 kHz | Resonance (0 % none, 30 % ≈ +1 dB, 100 % ≈ +12 dB) | – |
| 2 | Space | Reverb send rises, lowpass on everything, 21 kHz → 250 Hz | Reverb send rises, highpass on everything, 20 Hz → 3 kHz | Room size and decay (1 s … 6 s) | – |
| 3 | Dub Echo | Echo, lowpass in the feedback closes, 5 kHz → 500 Hz | Echo, highpass in the feedback opens, 80 Hz → 2.5 kHz | Maximum feedback (60 % … 98 %) | Echo time |
| 4 | Noise | White noise + lowpass, 21 kHz → 250 Hz: the noise sinks | White noise + highpass, 20 Hz → 5 kHz: a riser | Noise level | – |
| 5 | Crush | Sample rate drops, 22 kHz → 1 kHz, then a lowpass | Bit depth drops, 10 → 2 bits | Drive into a saturator (0 … +18 dB) | – |
| 6 | Gate | Soft tremolo | Hard chopping gate | Pulse width (20 % … 80 % open) | Pulse length |
| 7 | Roll | Captures from the moment the knob leaves the centre and repeats; loop 2×Beat → Beat/4 in four steps, darker (lowpass → 800 Hz) | The same, brighter (highpass → 1.5 kHz) | Original under the roll (0 % = roll only) | Loop lengths |
| 8 | Jet | Soft, hollow flanger (negative feedback) | Jet flanger (feedback up to +85 %) | Sweep rate (0.05 … 2 Hz) | – |
| 9 | Barber Pole | Endlessly falling flanger sweep | Endlessly rising sweep (builds) | Depth | – |
| 10 | Wash Out | Dark reverb, the dry signal fades out | Bright reverb, the dry signal fades out; the last 5 % freezes the tail | Damping inside the reverb | – |
| 11 | Tape Stop | Tape slows down to a standstill, pitch drops | Wow and flutter, a worn cassette | Left: brake time (0 … 1.5 s); right: wobble speed | – |

Echo, gate and roll lengths follow the MPC's tempo; the gate pulses lock to the song position while the MPC plays.

### Where this differs from the concept note

- **Gate:** the concept had slow note values on the left and fast ones on the right. Here both sides use the Beat parameter; left is a soft tremolo, right a hard gate, and the knob sets the depth.
- **Tape Stop:** Character also sets the wobble speed on the right (the concept named only the brake time).
- **Roll:** it starts at once when the knob leaves the centre, not on the next beat.

## Parameters

| # | Name | Range | Q-Link | MPC Sample knob |
| --- | --- | --- | --- | --- |
| 0 | Volume | −24 … +6 dB, default 0 | first of the second row | SHIFT + 1 |
| 1 | Macro | −100 … +100 %, shown as `L 40` / `Off` / `R 40` (DJ Filter: `LP` / `HP`) | 1 | 1 |
| 2 | Mode | the eleven modes above | 2 | 3 |
| 3 | Character | 0 … 100 %, default 30 | 3 | 2 |
| 4 | Beat | 1/64 … 2/1, default 1/8 | 4 | SHIFT + 2 |

The parameter order, ids and the order of the modes are fixed: projects save them. New parameters are only ever appended.

Built-in programs: DJ Filter, Resonant, Space, Dub Echo (1/8D), Noise Riser, Crush, Gate 1/16, Roll, Jet, Barber Pole, Wash Out, Tape Stop.

## Touch screen

One page, `DJ FX`. The headline shows the current mode in large letters; one tap on it replaces the controls with eleven large mode tiles (tap one to choose, then tap the headline or Close to go back). The MPC's own list menu came up empty on an MPC Live II with MPC OS 3.10.1, so the skin uses no list menus. The large knob is Macro; its arc and the LED row under each side panel grow cyan to the left and orange to the right, and its value shows in the same colour. The side panels say what each direction does in the current mode. The right column holds Character (named for what it does in the mode), Beat (only in Dub Echo, Gate and Roll) and Volume. Double-tap a knob for the large editor. The top row of Q-Links turns Macro, Mode, Character and Beat; the first knob of the second row turns Volume.

The skin is hand-written: `tools/make_skin.py` draws every image and writes `skins/TUI.json` and `skins/Q-Links.json`, and `build.py` copies `skins/` into the plugin unchanged. To change the screen, edit `tools/make_skin.py` (texts per mode are in `MODES` at the top), then run it and build again:

```
python3 tools/make_skin.py
python3 ../mpc-plugin-builder-sdk/tools/build.py .
```

It needs Python 3 with numpy, and the SDK next to this folder for the kit's small knob and fader. The design came from `spec/ui-mockup.html`; `spec/ui-preview.png` is an approximate render of the generated skin (with a desktop font in place of the MPC's), made with `tools/preview_skin.html` (`python3 -m http.server 8000` in this folder, then `http://localhost:8000/tools/preview_skin.html`, `?mode=0` to `?mode=10` for the mode, `?menu=1` for the mode tiles). The on-screen texts use only Latin-1 characters, since the MPC's fonts may lack arrows and other symbols.

## Build and test

The SDK sits next to this folder (`../mpc-plugin-builder-sdk`).

```
python3 ../mpc-plugin-builder-sdk/tools/build.py .
../mpc-plugin-builder-sdk/.sdk-tools/host_sim build/native/dj-effects.dylib test --seconds 3
tests/run.sh
```

- `build.py` compiles the native test library plus the arm32 (MPC Live II and other 32-bit MPCs) and arm64 libraries, copies the touch screen skin from `skins/`, and validates the output folder `build/Jan Nehring - VST - DJ Effects/`.
- `host_sim` is the SDK's MPC host simulator. It renders with default parameters, i.e. with the effect off.
- `tests/run.sh` measures every mode with the transport running at 124 BPM: the centre is bit-exact, both ends are audible and stay below clipping, tails die away to exact dry, random knob jumps with block sizes 7 to 512 stay finite, slow sweeps do not click, plus checks per mode (echo time, freeze, tape stop, roll length, gate depth, mode changes). It writes listening files to `build/tests/`: the test loop dry and through each mode with the knob sweeping left and right over 16 s.

## CPU and memory

On a desktop Mac every mode takes 0.07–0.19 % of real time with the knob moving (Space is the heaviest). On an MPC Live II (MPC OS 3.10.1) the CPU meter showed 15 % with one instance of Space or Wash Out and 19 % with four instances of Space, so each further instance adds about 1.5 %.

Each instance allocates about 4.5 MB of audio buffers (Dub Echo 4 s, Roll 3 s, Tape Stop 6 s, stereo).

## Install

Copy `build/Jan Nehring - VST - DJ Effects/` into a folder named `VST2 Plugins` at the root of a drive, or install over the network with `../mpc-plugin-builder-sdk/tools/mpc_remote.py <ip> update .` (needs developer mode). The MPC needs MPC OS 3.10.1 or later, with Preferences → Enhancements (Beta) → Enable Enhancements and External Plugin Support turned on. After installing, restart the MPC; the plugin is listed under External Plugins when you add an insert effect. On a track that already uses it, remove and re-add it.

It also runs on the MPC Sample as Knob FX (firmware 1.4.0 or later; MIDI Config → Dev Enhancements (Beta) → Custom Plug-In Support), with Macro, Character and Mode on knobs 1–3 and Volume and Beat on SHIFT.

## Licence

MIT. All DSP is written for this plugin or comes from the SDK's `framework/dsp` (MIT): the state variable filter (Cytomic / Andy Simper topology), delay line, noise and one-pole filters. The reverb is a textbook feedback delay network.
