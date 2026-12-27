/*
 * lume_melody.h – the melody writer, in the audio flow. Phrases, not a walk:
 *   - the grid is the clock's eighths; a phrase is two bars, a period four phrases in the form A A' B A'';
 *   - a motif = its onsets (the first on beat 1, the last leaving a quarter of the phrase to ring) and a contour of
 *     intervals that has the shape in itself (mostly falling, an octave drop, steps rare), so every motif, and every
 *     repetition of it, is a falling line; A and B survive a period with probability 1 - PHRASE, so motifs return; a
 *     kept motif whose FALL or LEAP has moved since keeps its rhythm and takes a new contour at the next phrase; A''
 *     is A whose last notes fall in a cascade (an octave, a fifth, a fourth);
 *   - each phrase is played or rested: A' and B with 0.35 - 0.25 DENSITY E, drawn anew every period, at least one rest
 *     in four; A (the statement) and A'' (the period's cascade) never rest, nor does the first phrase after the start
 *     or a wind from asleep, which sounds at once;
 *   - pitches are chosen when each note sounds, so a motif re-fits to the chord heard (A' is A on the chord of its
 *     time): chord tones on beats 1 and 3; elsewhere chord tones and the COLOUR scale on the home root without the
 *     tones that rub (a semitone from a chord tone) – those, the scale's signature tones, sound only as passing tones on
 *     an off-beat eighth, resolving by step down to a chord tone; the contour falls (octave drops with
 *     FALL, wide leaps preferred, steps rare), at the floor (C4 + 12 octave) one wide leap up of 1 + 2 LEAP octaves; the
 *     phrase ends falling to the chord's root or fifth;
 *   - dynamics: an arc over the phrase, accents on beats 1 and 3; WEAR delays a note by up to 30 ms (15 ± 15) and
 *     misses one with probability 0.15 WEAR (never a phrase's last note, nor the first note after a wake);
 *   - FRACTAL puts the motif inside the motif: a note may carry a small copy of its own motif, an octave up,
 *     twice as fast and quieter (orn_start, orn_tick). The line itself is the same at every FRACTAL.
 * Notes leave through a small queue; the caller takes the ones due in its block (their frames, for the tines and MIDI).
 * Randomness is the composer's own (a function the caller passes: vd_noise, never vd_rand).
 */
#ifndef LUME_MELODY_H
#define LUME_MELODY_H
#include "lume_lattice.h"
#include "lume_harmony.h"
#include "lume_voices.h"

#define MEL_N 8                             /* notes a motif holds: 2 + 5 at DENSITY 1 and full energy = 7 */
#define MEL_NPE_MAX 32                      /* eighths a phrase holds at most (a longer bar: its tail is silent) */
/* a motif: onsets (eighths), contour (intervals, passing tones), start (semitones above the floor), and the FALL and
   LEAP its contour was drawn with */
typedef struct { int n, start; float fall, leap; uint8_t on[MEL_N], pass[MEL_N]; int8_t mv[MEL_N]; } motif;
enum { MF_A, MF_B, MF_A2 };
static motif mel_m[3];

/* what the writer reads once a block (the caller's parameters and state) */
typedef struct { float density, phrase, fall, leap, wear, mood, e, fractal; int colour, home, octave; } mel_in;

/* the COLOUR scales on the home root: TRIAD (chord tones only), PENTA, INSEN, HIRAJOSHI – 12-bit masks */
static const uint16_t MEL_SCALE[4] = { 0, 1 << 0 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 10, 1 << 0 | 1 << 1 | 1 << 5 | 1 << 7 | 1 << 10,
                                       1 << 0 | 1 << 2 | 1 << 3 | 1 << 7 | 1 << 8 };

