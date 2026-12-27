/*
 * lume_params.h – the 39 parameters and the page map.
 * The ids and their order are PERMANENT: DAW automation hangs on the id, test scripts address parameters by index.
 * New parameters are only ever appended.
 */
#ifndef LUME_PARAMS_H
#define LUME_PARAMS_H
#include "vibe.h"

enum {
  PR_FRACTAL, PR_WEAR, PR_VOICE, PR_TONE, PR_DRONE, PR_PAD, PR_MELODY, PR_NOISE, PR_SOFT, PR_AIR,
  PR_RUNDOWN, PR_REST, PR_MOOD_RETURN, PR_SAG, PR_SHAPE, PR_CHANGE, PR_ROAM, PR_HOME, PR_COLOUR, PR_DENSITY,
  PR_PHRASE, PR_FALL, PR_LEAP, PR_REV_SIZE, PR_REV_MIX, PR_SHIMMER, PR_TAPE, PR_DLY_TIME, PR_DLY_FB, PR_DLY_MIX,
  PR_DLY_TONE, PR_TEMPO, PR_SYNC, PR_KEYS, PR_MIDI_OUT, PR_HOLD, PR_CANVAS, PR_OCTAVE, PR_REWIND,
  NPARAM
};

static const char *const CH_VOICE[] = { "TIN", "GLASS", "REED", "TAPE" };
static const char *const CH_SHAPE[] = { "1:2", "2:3", "3:4", "3:5", "4:5", "5:7", "7:9" };
static const char *const CH_CHANGE[] = { "1 BAR", "2 BARS", "4 BARS", "8 BARS" };
static const char *const CH_HOME[] = { "C min", "C# min", "D min", "D# min", "E min", "F min",
                                       "F# min", "G min", "G# min", "A min", "A# min", "B min" };
static const char *const CH_COLOUR[] = { "TRIAD", "PENTA", "INSEN", "HIRAJOSHI" };
static const char *const CH_DLY_TIME[] = { "1/16", "1/8", "1/8D", "1/4", "1/4D", "1/2" };
static const char *const CH_SYNC[] = { "FREE", "FOLLOW" };
static const char *const CH_KEYS[] = { "MOVE", "PLAY" };
static const char *const CH_MIDI[] = { "OFF", "MELODY", "ALL" };
static const char *const CH_OFFON[] = { "OFF", "ON" };

/* 0…1 values carry no unit: the Editor prints the raw value, and "0.35 %" would read as a third of a percent */
static const vibe_param PARAMS[NPARAM] = {
  { "fractal",     "Fractal",   0, 1,    0.35f, "",    0, 0 },
  { "wear",        "Wear",      0, 1,    0.15f, "",    0, 0 },
  { "voice",       "Voice",     0, 3,    0,     "",    4, CH_VOICE },
  { "tone",        "Tone",      0, 1,    0.5f,  "",    0, 0 },
  { "mix_1_level", "Drone",     0, 1,    0.55f, "",    0, 0 },
  { "mix_2_level", "Pad",       0, 1,    0.6f,  "",    0, 0 },
  { "mix_3_level", "Melody",    0, 1,    0.7f,  "",    0, 0 },
  { "mix_4_level", "Noise",     0, 1,    0.3f,  "",    0, 0 },
  { "soft",        "Soft",      0.5f, 8, 3,     "s",   0, 0 },
  { "air",         "Air",       0, 1,    0.5f,  "",    0, 0 },
  { "rundown",     "Run time",  30, 600, 180,   "s",   0, 0 },
  { "rest",        "Rest mood", -1, 1,   0,     "",    0, 0 },
  { "mood_return", "Return",    2, 120,  28,    "s",   0, 0 },
  { "sag",         "Sag",       0, 1,    0.5f,  "",    0, 0 },
  { "shape",       "Shape",     0, 6,    1,     "",    7, CH_SHAPE },
  { "change",      "Change",    0, 3,    2,     "",    4, CH_CHANGE },
  { "roam",        "Roam",      0, 1,    0.5f,  "",    0, 0 },
  { "home",        "Home",      0, 11,   9,     "",    12, CH_HOME },
  { "colour",      "Colour",    0, 3,    2,     "",    4, CH_COLOUR },
  { "density",     "Density",   0, 1,    0.5f,  "",    0, 0 },
  { "phrase",      "Phrase",    0, 1,    0.35f, "",    0, 0 },
  { "fall",        "Fall",      0, 1,    0.5f,  "",    0, 0 },
  { "leap",        "Leap",      0, 1,    0.5f,  "",    0, 0 },
  { "rev_size",    "Size",      0, 1,    0.6f,  "",    0, 0 },
  { "rev_mix",     "Reverb",    0, 1,    0.35f, "",    0, 0 },
  { "shimmer",     "Shimmer",   0, 1,    0.25f, "",    0, 0 },
  { "tape",        "Tape",      0, 1,    0.35f, "",    0, 0 },
  { "dly_time",    "Echo time", 0, 5,    4,     "",    6, CH_DLY_TIME },
  { "dly_fb",      "Feedback",  0, 0.9f, 0.45f, "",    0, 0 },
  { "dly_mix",     "Echo mix",  0, 1,    0.25f, "",    0, 0 },
  { "dly_tone",    "Echo tone", 0, 1,    0.4f,  "",    0, 0 },
  { "tempo",       "Tempo",     40, 160, 72,    "BPM", 121, 0 },
  { "sync",        "Sync",      0, 1,    1,     "",    2, CH_SYNC },
  { "keys",        "Keys",      0, 1,    0,     "",    2, CH_KEYS },
  { "midi_out",    "MIDI out",  0, 2,    1,     "",    3, CH_MIDI },
  { "hold",        "Hold",      0, 1,    0,     "",    2, CH_OFFON },
  { "canvas",      "Canvas",    0, 1,    0,     "",    2, CH_OFFON },
  { "octave",      "Octave",    -2, 2,   0,     "oct", 5, 0 },
  { "rewind",      "Rewind",    0, 1,    1,     "",    2, CH_OFFON },   /* asleep 20 s: it winds itself; no sleep mid-song */
};

