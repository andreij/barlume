/*
 * lume_harmony.h – the audio flow's clock and its harmony walker.
 *
 * The clock counts sixteenths: its own TEMPO x (0.85 + 0.15 E) (the box slows as it tires), or – SYNC FOLLOW with a
 * host clock playing – the host's bpm, beat and bar_start, sample-exact. At most one sixteenth falls in a block (a
 * block is <= 256 frames; a sixteenth at 999 BPM is 662 frames at 44.1 kHz), so a block reports one tick at most,
 * with the frame it falls on. Bars of 4 beats (the host's signature when it gives one), phrases of 2 bars, periods
 * of 4 phrases.
 *
 * The walker: the chord is a cell of the lattice. On the change's last beat it picks the next cell (one PLR move, two
 * with ROAM·E) and the pad light glides there; on the bar line the chord sounds. Moves are weighted towards the home
 * cell (anchored: set by a new HOME and where F2's walk arrives) + 3.5·SIDE·mood along the fifths axis, and never undo
 * the last move heard; every 4th change cadences home when near and away for two changes; with E < 0.1 it walks home.
 * F2 or a new HOME: home along the shortest walk, one step a beat, then it rests there for CHANGE bars. A key MOVE walks
 * the same way, but its first step sounds on the key itself. In a host loop shorter than CHANGE the chord
 * changes once a pass, on the loop's first bar line.
 */
#ifndef LUME_HARMONY_H
#define LUME_HARMONY_H
#include "lume_shared.h"
#include "lume_math.h"
#include "lume_lattice.h"

/* ---- the clock ------------------------------------------------------------------------------------------------------ */
/* a sixteenth: its frame, its place in the bar, the bar; wraps: the host's loop ends before the next beat; jump: not
   the one after the last (a start, or the host moved its position) */
typedef struct { int frame, tib, bar, bar_ticks, wraps, jump; } clk_tick;

static float clk_ph = 1;                    /* own clock: position inside the sixteenth (1 = the first falls at once) */
static int clk_tib = -1, clk_bar, clk_bar_ticks = 16;
static double clk_host_last = -1e300;       /* the host's last sixteenth taken (a jump or a new start = a new tick) */
static float clk_spt, clk_bpm;              /* this block: sixteenths per frame, the tempo heard (for the picture) */
static int clk_following;
static int clk_loop_bar0, clk_loop_bars;    /* the host's loop: its first bar line and how many it holds (0 = none) */
static double clk_loop_q0, clk_loop_q1;     /* the host's loop in sixteenths, when clock_loop found one (else q1 < q0) */

static double floor_d(double x) { double f = (double)(int64_t)x; return f > x ? f - 1 : f; }   /* |x| < 2^63 */

/* the host's position, when SYNC follows it and it plays with sane numbers (every float checked: a NaN or infinity
   from a host never reaches the music) */
static int clock_host(const vibe_transport_info *h, int sync) {
  if (!sync || !h->has || !h->playing) return 0;
  if (!lm_isfinite(h->bpm) || h->bpm < 20 || h->bpm > 999) return 0;
  if (!lm_isfinite_d(h->beat) || !lm_isfinite_d(h->bar_start)) return 0;
  return h->beat > -1e7 && h->beat < 1e7 && h->bar_start > -1e7 && h->bar_start < 1e7;
}

/* the host's loop (bl quarters a bar): in sixteenths, and the bar lines inside [loop_start, loop_end) */
static void clock_loop(const vibe_transport_info *h, double bl) {
  clk_loop_bars = 0; clk_loop_q0 = 0; clk_loop_q1 = -1;
  if (!h->loop || !lm_isfinite_d(h->loop_start) || !lm_isfinite_d(h->loop_end)) return;
  if (!(h->loop_start > -1e7 && h->loop_end < 1e7 && h->loop_end > h->loop_start)) return;
  double b0 = -floor_d(-(h->loop_start / bl) + 1e-6), b1 = -floor_d(-(h->loop_end / bl) + 1e-6);   /* ceilings */
  clk_loop_bar0 = (int)b0; clk_loop_bars = (int)(b1 - b0);
  clk_loop_q0 = h->loop_start * 4; clk_loop_q1 = h->loop_end * 4;
}