static int mel_have, mel_fresh = 1;         /* motifs made; the next phrase is a first one (start, wake) */
static int mel_pid = -999999, mel_period = -999999, mel_slot = -1;   /* the phrase and period playing, the last eighth */
static int mel_rest[4], mel_rest_slot = 2;  /* which phrases of this period rest; the slot the last forced rest took */
static int mel_play, mel_which, mel_ofs, mel_k, mel_first;   /* this phrase: played, its motif, shift, next note, a first one */
static int mel_npe = 16, mel_epb = 8;       /* eighths in this phrase, eighths a bar (beats 1 and 3: every 4th of a bar) */
static int mel_prev = -1, mel_res = -1;     /* the last pitch written (-1: the phrase starts afresh); a passing tone's goal */

/* the queue: notes written on a tick, due at a frame from this block's start (WEAR's delay can carry one over) */
typedef struct { int left, note, len, orn; float vel, pan; } mnote;   /* orn: an ornament (a smaller ring on its star) */
#define MEL_Q 8
static mnote mel_q[MEL_Q];
static int mel_qn;

static int mel_floor_div(int a, int b) { int q = a / b; return q * b > a ? q - 1 : q; }
static int mel_pc(int p) { return ((p % 12) + 12) % 12; }
static int mel_rot(int m, int s) { s = mel_pc(s); return ((m << s) | (m >> (12 - s))) & 0xFFF; }

static int mel_pick(const float *w, int n, float u) {
  float sum = 0;
  for (int i = 0; i < n; i++) sum += w[i];
  u *= sum;
  for (int i = 0; i < n; i++) { if (w[i] > 0 && u <= w[i]) return i; u -= w[i]; }
  for (int i = n - 1; i >= 0; i--) if (w[i] > 0) return i;   /* rounding: the last one allowed */
  return 0;
}

/* the range: from the floor (C4 + 12 octave) 1 + 2 LEAP octaves (+ 11) up, never above the tines' top note */
static int mel_wide(const mel_in *in) { return (int)(2 * in->leap + 0.5f); }
static int mel_floor(const mel_in *in) { return 60 + 12 * in->octave; }
static int mel_ceil(const mel_in *in) {
  int c = mel_floor(in) + 12 * (1 + mel_wide(in)) + 11;
  return c < TINE_TOP ? c : TINE_TOP;
}

/* a motif's onsets for n notes in a phrase of npe eighths: the first on beat 1, the rest weighted to the strong beats,
   the beats, and the eighth before a strong beat (long-short pairs), never in the last quarter (the last note rings) */
static void mel_onsets(motif *m, int n, int npe, float (*rnd)(void)) {
  int last = npe * 3 / 4 - 1, k, s;
  float w[MEL_NPE_MAX];
  if (n > last + 1) n = last + 1;
  if (n > MEL_N) n = MEL_N;
  if (n < 1) n = 1;
  for (s = 0; s <= last; s++) {
    int b = s % mel_epb;
    w[s] = s == 0 ? 0 : b == 0 ? 1.0f : b % 4 == 0 ? 0.9f : b % 2 == 0 ? 0.45f : b % 4 == 3 ? 0.35f : 0.12f;
  }
  m->n = n; m->on[0] = 0;
  for (k = 1; k < n; k++) { s = mel_pick(w, last + 1, rnd()); m->on[k] = (uint8_t)s; w[s] = 0; }
  for (k = 1; k < n; k++) for (s = k; s > 0 && m->on[s] < m->on[s - 1]; s--) {   /* sorted */
    uint8_t t = m->on[s]; m->on[s] = m->on[s - 1]; m->on[s - 1] = t;
  }
}

/* a motif's contour for FALL and LEAP now, its onsets kept. Each interval: an octave down with 0.04 + 0.16 FALL (+0.1
   dark), else down (MEL_DOWN in all, +0.1 dark) – wide leaps preferred, steps rare – else up, wider with LEAP and a
   bright mood. A passing tone (at most one) may sit on an off-beat eighth with two notes still to come; the interval
   after it is its resolution, a step down by design (not counted as a step). Drawn again (up to 12 times) until it
   holds the shape: a third of its intervals falling or more, an octave drop (three notes or more, FALL above 0.5), at
   most one step. Then its start, high in the range: room to fall before the floor.
   These chances are low on purpose: the phrase endings and the cascade of A'' add falls and octaves of their own. What
   is heard (counted over 30 min at the defaults): ≈ 70 % down, octave drops ≈ 15 / 21 / 36 % at FALL 0 / 0.5 / 1,
   steps ≈ 3 % – leaving out the passing tones' resolutions, which are steps by design (with them 7–16 % at INSEN) */
