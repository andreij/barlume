/*
 * BARLUME – an ambient quartet travels a glowing lattice of chords, driven by a spring you wind with the knobs.
 * (c) 2026 Andrea Morandini, MIT licence. Built with the VIBE FM SDK.
 *
 * barlume.c holds the four callbacks, the events, the pages, FOCUS and the HOME rows; the headers are one unit with it:
 *   lume_params.h  the 39 parameters (permanent ids) and the page map
 *   lume_editor.h  the words of a host's Editor view: cards, notes, help
 *   lume_shared.h  the two-flow contract (VIBE_PARALLEL_AUDIO)
 *   lume_lattice.h the Tonnetz, the PLR moves and the orbit's rates – pure maths
 *   lume_music.h   the audio flow's composer (+ lume_harmony.h clock and walker, lume_midi.h, lume_voices.h the melody's
 *                  tines, lume_layers.h the pad, drone and noise, lume_fx.h)
 *   lume_light.h   the picture
 */
#include "vibe.h"
#include "vibe_dsp.h"
#include "vibe_gfx.h"
#include "lume_params.h"
#include "lume_editor.h"
#include "lume_shared.h"
#include "lume_lattice.h"
#include "lume_music.h"
#include "lume_light.h"

VIBE_PARALLEL_AUDIO

char *strcpy(char *, const char *);   /* the SDK provides them (AGENTS.md, hard rule 1), no header */
size_t strlen(const char *);

/* ---- the control flow's own state --------------------------------------------------------------------------------- */
static int page = PG_LUME, help, shift_held;
static float enc_acc[VE_COUNT];               /* fractional detents of every encoder that turns a stepped value */
static uint32_t c_lc = 0x6A7CFF, c_mc = 0x2ED3C0;   /* the last frame's light and mood colours (for a tapped ring) */
static float c_sr = 48000;
static uint64_t c_chord_t0;                   /* a played chord: the frame of its first key, */
static int c_chord_low = 128;                 /* and its lowest key so far – the one that names the home */
static float c_fractal_back, c_wear_back;     /* what encoder 3's and 4's push gives back */

enum { FO_CHIP_A = 1, FO_CHIP_B, FO_CHIP_SHAPE, FO_TAB = 10 };
#define FOCUS_RGB 0xF2C14E

static const char *const TAB_NAME[6] = { "LAYERS", "SPRING", "HARMONY", "MELODY", "SPACE", "TIME" };
static const char *const SOFT_NAME[6] = { "WIND", "GO HOME", "HOLD", "CANVAS", "CLEAR", "SLEEP" };
static const char *const COLOUR_SHORT[4] = { "TRIAD", "PENTA", "INSEN", "HIRA" };

/* HOME: what every control does. 11 rows at most: from 12 on vg_controls splits into two columns and cuts
   the text, so A / B / DATA and KEYS / PADS / the octave share rows */
#define HOME_ROWS_MAX 11
#define ROW_SOFT "wind, home, hold, CANVAS: slow fade, clear, sleep"
#define ROW_KEYS "KEYS / PADS / - +", "play, new home (SHIFT: only play) / play / octave"
static const char *const ROWS_LUME[] = {
  "ENCODER 1", "WIND the spring (left: let it go)",
  "ENCODER 2", "MOOD: dark - bright, drifts back",
  "ENCODER 3", "FRACTAL: intricacy of picture and music",
  "ENCODER 4", "WEAR: wow, warp, hiss, missed notes",
  "A / B / DATA", "COLOUR / VOICE / SHAPE - DATA press: go home",
  "F1 - F6", ROW_SOFT,
  "K1 - K6", "LAYERS SPRING HARMONY MELODY SPACE TIME",
  ROW_KEYS,
  "TOUCH", "tap a star: lean there; a chip: next; drag a column",
  "DATA held (or ENTER)", "FOCUS: every control with DATA",
  "STOP / PLAY / RETURN", "brake / let go / back here",
};
/* a sub-page: its four encoders (from PAGE_COLS), K again on a two-page group, then what every page shares – 11 rows */
static const char *const ROWS_ENC[4] = { "ENCODER 1", "ENCODER 2", "ENCODER 3", "ENCODER 4" };
static const char *const ROWS_SUB_TAIL[] = {
  "K1 - K6", "the pages; K1 and K5 again: their second page",
  "A / B / DATA", "COLOUR / VOICE / SHAPE - DATA press: go home",
  "F1 - F6", ROW_SOFT,
  ROW_KEYS,
  "DATA held (or ENTER)", "FOCUS: every control with DATA",
  "STOP / PLAY / RETURN", "brake / let go / back to BARLUME",
};
_Static_assert(sizeof ROWS_LUME / sizeof ROWS_LUME[0] / 2 <= HOME_ROWS_MAX, "BARLUME's HOME rows: vg_controls splits from 12");
_Static_assert(4 + 1 + sizeof ROWS_SUB_TAIL / sizeof ROWS_SUB_TAIL[0] / 2 <= HOME_ROWS_MAX, "a sub-page's HOME rows");

