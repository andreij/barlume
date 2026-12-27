/*
 * lume_editor.h – how a host's Editor view shows the 39 parameters: a card per page of the device, one line under its
 * title, and a help line per parameter (120 characters at most). Words only: nothing here reaches the sound or the
 * display.
 */
#ifndef LUME_EDITOR_H
#define LUME_EDITOR_H
#include "lume_params.h"

static const char *const ED_GROUP[NPARAM] = {
  [PR_FRACTAL] = "PLAY", [PR_WEAR] = "PLAY", [PR_COLOUR] = "PLAY", [PR_HOLD] = "PLAY", [PR_CANVAS] = "PLAY", [PR_OCTAVE] = "PLAY",
  [PR_DRONE] = "LAYERS", [PR_PAD] = "LAYERS", [PR_MELODY] = "LAYERS", [PR_NOISE] = "LAYERS",
  [PR_VOICE] = "TIMBRE", [PR_TONE] = "TIMBRE", [PR_SOFT] = "TIMBRE", [PR_AIR] = "TIMBRE",
  [PR_RUNDOWN] = "SPRING", [PR_REST] = "SPRING", [PR_MOOD_RETURN] = "SPRING", [PR_SAG] = "SPRING", [PR_REWIND] = "SPRING",
  [PR_SHAPE] = "HARMONY", [PR_CHANGE] = "HARMONY", [PR_ROAM] = "HARMONY", [PR_HOME] = "HARMONY",
  [PR_DENSITY] = "MELODY", [PR_PHRASE] = "MELODY", [PR_FALL] = "MELODY", [PR_LEAP] = "MELODY",
  [PR_REV_SIZE] = "SPACE", [PR_REV_MIX] = "SPACE", [PR_SHIMMER] = "SPACE", [PR_TAPE] = "SPACE",
  [PR_DLY_TIME] = "ECHO", [PR_DLY_FB] = "ECHO", [PR_DLY_MIX] = "ECHO", [PR_DLY_TONE] = "ECHO",
  [PR_TEMPO] = "TIME", [PR_SYNC] = "TIME", [PR_KEYS] = "TIME", [PR_MIDI_OUT] = "TIME",
};

static const vibe_card ED_CARDS[] = {
  { "PLAY",    12, "On the device: encoder 1 = WIND the spring, 2 = MOOD, 3 = FRACTAL, 4 = WEAR" },
  { "LAYERS",  6,  "The four players and how loud each one is" },
  { "TIMBRE",  6,  "What the voices are made of" },
  { "SPRING",  6,  "How long it runs, and how it falls asleep" },
  { "HARMONY", 6,  "How the light moves from chord to chord" },
  { "MELODY",  6,  "How the phrases are written" },
  { "SPACE",   6,  "The reverb and the tape" },
  { "ECHO",    6,  "The tape echo, in time with the music" },
  { "TIME",    6,  "Tempo, the DAW's clock, keys and MIDI out" },
};

static const char *const ED_HELP[NPARAM] = {
  [PR_FRACTAL] = "How intricate the picture and all four players are, together",
  [PR_WEAR] = "Age of the machine: wow, warp, hiss and missed notes",
  [PR_COLOUR] = "The scale the melody and the pads play",
  [PR_HOLD] = "Keeps the spring wound, so the music never falls asleep",
  [PR_CANVAS] = "Long exposure: the light stays and slowly builds a picture",
  [PR_OCTAVE] = "Octave of the keys and pads",
  [PR_DRONE] = "Level of the drone: root and fifth, very slow",
  [PR_PAD] = "Level of the pad: the chord, long and soft",
  [PR_MELODY] = "Level of the melody: the phrases",
  [PR_NOISE] = "Level of the noise: air, breath, tape",
  [PR_VOICE] = "The melody's timbre",
  [PR_TONE] = "Dark to bright voices",
  [PR_SOFT] = "The pad's attack and glide, in seconds",
  [PR_AIR] = "The noise's colour",
  [PR_RUNDOWN] = "Time from fully wound to asleep",
  [PR_REST] = "The mood it drifts back to: dark on the left, bright on the right",
  [PR_MOOD_RETURN] = "How fast the mood drifts back after you turn it",
  [PR_SAG] = "How far the pitch sinks as the spring runs down",
  [PR_REWIND] = "ON: after 20 seconds asleep it winds itself up again",
  [PR_SHAPE] = "The ratio of the light's orbits",
  [PR_CHANGE] = "Bars per chord",
  [PR_ROAM] = "How far the harmony wanders from home",
  [PR_HOME] = "The key it comes back to; a key you press moves it",
  [PR_DENSITY] = "How many notes the melody plays",
  [PR_PHRASE] = "Low: phrases repeat. High: they vary",
  [PR_FALL] = "How much the lines fall through the octaves",
  [PR_LEAP] = "How often the melody leaps upwards",
  [PR_REV_SIZE] = "Size of the reverb's room",
  [PR_REV_MIX] = "Reverb level",
  [PR_SHIMMER] = "An octave-up glow in the reverb",
  [PR_TAPE] = "Warmth and gentle saturation",
  [PR_DLY_TIME] = "Echo time as a note value",
  [PR_DLY_FB] = "How many times the echo repeats",
  [PR_DLY_MIX] = "Echo level",
  [PR_DLY_TONE] = "Dark to bright repeats",
  [PR_TEMPO] = "Beats per minute when no DAW leads",
  [PR_SYNC] = "FOLLOW: tempo and bars from the DAW while it plays. FREE: its own tempo",
  [PR_KEYS] = "MOVE: a key plays and moves the home there. PLAY: it only plays",
  [PR_MIDI_OUT] = "What goes out as MIDI: nothing, the melody, or all layers",
};

static void editor_init(void) {   /* after vibe_params */
  vibe_param_groups(ED_GROUP);
  vibe_editor_cards(ED_CARDS, sizeof ED_CARDS / sizeof ED_CARDS[0]);
  vibe_editor_accent(0x1FE0C4);
  vibe_editor_control(PR_REST, VIBE_CTL_BIPOLAR);
  vibe_editor_control(PR_HOLD, VIBE_CTL_TOGGLE); vibe_editor_control(PR_CANVAS, VIBE_CTL_TOGGLE); vibe_editor_control(PR_REWIND, VIBE_CTL_TOGGLE);
  for (int i = 0; i < NPARAM; i++) vibe_param_help(i, ED_HELP[i]);
}

#endif