#define MEL_DOWN 0.40f
static void mel_contour(motif *m, const mel_in *in, float (*rnd)(void)) {
  static const int DN[7] = { -2, -3, -4, -5, -7, -9, -10 }, UP[7] = { 2, 3, 4, 5, 7, 9, 12 };
  static const float DNW[7] = { 0.05f, 0.13f, 0.14f, 0.25f, 0.25f, 0.10f, 0.08f };
  int n = m->n, k;
  float dark = vd_maxf(0, -in->mood), bright = vd_maxf(0, in->mood);
  float p_oct = 0.04f + 0.16f * in->fall + 0.1f * dark, p_down = vd_maxf(MEL_DOWN + 0.1f * dark, p_oct);
  float upw[7] = { 0.05f, 0.16f, 0.14f, 0.25f, 0.22f + 0.15f * bright, 0.10f + 0.10f * in->leap, 0.08f + 0.12f * in->leap };
  m->fall = in->fall; m->leap = in->leap;
  m->mv[0] = 0; m->pass[0] = 0;
  for (int tries = 0; tries < 12; tries++) {
    int downs = 0, octs = 0, steps = 0, passes = 0;
    for (k = 1; k < n; k++) {
      if (m->pass[k - 1]) { m->mv[k] = -2; m->pass[k] = 0; downs++; continue; }   /* the resolution */
      float u = rnd();
      m->mv[k] = (int8_t)(u < p_oct ? -12 : u < p_down ? DN[mel_pick(DNW, 7, rnd())] : UP[mel_pick(upw, 7, rnd())]);
      m->pass[k] = (uint8_t)(!passes && k <= n - 3 && (m->on[k] & 1) && rnd() < 0.35f + 0.25f * (n <= 4));
      passes += m->pass[k];
      downs += m->mv[k] < 0; octs += m->mv[k] == -12; steps += m->mv[k] >= -2 && m->mv[k] <= 2;
    }
    if (downs * 3 >= n - 1 && (octs || n < 3 || in->fall <= 0.5f) && steps <= 1) break;
  }
  m->start = 19 + (int)(rnd() * (8 + 10 * in->leap));
}

/* A'': A ending with a falling cascade – its last three intervals an octave down, a fifth, a fourth (a short motif
   keeps its first interval, so it is still heard as A: four notes end octave, fourth; three end on the octave) – started
   an octave (or two) higher when A's lowest point would sink under the floor, as far as the ceiling allows; if even the
   ceiling leaves no room, the octave becomes a fourth (the cascade never meets the floor's leap up) */
static void mel_cascade(motif *d, const motif *a, const mel_in *in) {
  int k0 = a->n > 4 ? a->n - 3 : a->n > 2 ? 2 : 1, run = 0, low = 0, top = mel_ceil(in) - mel_floor(in);
  *d = *a;
  if (k0 > 1) d->pass[k0 - 1] = 0;   /* an octave is no passing tone's resolution */
  for (int k = k0; k < a->n; k++) { d->mv[k] = (int8_t)(k == k0 ? -12 : k == a->n - 1 ? -5 : -7); d->pass[k] = 0; }
  for (int k = 1; k < d->n; k++) { run += d->mv[k]; if (run < low) low = run; }
  while (d->start + low < 0 && d->start + 12 <= top) d->start += 12;
  if (d->start + low < 0 && d->n > 1) d->mv[k0] = -5;
}