static int clock_block(int n, float sr, float tempo, float e, int sync, clk_tick *tk) {
  const vibe_transport_info *h = vibe_transport();
  int got = 0;
  clk_following = clock_host(h, sync);
  if (clk_following) {
    int sn = h->sig_num, sd = h->sig_den;
    double bl = sn >= 1 && sn <= 32 && (sd == 2 || sd == 4 || sd == 8 || sd == 16) ? sn * 4.0 / sd : 4.0;   /* quarters */
    double q0 = h->beat * 4, dq = h->bpm / 60.0 * 4 / sr;
    clk_bpm = h->bpm; clk_spt = (float)dq;
    clock_loop(h, bl);
    /* a hair before the loop's end – within the floor's own 1e-6 (a host that adds up its position block by block), or
       whose wrap was already taken (predicted in the last block): as if wrapped, never the end's sixteenth */
    if (clk_loop_q1 > clk_loop_q0 && q0 < clk_loop_q1 &&
        (q0 + 1e-6 >= clk_loop_q1 || (clk_host_last == floor_d(clk_loop_q0 + 1e-6) && q0 > clk_loop_q1 - 0.25)))
      q0 -= clk_loop_q1 - clk_loop_q0;
    double k0 = floor_d(q0 + 1e-6), k = k0;
    /* a hair behind the sixteenth already taken (its crossing was predicted in the last block, but the host's position
       runs a little slower than its tempo – a MIDI clock's correction, a tempo ramp – or jitters back): the same one */
    if (k0 == clk_host_last - 1 && clk_host_last - q0 < 0.25) k0 = clk_host_last;
    tk->jump = 0;
    if (k0 != clk_host_last) {   /* a start or a jump – or the next one, a hair early or late, or the loop's wrap: this sixteenth */
      double last_in = -floor_d(-clk_loop_q1 + 1e-6) - 1;   /* the loop's last sixteenth (its end rounded up, less one) */
      tk->jump = !(k0 == clk_host_last + 1 ||
                   (clk_loop_q1 > clk_loop_q0 && k0 == floor_d(clk_loop_q0 + 1e-6) && clk_host_last == last_in));
      k = k0; got = 1; tk->frame = 0;
    }
    else if (q0 + n * dq >= k0 + 1 || (q0 < clk_loop_q1 && q0 + n * dq >= clk_loop_q1)) {   /* the next one in this block */
      /* the loop's end comes first: the host wraps there, so the sixteenth heard is the loop's first – on the frame of
         the wrap, never the end's sixteenth and then the start's a block later (a double) */
      double at = k0 + 1;
      if (q0 < clk_loop_q1 && clk_loop_q1 <= k0 + 1) { at = clk_loop_q1; k = floor_d(clk_loop_q0 + 1e-6); }
      else k = k0 + 1;
      got = 1;
      tk->frame = (int)((at - q0) / dq + 0.999);
      if (tk->frame > n - 1) tk->frame = n - 1;
      if (tk->frame < 0) tk->frame = 0;
    }
    if (got) {   /* its bar and its place in the bar, by floor division (odd host numbers never make it loop) */
      int bt = (int)(bl * 4 + 0.5);
      double bs = floor_d(h->bar_start / bl + 0.5), rel = k - bs * bt, d = floor_d(rel / bt);
      clk_host_last = k; clk_tib = (int)(rel - d * bt); clk_bar = (int)(bs + d); clk_bar_ticks = bt;
      tk->wraps = k < clk_loop_q1 && k + 4 >= clk_loop_q1;
    }
    clk_ph = (float)(q0 + n * dq - clk_host_last);   /* the own clock carries on from here when the host stops */
    clk_ph = vd_clamp(clk_ph, 0, 1);
  } else {
    clk_host_last = -1e300; clk_loop_bars = 0; clk_loop_q1 = -1;
    clk_bpm = tempo * (0.85f + 0.15f * e);
    clk_spt = clk_bpm / 60.0f * 4 / sr;
    if (clk_ph + n * clk_spt >= 1) {
      got = 1;
      tk->frame = (int)((1 - clk_ph) / clk_spt + 0.999f);
      if (tk->frame > n - 1) tk->frame = n - 1;
      if (tk->frame < 0) tk->frame = 0;
      clk_ph += n * clk_spt - 1;
      clk_bar_ticks = 16; tk->wraps = 0; tk->jump = 0;
      if (++clk_tib >= clk_bar_ticks) { clk_tib = 0; clk_bar++; }
    } else clk_ph += n * clk_spt;
    clk_ph = vd_clamp(clk_ph, 0, 1);
  }
  tk->tib = clk_tib; tk->bar = clk_bar; tk->bar_ticks = clk_bar_ticks;
  return got;
}

