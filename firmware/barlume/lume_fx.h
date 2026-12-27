/*
 * lume_fx.h – after the layers: the TAPE stage on the dry sum, the ping-pong ECHO in the tempo, the
 * REVERB with its SHIMMER, and the master's soft limiter (tanh, ceiling 0.9).
 *
 *   dry sum ── TAPE ───────────────────────────────┐
 *   echo send (mono) ── ECHO ──┬── MIX ─────────── + ── limiter ── out
 *   reverb send (stereo) ───── + (0.5) ── REVERB ──┘
 *
 * Nothing feeds the echo back from the reverb, so there is no loop between them. Every loop gain is < 1, every fed-back
 * value goes through vd_tanh (slope ≤ 1, |y| ≤ 1) and is flushed of denormals. Lengths scale with the rate; every knob
 * is a ramp across the block, so no setting steps at any block size.
 */
#ifndef LUME_FX_H
#define LUME_FX_H
#include <stddef.h>
#include "vibe.h"
#include "vibe_dsp.h"
#include "lume_math.h"

void *memset(void *, int, size_t);            /* the SDK provides it (AGENTS.md, hard rule 1), no header */

static float fx_flush(float x) { return vd_absf(x) < 1e-15f ? 0 : x; }

/* a knob's value inside a block: from where the last block left it, linearly to v, which nears the target in ~20 ms */
typedef struct { float v, d; } fx_ramp;
static int fx_fresh;                          /* the first block after init: every ramp starts at its target */
static float fx_ramp_to(fx_ramp *r, float target, float keep, float inv_n) {   /* returns the value before the block */
  float v0 = fx_fresh ? target : r->v, v1 = target + (v0 - target) * keep;
  if (vd_absf(v1 - target) < 1e-7f) v1 = target;
  r->v = v1; r->d = (v1 - v0) * inv_n;
  return v0;
}
/* a level knob's taper: finer steps near the top, and the lower half already audible (0.25 → 0.44, 1 → 1) */
static float fx_level(float x) { return x * (2 - x); }

/* ---- TAPE --------------------------------------------------------------------------------------------------------- */
static fx_ramp tp_drive, tp_lpc;
static float tp_l, tp_r;

/* drive 1…4 into tanh with its gain taken back (quiet sound keeps its level, loud sound rounds off), then the warmth: a
   low-pass from 12 kHz down to 5 kHz */
static void tape_render(float *l, float *r, int n, float sr, float tape, float keep, float inv_n) {
  float d = fx_ramp_to(&tp_drive, 1 + 3 * tape, keep, inv_n);
  /* from the drive at both ends: a jump of TAPE bumps the level by at most 0.6 dB */
  float m = 1 / d, dm = (1 / tp_drive.v - m) * inv_n;
  float k = fx_ramp_to(&tp_lpc, 1 - lm_exp2(-6.2831853f * 1.4426950f * 12000.0f / sr * lm_exp2(-1.2630344f * tape)), keep, inv_n);
  for (int i = 0; i < n; i++) {
    d += tp_drive.d; m += dm; k += tp_lpc.d;
    tp_l += (vd_tanh(d * l[i]) * m - tp_l) * k; tp_r += (vd_tanh(d * r[i]) * m - tp_r) * k;
    l[i] = tp_l; r[i] = tp_r;
  }
  tp_l = fx_flush(tp_l); tp_r = fx_flush(tp_r);
}

/* ---- ECHO --------------------------------------------------------------------------------------------------------- */
#define EN 290888                             /* 3.0 s at 96 kHz with the wow's ±0.3 % and the interpolation */
#define ECHO_WOW 0.003f
#define ECHO_WIDE 0.92f                       /* a repeat's gain on its own side … */
#define ECHO_BLEED 0.39f                      /* … and on the other one (equal power: a repeat never sits in one ear) */
#define ECHO_GAIN 1.25f                       /* with the melody's send of 0.8: at MIX 1 the first repeat is as loud as the note */
static float eb[2][EN], e_hp[2], e_lp[2], e_wow_ph, e_duck;
static int e_w, e_ducking;
/* the delay in frames, without and with the wow, at the last block's end. Doubles: at 290,000 frames a float's step is
   1/32 frame, too coarse to add a slow glide to */
static double e_len, e_read;
static fx_ramp e_fb, e_mix, e_wear, e_lpc;
static const float DLY_QUARTERS[6] = { 0.25f, 0.5f, 0.75f, 1, 1.5f, 2 };   /* 1/16 1/8 1/8D 1/4 1/4D 1/2 */

