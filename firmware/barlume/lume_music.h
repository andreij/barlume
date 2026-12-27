/*
 * lume_music.h – the audio flow's composer: the spring, the mood, the clock and the harmony (lume_harmony.h), the
 * orbit, the notes and MIDI out (lume_midi.h), and the mix of the four layers (lume_voices.h, lume_layers.h) with
 * their levels, the energy's scaling and sleep. It owns the music; the control flow only sends gestures (totals,
 * counters, the req ring) and reads what is published (sh_*, the event ring).
 *
 * The melody is written by lume_melody.h on the clock's eighths; its notes strike the tines at their frames, go out on
 * MIDI channel 1 and ring their stars (the event ring).
 * Randomness here is the audio flow's own vd_noise – never vd_rand, which belongs to the control flow.
 */
#ifndef LUME_MUSIC_H
#define LUME_MUSIC_H
#include "lume_shared.h"
#include "lume_math.h"
#include "lume_lattice.h"
#include "lume_harmony.h"
#include "lume_midi.h"
#include "lume_voices.h"
#include "lume_layers.h"
#include "lume_melody.h"
#include "lume_fx.h"

static float a_sr, a_inv_sr;
static vd_noise a_rng = { 12345 };
static float a_energy = 0.85f, a_push, a_wind_seen, a_push_seen, a_ox, a_oy, a_phx, a_phy = 0.25f;
static float a_lx, a_ly;                    /* the pad light where the last block left it (the keys' stars) */
static uint32_t a_rq_wind_seen, a_rq_home_seen;
static int a_home_pc = 9;
static float a_wow_ph, a_flut_ph;
static float a_sl_pad = 1, a_sl_noise = 1, a_sl_drone = 1;   /* sleep: 1 awake; asleep −10 dB a second (the drone to a breath) */
static int a_was_asleep, a_was_quiet;       /* the last block was asleep; asleep or stopped (the next that is not: a wake) */
static uint32_t a_rq_sleep_seen;
static int a_sleepy, a_breath;              /* F6's run-down is on; the box is winding itself (rewind) */
static int a_hold_seen;                     /* HOLD, the last block */
static float a_asleep_s;                    /* how long it has been asleep */
static int a_last;                          /* the last note before sleep is written: the melody is over */
static float a_run = 1;                     /* the brake: 1 turning … 0 stopped */
static float a_pad_g, a_drone_g, a_noise_g, a_tines_g;   /* the layers' gains where their glides stand (carried across blocks) */
static float a_pitch[VIBE_MAX_BLOCK], a_l[VIBE_MAX_BLOCK], a_r[VIBE_MAX_BLOCK], a_g[VIBE_MAX_BLOCK];   /* scratch, sized by the largest block */
static float a_tl[VIBE_MAX_BLOCK], a_tr[VIBE_MAX_BLOCK];   /* the layer being rendered */
static float a_rev_l[VIBE_MAX_BLOCK], a_rev_r[VIBE_MAX_BLOCK], a_dly[VIBE_MAX_BLOCK];   /* the sends */

/* the layers' gains at level 1 and full energy, set from the rendered rms: the pad leads, the drone ≈ 6 dB
   under it at their default levels, the noise ≈ 10 dB under the pad */
#define PAD_LEVEL 0.125f
#define DRONE_LEVEL 0.050f
#define NOISE_LEVEL 0.40f
/* asleep the drone keeps this fraction, a breath ≤ 0.003 rms. The harmony sleeps on its home chord, where no
   pedal tone rubs and nothing dips the drone: above DRONE 0.5 the fraction falls, so a loud drone breathes no louder */
#define DRONE_BREATH(level) vd_minf(0.16f, 0.080f / vd_maxf(level, 0.01f))
/* the sends: how much of each layer reaches the reverb and the echo. The echo takes mostly the melody, so its
   repeats answer the phrases and never smear the held chord; the drone stays out of it. Only a little drone goes to the
   reverb: a small room has a peak or a dip at every held low tone, and with a send of 0.40 a new home would move the
   drone's root and fifth by −4 to +8 dB; at 0.12 it is −1 to +3 dB, and the breath of a sleeping box stays a breath */