/* ---- parameters: the control flow is the mirror's only writer ----------------------------------------------------- */
static void set_param(int i, float v) {
  v = vd_clamp(v, PARAMS[i].min, PARAMS[i].max);
  P[i] = v; vibe_param_set(i, v);
}
static void step_choice(int i, int d, int wrap) {
  int n = (int)(PARAMS[i].max - PARAMS[i].min) + 1, v = (int)(P[i] - PARAMS[i].min + 0.5f) + d;
  if (wrap) v = ((v % n) + n) % n; else v = v < 0 ? 0 : v >= n ? n - 1 : v;
  set_param(i, PARAMS[i].min + v);
}
/* an encoder on a stepped value: whole detents step, fractions add up (bounded: |v| ≤ 64 from on_encoder, |acc| < 1) */
static void turn_choice(int enc, float v, int i) {
  float a = enc_acc[enc] + v;
  int d = (int)a;
  enc_acc[enc] = a - (float)d;
  if (d) step_choice(i, d, 0);
}

static void open_page(int pg) {
  page = pg; help = 0;
  for (int c = 0; c < 4; c++) enc_acc[VE_1 + c] = 0;   /* a fraction left on the last page is not this page's */
}
/* K1–K6 (and a tap on a tab): the group's first page; pressed again on a two-page group, the other one */
static void open_group(int k) {
  open_page(PAGE_GROUP[page] == k && GROUP_PAGE[k][0] != GROUP_PAGE[k][1]
            ? (page == GROUP_PAGE[k][0] ? GROUP_PAGE[k][1] : GROUP_PAGE[k][0]) : GROUP_PAGE[k][0]);
}

static int is_on(int i) { return P[i] > 0.5f; }
/* encoder 3 or 4 pushed (a device with X3, X4): the value to 0, pushed again: back */
static void zero_or_back(int i, float *back) {
  if (P[i] > 0.001f) { *back = P[i]; set_param(i, 0); } else set_param(i, *back);
}

static void focus_press(int id) {
  if (id == FO_CHIP_A) step_choice(PR_COLOUR, 1, 1);
  else if (id == FO_CHIP_B) step_choice(PR_VOICE, 1, 1);
  else if (id == FO_CHIP_SHAPE) step_choice(PR_SHAPE, 1, 1);
  else if (id >= FO_TAB && id < FO_TAB + 6) open_group(id - FO_TAB);
}

static void on_encoder(int id, float v) {
  if (!lm_isfinite(v) || id < 0 || id >= VE_COUNT) return;   /* not a number, or an unknown encoder: nothing to do */
  v = vd_clamp(v, -64, 64);                            /* one event is never more than a fast spin */
  if (id == VE_A) turn_choice(VE_A, v, PR_COLOUR);
  else if (id == VE_B) turn_choice(VE_B, v, PR_VOICE);
  else if (id == VE_DATA) turn_choice(VE_DATA, v, PR_SHAPE);
  else if (page == PG_LUME) {   /* the two gestures, then FRACTAL and WEAR */
    if (id == VE_1) wind_total = wind_total + (v > 0 ? 0.06f : 0.05f) * v;
    else if (id == VE_2) push_total = push_total + 0.09f * v;
    else if (id == VE_3) set_param(PR_FRACTAL, P[PR_FRACTAL] + 0.05f * v);
    else set_param(PR_WEAR, P[PR_WEAR] + 0.04f * v);
  } else {                      /* a sub-page: the column's parameter, as the table says */
    const page_col *c = &PAGE_COLS[page][id - VE_1];
    if (c->fmt == FM_CHOICE || c->fmt == FM_INT) turn_choice(id, v, c->param);
    else set_param(c->param, P[c->param] + c->step * v);
  }
}