/* a wake from asleep on the own clock: its next sixteenth falls at once (frame 0 of this block, as clock_restart runs
   before clock_block) and is beat 1 of a phrase (the next even bar), so the first phrase after a wind starts on its
   first beat. Under a host the host keeps the time: nothing changes. Returns 1 when it
   restarted (the caller reports it as a jump) */
static int clock_restart(int sync) {
  if (clock_host(vibe_transport(), sync) || clk_tib < 0) return 0;
  clk_ph = 1; clk_tib = -1; clk_bar = (clk_bar + 2) & ~1;
  return 1;
}

/* A host loop shorter than CHANGE would never reach the next change: inside it the chord changes once a pass, on the
   loop's first bar line. Elsewhere every CHANGE bars, counted from bar 0. */
static int clk_short_loop(int bar, int change_bars) {
  return clk_loop_bars > 0 && clk_loop_bars < change_bars && bar >= clk_loop_bar0 && bar < clk_loop_bar0 + clk_loop_bars;
}
static int clk_change_bar(int bar, int change_bars) {
  if (clk_short_loop(bar, change_bars)) return bar == clk_loop_bar0;
  return (bar % change_bars + change_bars) % change_bars == 0;
}

/* ---- the walker ----------------------------------------------------------------------------------------------------- */
#define HOME_ID(pc) (12 + (pc))             /* home is always a minor triad (a key plays its note and moves home there) */
#define WRAP 32                             /* the safety net: |i| or |j| beyond this and the harmony moves a period back */
static cell h_cur = { 0, -1, 0 };           /* the sounding chord: A minor */
static cell h_next;                         /* decided on the change's last beat, sounding from the bar line h_next_bar */
static cell h_home_cell = { 0, -1, 0 };     /* the copy of home the walk leans around: anchored, so it cannot drift */
static int h_pending, h_next_move, h_next_bar, h_last_move = -1, h_changes, h_away, h_homing, h_free_bar, h_home = HOME_ID(9);
static int h_jumped;                        /* the host moved its position since the last beat (a jump between beats) */
static int h_since = 8;                     /* sixteenths since a key's step (h_homing 2), counted up to 8 */
static cell h_key_from;                     /* a key's step, while it may still be undone (h_key_open): the chord it */
static int h_key_last, h_key_away, h_key_open;   /* left, the move heard and h_away before it */
static uint32_t h_key_t;                    /* and the audio frame of the block it sounded in */
static float h_gx0, h_gy0, h_gx1, h_gy1, h_gt = 4;   /* the light's glide: from, to, ticks into it (4 = done) */

static void walker_init(void) {
  cell_centre(h_cur, &h_gx1, &h_gy1);
  h_gx0 = h_gx1; h_gy0 = h_gy1;
}

/* where the light's centre is now: a smooth glide over one beat (4 sixteenths) */
static void walker_centre(float *x, float *y) {
  float p = vd_clamp(h_gt * 0.25f, 0, 1), s = p * p * (3 - 2 * p);
  *x = h_gx0 + (h_gx1 - h_gx0) * s; *y = h_gy0 + (h_gy1 - h_gy0) * s;
}
static void glide_to(cell c) {
  walker_centre(&h_gx0, &h_gy0);
  cell_centre(c, &h_gx1, &h_gy1);
  h_gt = 0;
}
static void walker_advance(int n, float spt) { h_gt = vd_minf(h_gt + n * spt, 4); }   /* the glide, once a block */

/* one weighted move from c: each candidate's weight falls with its distance to the target (ROAM flattens it) */
static int pick_move(cell c, int not_move, float tx, float ty, float roam, float u) {
  float w[3], sum = 0, k = 0.3f + 2.7f * (1 - roam);
  for (int m = 0; m < 3; m++) {
    float x, y; cell_centre(cell_move(c, m), &x, &y);
    float d = ((x - tx) * (x - tx) + (y - ty) * (y - ty)) / (SIDE * SIDE);
    w[m] = m == not_move ? 0 : lm_exp2(-k * d);
    sum += w[m];
  }
  int pick = -1;
  u *= sum;
  for (int m = 0; m < 3; m++) if (w[m] > 0) { pick = m; if (u <= w[m]) break; u -= w[m]; }   /* rounding: the last allowed */
  return pick < 0 ? (not_move + 1) % 3 : pick;
}

/* The next chord from the current one (0 = stay). No move ever repeats the last one heard (h_last_move): that is the
   immediate undo, and the walks of nb_next never take it either. Homing (F2, a new HOME): a step a beat; tired
   (E < 0.1): a step a change; a cadence – every 4th change, once the walk has been away for two changes or more and
   home is one or two moves off – all the way home. h_last_move changes only when the chord sounds (walker_sound), so
   a decision called off leaves nothing behind. */