enum { LY_DRONE, LY_PAD, LY_MELODY, LY_NOISE };
static const float SEND_REV[4] = { 0.12f, 0.60f, 0.70f, 0.50f }, SEND_DLY[4] = { 0, 0.15f, 0.80f, 0.10f };
#define EL_DEFAULT (0.15f + 0.85f * 0.85f)  /* the energy factor at the starting E: there the melody sounds as before */

#define E_ASLEEP 0.03f
#define E_LAST 0.06f                        /* below it one last note, then the melody is silent */
#define SLEEP_S 8.0f                        /* F6: from fully wound to asleep */
#define REWIND_AFTER_S 20.0f                /* asleep this long, the box winds itself (parameter rewind) … */
#define REWIND_TO 0.5f
#define BREATH_S 3.0f                       /* … to here, in one breath */
#define E_SONG 0.35f                        /* while a host plays, the spring does not run down below this by itself */
#define BRAKE_S 1.5f
#define RELEASE_S 0.5f
static const int CHANGE_BARS[4] = { 1, 2, 4, 8 };

static float frand(void) { return vd_noise_next(&a_rng) * 0.5f + 0.5f; }
/* the melody writer's own stream: the harmony's walk never depends on what the melody draws (or on how many draws a
   later item adds to it) */
static vd_noise a_mel_rng = { 0x2F6B1D35u };
static float mrand(void) { return vd_noise_next(&a_mel_rng) * 0.5f + 0.5f; }

static void audio_init(float sr) {
  a_sr = sr; a_inv_sr = 1.0f / sr;
  drone_lfo_rate(sr); glide_init(sr); tines_init(sr); pad_init(sr); noise_init(sr); fx_init(sr); midi_init();
  plr_init(); walker_init();
  walker_centre(&a_ox, &a_oy);
  a_lx = sh_lx = a_ox; a_ly = sh_ly = a_oy; sh_ox = a_ox; sh_oy = a_oy; sh_cell = cell_pack(h_cur); sh_home = cell_pack(h_home_cell);
}

static int round_param(int i) { float v = P[i]; return (int)(v + (v < 0 ? -0.5f : 0.5f)); }

/* the melody's notes and their ornaments due in this block: on MIDI channel 1 at their frames, and a ring on their
   stars (the vertex of their pitch class nearest the pad light); the tines strike them in the render */
static int melody_due(mnote *due, int n, float lx, float ly) {
  int nd = mel_due(n, due, MEL_Q);
  for (int d = 0; d < nd; d++) {
    int note = due[d].note < 0 ? 0 : due[d].note > 127 ? 127 : due[d].note, i, j;
    midi_note(note, due[d].vel, due[d].len, due[d].left, -1);
    nearest_pc(note % 12, lx, ly, &i, &j);
    ev_push(EV_PLUCK, i, j, due[d].vel, note % 12, due[d].orn);
  }
  return nd;
}

/* keys, MIDI notes and touches from the control flow, taken at the block's start. Every key sounds at once:
   on the tines (+12·octave, at the velocity the control flow sent: a MOVE's is already × 0.8), on MIDI channel 1 (closed
   at its release or after 0.5 s; asleep too) and as a ring on the star of its pitch class nearest the light (lx, ly:
   the last block's). Returns the pitch class of the last MOVE taken – the home it names – or -1 */
