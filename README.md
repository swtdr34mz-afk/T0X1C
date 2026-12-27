# T0X1C · SWTD AUDIO

**A performance step sequencer for your DAW.** The workflow people love the OXI One MKII for (chords that
everything else follows, accumulators, ratchets, FLOW, generative modes), rebuilt for the computer and taken
further: drag patterns straight into your DAW as MIDI clips, capture what you just played, switch scenes
from automation, and get the same "random" on every bounce. Spoken "toxic". Free.

![T0X1C](docs/t0x1c.png)

**Download:** [Releases](https://github.com/swtdr34mz-afk/T0X1C/releases) ·
**Bugs & ideas:** [Discord](https://discord.gg/QEp8KqBcdG) · **Support:** [Ko-fi](https://ko-fi.com/swtdr34mz)

VST3 for Windows, macOS and Linux · AU on the Mac · LV2 on Linux · standalone app on the Mac and Linux.

## Getting sound out of it

T0X1C makes MIDI. It loads as an **instrument** with a MIDI output, and it plays a simple **preview sound**
right away, so you hear the pattern before anything is routed (turn it off with PREVIEW on the TRACK or SETUP page).

- **Cubase / Nuendo:** put T0X1C on an instrument track. On the MIDI or instrument track of your synth, set
  the input to *T0X1C – MIDI Out*. Each T0X1C track sends on its own MIDI channel (TRACK page: CHANNEL),
  so one synth per channel.
- **Ableton Live:** T0X1C on a MIDI track; on your synth's track set *MIDI From* to the T0X1C track and pick
  the channel (on the Mac the AU version works the same way).
- **Bitwig, Reaper, Studio One, FL Studio:** route the plugin's MIDI output to your instruments (each DAW
  calls it a little differently: "note receiver", "MIDI output", "MIDI port").
- **Standalone:** Options → Audio/MIDI settings → MIDI output: your interface (or BR41NROD's input).
  T0X1C runs on its own clock (PLAY), SETUP → CLOCK OUT sends MIDI clock to your hardware.

In a DAW T0X1C follows the transport: start, stop, loop and jump, and every track is where it should be.
With the DAW stopped, PLAY runs T0X1C on its own at the DAW's tempo.

## The panel

- **TRACKS** (left): the eight sequencers. Click selects, double-click renames, M / S mute and solo.
- **DISPLAY**: the track, the step you edit, the playheads of all eight tracks. The soft keys below do what
  the page says.
- **GRID**: 16 × 8 pads. The **VIEW** keys decide what it shows:
  - **NOTES:** rows are the notes of the scale (OCT + / – moves them). Click sets a note, click again removes
    it; drag to the right ties it over the next steps. POLY: more notes per step. CHORD: the row is the
    chord's root. DRUM: rows are the 8 lanes. STOCH: the columns are the scale's notes, the height their
    weight; the top row is an optional rhythm.
  - **VEL, GATE, PROB, RATCH, ACCUM, MICRO, MOD:** that value of every step as a bar: click or drag to draw.
  - **PERF:** a row per track: mute, solo, its 8 patterns, transpose –12 … +12. Live.
  - Ctrl / Cmd / right-click on a pad selects steps without changing them; shift-click past the end makes the pattern longer.
- **CONTROL**: twelve encoders, five pages:
  - **TRACK:** mode, length, rate, direction, swing, humanize, transpose, octave, gate %, velocity %, channel, harmonize.
  - **STEP:** note, velocity, gate, probability, condition, micro, ratchet, ramp, acceleration, accumulator and its
    range (CHORD: chord type, inversion, spread, strum). Works on all selected steps.
  - **GEN:** Euclid, random melody, mutate, drums, chord progression, shift, reverse, double, half; STOCH settings.
  - **MOD:** the four mod lanes (CC, pitch bend, aftertouch) and the LFO.
  - **SETUP:** key and scale, scene quantize, tempo (standalone), FLOW effect, KEYS, preview voice, BR41NROD device, seed, preview, thru, clock out.
  Drag or turn the wheel (shift: fine), double-click resets, click an encoder with a ▾ for its list.
  **Right-click** an automatable encoder (the small square in the track's colour: rate, swing, humanize, transpose, octave, gate %, velocity %):
  your DAW's menu for it, with MIDI learn and automation.
- **PERFORM:** **FILL** (hold), **FLOW** (click: on/off, hold: while held), **REC**, **CAPTURE**.
- **STEPS / PATTERNS / SCENES / EDIT:** which 16 steps the grid shows (shift: the pattern that long), the
  track's pattern (it switches on the next bar), the scenes (STORE, then a scene key), copy, paste, clear.
- **TRANSPORT:** PLAY, UNDO, REDO, and **DRAG MIDI**.

Click the name of a section (TRACKS, DISPLAY, GRID, CONTROL, PERFORM) to zoom it; ESC or a click beside it
goes back. The window keeps its size.

## What makes it T0X1C

- **Harmonize:** set a track's HARMONIZE to a CHORD track, and its notes snap to the chord playing right now.
  Write any melody, change the chords, everything follows.
- **Accumulators:** a step walks up (or down) the scale every time the pattern comes round and wraps after its
  range. On drums it ramps the velocity.
- **Ratchets with feel:** up to 8 hits in a step, the velocity ramping up or down, the hits speeding up or
  slowing down like a bouncing ball.
- **Conditions:** 1:2 … 8:8 (plays on the A-th of every B rounds), FIRST, FILL and !FILL, PRE and !PRE.
- **STOCH:** notes drawn from weights you set per scale note. CHANGE 0 is a locked loop (like a Turing
  machine), 100 always new, everything between slowly evolves.
- **FLOW:** each track has its FLOW effect (SETUP page): ratchet x2/x3/x4, reverse, octave up/down, half,
  double, stutter, random, mute. Hold FLOW for a fill, latch it for a section.
- **Polymeter:** every track its own length and rate.

## Made for the DAW

- **DRAG MIDI:** drag it onto a track in your DAW and the selected track (or ALL, one MIDI track each) lands
  there as a clip, 1 to 32 bars (BARS), with every ratchet, accumulator and probability as it played.
  Right-click: save it as a file.
- **The same on every playback:** probability, STOCH and random directions come from the song position and
  the project's seed. Play bar 17 twice and it is the same both times; the bounce is what you heard.
  SETUP → NEW SEED rolls new dice.
- **REC:** with the transport running, what you play goes into the selected track on the nearest step.
  Stopped: step record, each note (or chord) on the next step.
- **CAPTURE:** didn't press REC? Play, then CAPTURE: the last phrase becomes the pattern.
- **Scenes from the DAW:** the *Scene* parameter is automatable, and notes C-2 … G-2 on MIDI channel 16
  start scenes 1–8. Fill and Flow are parameters too, and every track's mute, solo, transpose, octave, swing,
  gate, velocity, humanize and rate.
- **KEYS:** a track with KEYS on is transposed by the notes you play into T0X1C (C3 = as written).
- **THRU:** what you play into T0X1C goes out on the selected track's channel, so your keyboard plays the synth.
- **Undo / redo** for everything you edit.

## BR41NROD link

If [BR41NROD](https://github.com/swtdr34mz-afk/BR41NROD) knows your rig, T0X1C does too: right-click a track
→ *Play a BR41NROD device* (or SETUP → DEVICE). The track takes the device's name and channel, a drum machine
makes it a DRUM track. T0X1C only reads BR41NROD's setlist file; it never changes it.

## Phone remote

**PHONE** in the header (beside the BR41NROD lamp): switch it on and scan the QR code with your phone (same Wi-Fi).
The phone gets PLAY, FILL (held), FLOW, PANIC, the eight scenes and the mutes and solos of all eight tracks - for
playing T0X1C away from the computer. Nothing to install on the phone; *New link* makes old codes stop working.
**EDIT** on the phone makes it your own page: hide controls, add any other control of the plugin, move and rename them, pick knob / fader / list and make your own tabs (saved on this computer; **DEFAULT** brings the original back).

## Projects

The project is saved with your DAW project. **SAVE** keeps it as one of yours
(*Documents / SWTD AUDIO / T0X1C Projects*, `.t0x1c` files, plain text), < and > step through the factory
projects and yours.

Factory: INIT, TOXIC TECHNO, CHORD FOG, ACID WASTE, EUCLID TRIBE, STOCHASTIC RAIN, HAZMAT HOUSE.

## Installing

- **Windows:** copy `T0X1C.vst3` to `C:\Program Files\Common Files\VST3`.
- **macOS:** `T0X1C.vst3` to `~/Library/Audio/Plug-Ins/VST3`, `T0X1C.component` to
  `~/Library/Audio/Plug-Ins/Components`, the app to *Applications*. T0X1C is free and not registered with
  Apple: if macOS says it "is damaged", run `xattr -cr ~/Library/Audio/Plug-Ins/VST3/T0X1C.vst3` (and the
  same for the component or the app) in *Terminal*.
- **Linux:** `T0X1C.vst3` to `~/.vst3`, `T0X1C.lv2` to `~/.lv2`, or start the standalone `T0X1C`.

## Building

Needs CMake 3.22+ and a C++17 compiler. JUCE 8.0.10 is downloaded by itself.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The engine's tests (no JUCE): `cmake -S tests -B build-tests && cmake --build build-tests && build-tests/core_tests`.
A picture of the editor without a window: `-DTX_SNAPSHOT=ON`, then `T0x1cShot out.png`; `T0x1cShot --selftest`
checks sound, MIDI, the state, the MIDI export and capture.

```
core/    the sequencer: model, engine, scales and chords, generators, the text format, factory projects (plain C++)
src/     the plugin: processor (DAW sync, recording, preview sound, MIDI export), editor, look
tests/   the engine's tests
tools/   the editor's picture and the self test
```

## License

MPL-2.0. Font: Barlow Condensed (SIL Open Font License, see `fonts/`).
T0X1C is not affiliated with OXI Instruments; "OXI One" is their trademark.
