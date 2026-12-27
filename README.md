# BARLUME

**A wind-up ambient quartet wanders a lattice of chords and draws its path in light.**

![The playing page: the mood has just been turned from teal to amber, and the older light still glows green](screenshots/1-playing.png)

*Barlume* is Italian for a glimmer, a faint light.

BARLUME is a native Vibe: an instrument for VIBE FM, written in C. Four players share one harmony: a drone, a pad, a melody and
a breath of noise. Every triangle on the display is a chord, and every corner is a note. The lit triangle is the chord you
hear; when the harmony moves, the light glides to a triangle nearby.

A spring drives it all, as in a music box. It runs for about three minutes, and as it runs down the music slows, sinks in
pitch and thins out. Then it plays one last hesitant note and falls asleep on its home chord. Wind it up again, or wait:
after 20 seconds asleep it winds itself.

## Try this first

1. **Listen.** It plays as soon as it starts.
2. **Turn encoder 2, MOOD.** To the left it goes dark and violet, to the right bright and amber. Let go, and it drifts back.
3. **Press a key.** Its note sounds at once, and the harmony sets off for a new home there. The pads play along and leave the
   harmony where it is.
4. **Turn encoder 3, FRACTAL,** all the way up. The picture and all four players become more intricate together.
5. **Press F4, CANVAS,** and change the mood now and then. The light stays, as in a long exposure.
6. **Keep it going.** F1 winds the spring fully; F3, HOLD, keeps it awake.

![CANVAS after 40 seconds and three moods: amber, violet and teal light in one picture](screenshots/2-canvas.png)

## VIBE features used

- **The 480 × 320 colour display.** The picture shows what plays: the comet is the drone, the white point is the pad, a
  firefly hops to the star of every melody note, and the noise is the wind that carries the fine lines of dust.
- **Four encoders, A, B and DATA**, with their rings. The whole instrument can be played from the knobs.
- **The extra memory.** 1.9 MB for the light, 2.3 MB for a stereo tape echo.
- **The DAW's song position and tempo.** Chords change on the song's bar lines, notes and echo keep its time.
- **MIDI out on three channels**: melody, pad and drone. **39 automatable parameters.**
- **The Editor view**, in the plugin and the web player: a card for every page, with a line that explains it and a tooltip on
  each control.
- **Keys, pads and MIDI in, with velocity.** A key plays a note and moves the music. The 16 pads play the melody's scale and
  light up to show it, the home's notes brighter.
- **Touch and FOCUS.** Tap a star, a chip or a tab, drag a value, or reach every control with DATA and ENTER.

## Controls

### On every page

| Control | What it does |
|---|---|
| Encoders 1–4 | the four values at the bottom of the display |
| A | the melody's scale: TRIAD, PENTA, INSEN, HIRAJOSHI |
| B | the melody's voice: TIN, GLASS, REED, TAPE |
| DATA | SHAPE: the curve the comet flies, from 1:2 to 7:9. Pressed: go home |
| F1 WIND | wind the spring fully |
| F2 GO HOME | the mood returns to rest, the harmony walks home |
| F3 HOLD | the spring stops running down |
| F4 CANVAS | the light fades much more slowly: half of it is left after 90 seconds |
| F5 CLEAR | wipe the light |
| F6 SLEEP | run down in a few seconds and fall asleep |
| Keys, MIDI in | the note sounds at once and becomes the new home (a minor chord) |
| SHIFT + key | only play the note |
| Pads | only play: the scale chosen with A, rising from the home at the bottom left; the highest come down an octave (TRIAD: the notes of the home chord) |
| − / + | the octave of the melody, the keys and the pads, two down to two up |
| STOP, PLAY | brake to silence; let go again |
| K1–K6 | the pages below; K1 and K5 again: their second page |
| RETURN | back to the playing page |
| HOME | what every control does on this page |
| DATA or ENTER, held | FOCUS: walk to any control on the display with DATA, use it with ENTER |
| Tap the picture | the star rings and the mood leans that way: dark to the left, bright to the right |

![A key has just been pressed: a ripple runs out from the new home](screenshots/4-key.png)