static int take_requests(float lx, float ly, int octave, int keys_play, int voice, float tone) {
  uint32_t w = rq_w, r = rq_r;
  int moved = -1;
  VIBE_ACQUIRE();
  for (; r != w; r++) {
    uint32_t v = rq_ring[r & (RQ_N - 1)];
    int kind = (int)(v & 7), key = (int)(v >> 3 & 127), note = key + 12 * octave, pad = (int)(v >> 17 & 127) - 64;
    int from = pad > 0 ? 127 + pad : key;   /* who plays: a key and a pad on the same note never close each other's */
    float vel = (float)(v >> 10 & 127) / 127.0f;
    note = note < 0 ? 0 : note > 127 ? 127 : note;
    if (kind == RQ_TOUCH) {   /* a tapped star sounds only when keys = PLAY (the control flow already rang it) */
      int i = (int)(v >> 17 & 127) - 64, j = (int)(v >> 24 & 127) - 64;
      if (keys_play) tine_strike((float)(60 + pc_at(i, j) + 12 * octave), vel, 0.5f, voice, tone);
      continue;
    }
    if (kind == RQ_OFF) { midi_key_off(from, 0); continue; }   /* the raw key or the pad: OCTAVE may have moved since */
    int bi, bj;
    nearest_pc(note % 12, lx, ly, &bi, &bj);
    tine_strike((float)note, vel, 0.5f, voice, tone);
    midi_note(note, vel, (int)(0.5f * a_sr), 0, from);
    ev_push(EV_KEY, bi, bj, vel, note % 12, 0);
    if (kind == RQ_MOVE) moved = key % 12;
  }
  VIBE_RELEASE(); rq_r = r;   /* the slots are read before the producer may reuse them */
  return moved;
}

/* the notes the pad's three voices hold, and the drone's root (A2–G#3) + fifth (for MIDI out) */
static void held_notes(int pad[3], int drone[2]) {
  for (int k = 0; k < 3; k++) pad[k] = PV[k].note;
  drone[0] = drone_root(a_home_pc); drone[1] = drone[0] + 7;
}

/* the layer just rendered goes to the dry sum and the two sends, and its buffer is empty again */
static void layer_mix(int layer, int n) {
  float rev = SEND_REV[layer], dly = 0.5f * SEND_DLY[layer];
  for (int i = 0; i < n; i++) {
    float l = a_tl[i], r = a_tr[i];
    a_l[i] += l; a_r[i] += r;
    a_rev_l[i] += rev * l; a_rev_r[i] += rev * r; a_dly[i] += dly * (l + r);
    a_tl[i] = a_tr[i] = 0;
  }
}

/* the spring: u = 0.35 + 0.65 E runs down as du/dt = −u / rundown, in SLEEP_S after F6; WIND adds, F1 winds fully.
   HOLD freezes the energy wherever it is, STOP everything but the hand. With `rewind` a box asleep for 20 s breathes in by
   itself, and in a playing song (`song`) it tires but never falls asleep by itself: letting it go below the last note's
   mark and F6 still send it to sleep */
static void spring_step(float dt, float rundown, int hold, int rewind, int song) {
  float wv = wind_total, wind = wv - a_wind_seen;
  uint32_t rw = rq_wind, rs = rq_sleep;
  a_wind_seen = wv;
  a_energy = vd_clamp(a_energy + wind, 0, 1);
  if (rw != a_rq_wind_seen) { a_rq_wind_seen = rw; a_energy = 1; wind = 1; }
  if (wind > 0) a_sleepy = 0;               /* the last hand on the spring wins */
  if (hold && !a_hold_seen) a_sleepy = 0;
  a_hold_seen = hold;
  if (wind != 0 || hold) a_breath = 0;
  if (rs != a_rq_sleep_seen) { a_rq_sleep_seen = rs; a_sleepy = 1; a_breath = 0; }
  if (!run_on) return;
  if (a_breath) {
    a_asleep_s = 0;
    a_energy += dt * REWIND_TO / BREATH_S;
    if (a_energy >= REWIND_TO) { a_energy = REWIND_TO; a_breath = 0; }
  } else if (a_sleepy || !hold) {
    float u = (0.35f + 0.65f * a_energy) * lm_exp2(-dt / (a_sleepy ? SLEEP_S : rundown) * 1.442695f);
    float e = vd_maxf(0, (u - 0.35f) / 0.65f);
    a_energy = song && rewind && !a_sleepy && a_energy >= E_LAST && e < E_SONG ? vd_minf(a_energy, E_SONG) : e;
  }
  if (a_energy >= E_ASLEEP) { a_asleep_s = 0; return; }
  if (a_breath) return;
  a_sleepy = 0;
  a_asleep_s = vd_minf(a_asleep_s + dt, REWIND_AFTER_S);
  if (rewind && !hold && a_asleep_s >= REWIND_AFTER_S) a_breath = 1;
}