/* the notes a motif should hold now: round(2 + 5 DENSITY (0.4 + 0.6 E)) */
static int mel_count(const mel_in *in) { return (int)(2 + 5 * in->density * (0.4f + 0.6f * in->e) + 0.5f); }

/* a new period: each motif survives with 1 - PHRASE (and while its note count still fits DENSITY · E). The rests are
   drawn anew: A' and B each with 0.35 - 0.25 DENSITY E, at least one of them; when the dice give none, the forced rest
   takes the slot the last forced one did not (B is never silent for long). A never rests (a motif is always stated
   first), nor A'' (it is where the period falls) */
static void mel_new_period(int npe, const mel_in *in, float (*rnd)(void)) {
  int n = mel_count(in);
  for (int f = MF_A; f <= MF_B; f++)
    if (!mel_have || rnd() < in->phrase || mel_m[f].n - n > 1 || n - mel_m[f].n > 1) {
      mel_onsets(&mel_m[f], n, npe, rnd);
      mel_contour(&mel_m[f], in, rnd);
    }
  float p = vd_clamp(0.35f - 0.25f * in->density * in->e, 0.05f, 0.35f);
  mel_rest[0] = mel_rest[3] = 0;
  for (int s = 1; s < 3; s++) mel_rest[s] = rnd() < p;
  if (!(mel_rest[1] | mel_rest[2])) { mel_rest_slot = 3 - mel_rest_slot; mel_rest[mel_rest_slot] = 1; }
  mel_have = 1;
}

/* a phrase begins at eighth `slot` of phrase `pid` (npe eighths, epb a bar): a first phrase (start, wake) starts its
   motif right here, else the motif keeps its place in the bars and the notes before `slot` (a host that jumped or
   looped in) are skipped. A kept motif whose FALL or LEAP moved by more than 0.15 takes a new contour here */
static void mel_begin(int pid, int slot, int npe, int epb, const mel_in *in, float (*rnd)(void)) {
  int period = mel_floor_div(pid, 4), ps = pid - 4 * period;
  mel_npe = npe; mel_epb = epb;
  if (period != mel_period || !mel_have) { mel_new_period(npe, in, rnd); mel_period = period; }
  for (int f = MF_A; f <= MF_B; f++)
    if (vd_absf(mel_m[f].fall - in->fall) > 0.15f || vd_absf(mel_m[f].leap - in->leap) > 0.15f) mel_contour(&mel_m[f], in, rnd);
  mel_cascade(&mel_m[MF_A2], &mel_m[MF_A], in);   /* on the range of now (OCTAVE, LEAP) */
  mel_pid = pid;
  mel_play = mel_fresh || !mel_rest[ps];
  mel_which = ps == 2 ? MF_B : ps == 3 ? MF_A2 : MF_A;
  mel_ofs = mel_fresh ? slot : 0;
  mel_first = mel_fresh;
  mel_fresh = 0;
  const motif *m = &mel_m[mel_which];
  for (mel_k = 0; mel_k < m->n && m->on[mel_k] + mel_ofs < slot; mel_k++) {}
  if (mel_k == 0) mel_prev = -1;
  mel_res = -1;
}

/* the pitch of mask (12-bit pitch classes) nearest t, below `prev` when dir < 0 and above it when dir > 0; a tie goes
   down (the contour falls). -1 when none lies within an octave */
static int mel_near(int t, int mask, int dir, int prev) {
  for (int d = 0; d <= 12; d++)
    for (int s = 0; s < 2; s++) {
      int p = s ? t + d : t - d;
      if (!(mask >> mel_pc(p) & 1) || (dir < 0 && p >= prev) || (dir > 0 && p <= prev)) continue;
      return p;
    }
  return -1;
}

/* the tones that may sound anywhere on the chord heard now: its own, and the COLOUR scale's that do not rub (a semitone
   from a chord tone) */
