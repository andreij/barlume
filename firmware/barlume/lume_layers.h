/*
 * lume_layers.h – the three held layers of the audio flow:
 *   the PAD   – a self-FM chord voice, three voices voice-led in A2–C4
 *   the DRONE – the home's root (A2 at home A) + its fifth + a sub an octave down, a pedal that reads the orbit slowly
 *   the NOISE – band-passed air with gusts and a breath on chord changes, tape hiss and crackle
 * Each has a per-block step (glides, envelopes, coefficients: everything that can be per block) and a render that adds
 * a whole block into the caller's buffers; gain[] carries the layer's gain per sample (gain_glide, lume_voices.h).
 * Randomness is the layers' own vd_noise states, so the noise never changes the composer's choices (a_rng).
 */
#ifndef LUME_LAYERS_H
#define LUME_LAYERS_H
#include "vibe_dsp.h"
#include "lume_math.h"
#include "lume_lattice.h"
#include "lume_shared.h"

static float hz_of(float note) { return 440.0f * lm_exp2((note - 69.0f) * (1.0f / 12.0f)); }   /* exact at every note */
static float smooth01(float x) { x = vd_clamp(x, 0, 1); return x * x * (3 - 2 * x); }
static float db_gain(float db) { return lm_exp2(db * 0.16609640f); }                              /* 10^(dB/20) */
/* a one-pole low-pass factor for a cutoff in Hz (per block: the exp is not cheap) */
static float lp_coef(float hz, float sr) { return 1 - lm_exp2(-6.2831853f * 1.4426950f * hz / sr); }

/* ---- the PAD ------------------------------------------------------------------------------------------------------ */
/* a voice: the note it holds (MIDI out reads it), its glide (from n0 to n1, gt 0..1 over 0.6 s), three phases (the
   self-FM sine, its detuned twin, the sine an octave down), the low-pass, its level, and the swell: a state in dB
   (sw_db, rising while sw_up) moved by a rate, so a voice that moves again mid-swell, any block size or a turned
   SOFT only changes how fast it moves, never where it stands; sw = its gain at the block's end */
typedef struct { int note, sw_up; float n0, n1, gt, inc, ph, ph2, phs, lp, a, at, sw_db, sw; } pvoice;
static pvoice PV[3];
static const float PAD_PAN[3] = { -0.4f, 0, 0.4f };   /* voice 0 starts lowest: low left, high right */
static float pv_lev_k;                       /* per-sample factor of the levels' 1 s smoothing */
static float pv_kfm, pv_lpc;                 /* the FM depth and low-pass factor at the last block's end (0: snap) */
static int pv_fresh = 1;                     /* the first chord starts at its sustain level (it plays at once) */

static void pad_init(float sr) {
  pv_lev_k = 1 - lm_coef(1.0f, sr);
  for (int k = 0; k < 3; k++) {
    PV[k].note = PAD_START[k]; PV[k].n0 = PV[k].n1 = (float)PAD_START[k]; PV[k].gt = 1;
    PV[k].sw_db = 0; PV[k].sw_up = 0; PV[k].sw = 1;
  }
}

/* the voices follow the triad: a new triad is voice-led (voice_lead: the held notes stay, the moving one steps, all in
   A2–C4) and the moving voice glides there with its swell; each voice's level is 0.4 + 0.6 w, where the light stands */
static void pad_follow(const tri *t) {
  int pcs[3], k, m, same = 1;
  for (k = 0; k < 3; k++) {
    pcs[k] = pc_at(t->vi[k], t->vj[k]);
    int held = 0;
    for (m = 0; m < 3; m++) held |= PV[m].note % 12 == pcs[k];
    same &= held;
  }
  if (!same) {
    int old[3], nn[3];
    for (m = 0; m < 3; m++) old[m] = PV[m].note;
    voice_lead(old, pcs, nn);
    for (m = 0; m < 3; m++) if (nn[m] != PV[m].note) {
      pvoice *v = &PV[m];
      v->n0 = v->n0 + (v->n1 - v->n0) * smooth01(v->gt);   /* from where its glide stands now */
      v->n1 = (float)nn[m]; v->gt = 0; v->note = nn[m]; v->sw_up = 1;
    }
  }
  for (m = 0; m < 3; m++) for (k = 0; k < 3; k++) if (PV[m].note % 12 == pcs[k]) PV[m].at = 0.4f + 0.6f * t->w[k];
}