static void on_button(int id, int down) {
  if (id == VB_SHIFT) { shift_held = down; return; }
  if (!down) return;
  if (id == VB_HOME) help = !help;
  else if (id == VB_RETURN) { if (help) help = 0; else open_page(PG_LUME); }
  else if (id == VB_F1 || id == VB_X1) rq_wind = rq_wind + 1;   /* X1–X6: the encoders pushed (1–4, A, B) */
  else if (id == VB_F2 || id == VB_DATA_PUSH || id == VB_X1 + 1) rq_home = rq_home + 1;
  else if (id == VB_F3) set_param(PR_HOLD, !is_on(PR_HOLD));
  else if (id == VB_F4) set_param(PR_CANVAS, !is_on(PR_CANVAS));
  else if (id == VB_F5) d_clear = 1;
  else if (id == VB_F6) { set_param(PR_HOLD, 0); rq_sleep = rq_sleep + 1; }   /* a held spring could not run down */
  else if (id == VB_STOP) run_on = 0;
  else if (id == VB_PLAY) run_on = 1;
  else if (id == VB_X1 + 2) zero_or_back(PR_FRACTAL, &c_fractal_back);
  else if (id == VB_X1 + 3) zero_or_back(PR_WEAR, &c_wear_back);
  else if (id == VB_X1 + 4) step_choice(PR_COLOUR, 1, 1);
  else if (id == VB_X1 + 5) step_choice(PR_VOICE, 1, 1);
  else if (id >= VB_K1 && id <= VB_K6) open_group(id - VB_K1);
  else if (id == VB_OCT_DOWN) step_choice(PR_OCTAVE, -1, 0);
  else if (id == VB_OCT_UP) step_choice(PR_OCTAVE, 1, 0);
}

/* a tap on the picture: the mood leans that way and the nearest star rings (it sounds when keys = PLAY) */
static void on_touch(int x, int y) {
  if (help || y >= PH) return;
  if (y >= CHIP_Y && y < CHIP_Y + CHIP_H && x >= CHIP_X[0]) return;
  if (page != PG_LUME && y >= TAB_Y && y < TAB_Y + TAB_H) {
    /* a tab: FOCUS's click took it, unless no frame has drawn the tabs yet – then it is ours. The gap between two
       tabs goes half to each, so the row has no dead pixel */
    int gap = TAB_PITCH - TAB_W, k = (x - TAB_X(0) + gap / 2) / TAB_PITCH;
    if (x >= TAB_X(0) - gap / 2 && k < 6) open_group(k);
    return;
  }
  push_total = push_total + (x - W / 2) / (3.5f * SIDE) * 0.5f;
  int i, j;
  if (star_at(x, y, &i, &j)) {   /* the ring's 0.6 is the tap's velocity too; the audio flow decides if it sounds */
    ring_add(i, j, 0.6f, c_lc, c_mc, RG_TAP);
    rq_push(rq_pack(RQ_TOUCH, 0, (int)(0.6f * 127), i, j));
  }
}

/* a hit's velocity, 1..127; one that is not a number plays softly rather than not at all */
static int hit_vel(float value) {
  float v = lm_isfinite(value) ? vd_clamp(value, 0, 1) : 0.5f;
  int vel = (int)(v * 127);
  return vel < 1 ? 1 : vel;
}
/* a key in MOVE and a pad sound at 0.8 of it */
static int hit_soft(int vel) { int v = (int)(vel * 0.8f + 0.5f); return v < 1 ? 1 : v; }

/* a key, MOVE: it sounds at once, at its velocity × 0.8. Keys within 30 ms of a chord's first are that
   chord: only a new lowest one names the home (a played chord's bass names the key), the others just sound; later keys
   start a new chord – in succession the last one wins. The control flow, home's only writer, decides it here, so the
   parameter and the audio flow's walk always agree; `home` is set before the key is sent (the audio flow reads it
   after). vibe_frames() advances in whole blocks while audio runs: with blocks longer than 30 ms two keys 5 ms apart
   can fall in two chords, and with the audio suspended (no blocks) every key joins one chord */
static void key_move(int note, int vel) {
  uint64_t now = vibe_frames();
  int v = hit_soft(vel);
  if (now - c_chord_t0 >= (uint64_t)(KEY_CHORD_S * c_sr)) { c_chord_t0 = now; c_chord_low = 128; }
  if (note < c_chord_low) { c_chord_low = note; set_param(PR_HOME, (float)(note % 12)); rq_push(rq_pack(RQ_MOVE, note, v, 0, 0)); }
  else rq_push(rq_pack(RQ_PLAY, note, v, 0, 0));
}

