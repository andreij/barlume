/*
 * lume_shared.h – the two-flow contract. VIBE_PARALLEL_AUDIO: the audio flow may run beside events and draw.
 * Everything shared is a 32-bit value with ONE writer, or a single-producer / single-consumer ring:
 *   writer: data, VIBE_RELEASE(), counter + 1        reader: counter, VIBE_ACQUIRE(), data
 */
#ifndef LUME_SHARED_H
#define LUME_SHARED_H
#include "vibe.h"
#include "lume_params.h"

/* ---- control → audio -------------------------------------------------------------------------------------------- */
static volatile float P[NPARAM];              /* the parameter mirror: written by the control flow only, read once a block */
static volatile float wind_total, push_total; /* encoder gestures as running totals: the audio applies the difference */
static volatile uint32_t rq_wind, rq_home, rq_sleep;   /* request counters (F1 wind fully; F2 / DATA pressed go home; F6) */
static volatile int run_on = 1;               /* PLAY 1, STOP 0 */
#define KEY_CHORD_S 0.030f                    /* keys this close together are one chord: key_move (barlume.c) and the walk's undo */

/* req ring: notes and touches. Entry: kind 3 b · note 7 b · vel 7 b · (i+64) 7 b · (j+64) 7 b.
   RQ_MOVE: a key that names the new home (the control flow decided which one and already set `home`); RQ_PLAY: a key
   that only plays (SHIFT, keys = PLAY, or a chord's upper note) or a pad; RQ_OFF: a key or a pad released (its MIDI note
   closes). In RQ_PLAY and RQ_OFF i is 0 for a key and 1 + the pad for a pad, whose release carries no note */
enum { RQ_MOVE = 1, RQ_PLAY = 2, RQ_TOUCH = 3, RQ_OFF = 4 };
#define RQ_N 32
static volatile uint32_t rq_ring[RQ_N], rq_w;
static volatile uint32_t rq_r;                /* read position: written by the audio flow only */

static inline uint32_t rq_pack(int kind, int note, int vel, int i, int j) {
  return (uint32_t)(kind & 7) | (uint32_t)(note & 127) << 3 | (uint32_t)(vel & 127) << 10 |
         (uint32_t)((i + 64) & 127) << 17 | (uint32_t)((j + 64) & 127) << 24;
}
/* control flow: a full ring drops the newest entry (32 notes within one block cannot be played anyway) */
static inline void rq_push(uint32_t v) {
  uint32_t w = rq_w, r = rq_r;
  VIBE_ACQUIRE();                             /* the audio flow is done with every slot before r */
  if (w - r >= RQ_N) return;
  rq_ring[w & (RQ_N - 1)] = v; VIBE_RELEASE(); rq_w = w + 1;
}

/* ---- audio → control -------------------------------------------------------------------------------------------- */
static volatile float sh_energy = 0.85f, sh_mood, sh_dphx, sh_dphy = 0.25f;
static volatile float sh_lx, sh_ly;           /* the pad light (lattice px); sh_cell says which triangle sounds */
static volatile float sh_ox, sh_oy;           /* the orbit's centre: home + the mood's lean along the fifths */
static volatile float sh_host_bpm;            /* the host's tempo while the clock follows it, else 0 */
static volatile uint32_t sh_cell;             /* the sounding chord's cell, packed (cell_pack) */
static volatile uint32_t sh_home;             /* the home cell the walk leans around, packed (its root star breathes) */
static volatile float sh_gust;                /* the noise's gust 0..1 (the dust's wind) */
static volatile uint32_t sh_samples, sh_state;   /* sh_state: ST_SLEEPY = F6's quick run-down */
enum { ST_PLAYING, ST_SLEEPY, ST_ASLEEP };
static volatile float sh_run = 1;             /* STOP brakes it from 1 to 0, PLAY lets it go back to 1 */

/* the drone's breathing (±2 dB on 11 s and 13 s), read off the sample clock by both flows – drone_render at
   its block's end, the halo at sh_samples – so the halo breathes in phase with what is heard, for ever. Each LFO is a
   32-bit phase, samples · step with step = 2^32 / (period · sr) rounded (the period is then right within 0.03 %):
   the product wraps exactly when sh_samples does, so the breathing never jumps, also past 2^32 samples (6.2 h at
   192 kHz) */
#define DRONE_BREATH_L 11.0f
#define DRONE_BREATH_R 13.0f
static uint32_t drone_k[2];   /* the two steps, computed once in vibe_on_init (before either flow runs) and only read
                                 after: both flows use the very same numbers, however each would round */
static void drone_lfo_rate(float sr) {
  drone_k[0] = (uint32_t)(4294967296.0f / (DRONE_BREATH_L * sr) + 0.5f);
  drone_k[1] = (uint32_t)(4294967296.0f / (DRONE_BREATH_R * sr) + 0.5f);
}
static void drone_lfo(uint32_t samples, float *b1, float *b2) {
  *b1 = (float)((samples * drone_k[0]) >> 8) * (1.0f / 16777216.0f);   /* the top 24 bits: exact in a float, < 1 */
  *b2 = (float)((samples * drone_k[1]) >> 8) * (1.0f / 16777216.0f);
}

/* event ring: what the music did, for the picture. Entry: kind 3 b · (i+64) 7 b · (j+64) 7 b · vel 7 b · pc 4 b · level 2 b
   (0 = a note, 1 = its ornament) */
enum { EV_PLUCK = 1, EV_KEY = 2, EV_HOME = 3 };   /* EV_HOME: a key moved home – (i, j) its root star, pc its root */
#define EV_N 64
static volatile uint32_t ev_ring[EV_N], ev_w;

static inline void ev_push(int kind, int i, int j, float vel, int pc, int level) {
  uint32_t w = ev_w, v = (uint32_t)(kind & 7) | (uint32_t)((i + 64) & 127) << 3 | (uint32_t)((j + 64) & 127) << 10 |
                         (uint32_t)((int)(vel * 127) & 127) << 17 | (uint32_t)(pc & 15) << 24 | (uint32_t)(level & 3) << 28;
  ev_ring[w & (EV_N - 1)] = v; VIBE_RELEASE(); ev_w = w + 1;   /* never waits: a reader too far behind skips ahead */
}

#endif