static int walker_decide(float e, float mood, float roam, float (*rnd)(void)) {
  int last = h_last_move, steps = 0, to_home = nb_dist[last + 1][cell_id(h_cur)][h_home];
  int cadence = h_changes % 4 == 3 && h_away >= 2 && to_home >= 1 && to_home <= 2;
  cell c = h_cur;
  if (h_homing || e < 0.1f || cadence) {
    int n = cadence ? to_home : 1;
    for (; steps < n && cell_id(c) != h_home; steps++) { last = nb_next[last + 1][cell_id(c)][h_home]; c = cell_move(c, last); }
  } else {   /* towards the anchored home + 3.5 SIDE * mood along the fifths, one move (two with ROAM * E) */
    float hx, hy; cell_centre(h_home_cell, &hx, &hy);
    float tx = hx + 3.5f * SIDE * mood, ty = hy;
    int n = 1 + (rnd() < roam * e);
    for (; steps < n; steps++) { last = pick_move(c, last, tx, ty, roam, rnd()); c = cell_move(c, last); }
  }
  if (!steps) return 0;
  h_next = c; h_next_move = last; h_pending = 1;
  glide_to(c);
  return 1;
}

/* the decided chord sounds: its last move is now the one never to repeat */
static void walker_sound(void) {
  h_cur = h_next; h_pending = 0; h_last_move = h_next_move; h_key_open = 0;   /* another chord: a key's step stays */
  h_away = cell_id(h_cur) == h_home ? 0 : h_away + 1;
}
static void walker_call_off(void) { if (h_pending) { h_pending = 0; glide_to(h_cur); } }   /* the light goes back */

/* A new home or F2: head home along the shortest walk, a step a beat, the first decided at once (it sounds on the next
   beat). Already home: a move not yet heard is called off and the walker rests there for CHANGE bars. */
static void walker_go_home(int home_id, int change_bars, float e, float mood, float roam, float (*rnd)(void)) {
  if (home_id != h_home) { float x, y; cell_centre(h_cur, &x, &y); h_home = home_id; h_home_cell = cell_nearest(h_home, x, y); }
  walker_call_off();
  if (cell_id(h_cur) == h_home) { h_homing = 0; h_away = 0; h_home_cell = h_cur; h_free_bar = clk_bar + 1 + change_bars; return; }
  h_homing = 1;
  walker_decide(e, mood, roam, rnd);
}

/* A key MOVE: everything starts on the key. Home is set as for a new HOME, and the walk's first step sounds
   at once (the light starts its glide there); then the walk goes on one step a beat, each decided and heard on its own
   beat (h_homing 2: the light follows the sound, it does not anticipate it), then rests home for CHANGE bars. Already
   home: nothing moves.
   A chord rolled on a keyboard comes as several MOVEs a few ms apart, in different blocks: a MOVE within `window`
   audio frames (30 ms) of the last key's step first undoes that step – the chord, the move heard and h_away go back,
   home is anchored from there – so the roll takes one step, the one towards its last home.
   `now`: the audio frame count at this block's start. Returns 1 when the chord changed (now, in this block) */
static int walker_key_home(int home_id, int change_bars, float e, float mood, float roam, float (*rnd)(void),
                           uint32_t now, uint32_t window) {
  int undone = h_key_open && now - h_key_t < window;
  if (undone) {
    float x, y;
    walker_call_off();
    h_cur = h_key_from; h_last_move = h_key_last; h_away = h_key_away;
    glide_to(h_cur);
    cell_centre(h_cur, &x, &y); h_home = home_id; h_home_cell = cell_nearest(h_home, x, y);
  }
  h_key_open = 0;
  walker_go_home(home_id, change_bars, e, mood, roam, rnd);
  if (!h_homing || !h_pending) return undone;   /* undone, and home already: the chord went back, that is the change */
  cell from = h_cur;
  int last = h_last_move, away = h_away;
  walker_sound();
  h_key_from = from; h_key_last = last; h_key_away = away; h_key_t = now; h_key_open = 1;
  h_since = 0;
  if (cell_id(h_cur) == h_home) { h_homing = 0; h_home_cell = h_cur; h_free_bar = clk_bar + 1 + change_bars; }
  else h_homing = 2;
  return 1;
}