/* a pad's note before OCTAVE: the melody's scale (TRIAD: the home chord) from the home up. Pad 0 is the top left one, and
   the notes rise upwards, so the home is the bottom left pad. A note above the tines' range comes down by octaves */
static int pad_note(int pad) {
  int home = round_param(PR_HOME), colour = round_param(PR_COLOUR) & 3, octave = round_param(PR_OCTAVE);
  int mask = colour ? MEL_SCALE[colour] : 1 << 0 | 1 << 3 | 1 << 7, n = 0;
  for (int k = 4 * (3 - pad / 4) + pad % 4; k > 0; k--) do n++; while (!(mask >> (n % 12) & 1));   /* every mask holds the home */
  n += 48 + home;
  while (n + 12 * octave > TINE_TOP) n -= 12;
  return n;
}

/* the tables' invariants, checked once: a slip in lume_params.h shows in the log, not as a wrong value */
static void check_tables(void) {
  for (int pg = PG_LAYERS; pg < NPAGES; pg++) for (int c = 0; c < 4; c++) {
    const page_col *pc = &PAGE_COLS[pg][c];
    const vibe_param *pp = &PARAMS[pc->param];
    if (pc->fmt == FM_CHOICE && (!pp->choices || pp->steps != (int)(pp->max - pp->min) + 1)) vibe_log("BARLUME: a choice column without its choices");
    if (pc->fmt == FM_SIGNED && (pp->min != -1 || pp->max != 1)) vibe_log("BARLUME: a signed column not -1...1");
  }
}

/* ---- the four callbacks ------------------------------------------------------------------------------------------- */
void vibe_on_init(float sample_rate) {
  c_sr = sample_rate;
  /* a restored session brings the whole memory back: no key is held any more, the start page opens, the music runs */
  shift_held = 0; help = 0; page = PG_LUME; run_on = 1;
  for (int i = 0; i < NPARAM; i++) P[i] = PARAMS[i].def;
  c_fractal_back = PARAMS[PR_FRACTAL].def; c_wear_back = PARAMS[PR_WEAR].def;
  vibe_params(PARAMS, NPARAM);
  editor_init();
  check_tables();
  vibe_notes(VIBE_NOTES | VIBE_NOTES_OWN_OCTAVE);
  vf_mode(VF_ON_HOLD); vf_clicks(1);
  vibe_extras_own(1);
  for (int k = 0; k < 6; k++) vibe_label(VB_F1 + k, SOFT_NAME[k]);
  for (int k = 0; k < 6; k++) vibe_label(VB_K1 + k, TAB_NAME[k]);   /* ≤ 7 characters: HARMONY is the longest */
  audio_init(sample_rate); light_init(sample_rate);
}

void vibe_on_event(const vibe_event *ev) {
  /* a turn or a touch that is not a number means nothing – and must not reach FOCUS either: walking the frame by an
     infinite number of detents never ends; one turn is never more than a fast spin */
  if ((ev->type == VIBE_EV_ENCODER || ev->type == VIBE_EV_TOUCH) && !lm_isfinite(ev->value)) return;
  vibe_event te = *ev;
  if (te.type == VIBE_EV_ENCODER) te.value = vd_clamp(te.value, -64, 64);
  const vibe_event *e = &te;
  int id, r = vf_event(e, &id);
  if (r == VF_PRESS) { focus_press(id); return; }
  if (r != VF_NO) return;
  switch (e->type) {
    case VIBE_EV_PARAM:   /* take e->value; not a number: ignored */
      if (e->id < NPARAM && lm_isfinite(e->value)) P[e->id] = vd_clamp(e->value, PARAMS[e->id].min, PARAMS[e->id].max);
      break;
    case VIBE_EV_NOTE:
      if (e->id >= 128) break;
      if (!e->down) rq_push(rq_pack(RQ_OFF, e->id, 0, 0, 0));   /* its MIDI note closes; nothing moves */
      else {
        int vel = hit_vel(e->value);
        if (shift_held || P[PR_KEYS] > 0.5f) rq_push(rq_pack(RQ_PLAY, e->id, vel, 0, 0));   /* only play */
        else key_move(e->id, vel);
      }
      break;
    case VIBE_EV_PAD:   /* only plays: the home stays. Its release names the pad, so the scale, the home and OCTAVE may move */
      if (e->id >= VIBE_PADS) break;
      if (e->down) rq_push(rq_pack(RQ_PLAY, pad_note(e->id), hit_soft(hit_vel(e->value)), e->id + 1, 0));
      else rq_push(rq_pack(RQ_OFF, 0, 0, e->id + 1, 0));
      break;
    case VIBE_EV_ENCODER: on_encoder(e->id, e->value); break;
    case VIBE_EV_BUTTON: on_button(e->id, e->down); break;
    case VIBE_EV_TOUCH:   /* value = y·512 + x: only a point on the display is a touch */
      if (e->id == VIBE_TOUCH_DOWN && lm_isfinite(e->value) && e->value >= 0 && e->value < 512.0f * 320)
        on_touch(VIBE_TOUCH_X(e), VIBE_TOUCH_Y(e));
      break;
    default: break;
  }
}