/* a voice's glide and swell over dt s: the swell rises 3 dB over SOFT and falls back over 2 SOFT (the attack and the
   release of a moving voice), from wherever it stands */
static void pad_clocks(pvoice *v, float dt, float soft) {
  v->gt = vd_minf(1, v->gt + dt / 0.6f);
  if (v->sw_up) { v->sw_db += 3 * dt / soft; if (v->sw_db >= 3) { v->sw_db = 3; v->sw_up = 0; } }
  else v->sw_db = vd_maxf(0, v->sw_db - 1.5f * dt / soft);
}

/* the pad not rendered (level 0, asleep): its clocks keep time, so on its return a voice is where its glide and swell
   would be, and its pitch, swell gain, timbre and level start there instead of sweeping from stale values */
static void pad_idle(float dt, float soft) {
  for (int m = 0; m < 3; m++) {
    pvoice *v = &PV[m];
    pad_clocks(v, dt, soft);
    v->inc = 0; v->sw = db_gain(v->sw_db); v->a = v->at;
  }
  pv_kfm = pv_lpc = 0;
}

/* one block: tone 0..1 (the FM depth k = 0.08 (0.5 + TONE) turn), f = FRACTAL (the twin's + (2 + 10 f) cents), soft =
   SOFT s, lpc = the low-pass factor (TONE, mood, energy: per block, by the caller). Pitch, swell, FM depth and
   low-pass all move linearly across the block from where the last one left them, so nothing steps at any block size */
static void pad_render(const float *pitch, const float *gain, float *l, float *r, int n, float sr, float tone, float f,
                       float soft, float lpc) {
  float dt = n / sr, kfm1 = 0.08f * (0.5f + tone), twin = lm_exp2((2 + 10 * f) * (1.0f / 1200)), inv_n = 1.0f / n;
  if (pv_kfm <= 0) { pv_kfm = kfm1; pv_lpc = lpc; }
  float dk = (kfm1 - pv_kfm) * inv_n, dl = (lpc - pv_lpc) * inv_n;
  for (int m = 0; m < 3; m++) {
    pvoice *v = &PV[m];
    if (pv_fresh) v->a = v->at;
    pad_clocks(v, dt, soft);
    float inc1 = hz_of(v->n0 + (v->n1 - v->n0) * smooth01(v->gt)) / sr;
    if (v->inc <= 0) v->inc = inc1;
    float sw1 = db_gain(v->sw_db), dinc = (inc1 - v->inc) * inv_n, dsw = (sw1 - v->sw) * inv_n;
    float inc = v->inc, sw = v->sw, ph = v->ph, ph2 = v->ph2, phs = v->phs, lp = v->lp, a = v->a, at = v->at;
    float k_fm = pv_kfm, lc = pv_lpc, gl = 1 - PAD_PAN[m], gr = 1 + PAD_PAN[m];
    for (int i = 0; i < n; i++) {
      inc += dinc; sw += dsw; k_fm += dk; lc += dl;
      float d = inc * pitch[i];
      ph += d; ph -= (float)(int)ph;
      ph2 += d * twin; ph2 -= (float)(int)ph2;
      phs += d * 0.5f; phs -= (float)(int)phs;
      float s = 0.5f * (vd_sin(ph + k_fm * vd_sin(ph)) + vd_sin(ph2 + k_fm * vd_sin(ph2))) + 0.25f * vd_sin(phs);
      lp += (s - lp) * lc;
      a += (at - a) * pv_lev_k;
      float o = lp * a * sw * gain[i];
      l[i] += o * gl; r[i] += o * gr;
    }
    v->inc = inc1; v->sw = sw1; v->ph = ph; v->ph2 = ph2; v->phs = phs; v->a = a;
    v->lp = vd_absf(lp) < 1e-15f ? 0 : lp;
  }
  pv_kfm = kfm1; pv_lpc = lpc; pv_fresh = 0;
}

/* ---- the DRONE ---------------------------------------------------------------------------------------------------- */
/* the root note's glide (4 s on a home change, 3 s on a key's), the three phases (root, fifth, sub), the low-pass, the clash dips (dB,
   root and fifth), the FRACTAL waver's phase, and the 8 s low-passed orbit (also the noise's colour). The breathing
   LFOs are no state: drone_lfo (lume_shared.h) reads them off the sample clock, as the picture's halo does */
