# Echo Line

![The Echo Line screen](spec/ui-preview.png)

A delay for Akai MPC standalone hardware, by Jan Nehring. Its time is one continuous line from 1 ms to 10 s, with the note values of the current tempo marked on it: turn freely between them, or let Time snap to them. Six machines give the echoes their sound, Insert or Send puts the delay on a single track, and the LOOP page captures a short piece (a scream into the mic, say), freezes it and lets you reshape it. The design is in [spec/concept-note.md](spec/concept-note.md), the screen in [spec/ui-mockup.html](spec/ui-mockup.html).

## The Time line

- **1 ms to 10 s, piecewise logarithmic.** 50 ms to 4 s, where the musical note values live, gets 68 % of the travel; 1 to 10 ms and 10 to 50 ms get 8 % and 12 %, 4 to 10 s gets 12 %. Inside each segment a doubling of the time is always the same distance (about 11 % in the middle segment).
- **Marks:** every note value from 1/64 to 4/1, straight, dotted (D) and triplet (T), at the MPC's tempo. They move when the tempo changes.
- **Grid:** `Free` turns smoothly; `Sync` snaps Time to the nearest mark (with a little hysteresis) and follows tempo changes. On the screen the red line sits on the snapped mark, while the grey grip follows your finger and the Q-Link, so turning on always reaches the next mark. Without a tempo from the MPC, 120 BPM is used.
- **Tap:** tap the Tap key; Time becomes the mean of the last up to four intervals and Grid switches to Free. A pause of more than 2 s starts over.
- **Value text:** `1/8D 375 ms` on a mark, otherwise `263 ms`; below 100 ms with one decimal, from 1 s in seconds.

## The machines

| # | Machine | When Time changes | Color 1 | Color 2 | Color 3 | Color 4 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Digital | Two heads crossfade; the pitch stays. While Time keeps moving the head rests at least 40 ms after each crossfade | Mod (chorus, up to 3 ms) | Diffuse (four allpasses) | Drive | Fade (5 ms .. 1 s) |
| 2 | Tape | The head glides; the pitch bends | Wobble (wow, flutter, drift) | Saturation (and a bump at 100 Hz) | Age (darker, hiss, dropouts) | Motor (20 ms .. 1.5 s, default 0.11 s) |
| 3 | BBD | The clock glides; the pitch bends. The bandwidth follows the time: about 12 kHz at 20 ms, 4 kHz at 300 ms, 1.5 kHz from 2 s | Chorus | Drive (and some pumping) | Age (clock noise, darker) | Glide |
| 4 | Lo-Fi | The clock glides; the pitch bends | Bits (16 .. 4) | Rate (44.1 .. 4 kHz) | Warble | Glide |
| 5 | Reverse | Each repeat plays backwards in chunks of length Time (up to 5.9 s) | Mod | Swell (hard to swelling) | Forward (adds normal echoes) | Fade |
| 6 | Shimmer | Two heads crossfade; a pitch shifter in the feedback lifts every repeat | Interval (-12, -5, +5, +7, +12, +19, +24 st) | Amount | Diffuse | Fade |

Every machine remembers its own four colours: switching to Tape and back to Digital brings Digital's colours back. The memory is saved with the project. Changing machine crossfades in 50 ms; the echoes already in the memory keep playing in the new colour.

Hiss and clock noise only sit under the echoes: with nothing in the delay the output is the dry signal, bit for bit.

## Routing and the keys

- **Insert:** Mix crossfades dry and wet (equal power).
- **Send:** the dry signal stays at full level on the same track; the Mix knob becomes Send (`-inf .. +6 dB`, 50 % = 0 dB) and sets what goes into the delay. Closing it lets the echoes ring out.
- **Return:** the level of the echoes (50 % = 0 dB). On the LOOP page it is called Level.
- **Throw** (held): opens the send to 0 dB while you hold it; with Routing Send the Send knob shows 0 dB meanwhile and gets its old value back when you let go. In Freeze it overdubs into the loop.
- **Freeze:** closes the input and switches Feedback to 100 %. You see the knob jump; turn it down to let the frozen echoes fade. Switching Freeze off gives the old Feedback back.
- **Feedback** goes to 150 %. Above 100 % the delay builds up and distorts more and more; a soft limit in the feedback keeps it below 0 dBFS.
- **Low Cut** and **Damping** sit in the feedback (every repeat gets thinner or darker). In Freeze they act on the loop's output instead.
- **Duck:** the echoes step back while the input plays.
- **Stereo:** Mono, Stereo (Spread moves the right time by -50 .. +50 %) or Ping-Pong (Spread is the width).

## LOOP: capture a scream and reshape it