static int mel_soft_mask(const mel_in *in, int *chord) {
  int vi[3], vj[3], c = 0;
  cell_verts(h_cur, vi, vj);
  for (int q = 0; q < 3; q++) c |= 1 << pc_at(vi[q], vj[q]);
  *chord = c;
  return c | (mel_rot(MEL_SCALE[in->colour], in->home) & ~(mel_rot(c, 1) | mel_rot(c, -1)));
}

/* note k of motif m (on beat 1 or 3: strong; the phrase's last: last): its pitch on the chord heard now */
static int mel_pitch(const motif *m, int k, int strong, int last, const mel_in *in) {
  int chord, soft = mel_soft_mask(in, &chord), root = cell_root(h_cur), floor_ = mel_floor(in);
  int ceil_ = mel_ceil(in);
  int scale = mel_rot(MEL_SCALE[in->colour], in->home), rub = mel_rot(chord, 1) | mel_rot(chord, -1);
  int mask = last ? (1 << root | 1 << mel_pc(root + 7)) : strong ? chord : soft;
  int p, res = mel_res;
  mel_res = -1;
  if (mel_prev < 0) {   /* the phrase's first note: where the motif starts (lower when the mood is dark) */
    p = mel_near(floor_ + m->start - (int)(5 * vd_maxf(0, -in->mood)), mask, 0, 0);
  } else if (res >= 0 && (chord >> mel_pc(res) & 1) && !last) {
    p = res;              /* a passing tone's resolution: a step down to a chord tone */
  } else {
    int mv = m->mv[k], t = mel_prev + mv;
    p = -1;
    if (m->pass[k] && !last && !strong) {   /* a scale tone (the rubbing ones first) a step above a chord tone */
      int pm = scale & ~chord & (mel_rot(chord, 1) | mel_rot(chord, 2)), q = mel_near(t, pm & rub, mv < 0 ? -1 : 1, mel_prev);
      if (q < 0) q = mel_near(t, pm, mv < 0 ? -1 : 1, mel_prev);
      while (q > ceil_) q -= 12;   /* folded here, so its resolution is a step below where it sounds */
      if (q >= floor_ + 2) { p = q; mel_res = chord >> mel_pc(q - 1) & 1 ? q - 1 : q - 2; }
    }
    if (p < 0 && mv == -12 && (mask >> mel_pc(mel_prev) & 1) && mel_prev - 12 >= floor_) p = mel_prev - 12;
    if (last) {           /* the phrase's end: the root or fifth the contour points to, at most a fourth up (never a
                             leap up, nor the floor's: then the root or fifth below, else the nearest above the floor) */
      if (p < 0) p = mel_near(t, mask, mv < 0 ? -1 : mv > 0 ? 1 : 0, mel_prev);
      if (p > mel_prev + 5 || p < floor_) p = mel_near(mel_prev, mask, -1, mel_prev);
      if (p < floor_) p = mel_near(floor_, mask, 1, floor_ - 1);
    } else {
      if (p < 0) p = mel_near(t, mask, mv < 0 ? -1 : mv > 0 ? 1 : 0, mel_prev);
      if (p >= 0 && p < floor_) {   /* through the floor: one wide leap up instead (Kanaan's cascade) */
        int up = mel_prev + 12 * (1 + mel_wide(in));
        p = mask >> mel_pc(mel_prev) & 1 ? up : mel_near(up, mask, 1, mel_prev);
        mel_res = -1;
      }
    }
    if (p < 0) p = mel_near(t, mask, 0, 0);
  }
  if (p < 0) p = mel_prev >= 0 ? mel_prev : floor_ + 12;   /* never reached: every mask holds a chord tone */
  while (p > ceil_) p -= 12;
  while (p < floor_) p += 12;
  return p;
}

static void mel_queue(int left, int note, float vel, float pan, int len, int orn) {
  if (mel_qn >= MEL_Q) return;   /* eight notes due within one block cannot be written anyway */
  mnote *q = &mel_q[mel_qn++];
  q->left = left; q->note = note; q->vel = vel; q->pan = pan; q->len = len; q->orn = orn;
}