static struct {
  float n0, n1, gt, gs, ph[3], inc[3], amp[3], lp, dip[2], wv, ox, oy;
  int root, gn;   /* gn: blocks since the glide started, counted up to 2 */
} DR = { 45, 45, 1, 4, { 0 }, { 0 }, { 0 }, 0, { 0, 0 }, 0, 0, 0, 45, 2 };

/* the root (MIDI 45–56: the home's pitch class above A2) – the same numbers MIDI out sends on channel 3 */
static int drone_root(int home_pc) { return 45 + (home_pc + 3) % 12; }

/* the 8 s low-pass of the orbit (normalised −1..1 on each axis), once a block */
static void drone_orbit(float phx, float phy, float e, float f, float dt) {
  float r = e > 1e-4f ? vd_pow(e, 0.7f) : 0, k = 1 - lm_exp2(-dt / 8.0f * 1.4426950f);
  DR.ox += (r * wpath(phx, f) - DR.ox) * k;
  DR.oy += (r * wpath(phy, f) - DR.oy) * k;
  if (vd_absf(DR.ox) < 1e-9f) DR.ox = 0;   /* asleep (e = 0) both decay towards a denormal */
  if (vd_absf(DR.oy) < 1e-9f) DR.oy = 0;
}

/* is pitch class p a semitone or a tritone from a tone of the chord? (the pedal must never rub) */
static int drone_clash(int p, const int pcs[3]) {
  for (int k = 0; k < 3; k++) { int d = ((pcs[k] - p) % 12 + 12) % 12; if (d == 1 || d == 11 || d == 6) return 1; }
  return 0;
}

/* one block: home_pc the home's root, glide_s the glide's time if it moved in this block (4 s, a key's 3 s), pcs
   the sounding chord, f = FRACTAL (the waver, 6 cents · f), depth = the breathing's dB depth (2 awake, more asleep),
   samples = the sample clock at the block's end (sh_samples) */