/* a sixteenth of the clock: returns 1 when the chord changed on it (its frame is the tick's) */
static int walker_tick(const clk_tick *tk, int change_bars, float e, float mood, float roam, float (*rnd)(void)) {
  int changed = 0;
  h_jumped |= tk->jump;        /* a relocation that lands between beats is kept for the next beat */
  if (h_since < 8) h_since++;
  if (h_since >= 2) h_key_open = 0;   /* long past the chord window: the frame counter may wrap, an old step is never undone */
  if (tk->tib % 4) return 0;   /* beats only */
  int jumped = h_jumped;
  h_jumped = 0;
  /* the bar's last beat (any signature: 4/4 → tick 12, 3/4 → 8, 5/8 → 8, a bar of one beat → its downbeat), or the
     last beat before a short loop wraps (a loop need not end on a bar line): the next bar line heard is the loop's first */
  int loop_end = tk->wraps && clk_short_loop(tk->bar, change_bars);
  int bar_line = tk->tib == 0, last_beat = loop_end || tk->tib == (tk->bar_ticks - 1) / 4 * 4;
  if (h_homing) {   /* one step a beat */
    if (h_homing == 2) {   /* a key's walk: decided and heard on this beat – not on one that falls within a sixteenth
                              of the key's own step (two steps would sound as one stumble) */
      if (h_since < 2) return 0;
      walker_decide(e, mood, roam, rnd);
    }
    if (h_pending) { walker_sound(); changed = 1; }
    if (cell_id(h_cur) == h_home) {   /* arrived: home is anchored here (only here and on a new HOME – a cadence or a
                                         tired walk that ends on another copy of home must not drag the anchor along) */
      h_homing = 0; h_home_cell = h_cur; h_free_bar = tk->bar + (bar_line ? 0 : 1) + change_bars;
    } else if (h_homing == 1) walker_decide(e, mood, roam, rnd);
    return changed;
  }
  /* the decided move sounds on its bar line; it is called off on another bar line, on its own when CHANGE was turned
     since, or when the host jumped – never on the beats between a short loop's last and its wrap to the first bar line
     (a loop that does not start on one: decided before the wrap, it sounds after it) */
  int its_bar = tk->bar == h_next_bar;
  if (h_pending && bar_line && its_bar && clk_change_bar(tk->bar, change_bars)) { walker_sound(); h_changes++; changed = 1; }
  else if (jumped || bar_line || its_bar) walker_call_off();
  if (last_beat) {   /* the next bar line heard: after the host's wrap, the loop's first */
    int nb = tk->wraps && clk_loop_bars > 0 ? clk_loop_bar0 : tk->bar + 1;
    if (h_free_bar - nb > change_bars) h_free_bar = nb;   /* the host looped back: never wait for a bar it skipped */
    if (clk_change_bar(nb, change_bars) && nb >= h_free_bar && !(h_pending && h_next_bar == nb) &&
        walker_decide(e, mood, roam, rnd))
      h_next_bar = nb;
  }
  return changed;
}

/* The safety net (the anchored walk stays within a few cells of home, but a home re-anchored on arrival, again and
   again for hours, could still creep): past |i| or |j| > WRAP the harmony moves to its copy 12 fifths or 3 major
   thirds nearer the origin – the same pitch classes, so nothing is heard, and every packing (7-bit rings, 12-bit
   cells) stays in range. On any sixteenth that did not change the chord (the caller's rule; a bar of one beat at
   CHANGE 1 changes on every beat, a bar of two sixteenths on every other one – each still has sixteenths without a
   change), in every meter, decided or homing or not: a move decided moves with it. The picture snaps its camera,
   rings and wobble by the same period (cell_period_shift). Returns 1 and the shift in px for the caller's orbit
   centre. */
static int walker_wrap(float *dx, float *dy) {
  int di = h_cur.i > WRAP ? -12 : h_cur.i < -WRAP ? 12 : 0, dj = h_cur.j > WRAP ? -3 : h_cur.j < -WRAP ? 3 : 0;
  if (!di && !dj) return 0;
  *dx = (di + dj * 0.5f) * SIDE; *dy = -dj * HH;
  h_cur.i += di; h_cur.j += dj; h_home_cell.i += di; h_home_cell.j += dj;
  if (h_pending) { h_next.i += di; h_next.j += dj; }
  if (h_key_open) { h_key_from.i += di; h_key_from.j += dj; }
  h_gx0 += *dx; h_gx1 += *dx; h_gy0 += *dy; h_gy1 += *dy;
  return 1;
}

#endif