/* ---- the ornaments: the motif inside the motif -------------------------------------------------------------------- */
/* With probability 0.6 FRACTAL a note is answered by a small copy of its motif: a sixteenth later its own tone an octave
   up, then the motif's first three intervals from there, on the motif's rhythm at twice the speed (its eighths become
   sixteenths), at 0.45 of the note's velocity. One copy at a time, so they never pile up, and never more than ORN_MAX
   notes in any second. The copy falls like its motif but not under the note it answers (unless the tines' top leaves no
   room above): it glints above the line, it does not cross it.
   A pitch is chosen when it sounds, on the chord of that moment: a chord tone or a COLOUR tone that does not rub.
   The dice are the ornaments' own and are thrown for every note, so turning FRACTAL never changes the line */
#define ORN_MAX 10
/* the copy: its next note and their count, sixteenths since its start, its last pitch, the note it answers */
static struct { int k, n, at, prev, low, delay; float vel, pan; motif m; } orn;
static vd_noise orn_rng = { 0x51F15EEDu };
/* frames played; when the last ORN_MAX ornaments sounded; how many ever */
static uint32_t mel_clock, orn_at[ORN_MAX], orn_c;

static void orn_start(const motif *m, int note, float vel, float pan, int delay, float fractal) {
  float u = vd_noise_next(&orn_rng) * 0.5f + 0.5f;
  if (orn.k < orn.n || u >= 0.6f * fractal) return;
  orn.m = *m; orn.k = 0; orn.n = m->n < 4 ? m->n : 4; orn.at = -1;
  orn.prev = note + 12; orn.low = note; orn.vel = 0.45f * vel; orn.delay = delay;
  orn.pan = 1 - pan;                          /* it answers from the other side */
}
/* a sixteenth went by: the copy's next note, if it falls here */
static void orn_tick(int frame, const mel_in *in, float sr) {
  if (orn.k >= orn.n || ++orn.at < orn.m.on[orn.k]) return;
  int mv = orn.m.mv[orn.k++], chord, mask = mel_soft_mask(in, &chord);
  int top = mel_ceil(in) + 12 < TINE_TOP ? mel_ceil(in) + 12 : TINE_TOP;
  int p = mel_near(orn.prev + mv, mask, mv < 0 ? -1 : mv > 0 ? 1 : 0, orn.prev);
  if (p < 0) p = mel_near(orn.prev + mv, mask, 0, 0);
  while (p < orn.low) p += 12;
  while (p > top) p -= 12;
  orn.prev = p;
  uint32_t now = mel_clock + (uint32_t)(frame + orn.delay), *slot = &orn_at[orn_c % ORN_MAX];
  if (orn_c >= ORN_MAX && (int32_t)(now - *slot) < (int32_t)sr) return;   /* a very fast host: this note is not heard */
  *slot = now; orn_c++;
  mel_queue(frame + orn.delay, p, orn.vel, orn.pan, (int)(0.2f * sr), 1);
}

/* the motif's next note, if it falls on eighth `slot`: written at `frame` of this block (+ WEAR's delay) */
static void mel_note(int slot, int frame, const mel_in *in, float sr, float (*rnd)(void)) {
  const motif *m = &mel_m[mel_which];
  if (!mel_play || mel_k >= m->n || m->on[mel_k] + mel_ofs != slot) return;
  int k = mel_k++, last = k == m->n - 1 || m->on[k + 1] + mel_ofs >= mel_npe;
  int strong = (slot % mel_epb) % 4 == 0, p = mel_pitch(m, k, strong, last, in);
  mel_prev = p;
  /* a missed note: the hand slipped, the line goes on – never the phrase's end, nor the note that answers a wake */
  if (!last && !(k == 0 && mel_first) && rnd() < 0.15f * in->wear) return;
  float pos = (float)slot / (float)mel_npe, arc = vd_sin(0.05f + 0.4f * pos);
  float vel = vd_clamp(0.40f + 0.25f * arc + (strong ? 0.12f : 0) + 0.06f * rnd(), 0.1f, 1);
  float pan = vd_clamp(0.5f + 0.25f * (float)(p - 78 - 12 * in->octave) / 18.0f + 0.1f * (rnd() - 0.5f), 0.15f, 0.85f);
  int delay = (int)(rnd() * 0.030f * in->wear * sr);
  vel = last ? vel * 0.9f : vel;
  mel_queue(frame + delay, p, vel, pan, (int)((last ? 0.5f : 0.4f) * sr), 0);
  orn_start(m, p, vel, pan, delay, in->fractal);
}