void vibe_on_audio(const float *in, float *out_l, float *out_r, int frames) {
  (void)in;
  /* the host asks for 1..VIBE_MAX_BLOCK frames (vibe.h), the size of the scratch buffers; one block, so every MIDI
     frame and tick frame is the block's own. More than that never comes; if it did, the rest is silence, not garbage */
  if (frames <= 0) return;
  int n = frames > VIBE_MAX_BLOCK ? VIBE_MAX_BLOCK : frames;
  audio_block(out_l, out_r, n);
  if (frames > n) { memset(out_l + n, 0, (size_t)(frames - n) * sizeof *out_l); memset(out_r + n, 0, (size_t)(frames - n) * sizeof *out_r); }
}

/* ---- drawing the words over the picture --------------------------------------------------------------------------- */
static void cat(char *d, const char *s) { strcpy(d + strlen(d), s); }

static void draw_header(const tri *t, uint32_t lc, uint32_t mc, int asleep, int stopped) {
  char buf[32];
  strcpy(buf, NOTE[t->root]); cat(buf, t->major ? " major" : " minor");
  if (page == PG_LUME) hush_l = 12 + vg_text(buf, 12, 6, VG_BIG, vg_mix(0xFFFFFF, lc, 0.4f), VG_LEFT);
  else {
    int w = vg_text(PAGE_NAME[page], 12, 6, VG_BIG, 0xE6EAF2, VG_LEFT);
    hush_l = 12 + w + 10 + vg_text(buf, 12 + w + 10, 12, VG_MED, 0xA8B0C2, VG_LEFT);
  }
  float m = sh_mood;
  const char *word = m < -0.6f ? "ABYSS" : m < -0.2f ? "DUSK" : m < 0.2f ? "STILL" : m < 0.6f ? "EMBER" : "DAWN";
  if (stopped) word = "STOPPED"; else if (asleep) word = "ASLEEP";
  hush_r = 468 - vg_text(word, 468, 4, VG_MED, mc, VG_RIGHT);
  /* the chips: A COLOUR, B VOICE, DATA SHAPE – the short form when the long one does not fit */
  for (int c = 0; c < 3; c++) {
    int ci = (int)(P[c == 0 ? PR_COLOUR : c == 1 ? PR_VOICE : PR_SHAPE] + 0.5f);
    strcpy(buf, c == 0 ? "A " : c == 1 ? "B " : "SHAPE ");
    cat(buf, c == 0 ? CH_COLOUR[ci] : c == 1 ? CH_VOICE[ci] : CH_SHAPE[ci]);
    if (c == 0 && vg_text_width(buf, VG_SMALL) > CHIP_W[0] - 4) { strcpy(buf, "A "); cat(buf, COLOUR_SHORT[ci]); }
    vg_round(CHIP_X[c], CHIP_Y, CHIP_W[c], CHIP_H, 4, 0x161A24);
    vg_text(buf, CHIP_X[c] + CHIP_W[c] / 2, CHIP_Y + 1, VG_SMALL, 0xE6EAF2, VG_CENTER);
  }
}