static void audio_block(float *out_l, float *out_r, int n) {
  float dt = n * a_inv_sr;
  /* the parameters, once a block */
  float wear = P[PR_WEAR], rundown = P[PR_RUNDOWN], rest = P[PR_REST];
  float mret = P[PR_MOOD_RETURN], sagp = P[PR_SAG], lv_pad = P[PR_PAD], lv_mel = P[PR_MELODY], roam = P[PR_ROAM];
  float lv_drone = P[PR_DRONE], lv_noise = P[PR_NOISE], tone = P[PR_TONE], fractal = P[PR_FRACTAL], soft = P[PR_SOFT];
  float air = P[PR_AIR], tape = P[PR_TAPE];
  int shape = round_param(PR_SHAPE), octave = round_param(PR_OCTAVE), keys_play = P[PR_KEYS] > 0.5f;
  int voice = round_param(PR_VOICE), colour = round_param(PR_COLOUR);
  int change = round_param(PR_CHANGE), home = round_param(PR_HOME), midi = round_param(PR_MIDI_OUT);
  shape = shape < 0 ? 0 : shape > 6 ? 6 : shape;
  change = CHANGE_BARS[change < 0 ? 0 : change > 3 ? 3 : change];
  home = home < 0 ? 0 : home > 11 ? 11 : home;
  midi = midi < MO_OFF ? MO_OFF : midi > MO_ALL ? MO_ALL : midi;
  voice = voice < 0 ? 0 : voice > 3 ? 3 : voice;
  colour = colour < 0 ? 0 : colour > 3 ? 3 : colour;
  octave = octave < -2 ? -2 : octave > 2 ? 2 : octave;

  int sync = P[PR_SYNC] > 0.5f, stopped = !run_on, was_sleepy = a_sleepy;
  float e0 = a_energy;
  spring_step(dt, rundown, P[PR_HOLD] > 0.5f, P[PR_REWIND] > 0.5f, clock_host(vibe_transport(), sync));
  /* STOP brakes the layers, the orbit and the light, PLAY lets them go; the energy is kept */
  a_run = stopped ? vd_maxf(0, a_run - dt / BRAKE_S) : vd_minf(1, a_run + dt / RELEASE_S);
  float brake = a_run > 0 ? db_gain(-60 * (1 - a_run)) : 0;
  /* the mood: rest + a push that returns by itself (half-life mood_return); F2 / DATA pressed drop the push at once
     and send the harmony home */
  float pv = push_total; uint32_t rh = rq_home;
  a_push = vd_clamp(a_push + (pv - a_push_seen), -1.2f, 1.2f); a_push_seen = pv;
  int go_home = rh != a_rq_home_seen;
  if (go_home) { a_rq_home_seen = rh; a_push = 0; }
  a_push *= lm_exp2(-dt / mret);
  if (vd_absf(a_push) < 1e-6f) a_push = 0;   /* no denormal tail after an hour */
  float mood = vd_clamp(rest + a_push, -1.2f, 1.2f), e = a_energy;
  int asleep = e < E_ASLEEP, quiet = asleep || stopped, wake = a_was_quiet && !quiet;
  int to_sleep = (asleep && !a_was_asleep) || (a_sleepy && !was_sleepy), stopping = stopped && !a_was_quiet;
  int last = !quiet && e < E_LAST && e0 >= E_LAST;   /* let go at once it falls asleep without a word */
  a_was_asleep = asleep; a_was_quiet = quiet;
  a_last = !asleep && e < E_LAST && (a_last || last);   /* STOP and PLAY do not bring the melody back */
  if (stopping) { mel_qn = 0; tines_damp(); walker_call_off(); }   /* no note, no move decided is left over for PLAY */
  if (quiet || a_last) mel_asleep();

  /* a new HOME (the HARMONY page, the DAW) or F2: the drone moves, the harmony heads home. Falling asleep (or F6) sends it
     home too, so the box always sleeps on its home chord; a_sleepy counts as tired: once home the walk stays there */
  float walk_e = a_sleepy ? 0 : e;
  if (home != a_home_pc || go_home || (to_sleep && !h_homing)) {
    a_home_pc = home; walker_go_home(HOME_ID(home), change, walk_e, mood, roam, frand);
  }
  /* the keys: they sound now; a MOVE moves home here and now – the drone's glide and the harmony's first step start on
     the key, a large ripple runs from the new home star. The control flow writes `home` before it sends the key, so
     the next blocks read the same pitch class; a block that reads the new `home` above before the key reaches the ring
     has only decided the walk's first step (walker_go_home): walker_key_home, in the block the key arrives, calls that
     step off and takes it at once, and the drone takes the key's shorter glide (drone_render) */
  int key_home = take_requests(a_lx, a_ly, octave, keys_play, voice, tone), key_changed = 0;
  uint32_t key_win = (uint32_t)(KEY_CHORD_S * a_sr);
  if (key_home >= 0) {
    a_home_pc = key_home;
    key_changed = walker_key_home(HOME_ID(key_home), change, walk_e, mood, roam, frand, sh_samples, key_win);
    ev_push(EV_HOME, h_home_cell.i, h_home_cell.j + 1, 1, key_home, 0);
  }

  /* the clock, then the harmony on its beats and bar lines; MIDI first brings the mode, sleep and STOP up to date */
  int pad[3], drone[2], changed = 0;
  held_notes(pad, drone);
  midi_update(midi, pad, drone, !quiet, 0);
  clk_tick tk;
  mel_in mi = { P[PR_DENSITY], P[PR_PHRASE], P[PR_FALL], P[PR_LEAP], wear, mood, e, fractal, colour, a_home_pc, octave };
  /* a wake (or PLAY) on the own clock restarts it on beat 1 of a phrase, heard as a relocation */
  int restarted = wake && clock_restart(sync);
  if (clock_block(n, a_sr, P[PR_TEMPO], e, sync, &tk)) {
    tk.jump |= restarted;
    if (!stopped || h_homing) changed = walker_tick(&tk, change, walk_e, mood, roam, frand);   /* stopped: only the way home */
    if (!changed) {   /* the safety net, on any sixteenth that did not change the chord (every meter has one) */
      float dx, dy;
      if (walker_wrap(&dx, &dy)) { a_ox += dx; a_oy += dy; }
    }
    /* the melody writer, on the chord just decided */
    mel_tick(&tk, quiet || a_last, &mi, a_sr, mrand);
  }
  if (last) mel_last_note(&mi, a_sr);
  if (wake && !a_last) mel_start_now(&mi, a_sr, mrand);   /* a host's clock: the first phrase starts in this block all the same */
  walker_advance(n, clk_spt);

  /* the orbit: two coprime phases (orbit_rate); it circles home, leaning along the fifths with the mood */
  float vx, vy; orbit_rate(shape, e, &vx, &vy);
  a_phx += vx * dt * a_run; a_phx -= ifloor(a_phx);
  a_phy += vy * dt * a_run; a_phy -= ifloor(a_phy);
  { float hx, hy, k = 1 - lm_exp2(-dt / 0.6f * 1.442695f);
    cell_centre(h_home_cell, &hx, &hy);
    a_ox += (hx + mood * 3.5f * SIDE - a_ox) * k; a_oy += (hy - a_oy) * k; }

  /* the pad light: the chord's centre (gliding on a change) + a circle at the orbit's speed, its radius breathing with
     the SHAPE's second phase – 0.22–0.28·SIDE, always inside the triangle's incircle (0.289·SIDE); its weights set the
     pad voices' levels */
  float lx, ly, rr = SIDE * (0.25f + 0.03f * vd_sin(a_phy)); walker_centre(&lx, &ly);
  lx += rr * vd_sin(a_phx + 0.25f); ly += rr * vd_sin(a_phx);
  int pcs[3];
  { tri t; cell_tri(h_cur, lx, ly, &t); pad_follow(&t); for (int k = 0; k < 3; k++) pcs[k] = pc_at(t.vi[k], t.vj[k]); }
  drone_orbit(a_phx, a_phy, e, fractal, dt);
  float gust = noise_gust(dt, fractal), breath = noise_breath(dt, changed | key_changed);
  if (changed | key_changed) {   /* only the moving note: on the beat's frame, or the key's (the block's start) */
    held_notes(pad, drone); midi_update(midi, pad, drone, !quiet, changed ? tk.frame : 0);
  }
  mnote due[MEL_Q];
  int nd = melody_due(due, n, lx, ly);
  midi_block_end(n);
  a_lx = lx; a_ly = ly;

  /* publish for the picture (one writer each) */
  sh_dphx = a_phx; sh_dphy = a_phy; sh_ox = a_ox; sh_oy = a_oy; sh_energy = e; sh_mood = mood;
  sh_lx = lx; sh_ly = ly; sh_cell = cell_pack(h_cur); sh_home = cell_pack(h_home_cell); sh_gust = gust;
  sh_host_bpm = clk_following ? clk_bpm : 0;
  sh_state = asleep ? ST_ASLEEP : a_sleepy ? ST_SLEEPY : ST_PLAYING; sh_run = a_run; sh_samples = sh_samples + (uint32_t)n;

  /* pitch per sample: the sag of a tired spring (−3·SAG·(1−E)^4 st) and the wow (WEAR, tiredness) */
  float ie = 1 - e, sag = lm_exp2(-3.0f * sagp * ie * ie * ie * ie / 12.0f);
  float wdepth = 0.0015f + 0.010f * wear + 0.012f * ie * ie;
  for (int i = 0; i < n; i++) {
    a_wow_ph += 0.57f * a_inv_sr; if (a_wow_ph >= 1) a_wow_ph -= 1;
    a_flut_ph += 6.3f * a_inv_sr; if (a_flut_ph >= 1) a_flut_ph -= 1;
    a_pitch[i] = sag * (1 + wdepth * vd_sin(a_wow_ph) + wdepth * 0.25f * wear * vd_sin(a_flut_ph));
    a_l[i] = a_r[i] = a_rev_l[i] = a_rev_r[i] = a_dly[i] = 0;
  }
  /* sleep: the pad and the noise fade linearly in dB, −60 dB at 6 s, then silence; the drone fades the
     same way to a breath. Awake again: the pad comes back over SOFT (its attack), the noise in 1 s, the drone in 2 s */
  if (asleep) {
    float k = lm_exp2(-1.6609640f * dt);   /* −10 dB a second */
    a_sl_pad *= k; if (a_sl_pad < 0.001f) a_sl_pad = 0;
    a_sl_noise *= k; if (a_sl_noise < 0.001f) a_sl_noise = 0;
    a_sl_drone = vd_maxf(DRONE_BREATH(lv_drone), a_sl_drone * k);
  } else {
    a_sl_pad = vd_minf(1, a_sl_pad + dt / soft);
    a_sl_noise = vd_minf(1, a_sl_noise + dt);
    a_sl_drone = vd_minf(1, a_sl_drone + dt / 2);
  }
  float el = 0.15f + 0.85f * e;   /* the energy scales every layer; the drone less (0.4 + 0.6 E) */
  gain_glide(&a_tines_g, 0.28f * lv_mel / 0.7f, a_g, n);
  {   /* played keys ring asleep too, at their own velocity (struck before the block); the melody's notes strike on
         their frames, with their MIDI notes, scaled by the energy like every layer (at the starting E: as written) */
    int f0 = 0;
    for (int d = 0; d < nd; d++) {
      if (due[d].left > f0) { tines_render(a_pitch + f0, a_g + f0, a_tl + f0, a_tr + f0, due[d].left - f0, a_inv_sr); f0 = due[d].left; }
      tine_strike((float)due[d].note, due[d].vel * el / EL_DEFAULT, due[d].pan, voice, tone);
    }
    tines_render(a_pitch + f0, a_g + f0, a_tl + f0, a_tr + f0, n - f0, a_inv_sr);
  }
  layer_mix(LY_MELODY, n);
  /* PAD: its low-pass 800 Hz – 5 kHz from TONE, the mood and the energy */
  float pad_t = PAD_LEVEL * el * lv_pad * a_sl_pad * brake;
  if (a_pad_g > 0 || pad_t > 0) {
    float u = vd_clamp(0.35f + 0.4f * (tone - 0.5f) + 0.2f * mood + 0.3f * (e - 0.85f), 0, 1);
    gain_glide(&a_pad_g, pad_t, a_g, n);
    pad_render(a_pitch, a_g, a_tl, a_tr, n, a_sr, tone, fractal, soft, lp_coef(800.0f * lm_exp2(2.6438562f * u), a_sr));
    layer_mix(LY_PAD, n);
  } else pad_idle(dt, soft);
  /* DRONE: always running (its glides and dips keep time), heard at its level; asleep its breathing deepens */
  gain_glide(&a_drone_g, DRONE_LEVEL * (0.4f + 0.6f * e) * lv_drone * a_sl_drone * brake, a_g, n);
  drone_render(a_pitch, a_g, a_tl, a_tr, n, a_sr, a_home_pc, key_home >= 0 ? 3.0f : 4.0f, pcs, fractal, 2 + 6 * (1 - a_sl_drone),
               sh_samples);   /* the clock at this block's end: its breathing is the halo's (drone_lfo) */
  layer_mix(LY_DRONE, n);
  /* NOISE: gusts and the breath shape the band; hiss with TAPE and WEAR, crackle with WEAR; level 0 = nothing at all.
     The band's level is kept by the filter's width (√ of the centre) and the rate (√ of sr: white noise spreads thinner) */
  float nl = lv_noise * el * a_sl_noise * brake;
  if (a_noise_g > 0 || nl > 0) {
    vd_svf_c c; float centre;
    noise_filter(&c, air, mood, a_sr, &centre);
    float band = NOISE_LEVEL * nl * (0.35f + 0.65f * gust) * (1 + 0.8f * breath) * vd_sqrt(1000.0f / centre * a_sr / 48000.0f);
    gain_glide(&a_noise_g, band, a_g, n);
    noise_render(a_g, NOISE_LEVEL * nl * 0.04f * (tape + wear) * vd_sqrt(48000.0f * a_inv_sr), 0.05f * nl, 2 * wear, &c,
                 a_tl, a_tr, n, a_sr);
    layer_mix(LY_NOISE, n);
  }
  int echo_time = round_param(PR_DLY_TIME);
  fx_in fx = { tape, P[PR_REV_SIZE], P[PR_REV_MIX], P[PR_SHIMMER], P[PR_DLY_FB], P[PR_DLY_MIX], P[PR_DLY_TONE], wear, mood,
               clk_bpm, echo_time < 0 ? 0 : echo_time > 5 ? 5 : echo_time };
  fx_master(a_l, a_r, a_rev_l, a_rev_r, a_dly, out_l, out_r, n, a_sr, &fx);
}

#endif