/* every asleep block, tick or not: the next phrase is a first one (a sleep shorter than a sixteenth sees no tick, and
   the wake's first phrase must still start at once, not rest) */
static void mel_asleep(void) { mel_fresh = 1; orn.k = orn.n; }

/* a sixteenth of the clock (the writer works on the eighths, the ornaments on every one; a clock that jumped drops
   them). Asleep it stops (mel_asleep marks the next phrase). sr: for WEAR's delay and the notes' MIDI length */
static void mel_tick(const clk_tick *tk, int asleep, const mel_in *in, float sr, float (*rnd)(void)) {
  if (asleep) return;
  if (tk->jump) orn.k = orn.n;
  orn_tick(tk->frame, in, sr);
  if (tk->tib & 1) return;
  int epb = (tk->bar_ticks + 1) / 2, npe = 2 * epb;
  if (npe > MEL_NPE_MAX) npe = MEL_NPE_MAX;
  int slot = (tk->bar & 1) * epb + tk->tib / 2, pid = mel_floor_div(tk->bar, 2);
  if (slot >= npe) return;
  if (pid != mel_pid || slot <= mel_slot || tk->jump || mel_fresh) mel_begin(pid, slot, npe, epb, in, rnd);
  mel_slot = slot;
  mel_note(slot, tk->frame, in, sr, rnd);
}

/* the block that wakes from asleep: the first phrase starts now, if this block's tick did not already start it (a
   host's clock between two eighths) – at the eighth under way, its first note at frame 0, the rest on the eighths that
   follow, so it is heard within 0.3 s. The own clock restarts on beat 1 instead (clock_restart), so its tick starts it */
static void mel_start_now(const mel_in *in, float sr, float (*rnd)(void)) {
  if (!mel_fresh || clk_tib < 0) return;
  int epb = (clk_bar_ticks + 1) / 2, npe = 2 * epb;
  if (npe > MEL_NPE_MAX) npe = MEL_NPE_MAX;
  int slot = (clk_bar & 1) * epb + clk_tib / 2;
  if (slot >= npe) return;
  mel_begin(mel_floor_div(clk_bar, 2), slot, npe, epb, in, rnd);
  mel_slot = slot;
  mel_note(slot, 0, in, sr, rnd);
}

/* the last note before sleep: the home root, soft and late, as if the comb hesitated. The caller then keeps the
   writer silent (mel_asleep), so nothing follows it */
static void mel_last_note(const mel_in *in, float sr) {
  int note = mel_floor(in) + in->home;
  mel_queue((int)(0.35f * sr), note > TINE_TOP ? note - 12 : note, 0.45f, 0.5f, (int)(0.5f * sr), 0);
}

/* the notes due in a block of n frames, in order of their frames, into out[] (at most max); the rest wait */
static int mel_due(int n, mnote *out, int max) {
  int c = 0, w = 0;
  for (int i = 0; i < mel_qn; i++) {
    mnote q = mel_q[i];
    if (q.left < n && c < max) {
      int j = c++;
      for (; j > 0 && out[j - 1].left > q.left; j--) out[j] = out[j - 1];
      out[j] = q;
    } else { q.left = q.left < n ? 0 : q.left - n; mel_q[w++] = q; }
  }
  mel_qn = w;
  mel_clock += (uint32_t)n;
  return c;
}

#endif