/* the echo's time in frames: the note value at the tempo heard, halved until it fits the buffer */
static double echo_frames(int value, float bpm, float sr) {
  double t = 60.0 / vd_maxf(bpm, 1) * DLY_QUARTERS[value] * sr, cap = (EN - 8) / (1.0 + ECHO_WOW);
  while (t > cap) t *= 0.5;
  return t < 64 ? 64 : t;
}

static float echo_read(const float *b, int p, float fr) {   /* fr frames before p */
  int q = p > 0 ? p - 1 : EN - 1;
  return b[p] + (b[q] - b[p]) * fr;
}

/* in: the mono send; out l / r: the repeats × MIX. The first repeat comes from the left, the next from the right, … Each
   passes the high-pass (120 Hz) and TONE's low-pass (1.5 → 9 kHz) on its way out of the buffer, so every repeat is
   thinner and darker than the one before.
   A small move of the time (the box slowing as it tires) is followed like a tape speed, at most 1 % (17 cents); a jump of
   more than 2 % (another note value, a wound spring, the DAW's tempo) ducks the echo: 15 ms down, move, 15 ms up. */
static void echo_render(const float *in, float *l, float *r, int n, float sr, int value, float bpm, float fb, float mix,
                        float tone, float wear, float keep, float inv_n) {
  double want = echo_frames(value, bpm, sr), len0 = e_len;
  if (fx_fresh) { e_len = e_read = want; e_duck = 1; e_ducking = 0; }
  else if (e_ducking && e_duck <= 0) { e_len = want; e_ducking = 0; }
  else if (!e_ducking) {
    double off = want - e_len, most = 0.01 * n, step = off * (n / (0.25 * sr));
    if (off > 0.02 * e_len || off < -0.02 * e_len) e_ducking = 1;
    else e_len += step > most ? most : step < -most ? -most : step;
  }
  float dk0 = e_duck, dk_step = n / (0.015f * sr);
  e_duck = vd_clamp(e_duck + (e_ducking ? -dk_step : dk_step), 0, 1);
  float dk = dk0, ddk = (e_duck - dk0) * inv_n;
  fx_ramp_to(&e_wear, wear, lm_coef(0.5f, sr / n), inv_n);   /* slowly: the depth moves the read head, a jump of WEAR would chirp */
  e_wow_ph += 0.43f * n / sr; e_wow_ph -= (float)(int)e_wow_ph;
  double read1 = e_len * (1.0 + ECHO_WOW * e_wear.v * vd_sin(e_wow_ph));
  if (dk0 <= 0 && e_len != len0) e_read = read1;   /* silent: the head jumps instead of sweeping */
  int base = (int)e_read;
  float fr0 = (float)(e_read - base), slope = (float)((read1 - e_read) * inv_n);
  e_read = read1;
  float f = fx_ramp_to(&e_fb, vd_clamp(fb, 0, 0.9f), keep, inv_n), m = fx_ramp_to(&e_mix, ECHO_GAIN * fx_level(mix), keep, inv_n);
  float kl = fx_ramp_to(&e_lpc, 1 - lm_exp2(-6.2831853f * 1.4426950f * 1500.0f / sr * lm_exp2(2.5849625f * tone)), keep, inv_n);
  float kh = 1 - lm_exp2(-6.2831853f * 1.4426950f * 120.0f / sr);
  for (int i = 0; i < n; i++) {
    float o = fr0 + slope * (float)(i + 1), y[2];
    int whole = (int)(o + 4096) - 4096, p = e_w - base - whole;   /* floor (a block's move is far below 4096 frames) */
    if (p < 0) p += EN; else if (p >= EN) p -= EN;
    dk += ddk; f += e_fb.d; m += e_mix.d; kl += e_lpc.d;
    for (int c = 0; c < 2; c++) {
      float x = echo_read(eb[c], p, o - (float)whole) * dk;
      e_hp[c] += (x - e_hp[c]) * kh; e_lp[c] += (x - e_hp[c] - e_lp[c]) * kl;
      y[c] = e_lp[c];
    }
    eb[0][e_w] = fx_flush(vd_tanh(in[i] + f * y[1]));
    eb[1][e_w] = fx_flush(vd_tanh(f * y[0]));
    if (++e_w >= EN) e_w = 0;
    l[i] = m * (ECHO_WIDE * y[0] + ECHO_BLEED * y[1]); r[i] = m * (ECHO_WIDE * y[1] + ECHO_BLEED * y[0]);
  }
  for (int c = 0; c < 2; c++) { e_hp[c] = fx_flush(e_hp[c]); e_lp[c] = fx_flush(e_lp[c]); }
}

