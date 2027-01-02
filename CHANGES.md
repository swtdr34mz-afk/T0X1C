# T0X1C – changes

The newest first. To release a new version: raise the number in VERSION and put its notes here under
"## <the new number>". After the merge into main the release is made by itself (build.yml), the
downloads are built into it, and the Discord post follows.

## Unreleased

## 1.6
- Closing the plugin window while a menu is open no longer risks a crash <!-- no-announce -->

## 1.5
- The window opens a little smaller the first time, so it leaves room for the DAW. The size you set yourself stays. <!-- no-announce -->

## 1.4
- Preview sounds: drums play in the middle; the kick on the first track was panned to the left

## 1.3
- Fix: knobs and the mouse wheel send the DAW one clean automation move each (no stuck touch, no jagged curve); trackpad scrolling no longer races; the phone remote keeps the order of quick moves. <!-- no-announce -->

## 1.2
- Windows: no longer needs the Visual C++ runtime installed – fixes the plugin not showing up in some DAWs (e.g. Ableton Live on Windows 10). <!-- no-announce -->

## 1.1.6
- New: a small Ko-fi button behind the version. <!-- no-announce -->

## 1.1.5
- Fix: MIDI Learn now writes clean automation (no host calls from the audio thread). <!-- no-announce -->

## 1.1.4
- Fix: INIT is really blank now - the STOCH track stays silent until you turn up its DENSITY. (Thanks IcedQuinn for the report!)
- Fix: clicking a lit note turns it off and a drag after that does nothing; dragging only sets the gate length on a note you just lit. (Thanks IcedQuinn for the report!)

## 1.1.3
<!-- no-announce -->
Mac: the installer now puts the VST3 into VST3/SWTDR34MZ, next to the other swtdr34mz plugins, and removes an older copy lying directly in VST3.

## 1.1.2
Fix: T0X1C no longer opens huge the first time on a big (4K) screen. It opens at its own size, and only smaller where the screen is too small for it. A window size left over from 1.1.0/1.1.1 larger than that is forgotten once; after that it keeps the size you give it.
Faster phone remote: what you do on the phone reaches T0X1C sooner, and the phone shows changes (playing, scenes, mutes) about three times as quickly.

## 1.1.1
<!-- no-announce -->
Fix: the phone remote connects at once - a phone browser's spare connections no longer hold it up, so no more scanning the QR code twice. The PHONE panel now says that Windows and the phone each ask once about network access.

## 1.1.0
New: PHONE REMOTE. Click PHONE in the header, switch it on and scan the QR code with your phone (same Wi-Fi). The phone gets PLAY, FILL (held), FLOW, PANIC, the eight scenes and the mutes and solos of all eight tracks - nothing to install. Every T0X1C in a project has its own code. Windows may ask once about network access: allow it for private networks.
New: your own phone page: tap EDIT on the phone to choose what is on it - hide controls, add any other control of the plugin, move and rename them, pick knob, fader or list and make your own tabs. Saved on this computer; DEFAULT brings the original page back.
New: a Mac installer (.pkg): VST3, AU and the app go where they belong, no Terminal step.
T0X1C now opens as large as your screen allows the first time; after that it keeps the size you left it at.

## 1.0.0
The first T0X1C: a performance step sequencer in the spirit of the OXI One MKII, built for the DAW.
- Eight sequencers, each with its own length (1–64 steps), rate (1/32 to 2 bars, triplets, dotted), direction and swing: polymeter out of the box. Eight patterns per track, eight scenes.
- Five modes: MONO, POLY (up to 6 notes a step), CHORD (smart chords that stay in key, inversions, open voicings, strum), DRUM (8 lanes) and STOCH (notes from weights, density, and a CHANGE amount from a locked loop to always new).
- Per step: velocity, gate (ties up to 16 steps), probability, conditions (1:2 … 8:8, FILL, FIRST, PRE), micro timing, ratchets with a velocity ramp and acceleration, and an accumulator that walks the note (or a drum's velocity) every cycle.
- HARMONIZE: a track follows the chords of another track. Everything snaps to what the chords play.
- FLOW: hold it (or latch it) and every track does its own trick: ratchets, reverse, octave, half or double speed, stutter, random, mute. FILL plays the FILL steps.
- Four mod lanes (any CC, pitch bend, aftertouch) and an LFO per track.
- GEN: Euclid, random melodies in key, mutate, drum patterns, chord progressions, shift, reverse, double, half.
- Made for the DAW: drag a pattern (or all tracks) straight onto a DAW track as a MIDI clip. REC records what you play (live or step by step), CAPTURE turns what you just played into a pattern. Scenes switch from automation or from notes on channel 16. Probability and STOCH play the same on every playback: what you hear is what you bounce. A built-in preview sound, so it plays the moment it is loaded. Undo and redo.
- BR41NROD link: tracks play your BR41NROD devices by name. MIDI clock out in the standalone.
- The look: flat and black, colour blocks framed by rounded elbows, tall condensed type; every track has its own colour, from its block to its pads and the encoders' bars. Section zoom (click a section's name), the window size is kept, right-click an automatable encoder (the small square) for MIDI learn.
- 7 factory projects. VST3 for Windows, the Mac and Linux, AU, LV2, the standalone app on the Mac and Linux.