static void drone_render(const float *pitch, const float *gain, float *l, float *r, int n, float sr, int home_pc,
                         float glide_s, const int pcs[3], float f, float depth, uint32_t samples) {
  float dt = n / sr, inv_n = 1.0f / n;
  int root = drone_root(home_pc);
  if (root != DR.root) {   /* a new home: glide there, from where the glide stands */
    DR.n0 = DR.n0 + (DR.n1 - DR.n0) * smooth01(DR.gt); DR.n1 = (float)root; DR.gt = 0; DR.gs = glide_s; DR.root = root;
    DR.gn = 0;
  } else if (DR.gn == 1 && glide_s < DR.gs) {   /* a key's home, read as a parameter one block before the key came:
                                                    the key's shorter glide, the time already
                                                    glided kept. Only in the very next block: the control flow
                                                    writes home and sends the key in one event */
    DR.gt *= DR.gs / glide_s; DR.gs = glide_s;
  }
  if (DR.gn < 2) DR.gn++;
  DR.gt = vd_minf(1, DR.gt + dt / DR.gs);
  float b1, b2;
  drone_lfo(samples, &b1, &b2);
  DR.wv += dt * 0.07f; DR.wv -= (float)(int)DR.wv;
  /* a clashing pedal tone fades to −12 dB over 2 s and returns over 2 s (the sub follows the root) */
  for (int q = 0; q < 2; q++) {
    float want = drone_clash((home_pc + 7 * q) % 12, pcs) ? -12.0f : 0.0f, step = 6 * dt;
    DR.dip[q] += vd_clamp(want - DR.dip[q], -step, step);
  }
  /* timbre from the slow orbit: x → the FM depth and the low-pass, y → the fifth / sub balance */
  float bx = 0.5f + 0.5f * vd_clamp(DR.ox, -1, 1), by = vd_clamp(DR.oy, -1, 1);
  float k_fm = 0.08f * (0.6f + 0.8f * bx), lpc = lp_coef(300.0f * lm_exp2(2.5f * bx), sr);
  float note = DR.n0 + (DR.n1 - DR.n0) * smooth01(DR.gt) + 0.06f * f * wpath(DR.wv, f);   /* 6 cents = 0.06 st */
  float breath = db_gain(depth * 0.5f * (vd_sin(b1) + vd_sin(b2))), d0 = db_gain(DR.dip[0]), d1 = db_gain(DR.dip[1]);
  static const float OFS[3] = { 0, 7, -12 };
  float amp1[3] = { breath * d0, breath * d1 * (0.55f + 0.25f * by), breath * d0 * 0.355f * (1 - 0.3f * by) };   /* sub −9 dB */
  float inc[3], dinc[3], amp[3], damp[3];
  for (int q = 0; q < 3; q++) {
    float i1 = hz_of(note + OFS[q]) / sr;
    if (DR.inc[q] <= 0) { DR.inc[q] = i1; DR.amp[q] = amp1[q]; }
    inc[q] = DR.inc[q]; dinc[q] = (i1 - inc[q]) * inv_n; DR.inc[q] = i1;
    amp[q] = DR.amp[q]; damp[q] = (amp1[q] - amp[q]) * inv_n; DR.amp[q] = amp1[q];
  }
  float p0 = DR.ph[0], p1 = DR.ph[1], p2 = DR.ph[2], lp = DR.lp;
  for (int i = 0; i < n; i++) {
    inc[0] += dinc[0]; inc[1] += dinc[1]; inc[2] += dinc[2];
    amp[0] += damp[0]; amp[1] += damp[1]; amp[2] += damp[2];
    p0 += inc[0] * pitch[i]; p0 -= (float)(int)p0;
    p1 += inc[1] * pitch[i]; p1 -= (float)(int)p1;
    p2 += inc[2] * pitch[i]; p2 -= (float)(int)p2;
    float s = amp[0] * vd_sin(p0 + k_fm * vd_sin(p0)) + amp[1] * vd_sin(p1 + k_fm * vd_sin(p1)) +
              amp[2] * vd_sin(p2 + k_fm * vd_sin(p2));
    lp += (s - lp) * lpc;
    float o = lp * gain[i];
    l[i] += o; r[i] += o;
  }
  DR.ph[0] = p0; DR.ph[1] = p1; DR.ph[2] = p2; DR.lp = vd_absf(lp) < 1e-15f ? 0 : lp;
}

/* ---- the NOISE ---------------------------------------------------------------------------------------------------- */
static vd_noise nz_l = { 0x2545F491u }, nz_r = { 0x6C8E9CF5u }, nz_c = { 0x1B873593u };   /* decorrelated, never 0 */
static vd_svf nz_svl, nz_svr;
static float nz_hl, nz_hr, nz_hc, nz_hg;     /* the hiss's low-pass states (hiss = noise − its low-pass), factor, gain */
static float nz_g1, nz_g2, nz_g3, nz_br_t = 1e6f;   /* the gust LFOs (turns); the breath's clock since a chord change */
static float nz_cr, nz_cr_pan, nz_cr_dec;   /* the crackle: the click sounding now, its side, its per-sample decay */
static int nz_cr_left = -1;                  /* frames to the next click (−1: none planned, WEAR 0) */
static float nz_cr_rate;                     /* the rate that wait was drawn at */

static void noise_init(float sr) {
  nz_hc = lp_coef(4500.0f, sr);
  nz_cr_dec = lm_coef(0.0004f, sr);
}

/* the gust 0..1: three coprime LFOs (7, 11, 13 s), each the self-similar sum (copies at 3x and 9x, 0.5^k · f) */
static float gust_lfo(float ph, float f) {
  float a = ph * 3 + 0.19f, b = ph * 9 + 0.38f;
  a -= (float)(int)a; b -= (float)(int)b;
  return (vd_sin(ph) + 0.5f * f * vd_sin(a) + 0.25f * f * vd_sin(b)) / (1 + 0.75f * f);
}
static float noise_gust(float dt, float f) {
  nz_g1 += dt / 7.0f; nz_g1 -= (float)(int)nz_g1;
  nz_g2 += dt / 11.0f; nz_g2 -= (float)(int)nz_g2;
  nz_g3 += dt / 13.0f; nz_g3 -= (float)(int)nz_g3;
  return vd_clamp(0.5f + (gust_lfo(nz_g1, f) + gust_lfo(nz_g2, f) + gust_lfo(nz_g3, f)) * (0.5f / 2.2f), 0, 1);
}
/* the breath: a swell on each chord change, 0.5 s up, then out with a 1.2 s time constant */
static float noise_breath(float dt, int changed) {
  if (changed) nz_br_t = 0;
  float t = nz_br_t; nz_br_t = vd_minf(nz_br_t + dt, 1e6f);
  return t < 0.5f ? t / 0.5f : lm_exp2(-(t - 0.5f) / 1.2f * 1.4426950f);
}

