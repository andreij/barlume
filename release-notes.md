# BARLUME v1.0.0

The first release, for the VIBE Box Challenge.

BARLUME is an ambient quartet with a spring inside. It wanders a lattice of chords, draws its path in light, and falls asleep when
the spring has run down.

**To play it:** drop `barlume.zip` onto the VIBE FM VST window, or `barlume.wasm` onto the device in the
[Playground](https://play.thefirmwarehub.com/). It plays by itself; HOME shows what every control does.

## What is in it

- a drone, a pad, a melody and noise, with reverb, shimmer and a tape echo
- four gestures on the playing page: WIND, MOOD, FRACTAL, WEAR
- 4 melody voices, 4 scales, 12 home keys; a key press moves the harmony
- 16 pads that play the chosen scale, with velocity, without moving the harmony
- CANVAS, a long exposure of everything it plays
- DAW sync, MIDI out on three channels, 39 automatable parameters

## Good to know

**It falls asleep on purpose.** After about three minutes without winding it goes quiet, and 20 seconds later it winds itself
halfway. HOLD keeps it awake, and RUN on the SPRING page makes the spring last up to 10 minutes. To let it sleep until you
wind it, set the parameter Rewind to OFF in the DAW; it has no control on the device.

**It plays on when the DAW stops**, at its own tempo. STOP on the device silences it. Keys and pads still sound then.

**Size in a DAW project.** BARLUME uses 5.3 MiB of memory. VIBE FM VST saves a device's memory with the project, so expect each
BARLUME to add about that much to the project or preset.

**What a saved project brings back.** All 39 parameters: levels, home, scale, voice, HOLD, CANVAS and the rest. The picture
starts afresh, so a CANVAS you like is worth a screenshot. Do not count on finding the same chord or phrase either; to keep a
moment, record its audio or its MIDI.

**Every fresh start opens with the same music.** Turn MOOD or press a key, and it goes elsewhere.

**New homes are always minor.** The harmony passes through major chords on its way.

**Not used:** audio in, CV and gate, the stage. Pitch bend, aftertouch and the sustain pedal are ignored.

**Where it has been tested.** With the SDK's own tools, at 44.1, 48, 96 and 192 kHz, and with simulated DAW playback; in
the Playground in Chrome, and in the plugin in GarageBand. It has not been tried on VIBE hardware yet. If something is wrong, please open an issue.

Built with the VIBE FM SDK. The licence is in `LICENSE`, credits in `CREDITS.md`.