static void draw_tabs(uint32_t mc) {
  int g = PAGE_GROUP[page];
  for (int k = 0; k < 6; k++) {
    int x = TAB_X(k), open = k == g;
    vg_round(x, TAB_Y, TAB_W, TAB_H, 4, open ? mc : 0x161A24);
    vg_text(TAB_NAME[k], x + TAB_W / 2, TAB_Y + 4, VG_BOLD, open ? 0x05060A : 0xA8B0C2, VG_CENTER);   /* room for the dots */
    if (GROUP_PAGE[k][0] != GROUP_PAGE[k][1])   /* a group with two pages: two dots, the open page's bright */
      for (int d = 0; d < 2; d++) {
        int lit = open && page == GROUP_PAGE[k][d];
        vg_circle(x + TAB_W / 2 - 5 + 10 * d, TAB_Y + 22, 2.0f, lit ? 0x05060A : open ? vg_mix(mc, 0x05060A, 0.4f) : 0x50586A);
      }
  }
}

/* a value column: caption, big value, then a bar from 0, a bipolar bar from the middle with its marker, or – for a
   choice (nchoice > 0) – one dot per choice, the current one bright */
enum { BAR_UNI, BAR_BI };
static void draw_column(int c, const char *cap, const char *val, uint32_t vcol, float bar, uint32_t bcol, int kind,
                        int nchoice, int ichoice) {
  int x0 = COL_X(c), cx = x0 + 57;
  vg_text(cap, cx, 238, VG_SMALL, 0x7A8296, VG_CENTER);
  vg_text(val, cx, 251, vg_text_width(val, VG_BIG) > 108 ? VG_MED : VG_BIG, vcol, VG_CENTER);
  if (nchoice > 0) {
    int sp = nchoice > 8 ? 8 : 12, xl = cx - (nchoice - 1) * sp / 2;
    for (int k = 0; k < nchoice; k++) vg_circle((float)(xl + k * sp), 277.5f, k == ichoice ? 2.5f : 1.5f, k == ichoice ? bcol : 0x50586A);
    return;
  }
  vg_rect(x0 + 12, 276, 91, 3, 0x1A1D26);
  if (kind == BAR_BI) {
    int m = (int)(45 * vd_clamp(bar, -1, 1));
    vg_rect(m < 0 ? cx + m : cx, 276, m < 0 ? -m : m, 3, bcol);
    vg_rect(cx, 274, 1, 7, 0x50586A);                     /* the middle */
    vg_rect(cx - 3 + m, 274, 6, 7, bcol);
  } else vg_rect(x0 + 12, 276, (int)(91 * vd_clamp(bar, 0, 1)), 3, bcol);
}

static void pct(float v, char *buf) { vg_itoa((int)(v * 100 + 0.5f), buf); cat(buf, "%"); }
static void mmss(int s, char *buf) {
  char b2[8];
  vg_itoa(s / 60, buf); cat(buf, s % 60 < 10 ? ":0" : ":"); cat(buf, vg_itoa(s % 60, b2));
}

static void draw_strip_lume(uint32_t lc, uint32_t mc, float e, int asleep, int stopped) {
  char buf[16], b2[8];
  /* WIND: the time left to sleep, t = rundown · ln((0.35 + 0.65 E) / 0.3695) */
  if (stopped) strcpy(buf, "STOP");
  else if (asleep) strcpy(buf, "ASLEEP");
  else if (is_on(PR_HOLD) && sh_state != ST_SLEEPY) strcpy(buf, "HOLD");
  else {
    int s = (int)((sh_state == ST_SLEEPY ? SLEEP_S : P[PR_RUNDOWN]) * vd_log2((0.35f + 0.65f * e) / 0.3695f) * 0.693147f);
    mmss(s < 0 ? 0 : s, buf);
  }
  draw_column(0, "WIND", buf, 0xE6EAF2, e, vg_mix(0x50586A, 0xFFFFFF, e), BAR_UNI, 0, 0);
  float m = sh_mood;
  strcpy(buf, m < 0 ? "-" : "+"); cat(buf, vg_ftoa(vd_absf(m), 2, b2));
  draw_column(1, "MOOD", buf, mc, m, mc, BAR_BI, 0, 0);
  pct(P[PR_FRACTAL], buf); draw_column(2, "FRACTAL", buf, 0xE6EAF2, P[PR_FRACTAL], lc, BAR_UNI, 0, 0);
  pct(P[PR_WEAR], buf); draw_column(3, "WEAR", buf, 0xE6EAF2, P[PR_WEAR], 0xC9A27A, BAR_UNI, 0, 0);
  vibe_led_ring(VE_1, e, 0); vibe_led_ring(VE_2, vd_clamp(m, -1, 1) * 0.5f + 0.5f, 1);
  vibe_led_ring(VE_3, P[PR_FRACTAL], 0); vibe_led_ring(VE_4, P[PR_WEAR], 0);
}