/* the band-pass's centre 300 Hz – 6 kHz from AIR, the mood and the slow orbit's y; Q 2 → 0.7 as AIR opens */
static void noise_filter(vd_svf_c *c, float air, float mood, float sr, float *centre) {
  float u = vd_clamp(0.2f + 0.45f * air + 0.25f * mood + 0.1f * DR.oy, 0, 1);
  *centre = 300.0f * lm_exp2(4.3219281f * u);   /* 300 · 20^u */
  vd_svf_set(c, *centre, 2.0f - 1.3f * air, sr);
}

/* frames to the next click: an exponential wait (a Poisson process of `rate` clicks a second) */
static int crackle_wait(float rate, float sr) {
  float u = 0.5f + 0.5f * vd_noise_next(&nz_c);
  return 1 + (int)vd_minf(-vd_log2(vd_maxf(u, 1e-6f)) * 0.6931472f / rate * sr, 1e8f);
}

/* one block: gb = the band's gain per sample, hiss = the hiss's gain (reached by the block's end: a ramp, so a turned
   level never steps), crack = a click's level, rate = clicks a second (2 WEAR) */
static void noise_render(const float *gb, float hiss, float crack, float rate, const vd_svf_c *c, float *l, float *r,
                         int n, float sr) {
  /* a new rate (WEAR turned by > 10 %) draws a new wait at once: a Poisson process forgets, so the redraw is exact */
  if (rate > 0 && (nz_cr_left < 0 || vd_absf(rate - nz_cr_rate) > 0.1f * nz_cr_rate)) {
    nz_cr_left = crackle_wait(rate, sr); nz_cr_rate = rate;
  }
  float k = c->k, hl = nz_hl, hr = nz_hr, cr = nz_cr, hg = nz_hg, dhg = (hiss - nz_hg) / n;
  int next = nz_cr_left;
  for (int i = 0; i < n; i++) {
    float xl = vd_noise_next(&nz_l), xr = vd_noise_next(&nz_r);
    vd_svf_out ol = vd_svf_tick(&nz_svl, c, xl), orr = vd_svf_tick(&nz_svr, c, xr);
    hl += (xl - hl) * nz_hc; hr += (xr - hr) * nz_hc; hg += dhg;
    float sl = ol.bp * k * gb[i] + (xl - hl) * hg, sr_ = orr.bp * k * gb[i] + (xr - hr) * hg;
    if (i == next && rate > 0) {   /* a click: random sign and side, the next one an exponential wait away */
      cr = crack * (vd_noise_next(&nz_c) < 0 ? -1.0f : 1.0f); nz_cr_pan = 0.5f + 0.4f * vd_noise_next(&nz_c);
      next = i + crackle_wait(rate, sr); nz_cr_rate = rate;
    }
    if (cr != 0) {
      sl += cr * (1 - nz_cr_pan) * 2; sr_ += cr * nz_cr_pan * 2;
      cr *= nz_cr_dec; if (vd_absf(cr) < 1e-6f) cr = 0;
    }
    l[i] += sl; r[i] += sr_;
  }
  nz_hl = hl; nz_hr = hr; nz_cr = cr; nz_hg = hiss;
  nz_cr_left = rate > 0 ? next - n : -1;
  if (vd_absf(nz_svl.ic1) < 1e-15f) nz_svl.ic1 = 0;   /* no denormal tails in the filters (white noise keeps them busy) */
  if (vd_absf(nz_svl.ic2) < 1e-15f) nz_svl.ic2 = 0;
  if (vd_absf(nz_svr.ic1) < 1e-15f) nz_svr.ic1 = 0;
  if (vd_absf(nz_svr.ic2) < 1e-15f) nz_svr.ic2 = 0;
}

#endif