### The pages

| Page | Encoder 1 | Encoder 2 | Encoder 3 | Encoder 4 |
|---|---|---|---|---|
| **Playing page** | WIND: wind the spring, or let it go | MOOD: dark to bright; it drifts back | FRACTAL: how intricate everything is | WEAR: wow, hiss, crackle, late and missed notes |
| **K1 LAYERS** | DRONE | PAD | MELODY | NOISE |
| **K1 again, TIMBRE** | VOICE (as B) | TONE: dark to bright | SOFT: the pad's attack | AIR: the noise's colour |
| **K2 SPRING** | RUN: 30 seconds to 10 minutes | REST: the mood it returns to | RETURN: how fast | SAG: how far the pitch sinks |
| **K3 HARMONY** | CHANGE: 1 to 8 bars a chord | ROAM: how far it wanders | HOME: the key | SHAPE (as DATA) |
| **K4 MELODY** | DENSITY: how many notes | PHRASE: repeat or vary | FALL: octaves falling | LEAP: wide leaps up |
| **K5 SPACE** | SIZE | REVERB | SHIMMER: an octave above | TAPE: warmth |
| **K5 again, ECHO** | TIME: a note value | FEEDBACK | MIX | TONE |
| **K6 TIME** | TEMPO: 40 to 160 | SYNC: FREE or FOLLOW | KEYS: MOVE or PLAY | MIDI: OFF, MELODY or ALL |

With KEYS on PLAY, keys never move the harmony, and a tapped star sounds too.

![The LAYERS page: the picture goes on behind it](screenshots/5-layers-page.png)

### What FRACTAL does

The melody answers some of its notes with a small copy of its own motif, an octave higher and twice as fast. The pad's voices
beat against each other, the drone wavers and the noise flutters. On the display the comet's tail splits into strands, the lit
triangle fills with smaller triangles and the fine lines curl. The chords and the melody's own line stay the same.

![FRACTAL at 100 %: rings from a played chord](screenshots/3-fractal.png)

## In a DAW

**SYNC is on FOLLOW from the start.** While the DAW plays, BARLUME takes its tempo and its bars. If you loop fewer bars than
CHANGE asks for, the chord changes once every time round. It tires, but it does not fall asleep by itself in the middle of a
song. When the DAW stops, BARLUME plays on at its own TEMPO. On FREE it ignores the DAW's clock.

**MIDI out** can be recorded or sent to other instruments:

| Channel | What | MIDI set to |
|---|---|---|
| 1 | the melody, and the keys and pads you play | MELODY (default) or ALL |
| 2 | the pad: three held notes; on a chord change only the notes that move | ALL |
| 3 | the drone: root and fifth, held | ALL |

What a DAW project keeps, and what it does not, is in the release notes.

## Install

Download `barlume.zip` from the [release](https://github.com/andreij/barlume/releases/tag/v1.0.0) and drop it onto the VIBE FM VST window, or drop
`barlume.wasm` onto the device in the [Playground](https://play.thefirmwarehub.com/).

## Build from source

You need Zig 0.13.0 and the VIBE FM SDK. From an empty folder:

```sh
git clone https://github.com/Vibe-FM-SDK/vibe-fm-sdk
git -C vibe-fm-sdk checkout bf4b58f          # the version this was built with
git clone https://github.com/andreij/barlume barlume
sh vibe-fm-sdk/tools/build.sh "$PWD/barlume/firmware/barlume"
```

The result is `vibe-fm-sdk/build/barlume.wasm` and `barlume.zip`. To check it (Node 18 or later):

```sh
node vibe-fm-sdk/tools/vibe-check.mjs vibe-fm-sdk/build/barlume.wasm
```

The code is in `firmware/barlume/`. Start reading at `barlume.c`. [`barlume.cheat.html`](barlume.cheat.html) is a cheat
sheet for the web player's box beside the device.

## Licence and credits

MIT, see `LICENSE`. Every sound is computed while it plays: there are no samples. Details in [CREDITS.md](CREDITS.md).

Built with the VIBE FM SDK. "VIBE FM" is a trademark of Sven Trogus.