/* the pages: BARLUME, then the sub-pages behind K1–K6 (K1 and K5 hold two pages each, pressed again = the other one) */
enum { PG_LUME, PG_LAYERS, PG_TIMBRE, PG_SPRING, PG_HARMONY, PG_MELODY, PG_SPACE, PG_ECHO, PG_TIME, NPAGES };
static const char *const PAGE_NAME[NPAGES] = { "BARLUME", "LAYERS", "TIMBRE", "SPRING", "HARMONY", "MELODY", "SPACE",
                                               "ECHO", "TIME" };
static const int PAGE_GROUP[NPAGES] = { -1, 0, 0, 1, 2, 3, 4, 4, 5 };   /* which K key (0..5) */
static const int GROUP_PAGE[6][2] = { { PG_LAYERS, PG_TIMBRE }, { PG_SPRING, PG_SPRING }, { PG_HARMONY, PG_HARMONY },
                                      { PG_MELODY, PG_MELODY }, { PG_SPACE, PG_ECHO }, { PG_TIME, PG_TIME } };

/* a sub-page's four values: what each encoder turns, how the strip shows it, what HOME says.
   BARLUME's four are gestures and drawn by barlume.c, so its row stays empty. */
enum { FM_PCT, FM_CHOICE, FM_INT, FM_SEC, FM_SEC1, FM_MMSS, FM_SIGNED };   /* 55% · TIN · 72 · 28 s · 3.0 s · 3:00 · +0.00 */
enum { BC_PLAIN, BC_REST, BC_DRONE, BC_PAD, BC_MELODY, BC_NOISE };        /* the bar's colour (layers in their colour) */
typedef struct { const char *cap; uint8_t param, fmt, bar; float step; const char *help; } page_col;
/* step: per detent for the continuous values (REST spans −1…1, so 0.04 = the 50 detents of a 0…1 value at
   0.02); FM_CHOICE and FM_INT move by whole steps, detent fractions adding up */