/* ---- REVERB ------------------------------------------------------------------------------------------------------- */
#define RN 16384                              /* the longest line at 192 kHz and SIZE 1 is 14,958 frames: all four stay */
#define RD 2048                               /* distinct up to 210 kHz; above, one scale for all four keeps them so */
static const int R_LEN[4] = { 1553, 1871, 2243, 2671 };        /* at 48 kHz, × 0.6 + 0.8 SIZE */
static const int R_DIFF[4] = { 142, 379, 107, 277 };           /* at 48 kHz: two in series on the left, two on the right */
static float rb[4][RN], rs[2][RN], rd[4][RD];                  /* the lines, the shimmer's memory (one an ear), the diffusers */
static float r_lp[4], r_len[4], r_scale, r_damp, r_bass, r_side;
static int r_w, r_dw, r_dlen[4], r_win, r_sc;
static fx_ramp r_loop, r_glow, r_wet;
#define R_AP 0.6f
#define R_GAIN 2.9f                           /* the wet level at REVERB 1 */

static void reverb_init(float sr) {
  r_scale = vd_minf(sr / 48000.0f, (RN - 4) / (2671 * 1.4f));
  for (int k = 0; k < 4; k++) r_dlen[k] = (int)(R_DIFF[k] * r_scale + 0.5f);
  /* the damping, which gives the room its dark tail: a one-pole at 0.45 a sample at 48 kHz, ≈ 4.6 kHz, the same
     cutoff at every rate: 1 − 0.55^(48000 / sr) (log2 0.55 = −0.862496) */
  r_damp = 1 - lm_exp2(-0.862496f * 48000.0f / sr);
  r_bass = 1 - lm_exp2(-6.2831853f * 1.4426950f * 300.0f / sr);
  r_win = (int)vd_minf(0.085f * sr, RN - 8) & ~3;   /* the shimmer's window, a multiple of 4 (the heads' places) */
}

static float diffuse(int k, float x) {
  int p = r_dw - r_dlen[k]; if (p < 0) p += RD;
  float d = rd[k][p], v = fx_flush(x + R_AP * d);
  rd[k][r_dw] = v;
  return d - R_AP * v;
}

/* l / r in: the send (kept); wl / wr: the wet sound × REVERB, added.
   The loop: g ≤ 0.93 with every mood offset, the Hadamard mix keeps the energy, the damping only loses some, and each
   line passes vd_tanh on its way back – so the tail always decays, whatever is played into it. The SHIMMER stands after
   the loop and is never fed back: it lays an octave over the tail without shortening it or being able to run away */
