/*
 * lume_voices.h – the melody's voice: a modal comb like a music box's, 16 tines x 3 partials, in four VOICEs
 * (TIN = the plain metal comb, GLASS, REED, TAPE) shaped by TONE. The held layers (PAD, DRONE, NOISE) live in
 * lume_layers.h. A render adds a whole block into the caller's buffers; pitch[] carries sag and wow per sample, gain[] the layer's gain per sample (see gain_glide).
 */
#ifndef LUME_VOICES_H
#define LUME_VOICES_H
#include "vibe_dsp.h"
#include "lume_math.h"

/* a layer's gain glides to its target in ~10 ms, sample by sample: neither a level change nor a block of one frame can
   step it (a step is a click) */
static float gain_k;                        /* per-sample glide factor, from the rate (glide_init) */

static void glide_init(float sr) { gain_k = 1 - lm_coef(0.010f, sr); }

static void gain_glide(float *g, float target, float *out, int n) {
  float v = *g;
  for (int i = 0; i < n; i++) { v += (target - v) * gain_k; out[i] = v; }
  *g = vd_absf(v - target) < 1e-7f ? target : v;   /* snaps to the target once within 1e-7: the glide never ends in a denormal tail */
}

/* ---- the tines ---------------------------------------------------------------------------------------------------- */
#define NT 16                               /* tines that take new notes */
#define ND 8                                /* spare slots where a stolen, still ringing tine dies out (no click) */
#define NVOICE 4
#define TINE_TOP 108                        /* the highest note a tine plays (C8): the melody writer's ceiling too */
/* a tine: its pitch, three partials (phase, amplitude), side, release (1 rings; below 1 the extra per-sample release),
   its attack envelope (env rising by einc a sample to 1) and the VOICE it was struck with (its ratios and decays) */
typedef struct { float f, ph[3], a[3], pan, rel, env, einc; int voice; } tine;
static tine T[NT + ND];
/* the VOICE table. TIN is short and dry on purpose. Its decays are the times that vd_coef really gives at 48 kHz when it is
   asked for 1.7 / 0.55 / 0.18 s, because of vd_exp2's error (lume_math.h); at 96 kHz it would give 0.114 / 0.100 / 0.073 s.
   Written out here and used with lm_coef, they are the same at every rate. The other three ring longer. V_GAIN evens out
   their loudness: a longer ring carries more energy for the same strike – set so the four match TIN's rms at TONE 0.5
   within ~0.5 dB (the melody alone, through the room) */
static const float V_RATIO[NVOICE][3] = { { 1, 2.756f, 5.404f }, { 1, 2.32f, 4.25f }, { 1, 2, 3 }, { 1, 1.003f, 2 } };
static const float V_AMP[NVOICE][3] = { { 1, 0.32f, 0.10f }, { 1, 0.45f, 0.20f }, { 1, 0.5f, 0.33f }, { 0.8f, 0.8f, 0.25f } };
static const float V_DEC[NVOICE][3] = { { 0.213f, 0.169f, 0.104f }, { 3.2f, 1.4f, 0.6f }, { 1.2f, 0.9f, 0.6f }, { 2.5f, 2.5f, 1.2f } };
static const float V_ATT[NVOICE] = { 0, 0.003f, 0.040f, 0.120f };
static const float V_GAIN[NVOICE] = { 1, 0.235f, 0.39f, 0.295f };
static float v_dec[NVOICE][3], tin_rel, tin_nyq, tin_sr;   /* per-sample decay and release factors; the highest partial, Hz */

/* how loud a tine still is: its louder partial (the fundamental, or a 2nd partial struck brighter) – one measure for
   stealing, for the spare given up and for skipping a silent tine */
static float tine_level(const tine *t) { return vd_maxf(t->a[0], t->a[1]); }

static void tines_init(float sr) {
  for (int v = 0; v < NT + ND; v++) T[v] = (tine){ 0 };   /* a restored session may bring its ringing tines back: silent here */
  for (int v = 0; v < NVOICE; v++) for (int k = 0; k < 3; k++) v_dec[v][k] = lm_coef(V_DEC[v][k], sr);
  tin_rel = lm_coef(0.003f, sr);
  tin_nyq = 0.45f * sr;
  tin_sr = sr;
}

/* strike a tine with VOICE voice (0..3) and TONE tone (0..1: partials 2-3 x 0.3 + 1.4 tone; the attack click, the
   onset's sharpness, softened by up to 2 ms as TONE falls). The quietest tine is taken; if it still sounds at all, it
   first moves to a spare slot and dies out there in ~3 ms (a ringing tine cut dead is a click). The spare given up is
   the one with the least left to play (every spare has the same release, so the lowest tine_level): a silent one if
   any, else the nearest to silence (8 spares, never a loud cut) */
static void tine_strike(float note, float vel, float pan, int voice, float tone) {
  int q = 0;
  voice = voice < 0 ? 0 : voice >= NVOICE ? NVOICE - 1 : voice;
  for (int v = 1; v < NT; v++) if (tine_level(&T[v]) < tine_level(&T[q])) q = v;
  if (tine_level(&T[q]) >= 0.0005f) {
    int d = NT;
    for (int v = NT + 1; v < NT + ND; v++) if (tine_level(&T[v]) < tine_level(&T[d])) d = v;
    T[d] = T[q]; T[d].rel = tin_rel;
  }
  tine *t = &T[q];
  float att = V_ATT[voice] + 0.002f * (1 - vd_clamp(tone, 0, 1)), bright = 0.3f + 1.4f * vd_clamp(tone, 0, 1);
  t->f = vd_mtof(vd_clamp(note, 0, TINE_TOP)); t->pan = pan; t->rel = 1; t->voice = voice;
  t->env = att > 0 ? 0 : 1; t->einc = att > 0 ? 1 / (att * tin_sr) : 1;
  for (int k = 0; k < 3; k++) {   /* a partial above 0.45·sr would fold back as a false note: left silent */
    t->a[k] = t->f * V_RATIO[voice][k] > tin_nyq ? 0 : vel * V_GAIN[voice] * V_AMP[voice][k] * (k ? bright : 1);
    t->ph[k] = 0;
  }
}

/* STOP: whatever rings dies out in about a second (−60 dB in 1.4 s), also the long GLASS; a key struck later rings on */
static void tines_damp(void) {
  float rel = lm_coef(0.2f, tin_sr);
  for (int v = 0; v < NT + ND; v++) T[v].rel = vd_minf(T[v].rel, rel);
}

static void tines_render(const float *pitch, const float *gain, float *l, float *r, int n, float inv_sr) {
  for (int v = 0; v < NT + ND; v++) {
    tine *q = &T[v];
    if (tine_level(q) < 0.0005f) { q->a[0] = q->a[1] = q->a[2] = 0; continue; }
    const float *ratio = V_RATIO[q->voice];
    float d0 = q->f * inv_sr, pl = 1 - q->pan, pr = q->pan, dec[3], env = q->env, einc = q->einc;
    for (int k = 0; k < 3; k++) dec[k] = v_dec[q->voice][k] * q->rel;
    for (int i = 0; i < n; i++) {
      float d = d0 * pitch[i], s = 0;
      for (int k = 0; k < 3; k++) {
        q->ph[k] += d * ratio[k]; q->ph[k] -= (float)(int)q->ph[k];
        s += q->a[k] * vd_sin(q->ph[k]); q->a[k] *= dec[k];
      }
      if (env < 1) { env += einc; if (env > 1) env = 1; s *= env; }
      s *= gain[i];
      l[i] += s * pl; r[i] += s * pr;
    }
    q->env = env;
  }
}

#endif