1. On ECHO: Routing **Send**, Send turned all the way down. The delay hears nothing and is silent.
2. Grid **Sync**, Time **1/16**. Open **LOOP**.
3. Tap **Capture**: it glows amber, the state shows **ARMED**.
4. Scream. As soon as the input passes about -30 dBFS, Echo Line records exactly one loop length (1/16, 125 ms at 120 BPM) whatever the Send says: **REC**.
5. Then Freeze switches on by itself and Feedback goes to 100 %. If the MPC plays, the loop starts on the next 1/16 of the song. **LOOP**.
6. Reshape it: **Pitch** (-24 .. +24 st, length unchanged), **Speed** (tape speed -2 .. +2, rests on ±1/2, ±1, ±2; 1/2 is an octave down and twice as long, negative plays backwards), **Voices** (Oct, 5th, Major, Minor, Sus, Oct+5) with **Voice Mix**, **Length** (the window: Full, 1/2 .. 1/32 of the loop, for stutters) and **Position** (where the window sits). The machine still colours it: Tape with Wobble makes it wobble.
7. **Level** sets its volume; **Feedback** below 100 % makes it fade a little with every pass.
8. Hold **Throw** to add a second scream on top (**OVERDUB**). Tap **Capture** again to replace the loop. Switch **Freeze** off to let it ring out with the old Feedback.

**FX Pos:** `Out` applies Pitch and Voices to what you hear. `Loop` puts them into the feedback, so they add up with every pass (+3 becomes a rising arpeggio). This works in the running delay and, at Speed ±1, in the frozen loop.

## Parameters

The order, the ids and the order of the machines are fixed: projects save them. New parameters are only ever appended.

| # | Name | Range | Default | Q-Link (ECHO page and Program mode) |
| --- | --- | --- | --- | --- |
| 0 | Time | position 0 .. 1 on the line (1 ms .. 10 s) | 1/8D (375 ms at 120 BPM) | row 1, knob 1 |
| 1 | Feedback | 0 .. 150 % | 40 % | row 1, knob 2 |
| 2 | Mix / Send | Insert: 0 .. 100 % wet. Send: -inf .. +6 dB | 30 % | row 1, knob 3 |
| 3 | Machine | Digital, Tape, BBD, Lo-Fi, Reverse, Shimmer | Tape | row 1, knob 4 |
| 4-7 | Color 1-4 | 0 .. 100 %, meaning per machine | per machine | row 2 |
| 8 | Grid | Free, Sync | Sync | row 3, knob 1 |
| 9 | Low Cut | 20 Hz .. 1 kHz | 80 Hz | row 3, knob 2 |
| 10 | Damping | 20 kHz .. 500 Hz | 6 kHz | row 3, knob 3 |
| 11 | Return | 0 .. 100 % (-inf .. +6 dB) | 0 dB | row 3, knob 4 |
| 12 | Routing | Insert, Send | Insert | row 4, knob 1 |
| 13 | Stereo | Mono, Stereo, Ping-Pong | Stereo | row 4, knob 2 |
| 14 | Spread | 0 .. 100 % | 50 % | row 4, knob 3 |
| 15 | Duck | 0 .. 100 % | 0 % | row 4, knob 4 |
| 16 | Freeze | Off, On | Off | key |
| 17 | Throw | Off, On while held | Off | key |
| 18 | Tap | Off, On (the plugin switches it off after 0.15 s) | Off | key |
| 19 | Tempo | 60 .. 200 BPM, display only, set by the plugin | | |
| 20 | Capture | Off, On (the plugin switches it off after 0.15 s) | Off | key |
| 21 | Length | Full, 1/2, 1/4, 1/8, 1/16, 1/32 | Full | LOOP |
| 22 | Position | 0 .. 100 % | 0 % | LOOP |
| 23 | Pitch | -24 .. +24 st | 0 | LOOP |
| 24 | Speed | -2 .. +2 | 1 | LOOP |
| 25 | Voices | Off, Oct, 5th, Major, Minor, Sus, Oct+5 | Off | LOOP |
| 26 | Voice Mix | 0 .. 100 % | 50 % | LOOP |
| 27 | FX Pos | Out, Loop | Out | key |
| 28 | Loop State | Empty, Armed, Rec, Loop, Overdub; display only, set by the plugin | Empty | |
| 29 | Time Line | position 0 .. 1; display only, set by the plugin: the time you hear (snapped with Sync) | | |

The Q-Links follow the page. ECHO and Program mode: the four rows above. TONE: Low Cut, Damping, Return, Duck on the top row; Stereo and Spread below. LOOP: Pitch, Speed, Length, Position on the top row; Voices, Voice Mix, Feedback, Level below.

MPC Sample (Knob FX): Time, Feedback, Mix; with SHIFT Machine, Grid, Damping.

Built-in programs: Tape Echo 1/8D, Dub Throw, Slapback, BBD Chorus Echo, Digital Ping-Pong, Lo-Fi Crunch, Flanger Line, Ambient 4 s, Reverse Swell, Shimmer Octave, Runaway, Scream Catcher.

## Touch screen

Three pages on the function keys, all texts in English:

- **ECHO:** the machine as a large headline in its colour; a tap opens six machine tiles. Insert/Send, Freeze and Throw beside it. Below: the time value, Tap and Grid, the Time line (marks, decades, a grey grip you drag sideways and a red line on the time you hear), then Feedback, Mix/Send and the four colours named for the machine.
- **TONE:** three panels: Filter in the feedback (Low Cut, Damping), Echoes (Return, Duck), Stereo (Mono / Stereo / Ping-Pong and Spread). Routing lives on ECHO only.
- **LOOP:** the state in large letters (EMPTY, ARMED, REC, LOOP, OVERDUB), the loop length, Capture, Freeze and Throw; the loop bar with the window (Length, Position; drag it sideways); Length and FX Pos keys; Pitch, Speed, Voices, Voice Mix, Feedback, Level.

The skin is hand-written: `tools/make_skin.py` draws every image and writes `skins/TUI.json` and `skins/Q-Links.json`; `build.py` copies `skins/` into the plugin unchanged. The note marks are a film strip of 71 frames (one per 2 BPM from 60 to 200 BPM) that follows the display-only parameter Tempo. To change the screen, edit `tools/make_skin.py`, then:

```
python3 tools/make_skin.py
python3 ../mpc-plugin-builder-sdk/tools/build.py .
```

It needs Python 3 with numpy, and the SDK next to this folder for the kit's knobs. `tools/preview_skin.html` draws an approximate picture of the generated skin in a browser (`python3 -m http.server` in this folder, then open `/tools/preview_skin.html`, with `?tab=2`, `?tab=3`, `?menu=1` or `?state=3`).

## Where this differs from the concept note

- **Speed** works on the frozen loop only; in the running delay it has no effect.
- **Time in Freeze** does not scratch the frozen loop: its length is fixed when it freezes. Speed does the scratching.
- **FX Pos = Loop in Freeze** builds up only at Speed ±1; at other speeds it acts like Out.
- **Reverse** plays chunks of at most 5.9 s (half the delay memory).
- **Throw** matters in Send (and for overdubs in Freeze); in Insert the delay hears the full input anyway.
- **The loop bar** on the device shows a drawn piece of audio, not the captured one, and no moving play head: the skin cannot draw live audio.
- **The Time cursor** sits where the knob is; with Sync the value text shows the snapped time.

## To check on the device

These work in the host simulator but depend on how MPC OS behaves:

- The plugin writes some parameters itself and tells the MPC (Feedback on Freeze, Color 1-4 on a machine change, Time and Grid after Tap, Freeze after a capture, Tempo and Loop State). It does this from the audio thread, once per change. Check that the knobs and the screen follow, and that nothing stutters.
- Throw, on only while held: on an MPC Live II with MPC OS 3.10.1 buttons bound to `ResetOnGestureEnd` do not react (neither `Hold` nor `Instant`). Of five controls tried, only a knob with `dragOrientation: AbsoluteRotaryKnob` bound to `ResetOnGestureEnd/Parameter 17` was on while touched and off when let go. So the Throw key is an invisible such knob over the key's images, centred on the key's bottom edge, and the plugin counts any Throw value above zero as on. Tap and Capture are plain switches the plugin turns off again after 0.15 s.
- The Time line (grip and red line) and the loop window are `TrackAndThumb` sliders; check that they sit where the value is, and that the keys (now 80 to 92 px high) are easy to hit.
- The marks film strip is 1232 x 84 px x 71 frames (about 29 MB once decoded).

## Build and test

The SDK sits next to this folder (`../mpc-plugin-builder-sdk`).

```
python3 ../mpc-plugin-builder-sdk/tools/build.py .
../mpc-plugin-builder-sdk/.sdk-tools/host_sim build/native/echo-line.dylib test --seconds 3
tests/run.sh
```

- `build.py` compiles the native test library plus the arm32 and arm64 libraries, copies the skin from `skins/` and validates `build/Jan Nehring - VST - Echo Line/`.
- `host_sim` is the SDK's MPC host simulator (block sizes, parameter sweeps, state round trip, in-place processing, CPU).
- `tests/run.sh` measures, at 120 BPM: the Time line and its marks, the echo time of every machine to the sample, Sync snapping, bit-exact dry signal in Send and at Mix 0 %, Throw, the pitch staying (Digital) or bending (Tape) while Time moves, no clicks, Freeze and its Feedback switch, the colour memory, Tap, the whole capture workflow (arm, record a 1/16, freeze, Pitch +12, Speed 1/2, Voices, Length, fade, unfreeze), Feedback 150 % with all colours at 100 % for every machine, random parameter jumps with block sizes from 1 to 512 frames, and desktop CPU. It writes listening files to `build/tests/`: a 120 BPM loop through each machine with Time gliding, and the capture workflow.

Memory: about 4 MB of delay memory (2 x 2^19 floats) and about 1 MB for pitch shifters and diffusers, allocated in `prepare()`. CPU on the desktop: well under 1 % of real time for every machine; on the MPC it still has to be measured.