static const page_col PAGE_COLS[NPAGES][4] = {
  [PG_LAYERS] = {
    { "DRONE",    PR_DRONE,  FM_PCT,    BC_DRONE,  0.02f, "DRONE: root and fifth, very slow" },
    { "PAD",      PR_PAD,    FM_PCT,    BC_PAD,    0.02f, "PAD: the chord, long and soft" },
    { "MELODY",   PR_MELODY, FM_PCT,    BC_MELODY, 0.02f, "MELODY: the phrases" },
    { "NOISE",    PR_NOISE,  FM_PCT,    BC_NOISE,  0.02f, "NOISE: air, breath, tape" } },
  [PG_TIMBRE] = {
    { "VOICE",    PR_VOICE,  FM_CHOICE, BC_PLAIN,  1,     "VOICE: the melody's timbre (as B)" },
    { "TONE",     PR_TONE,   FM_PCT,    BC_PLAIN,  0.02f, "TONE: dark - bright voices" },
    { "SOFT",     PR_SOFT,   FM_SEC1,   BC_PLAIN,  0.25f, "SOFT: the pad's attack and glide" },
    { "AIR",      PR_AIR,    FM_PCT,    BC_PLAIN,  0.02f, "AIR: the noise's colour" } },
  [PG_SPRING] = {
    { "RUN",      PR_RUNDOWN, FM_MMSS,  BC_PLAIN,  10,    "RUN: time from fully wound to asleep" },
    { "REST",     PR_REST,   FM_SIGNED, BC_REST,   0.04f, "REST: the mood it drifts back to" },
    { "RETURN",   PR_MOOD_RETURN, FM_SEC, BC_PLAIN, 2,    "RETURN: how fast the mood drifts back" },
    { "SAG",      PR_SAG,    FM_PCT,    BC_PLAIN,  0.02f, "SAG: the pitch sinks as it runs down" } },
  [PG_HARMONY] = {
    { "CHANGE",   PR_CHANGE, FM_CHOICE, BC_PLAIN,  1,     "CHANGE: bars per chord" },
    { "ROAM",     PR_ROAM,   FM_PCT,    BC_PLAIN,  0.02f, "ROAM: how far the harmony wanders" },
    { "HOME",     PR_HOME,   FM_CHOICE, BC_PLAIN,  1,     "HOME: the key it comes back to" },
    { "SHAPE",    PR_SHAPE,  FM_CHOICE, BC_PLAIN,  1,     "SHAPE: the orbits' ratio (as DATA)" } },
  [PG_MELODY] = {
    { "DENSITY",  PR_DENSITY, FM_PCT,   BC_PLAIN,  0.02f, "DENSITY: how many notes" },
    { "PHRASE",   PR_PHRASE, FM_PCT,    BC_PLAIN,  0.02f, "PHRASE: repeat - vary" },
    { "FALL",     PR_FALL,   FM_PCT,    BC_PLAIN,  0.02f, "FALL: lines falling through octaves" },
    { "LEAP",     PR_LEAP,   FM_PCT,    BC_PLAIN,  0.02f, "LEAP: wide leaps up" } },
  [PG_SPACE] = {
    { "SIZE",     PR_REV_SIZE, FM_PCT,  BC_PLAIN,  0.02f, "SIZE: the reverb's room" },
    { "REVERB",   PR_REV_MIX, FM_PCT,   BC_PLAIN,  0.02f, "REVERB: reverb level" },
    { "SHIMMER",  PR_SHIMMER, FM_PCT,   BC_PLAIN,  0.02f, "SHIMMER: an octave-up glow in the reverb" },
    { "TAPE",     PR_TAPE,   FM_PCT,    BC_PLAIN,  0.02f, "TAPE: warmth and gentle saturation" } },
  [PG_ECHO] = {
    { "TIME",     PR_DLY_TIME, FM_CHOICE, BC_PLAIN, 1,    "TIME: echo as a note value" },
    { "FEEDBACK", PR_DLY_FB, FM_PCT,    BC_PLAIN,  0.02f, "FEEDBACK: how many repeats" },
    { "MIX",      PR_DLY_MIX, FM_PCT,   BC_PLAIN,  0.02f, "MIX: echo level" },
    { "TONE",     PR_DLY_TONE, FM_PCT,  BC_PLAIN,  0.02f, "TONE: dark - bright repeats" } },
  [PG_TIME] = {
    { "TEMPO",    PR_TEMPO,  FM_INT,    BC_PLAIN,  1,     "TEMPO: BPM when no host clock leads" },
    { "SYNC",     PR_SYNC,   FM_CHOICE, BC_PLAIN,  1,     "SYNC: FREE, or FOLLOW the host clock" },
    { "KEYS",     PR_KEYS,   FM_CHOICE, BC_PLAIN,  1,     "KEYS: MOVE the home and play, or PLAY" },
    { "MIDI",     PR_MIDI_OUT, FM_CHOICE, BC_PLAIN, 1,    "MIDI out: OFF, the MELODY or ALL layers" } },
};
/* the HOME row of a two-page group: what pressing its K key again opens */
static const char *const PAGE_AGAIN[NPAGES][2] = {
  [PG_LAYERS] = { "K1 again", "TIMBRE: voice, tone, soft, air" }, [PG_TIMBRE] = { "K1 again", "LAYERS: the four levels" },
  [PG_SPACE] = { "K5 again", "ECHO: the delay" },                   [PG_ECHO] = { "K5 again", "SPACE: the reverb" },
};

#endif