static void reverb_render(const float *l, const float *r, float *wl, float *wr, int n, float size, float mix, float shimmer,
                          float mood, float keep, float inv_n) {
  float g1 = vd_minf(0.93f, 0.70f + 0.20f * size + 0.03f * vd_maxf(0, -mood));
  /* the octave's gain beside the tail's 1: SHIMMER 1 is a choir, a bright mood adds a little, and 0.85 is the most – with
     what the two heads' windows take, the octave is never louder than the tail it sings over */
  float s1 = vd_minf(0.85f, 0.8f * shimmer + 0.2f * vd_maxf(0, mood));
  float g = fx_ramp_to(&r_loop, g1, keep, inv_n), s = fx_ramp_to(&r_glow, s1, keep, inv_n);
  float w = fx_ramp_to(&r_wet, R_GAIN * fx_level(mix), keep, inv_n);
  /* SIZE turned: the lines glide to their new whole lengths at 5 % (the tail bends by under a semitone, no click) */
  float len0[4], slope[4];
  for (int k = 0; k < 4; k++) {
    float to = (float)(int)(R_LEN[k] * r_scale * (0.6f + 0.8f * size) + 0.5f);
    if (fx_fresh) r_len[k] = to;
    len0[k] = r_len[k];
    r_len[k] += vd_clamp(to - r_len[k], -0.05f * n, 0.05f * n);
    slope[k] = (r_len[k] - len0[k]) * inv_n;
  }
  const int win = r_win, half = win / 2;
  const float inv_half = 1.0f / half;
  for (int i = 0; i < n; i++) {
    float o[4], h[4];
    g += r_loop.d; s += r_glow.d; w += r_wet.d;
    for (int k = 0; k < 4; k++) {
      float at = len0[k] + slope[k] * (float)(i + 1);
      int a = (int)at, p = (r_w - a) & (RN - 1), q = (p - 1) & (RN - 1);
      float x = rb[k][p] + (rb[k][q] - rb[k][p]) * (at - (float)a);
      r_lp[k] = fx_flush(r_lp[k] + (x - r_lp[k]) * r_damp); o[k] = r_lp[k];
    }
    { float a = 0.5f * (o[0] + o[1]), b = 0.5f * (o[0] - o[1]), c = 0.5f * (o[2] + o[3]), d = 0.5f * (o[2] - o[3]);
      h[0] = a + c; h[1] = b + d; h[2] = a - c; h[3] = b - d; }
    float dl = diffuse(1, diffuse(0, l[i])), dr = diffuse(3, diffuse(2, r[i])), in[4] = { -dl, dr, dr, -dl };
    r_dw = (r_dw + 1) & (RD - 1);
    for (int k = 0; k < 4; k++) rb[k][r_w] = fx_flush(in[k] + vd_tanh(g * h[k]));
    /* two rows of the mix: both ears hear all four lines at the same gain, with different signs (wide). With four lines
       any one held note still leans to a side: of all the rows, input sides and signs these lean least (over the notes
       A1–F6 the ears are within 1 dB at every SIZE), and below 300 Hz, where the held layers live, the difference
       between the ears fades out – the bass stays in the middle, and survives in mono */
    float ear[2] = { h[0], h[3] };
    /* the shimmer: what each ear hears, read at twice the speed (+12 st) by two heads half a window apart, whose
       triangular gains sum to 1; the ears' windows are a quarter apart, so their pulses do not add up */
    for (int e = 0; e < 2; e++) {
      int c1 = r_sc + e * (win / 4); if (c1 >= win) c1 -= win;
      int c2 = c1 + half; if (c2 >= win) c2 -= win;
      float t1 = (c1 < half ? c1 : win - c1) * inv_half;
      float up = rs[e][(r_w - win + c1) & (RN - 1)] * t1 + rs[e][(r_w - win + c2) & (RN - 1)] * (1 - t1);
      rs[e][r_w] = ear[e];
      ear[e] += s * up;
    }
    if (++r_sc >= win) r_sc = 0;
    r_w = (r_w + 1) & (RN - 1);
    float mid = 0.5f * (ear[0] + ear[1]), side = 0.5f * (ear[0] - ear[1]);
    r_side += (side - r_side) * r_bass; side -= r_side;
    wl[i] += w * (mid + side); wr[i] += w * (mid - side);
  }
  r_side = fx_flush(r_side);
}

/* ---- all of it ---------------------------------------------------------------------------------------------------- */
/* a restored session may put the whole static memory back before vibe_on_init: whatever still rang in it goes here */
static void fx_init(float sr) {
  memset(eb, 0, sizeof eb); memset(rb, 0, sizeof rb); memset(rs, 0, sizeof rs); memset(rd, 0, sizeof rd);
  memset(e_hp, 0, sizeof e_hp); memset(e_lp, 0, sizeof e_lp); memset(r_lp, 0, sizeof r_lp);
  tp_l = tp_r = e_wow_ph = r_side = 0;
  e_w = r_w = r_dw = r_sc = 0;
  fx_fresh = 1;
  reverb_init(sr);
}

typedef struct { float tape, size, rev, shimmer, fb, mix, tone, wear, mood, bpm; int time; } fx_in;

/* dry l / r (changed in place), the reverb's send (stereo; the echo is added to it) and the echo's (mono) → the output */
static void fx_master(float *l, float *r, float *rev_l, float *rev_r, const float *dly, float *out_l, float *out_r, int n,
                      float sr, const fx_in *p) {
  static float wl[VIBE_MAX_BLOCK], wr[VIBE_MAX_BLOCK];   /* the wet sum */
  float inv_n = 1.0f / n, keep = lm_coef(0.020f, sr / n);
  tape_render(l, r, n, sr, p->tape, keep, inv_n);
  echo_render(dly, wl, wr, n, sr, p->time, p->bpm, p->fb, p->mix, p->tone, p->wear, keep, inv_n);
  for (int i = 0; i < n; i++) { rev_l[i] += 0.5f * wl[i]; rev_r[i] += 0.5f * wr[i]; }
  reverb_render(rev_l, rev_r, wl, wr, n, p->size, p->rev, p->shimmer, p->mood, keep, inv_n);
  for (int i = 0; i < n; i++) {
    out_l[i] = 0.9f * vd_tanh(l[i] + wl[i]);
    out_r[i] = 0.9f * vd_tanh(r[i] + wr[i]);
  }
  fx_fresh = 0;
}

#endif