/* a sub-page's strip, straight from PAGE_COLS: P[] is read every frame, so a VIBE_EV_PARAM shows at once */
static void draw_strip_page(uint32_t lc, uint32_t mc, int root) {
  char buf[16], b2[8];
  for (int c = 0; c < 4; c++) {
    const page_col *pc = &PAGE_COLS[page][c];
    const vibe_param *pp = &PARAMS[pc->param];
    float v = P[pc->param], u = (v - pp->min) / (pp->max - pp->min);
    int n = pc->fmt == FM_CHOICE ? pp->steps : 0, ci = (int)(v - pp->min + 0.5f);
    if (ci < 0) ci = 0;
    if (n && ci >= n) ci = n - 1;
    uint32_t vcol = 0xE6EAF2, bcol = vg_mix(0x07080C, 0xE6EAF2, 0.7f);
    switch (pc->fmt) {
      case FM_CHOICE: strcpy(buf, pp->choices[ci]); break;
      case FM_INT: {  /* TEMPO while the clock follows a host: the host's tempo (read once: the audio flow writes it) */
        float hb = sh_host_bpm;
        if (pc->param == PR_TEMPO && hb > 0) { strcpy(buf, "DAW "); vg_itoa((int)(hb + 0.5f), b2); cat(buf, b2); }
        else vg_itoa((int)(v + 0.5f), buf);
        break; }
      case FM_SEC:    vg_itoa((int)(v + 0.5f), buf); cat(buf, " s"); break;
      case FM_SEC1:   vg_ftoa(v, 1, buf); cat(buf, " s"); break;
      case FM_MMSS:   mmss((int)(v + 0.5f), buf); break;
      case FM_SIGNED: strcpy(buf, v < 0 ? "-" : "+"); cat(buf, vg_ftoa(vd_absf(v), 2, b2)); break;
      default:        pct(v, buf); break;
    }
    switch (pc->bar) {   /* the layers in their colours, so the mixer reads as the picture's legend */
      case BC_REST:   vcol = bcol = mood_colour(v); break;
      case BC_DRONE:  bcol = lc; break;
      case BC_PAD:    bcol = note_colour(lc, root); break;
      case BC_MELODY: bcol = note_colour(lc, d_last_pc); break;
      case BC_NOISE:  bcol = vg_mix(mc, note_colour(lc, d_last_pc), 0.5f); break;
      default: break;
    }
    draw_column(c, pc->cap, buf, vcol, pc->fmt == FM_SIGNED ? v : u, bcol, pc->fmt == FM_SIGNED ? BAR_BI : BAR_UNI, n, ci);
    vibe_led_ring(VE_1 + c, pc->fmt == FM_SIGNED ? v * 0.5f + 0.5f : u, pc->fmt == FM_SIGNED);
  }
}

/* HOLD and CANVAS stay lit while they are on, on the display and on their keys */
static void draw_soft_keys(uint32_t mc) {
  vg_rect(0, SOFT_Y, W, 320 - SOFT_Y, 0x0D0F15);
  for (int i = 0; i < 6; i++) {
    int on = (i == 2 && is_on(PR_HOLD)) || (i == 3 && is_on(PR_CANVAS));
    vg_round(3 + 80 * i, 286, 74, 30, 5, on ? vg_mix(0x161A24, mc, 0.55f) : 0x161A24);
    vg_text(SOFT_NAME[i], 40 + 80 * i, 293, VG_BOLD, on ? 0xFFFFFF : 0xA8B0C2, VG_CENTER);
    vibe_led_button(VB_F1 + i, mc, on ? 1.0f : 0.0f);
  }
}

/* the walk's order and the columns' frames (fixed pixels) are what automated tests look for: if they move, so must the tests */
static void draw_focus(void) {
  vf_begin();
  for (int c = 0; c < 3; c++) vf_button(FO_CHIP_A + c, CHIP_X[c], CHIP_Y, CHIP_W[c], CHIP_H);
  if (page != PG_LUME) for (int k = 0; k < 6; k++) vf_button(FO_TAB + k, TAB_X(k), TAB_Y, TAB_W, TAB_H);
  for (int c = 0; c < 4; c++) vf_encoder(VE_1 + c, COL_X(c) + 2, 237, 111, 44);
  for (int i = 0; i < 6; i++) vf_key(VB_F1 + i, 3 + 80 * i, 286, 74, 30);
  vf_end(FOCUS_RGB);
}

void vibe_on_draw(uint16_t *fb) {
  if (help) {
    vg_clear(0x0B1220);
    if (page == PG_LUME) vg_controls("BARLUME", ROWS_LUME, sizeof ROWS_LUME / sizeof ROWS_LUME[0] / 2);
    else {   /* the page's rows, gathered from the tables (≤ 11: vg_controls splits from 12 on) */
      static const char *rows[2 * 11];
      int n = 0;
      for (int c = 0; c < 4; c++, n++) { rows[2 * n] = ROWS_ENC[c]; rows[2 * n + 1] = PAGE_COLS[page][c].help; }
      if (PAGE_AGAIN[page][0]) { rows[2 * n] = PAGE_AGAIN[page][0]; rows[2 * n + 1] = PAGE_AGAIN[page][1]; n++; }
      for (unsigned r = 0; r + 1 < sizeof ROWS_SUB_TAIL / sizeof ROWS_SUB_TAIL[0]; r += 2, n++) {
        rows[2 * n] = ROWS_SUB_TAIL[r]; rows[2 * n + 1] = ROWS_SUB_TAIL[r + 1];
      }
      vg_controls(PAGE_NAME[page], rows, n);
    }
    vf_begin(); vf_end(FOCUS_RGB);   /* nothing to focus on the overview */
    return;
  }
  tri t; uint32_t lc;
  float e = sh_energy;
  int asleep = sh_state == ST_ASLEEP, stopped = !run_on;
  light_draw(fb, page != PG_LUME, &t, &lc);
  uint32_t mc = mood_colour(sh_mood);
  c_lc = lc; c_mc = mc;

  hush_hint = 0;
  if (asleep || stopped) {   /* the hint pulses at 0.5 Hz */
    float p = 0.5f + 0.5f * vd_sin(d_time * 0.5f);
    hush_hint = vg_text(stopped ? "PRESS PLAY" : "WIND ME - KNOB 1 OR F1", W / 2, HINT_Y, VG_MED,
                        vg_mix(0x30343C, mc, 0.4f + 0.6f * p), VG_CENTER) / 2;
  }
  draw_header(&t, lc, mc, asleep, stopped);
  if (page != PG_LUME) draw_tabs(mc);
  if (d_toast > 0) {   /* "HOME D minor" for 2 s after a key MOVE: under the title, or under the tabs on
                          a sub-page; it fades in its last 0.4 s */
    char buf[24];
    strcpy(buf, "HOME "); cat(buf, NOTE[d_toast_pc]); cat(buf, " minor");
    vg_text(buf, 12, page == PG_LUME ? 30 : TAB_Y + TAB_H + 5, VG_SMALL,
            vg_mix(0x05060A, vg_mix(0xFFFFFF, mc, 0.35f), vd_minf(1, d_toast / 0.4f)), VG_LEFT);
  }
  vg_rect(0, STRIP_Y, W, SOFT_Y - STRIP_Y, 0x07080C);
  vg_rect(0, STRIP_Y, W, 1, 0x141824);
  if (page == PG_LUME) draw_strip_lume(lc, mc, e, asleep, stopped);
  else draw_strip_page(lc, mc, t.root);
  draw_soft_keys(mc);

  /* where each knob stands (SDK 29; encoders 1–4: the strips), the open group's K key, the pads, PLAY or STOP */
  vibe_led_ring(VE_A, P[PR_COLOUR] / 3.0f, 0); vibe_led_ring(VE_B, P[PR_VOICE] / 3.0f, 0);
  vibe_led_ring(VE_DATA, P[PR_SHAPE] / 6.0f, 0);
  for (int k = 0; k < 6; k++) vibe_led_button(VB_K1 + k, mc, PAGE_GROUP[page] == k ? 1.0f : 0.0f);
  for (int k = 0; k < VIBE_PADS; k++)   /* the pads: the home's notes bright */
    vibe_led_pad(k, mc, (pad_note(k) - round_param(PR_HOME)) % 12 ? 0.25f : 0.8f);
  vibe_led_button(VB_PLAY, mc, stopped ? 0.0f : 1.0f); vibe_led_button(VB_STOP, mc, stopped ? 1.0f : 0.0f);
  draw_focus();
}
