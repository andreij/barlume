/*
 * lume_light.h – the picture (control flow only): the lattice lit like a lantern, the light's triangle with its
 * Sierpinski, and the light itself, in two layers that are shown through one tone map:
 *   the exposure – what lingers (2.6 s half-life) and moves with the camera: the dust's filaments, the pad's trail, the
 *                  firefly's stroke, a note's afterglow, the ribbon's faint wisps;
 *   the glow     – what is redrawn every frame: the comet (the orbit's ribbon, a bright head and a tail that widens and
 *                  fades), the rings of the notes and the hearts of light on the stars that sound.
 * The filaments carry the picture: whatever sounds sheds a sheaf of grains from its star, side by side; they drift along
 * one flow field and each paints a hairline, so a sheaf draws a long S, fans out and gathers again.
 * Paths are stamped by arc length and the tone map keeps the hue, so overlaps glow and neither knot nor bleach. The pad
 * light (its place and its triangle) comes from the audio flow (sh_lx, sh_ly, sh_cell); the camera follows the sounding
 * chord. The layers show as their paths: the comet as bright as the DRONE level, the home star's halo breathing
 * with the drone, the MELODY's firefly hopping star to star, the dust blown in by the NOISE's gusts (sh_gust).
 * All geometry of the display lives here: the draw, FOCUS and the touch handler use the same constants.
 */
#ifndef LUME_LIGHT_H
#define LUME_LIGHT_H
#include "vibe_gfx.h"
#include "lume_shared.h"
#include "lume_lattice.h"
#include "lume_math.h"

void *memmove(void *, const void *, size_t);   /* the SDK provides them (AGENTS.md, hard rule 1), no header */
void *memset(void *, int, size_t);

/* ---- geometry ----------------------------------------------------------------------------------------------------- */
#define W 480
#define PH 236                                  /* the picture y 0..235 = the light buffer's height */
#define STRIP_Y 236                             /* the value strip y 236..281 */
#define COL_X(c) (10 + 115 * (c))               /* value column c: x0; centre x0 + 57 */
#define SOFT_Y 282                              /* the soft keys y 282..319 */
#define CHIP_Y 21
#define CHIP_H 16
static const int CHIP_X[3] = { 236, 332, 400 }, CHIP_W[3] = { 92, 64, 68 };   /* A COLOUR, B VOICE, DATA SHAPE */
#define TAB_Y 41
#define TAB_H 26
#define TAB_PITCH 77                            /* tab k at x TAB_X(k), TAB_W wide: a 4 px gap between tabs */
#define TAB_X(k) (10 + TAB_PITCH * (k))
#define TAB_W 73

/* ---- palette ------------------------------------------------------------------------------------------------------ */
static uint32_t mood_colour(float m) {   /* nine stops, M = −1 … +1 in steps of 0.25: the mixes stay saturated */
  static const uint32_t STOP[9] = { 0x6A4CFF, 0x5562FF, 0x3F7BFF, 0x34A8E6, 0x2ED3C0, 0x8ED64A, 0xFF9A3C, 0xFFAE42, 0xFFC04A };
  float u = (vd_clamp(m, -1, 1) + 1) * 4; int k = (int)u; if (k > 7) k = 7;
  return vg_mix(STOP[k], STOP[k + 1], u - k);
}
static uint32_t light_colour(uint32_t mc, int major) { return vg_mix(mc, major ? 0xFFC46A : 0x6A7CFF, 0.15f); }
/* a note's colour: the light tinted by the note's place on the circle of fifths, (pc·7) mod 12. Where the light and the tint
   are near opposites (D in a violet mood) the mix is almost grey: its lower channels are then pulled down to a saturation
   of 0.5, so a note always has a colour */
static uint32_t note_colour(uint32_t lc, int pc) {
  static const uint32_t TINT[12] = { 0xFF8A5C, 0xFFB45C, 0xFFD86A, 0xD8E86A, 0x9BE37A, 0x5CE0A8,
                                     0x3ED6D0, 0x4CB4FF, 0x6A8CFF, 0x8C6CFF, 0xC06CF0, 0xF070B8 };
  uint32_t c = vg_mix(lc, TINT[(pc * 7) % 12], 0.35f);
  int r = (int)(c >> 16 & 255), g = (int)(c >> 8 & 255), b = (int)(c & 255);
  int hi = r > g ? r : g, lo = r < g ? r : g;
  if (b > hi) hi = b;
  if (b < lo) lo = b;
  if (hi == lo || 2 * (hi - lo) >= hi) return c;
  float k = 0.5f * (float)hi / (float)(hi - lo);
  r = hi - (int)((float)(hi - r) * k); g = hi - (int)((float)(hi - g) * k); b = hi - (int)((float)(hi - b) * k);
  return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

/* ---- state -------------------------------------------------------------------------------------------------------- */
/* LIGHT_HALF: the fallback for a slow machine – the light at half the size, shown doubled. Off */
#ifndef LIGHT_HALF
#define LIGHT_HALF 0
#endif
#define LS (LIGHT_HALF ? 2 : 1)                 /* display pixels per light pixel, on each axis */
#define MX (64 / LS)                            /* the light reaches past the picture by 64 px left and right, 48 above */
#define MY (48 / LS)                            /* and below: a camera move brings a trail's rest into view, not a cut edge */
#define LW (W / LS + 2 * MX)
#define LH (PH / LS + 2 * MY)
static uint16_t LB[3][LW * LH], GB[3][(W / LS) * (PH / LS)];   /* the exposure, the glow; 128 = one display level before
                                                                  the tone map */
typedef struct { uint16_t *ch[3]; int w, h, mx, my; } layer;   /* light pixels; (mx, my) = the picture's top left corner */
static const layer EXPO = { { LB[0], LB[1], LB[2] }, LW, LH, MX, MY }, GLOW = { { GB[0], GB[1], GB[2] }, W / LS, PH / LS, 0, 0 };
#define TONE_BITS 22
static uint16_t vivid[1024];                    /* how far the other channels stay from m, Q8 (show_light) */
static uint16_t tone[1024];                     /* F(m) / m in Q22 for the brightest channel m, indexed by m >> 6 */
#define TONE_KNEE 140.0f
#define TONE_MAX 235.0f                         /* the light nears this level and never passes it */
#define VIVID_LOW 1.5f                          /* faint light: more colourful than the sum of its colours … */
#define VIVID_HOT 0.76f                         /* … the brightest hearts: paler, as light is – never white */
static float bell[257];                         /* 2^(−7 (i / 256)²): the soft brush's profile, 1/128 at its rim */
static cell d_cell = { 0, -1, 0 };              /* the chord the last frame drew */
static int cam_ix, cam_iy, d_have, d_last_pc = 9;   /* d_last_pc: the last note heard (the strip's MELODY colour) */
static int d_wi, d_wj;                          /* the safety net's shifts so far: the stars' wobble keeps its phase */
#define LIGHT_HALF_LIFE 2.6f                    /* s */
#define CANVAS_HALF_LIFE 90.0f                  /* s: F4, the long exposure */
#define CANVAS_STEP 0.5f                        /* s: it fades twice a second – every fade rounds down, once a frame would eat it */
static float d_faded;                           /* seconds since the canvas last faded */
static float d_canvas_s, d_canvas_g;            /* how long the canvas has been open; how strongly it takes new light, 0 = closed */
static float d_padx, d_pady, d_pad_left;        /* the pad's trail: where the last frame's stamps ended */
static float d_orbit;                           /* the comet's clock: it stops with STOP, so the comet hangs where it is */
static int d_clear;                             /* F5: wipe the light at the next frame */
static float d_time, d_camx, d_camy, d_sr = 48000;   /* the camera: the lattice point at the centre */
static float d_wob, d_wobt;                     /* the stars' wobble: how far, and its own clock, which stops asleep */
static uint32_t d_samples, ev_r;
/* a note's ring, in its colour: who rang it (a melody note, its ornament, a key, a tap on the picture); age 0: none */
enum { RG_NOTE, RG_ORN, RG_KEY, RG_TAP };
#define NRING 24
static struct { int i, j, kind; float age, vel; uint32_t rgb; } RP[NRING];
static int rp_next;
static struct { int i, j; float age; uint32_t rgb; } HR;   /* the large ripple from a key's new home star (age 0: none) */
#define HR_LIFE 2.6f
static float d_toast;                           /* seconds the toast "HOME D minor" still shows */
static int d_toast_pc;
#define NDUST 900
static struct { float x, y, life, age; uint32_t rgb; } DU[NDUST];   /* a grain: display px,
                                                                  life 1 → 0, seconds since it was shed */
static int du_next;
static float du_acc, du_star;                   /* sheaves owed to the wind and to the sounding stars (a fraction, carried on) */
static const char *const NOTE[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

/* c × gain onto one light pixel; where the layer is full all three channels give way together: the hue stays */
static void add_light(const layer *l, int at, const float c[3], float gain) {
  uint32_t v[3], m = 0;
  for (int ch = 0; ch < 3; ch++) { v[ch] = l->ch[ch][at] + (uint32_t)(c[ch] * gain); if (v[ch] > m) m = v[ch]; }
  if (m > 65535) { float k = 65535.0f / (float)m; for (int ch = 0; ch < 3; ch++) v[ch] = (uint32_t)((float)v[ch] * k); }
  for (int ch = 0; ch < 3; ch++) l->ch[ch][at] = (uint16_t)v[ch];
}
/* a colour as three floats, `pale` of the way to white: the freshest light is lighter and settles into its colour. Blue
   and violet look dimmer than gold at the same level: they get more light, so a dark mood glows as a bright one does */
#define EVEN_LUMA 170.0f
static void channels(uint32_t rgb, float pale, float c[3]) {
  for (int ch = 0; ch < 3; ch++) { float v = (float)(rgb >> (16 - 8 * ch) & 255); c[ch] = v + (255 - v) * pale; }
  float k = vd_clamp(EVEN_LUMA / (0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2] + 1), 1, 1.7f);
  for (int ch = 0; ch < 3; ch++) c[ch] *= k;
}

/* CANVAS (F4) gathers for minutes, so two things the short exposure never shows need care. The longer it is open, the
   gentler new light falls (to a third), or it would fill up. And what the camera pushes out of the buffer is lost: towards
   its edges the light thins out over CANVAS_EDGE pixels, so no cut line ever comes into view – new light falls there with
   the weight below, and shift_light keeps to the same weight what it moves towards an edge */
#define CANVAS_EDGE (48 / LS)
static float canvas_gain(const layer *l, float px, float py) {   /* px, py: light pixels in the layer */
  if (l != &EXPO || d_canvas_g <= 0) return 1;
  float d = vd_minf(vd_minf(px, (float)(LW - 1) - px), vd_minf(py, (float)(LH - 1) - py));
  return d_canvas_g * vd_clamp((d + 0.5f) / CANVAS_EDGE, 0, 1);
}

/* one soft stamp, radius r px, centre (x, y); a pixel's own centre lies at + 0.5, as in vg_circle. The bell is a product
   of its two axes, so any radius sits at any sub-pixel place without a table for each */
#define SOFT_MAX 20
static void soft(const layer *l, float x, float y, float r, const float c[3], float gain) {
  float gx[2 * SOFT_MAX + 2];
  if (r > SOFT_MAX) r = SOFT_MAX;
  x = x / LS - 0.5f + l->mx; y = y / LS - 0.5f + l->my; r /= LS;
  if (r < 1.2f) r = 1.2f;
  gain *= canvas_gain(l, x, y);
  int x0 = ifloor(x - r) + 1, x1 = ifloor(x + r), y0 = ifloor(y - r) + 1, y1 = ifloor(y + r);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 >= l->w) x1 = l->w - 1;
  if (y1 >= l->h) y1 = l->h - 1;
  float k = 256 / r;
  for (int px = x0; px <= x1; px++) gx[px - x0] = bell[(int)(vd_absf((float)px - x) * k)];
  for (int py = y0; py <= y1; py++) {
    float gy = gain * bell[(int)(vd_absf((float)py - y) * k)];
    for (int px = x0; px <= x1; px++) add_light(l, py * l->w + px, c, gy * gx[px - x0]);
  }
}
/* the finest point: one light pixel's worth, shared among the four it touches – a row of them is a smooth hairline */
static void point(const layer *l, float x, float y, const float c[3], float gain) {
  x = x / LS - 0.5f + l->mx; y = y / LS - 0.5f + l->my;
  int px = ifloor(x), py = ifloor(y);
  if (px < 0 || px >= l->w - 1 || py < 0 || py >= l->h - 1) return;
  float fx = x - px, fy = y - py; int at = py * l->w + px;
  gain *= canvas_gain(l, x, y);
  if (LIGHT_HALF) gain *= 0.21f;                /* its line is twice as wide: dimmer, so the picture stays as light */
  add_light(l, at, c, gain * (1 - fx) * (1 - fy)); add_light(l, at + 1, c, gain * fx * (1 - fy));
  add_light(l, at + l->w, c, gain * (1 - fx) * fy); add_light(l, at + l->w + 1, c, gain * fx * fy);
}
static void hairline(const layer *l, float x0, float y0, float x1, float y1, float gap, const float c[3], float level) {
  float dx = x1 - x0, dy = y1 - y0, len = vd_sqrt(dx * dx + dy * dy);
  int n = (int)(len / gap) + 1;                 /* points at most gap px apart; light per px of line: the same at any speed */
  if (n > 64) n = 64;
  for (int k = 0; k < n; k++) { float u = (k + 0.5f) / n; point(l, x0 + dx * u, y0 + dy * u, c, level * len / n); }
}

/* a stretch of a path from (x0, y0) to (x1, y1): a stamp every `step` px, the first after `left` px (what the stretch
   before still owed); returns what this one owes the next. level = the light at the line's heart (128 = one display level
   of a full channel): a stamp's gain is its share, so neither the speed nor the radius changes how bright a path is */
static float stroke(const layer *l, float x0, float y0, float x1, float y1, float left, float step, float r,
                    const float c[3], float level) {
  float dx = x1 - x0, dy = y1 - y0, len = vd_sqrt(dx * dx + dy * dy), gain = level * step / (0.805f * r);
  for (; left <= len; left += step) { float u = len > 0 ? left / len : 0; soft(l, x0 + dx * u, y0 + dy * u, r, c, gain); }
  return left - len;
}
#define STAMP_PX 1.5f
#define STAMPS_MAX 96                           /* a path, a frame: a longer path takes longer steps */
static float stamp_step(float len) { return vd_maxf(STAMP_PX, len / (STAMPS_MAX - 1)); }

/* a heart of light on a star or a head: a small pale core in a wide faint skirt */
static void heart(float x, float y, float r, uint32_t rgb, float g) {
  float c[3];
  if (g <= 0) return;
  channels(rgb, 0.60f, c); soft(&GLOW, x, y, r * 0.42f, c, 128 * 420 / 255.0f * g);
  channels(rgb, 0, c); soft(&GLOW, x, y, r, c, 128 * 110 / 255.0f * g);
}

/* from the lattice to the light buffer: it moves with the camera by whole light pixels (shift_light) */
static float light_x(float x) { return W / 2 + x - cam_ix * LS; }
static float light_y(float y) { return PH / 2 + y - cam_iy * LS; }

static void vertex_xy(int i, int j, float wob, float *x, float *y) {
  float t = d_wobt;
  int wi = i - d_wi, wj = j - d_wj;               /* the star's own place before any wrap: a wrap moves no star */
  *x = W / 2 + vx_of(i, j) - d_camx + wob * vd_sin(t * 0.11f + wi * 0.37f + wj * 0.21f);
  *y = PH / 2 + vy_of(j) - d_camy + wob * vd_sin(t * 0.083f + wi * 0.19f - wj * 0.43f);
}
/* the lattice rows and columns on screen (with a margin): row j runs over i0(j) - 5 .. i0(j) + 5 */
static int row_j0(void) { return -(int)(d_camy / HH + (d_camy < 0 ? -0.5f : 0.5f)); }
static int row_i0(int j) { return ifloor(d_camx / SIDE - j * 0.5f); }
/* generative art: dust drifts along a flow field (FRACTAL adds turbulence, the mood bends it); in turns */
static float flow_angle(float x, float y, float t, float mood, float g) {
  float a = vd_sin(x * 0.0031f + y * 0.0017f + t * 0.011f) + vd_sin(y * 0.0037f - x * 0.0013f + mood * 0.3f + 0.4f), amp = g, f = 1;
  for (int k = 0; k < 3; k++) {
    amp *= 0.42f; f *= 2.3f;
    a += amp * vd_sin((x * 0.0031f - y * 0.0023f) * f + k * 0.37f + t * 0.007f * f);
  }
  return a * 0.5f;
}

/* the field at a place on screen, read in the lattice before any wrap (as the stars' wobble): a wrap turns no filament */
static float flow_at(float x, float y, float mood, float f) {
  return flow_angle(x + d_camx - (d_wi + d_wj * 0.5f) * SIDE, y + d_camy + d_wj * HH, d_time, mood, f);
}

/* n grains side by side, within `spread` px of (x, y): neighbours in the flow, so their hairlines run together. Colours
   between the mood and rgb, each a little its own */
static void sheaf(float x, float y, int n, float spread, uint32_t rgb, uint32_t mc) {
  for (int q = 0; q < n; q++) {
    uint32_t rr = vd_rand(); float an = (rr & 1023) / 1024.0f, rad = 1.5f + (rr >> 10 & 63) / 63.0f * (spread - 1.5f);
    DU[du_next].x = x + rad * vd_sin(an); DU[du_next].y = y + rad * vd_sin(an + 0.25f);
    DU[du_next].age = 0; DU[du_next].life = 0.55f + (rr >> 16 & 127) / 127.0f * 0.45f;
    DU[du_next].rgb = vg_mix(mc, rgb, 0.35f + 0.5f * (rr >> 23 & 127) / 127.0f);
    du_next = (du_next + 1) % NDUST;
  }
}
/* the grains move on by dt: steps along the flow of at most 2.5 px, each painted as a stretch of hairline.
   past: a stretch of the pre-roll, already faded by `fade`, in steps up to 4 px with sparser points: they all fall in
   one frame */
#define DUST_LIFE 7.5f                          /* s */
#define DUST_LEVEL 46.0f
static void dust_step(float dt, float e, float mood, float f, float gust, float fade, int past) {
  float v = (20 + 36 * e) * (0.7f + 0.6f * gust), stride = past ? 4.0f : 2.5f, gap = past ? 1.0f : 0.7f;
  for (int q = 0; q < NDUST; q++) if (DU[q].life > 0) {
    float life = DU[q].life, x = DU[q].x, y = DU[q].y, c[3];
    /* pale and bright when fresh, then its own colour, then out */
    float fresh = vd_clamp((life - 0.45f) * 2, 0, 1);
    float level = DUST_LEVEL * fade * vd_minf(1, 2 * life) * (0.5f + 2.2f * fresh * fresh);
    level *= vd_minf(1, DU[q].age * 2.5f); DU[q].age += dt;   /* it lights up as it leaves: no specks */
    channels(DU[q].rgb, 0.28f * fresh, c);
    int n = (int)(v * dt / stride) + 1; if (n > 8) n = 8;
    float h = v * dt / n;
    for (int k = 0; k < n; k++) {
      float a = flow_at(x, y, mood, f);
      float nx = x + h * vd_sin(a + 0.25f), ny = y + h * vd_sin(a);
      hairline(&EXPO, x, y, nx, ny, gap, c, level);
      x = nx; y = ny;
    }
    DU[q].x = x; DU[q].y = y; DU[q].life = life - dt / DUST_LIFE;
    if (x < -60 || x > W + 60 || y < -44 || y > PH + 44) DU[q].life = 0;
  }
}

/* ---- the rings: a thin circle of light runs out from the star of every note and fades ----------------------------- */
/* how bright a ring of this kind is: the MELODY level governs its notes, their ornaments and the played keys, which sound
   on its tines; the notes also follow the energy, as they do in the sound (a key plays at its own velocity, asleep too).
   A tap always answers: 1 = the light at the defaults (MELODY 0.7, energy 0.85) */
static float ring_gain(int kind) {
  float g = P[PR_MELODY] * (1 / 0.7f);
  if (kind == RG_TAP) return 1;
  return kind == RG_KEY ? g : g * (0.3f + 0.7f * sh_energy) * (1 / 0.895f);
}
/* a ring on star (i, j) in colour rgb (a note's colour; a tap's: the light's), an afterglow on the star, and the dust it
   sheds, between the mood and that colour: a sheaf for a note, three or four grains for an ornament. A frame
   sheds SHED_MAX grains at most (25 keys at once would take most of the dust there is), then a few a note */
#define SHED_MAX 120
#define AFTERGLOW 60.0f
static int ring_shed;                           /* grains the rings of this frame may still shed (a tap: what the last frame left) */
static void ring_add(int i, int j, float vel, uint32_t rgb, uint32_t mc, int kind) {
  float vx, vy, g = ring_gain(kind), c[3]; vertex_xy(i, j, d_wob, &vx, &vy);
  if (g <= 0.02f) return;                       /* a muted melody leaves no path */
  RP[rp_next].i = i; RP[rp_next].j = j; RP[rp_next].kind = kind; RP[rp_next].vel = vel; RP[rp_next].age = 0.0001f;
  RP[rp_next].rgb = rgb;
  rp_next = (rp_next + 1) % NRING;
  int n = kind == RG_ORN ? 3 + (vel > 0.4f) : ring_shed > 0 ? 12 + (int)(vel * 12) : 4;
  n = (int)((float)n * vd_minf(1, g) + 0.5f); ring_shed -= n;
  sheaf(vx, vy, n, 9, rgb, mc);
  channels(rgb, 0, c); soft(&EXPO, vx, vy, 14, c, AFTERGLOW * vd_minf(1, g) * vel);
}
/* a circle of `seg` straight hairlines on the glow, level = the light along it. Drawn into the glow, not over the
   picture: it adds its light to the filaments it crosses and is held down behind the header's words */
static void circle(float x, float y, float rad, int seg, const float c[3], float level) {
  float px = x + rad, py = y;
  for (int k = 1; k <= seg; k++) {
    float ph = (float)(k % seg) / seg, nx = x + rad * vd_sin(ph + 0.25f), ny = y + rad * vd_sin(ph);
    if (vd_maxf(px, nx) > 0 && vd_minf(px, nx) < W && vd_maxf(py, ny) > 0 && vd_minf(py, ny) < PH)
      hairline(&GLOW, px, py, nx, ny, 0.7f, c, level);
    px = nx; py = ny;
  }
}
#define RING_T 1.2f
#define RING_SEG 32
#define RING_LEVEL 200.0f
#define FLARE_T 0.6f
static float ring_life(int k) { return 1 - RP[k].age / (RP[k].kind == RG_ORN ? 0.5f * RING_T : RING_T); }
/* every ring alive: from 6 to 56 px, quick at first, thinning from two hairlines to one; an ornament's is half the size
   and half as long. Its flare is a heart of light on the star */
static void draw_rings(float dt) {
  for (int k = 0; k < NRING; k++) if (RP[k].age > 0) {
    float vx, vy, c[3], life = ring_life(k), u = 1 - life, size = RP[k].kind == RG_ORN ? 0.5f : 1;
    float g = ring_gain(RP[k].kind), a = RP[k].age / (FLARE_T * size);
    vertex_xy(RP[k].i, RP[k].j, d_wob, &vx, &vy);
    if (a < 1) heart(vx, vy, 5 + 10 * size, RP[k].rgb, 1.5f * g * RP[k].vel * (1 - a) * (1 - a));
    float rad = size * (6 + 50 * (1 - life * life));
    float level = RING_LEVEL * g * (0.35f + 0.65f * RP[k].vel) * life * vd_sqrt(life);
    channels(RP[k].rgb, 0.15f * life, c);
    circle(vx, vy, rad, RING_SEG, c, level);
    if (u < 0.5f) circle(vx, vy, rad - 1, RING_SEG, c, level * (1 - 2 * u));
    RP[k].age += dt; if (ring_life(k) <= 0) RP[k].age = 0;
  }
  if (HR.age > 0) {   /* the home ripple: a front racing out to ≈ 230 px (easing off) with an echo, a flare at the start */
    float vx, vy, c[3]; vertex_xy(HR.i, HR.j, d_wob, &vx, &vy);
    float life = 1 - HR.age / HR_LIFE, ease = 1 - life * life * life;
    heart(vx, vy, 18, HR.rgb, 1.6f * life * life);
    channels(HR.rgb, 0.15f * life, c);
    circle(vx, vy, 8 + 222 * ease, 96, c, RING_LEVEL * life * life);
    circle(vx, vy, 8 + 152 * ease, 96, c, 0.4f * RING_LEVEL * life * life);
    HR.age += dt; if (HR.age > HR_LIFE) HR.age = 0;
  }
}
/* how much star (i, j)'s label flashes: a note has just sounded there */
static float star_flash(int i, int j) {
  float f = 0;
  for (int k = 0; k < NRING; k++)
    if (RP[k].age > 0 && RP[k].i == i && RP[k].j == j) f = vd_maxf(f, vd_minf(1, ring_gain(RP[k].kind)) * ring_life(k));
  return f;
}

/* a tap on the picture: the star nearest (x, y) within 40 px, from the geometry the last draw used; 0 = none */
static int star_at(int x, int y, int *bi, int *bj) {
  float best = 40 * 40; int found = 0, j0 = row_j0();
  for (int j = j0 - 3; j <= j0 + 3; j++) for (int i = row_i0(j) - 5; i <= row_i0(j) + 5; i++) {
    float vx, vy; vertex_xy(i, j, d_wob, &vx, &vy);
    float d = (vx - x) * (vx - x) + (vy - y) * (vy - y);
    if (d < best) { best = d; *bi = i; *bj = j; found = 1; }
  }
  return found;
}

/* ---- the firefly: the melody's light. On each note it hops to the note's star along an arc – a
   quadratic curve through a point 20 px above the midpoint, 0.22 s – leaving a fine stroke (r 2) in the note's colour.
   Its points are kept in lattice px (screen − the camera), so the camera's glide never bends the path */
#define FF_HOP 0.22f
#define FIREFLY_LEVEL 110.0f                   /* light at the heart of the stroke */
static struct { float x0, y0, t, left; int i, j, have; uint32_t rgb; } FF;   /* from, progress, the stroke's next stamp; the star */

static void firefly_pos(float *x, float *y) {
  float ex, ey; vertex_xy(FF.i, FF.j, d_wob, &ex, &ey);
  ex += d_camx - W / 2; ey += d_camy - PH / 2;
  float s = vd_clamp(FF.t, 0, 1), cx, cy;
  s = s * s * (3 - 2 * s);
  cx = (FF.x0 + ex) * 0.5f; cy = (FF.y0 + ey) * 0.5f - 40;   /* the control point: the curve passes 20 px above the midpoint */
  *x = (1 - s) * (1 - s) * FF.x0 + 2 * s * (1 - s) * cx + s * s * ex;
  *y = (1 - s) * (1 - s) * FF.y0 + 2 * s * (1 - s) * cy + s * s * ey;
}
static void firefly_hop(int i, int j, uint32_t rgb) {
  if (FF.have) { firefly_pos(&FF.x0, &FF.y0); FF.t = 0; }
  FF.i = i; FF.j = j; FF.rgb = rgb;
  if (!FF.have) { FF.t = 1; firefly_pos(&FF.x0, &FF.y0); FF.have = 1; }   /* the first: there */
}
/* a frame: the hop moves on and leaves its stroke, as bright as the MELODY level × (0.3 + 0.7 E); at rest it leaves nothing
   (a resting stamp would grow a blob). FF_SUB stretches a frame follow the arc: a hop is only seven frames long */
#define FF_SUB 4
static void firefly_step(float dt, float g) {
  if (!FF.have || FF.t >= 1) return;
  float px[FF_SUB + 1], py[FF_SUB + 1], len = 0, t0 = FF.t;
  for (int k = 0; k <= FF_SUB; k++) {
    FF.t = vd_minf(1, t0 + dt / FF_HOP * k / FF_SUB); firefly_pos(&px[k], &py[k]);
    if (k) len += vd_sqrt((px[k] - px[k - 1]) * (px[k] - px[k - 1]) + (py[k] - py[k - 1]) * (py[k] - py[k - 1]));
  }
  if (g <= 0) return;
  float step = stamp_step(len), c[3]; channels(FF.rgb, 0.2f, c);
  for (int k = 1; k <= FF_SUB; k++)
    FF.left = stroke(&EXPO, light_x(px[k - 1]), light_y(py[k - 1]), light_x(px[k]), light_y(py[k]), FF.left, step, 2, c,
                     FIREFLY_LEVEL * g);
}

/* ---- the comet: the orbit's ribbon. Where the orbit was over the last TAIL_S seconds is kept, and the
   whole of it is redrawn every frame: a luminous head, then a tail that widens, softens and fades. The curve is the
   plain Lissajous at any FRACTAL; FRACTAL parts it into thin strands that wander around it, each with small frills at
   3 × and 9 × the speed (self-similar copies of its path), and rejoin at the head, at the tail's end and where the slow
   envelope closes: lace, never a wrinkle.
   Its brightness × (0.4 + 0.6 · DRONE level) × (0.3 + 0.7 E) */
#define TAIL_S 3.0f
#define TAIL_PX 620.0f                          /* a fast SHAPE's tail ends here instead: one sweep, not a ball of wool */
#define TAIL_N 256                              /* a power of two; light_draw keeps at most 80 points a second: 3 s fit */
#define TAIL_SUB 4
#define STRANDS 4
#define COMET_LEVEL 215.0f
typedef struct { float t, phx, phy, cx, cy, r, lace; uint32_t rgb; } tail_pt;   /* cx, cy: lattice px; phases in 0..1 */
static tail_pt TP[TAIL_N];
static uint32_t tp_n;                           /* points ever pushed; the newest is TP[(tp_n − 1) & (TAIL_N − 1)] */

static float turn_to(float a, float b) { float d = b - a; return d - ifloor(d); }   /* forwards from phase a to b, 0..1 */
/* a strand's place between two kept points; open 0..1: how far it wanders from the curve */
static void strand_xy(const tail_pt *a, const tail_pt *b, float u, int s, float open, float *x, float *y) {
  float phx = a->phx + turn_to(a->phx, b->phx) * u, phy = a->phy + turn_to(a->phy, b->phy) * u;
  float r = a->r + (b->r - a->r) * u, lace = (a->lace + (b->lace - a->lace) * u) * open;
  float bx = vd_sin(phx), by = vd_sin(phy);
  if (lace > 0) {
    float k = s * (1.0f / STRANDS), env = 0.5f + 0.5f * vd_sin(phx + phy + 0.3f * k);
    float cx = vd_sin(phx + 0.25f), cy = vd_sin(phy + 0.25f);
    lace *= (0.15f + 0.85f * env) * vd_minf(1, 0.2f + cx * cx + cy * cy);   /* where the orbit turns, slowly, less: no knot */
    bx += lace * (0.140f * vd_sin(3 * phx + k) + 0.045f * vd_sin(9 * phx + 2 * k + 0.2f));
    by += lace * (0.200f * vd_sin(3 * phy + k + 0.31f) + 0.060f * vd_sin(9 * phy + 3 * k));
  }
  *x = a->cx + (b->cx - a->cx) * u + 1.9f * SIDE * r * bx;
  *y = a->cy + (b->cy - a->cy) * u + 1.25f * SIDE * r * by;
}
/* the strands leave the head as one, wander, and are one again where the tail ends; ua = 0 at the head, 1 at the end */
static float open_at(float ua) {
  float h = vd_clamp(ua / 0.30f, 0, 1), t = vd_clamp((1 - ua) / 0.35f, 0, 1);
  return h * h * (3 - 2 * h) * t * t * (3 - 2 * t);
}
static int strands_of(float lace) { return lace < 0.02f ? 1 : lace < 0.35f ? 2 : lace < 0.7f ? 3 : STRANDS; }

/* the newest point, and the wisp it leaves in the exposure: a whisper of the curve that outlives the tail */
static void comet_push(const tail_pt *p, float level) {
  static float left;
  tail_pt *b = &TP[tp_n & (TAIL_N - 1)]; *b = *p; tp_n++;
  if (tp_n < 2 || level <= 0) return;
  const tail_pt *a = &TP[(tp_n - 2) & (TAIL_N - 1)];
  float c[3], px[TAIL_SUB + 1], py[TAIL_SUB + 1], len = 0; channels(p->rgb, 0, c);
  for (int q = 0; q <= TAIL_SUB; q++) {
    strand_xy(a, b, (float)q / TAIL_SUB, 0, 0, &px[q], &py[q]);
    if (q) len += vd_sqrt((px[q] - px[q - 1]) * (px[q] - px[q - 1]) + (py[q] - py[q - 1]) * (py[q] - py[q - 1]));
  }
  float step = stamp_step(len);
  for (int q = 1; q <= TAIL_SUB; q++)
    left = stroke(&EXPO, light_x(px[q - 1]), light_y(py[q - 1]), light_x(px[q]), light_y(py[q]), left, step, 3, c, level);
}

/* the tail, head first, onto the glow */
static void comet_draw(float now, float level) {
  int n = tp_n < TAIL_N ? (int)tp_n : TAIL_N;
  if (n < 2 || level <= 0) return;
  const tail_pt *head = &TP[(tp_n - 1) & (TAIL_N - 1)];
  int ns = strands_of(head->lace);
  float thin = 1 - 0.42f * head->lace, share = 1 / (0.7f + 0.3f * ns);
  for (int s = 0; s < ns; s++) {
    float x0, y0, run = 0, next = 0;
    strand_xy(head, head, 0, s, 0, &x0, &y0);
    for (int k = 1; k < n; k++) {
      const tail_pt *b = &TP[(tp_n - (uint32_t)k) & (TAIL_N - 1)], *a = &TP[(tp_n - 1 - (uint32_t)k) & (TAIL_N - 1)];
      float ua = vd_maxf((now - a->t) / TAIL_S, run / TAIL_PX), c[3];
      if (ua >= 1) break;
      channels(b->rgb, 0.40f * (1 - ua) * (1 - ua) * (1 - ua) * (1 - ua), c);
      float dim = (1 - ua) * (1 - ua), r = (4.0f + 10.0f * ua) * thin;
      float lv = level * share * dim * dim * (0.75f + 0.5f * (1 - ua) * (1 - ua));
      float open = open_at(ua), step = vd_maxf(1.2f, 0.42f * r), gain = lv * step / (0.805f * r);
      gain *= (1 + (ns * share - 1) * open) / (ns * share);   /* together the strands are no brighter than one */
      for (int q = 1; q <= TAIL_SUB; q++) {
        float x1, y1, u1 = 1 - (float)q / TAIL_SUB;
        strand_xy(a, b, u1, s, open_at(vd_maxf((now - a->t - (b->t - a->t) * u1) / TAIL_S, run / TAIL_PX)), &x1, &y1);
        float dx = x1 - x0, dy = y1 - y0, len = vd_sqrt(dx * dx + dy * dy);
        for (; next <= len; next += step) {
          float u = len > 0 ? next / len : 0;
          soft(&GLOW, x0 + dx * u + W / 2 - d_camx, y0 + dy * u + PH / 2 - d_camy, r, c, gain);
        }
        next -= len; run += len; x0 = x1; y0 = y1;
      }
    }
  }
  float hx, hy; strand_xy(head, head, 0, 0, 0, &hx, &hy);
  heart(hx + W / 2 - d_camx, hy + PH / 2 - d_camy, 16, head->rgb, level / COMET_LEVEL);
}

#define WISP_LEVEL 26.0f
static float radius_of(float e) { return e > 1e-4f ? vd_pow(e, 0.7f) : 0; }
static float lace_of(float f) { return vd_clamp((f - 0.30f) / 0.70f, 0, 1); }   /* up to the default a single clean curve */

/* where the comet was `age` s before the point p, at the orbit's rates of now */
static tail_pt comet_past(const tail_pt *p, float age, int shape, float e) {
  float vx, vy; orbit_rate(shape, e, &vx, &vy);
  tail_pt q = *p; q.t -= age;
  q.phx -= vx * age; q.phx -= ifloor(q.phx); q.phy -= vy * age; q.phy -= ifloor(q.phy);
  return q;
}
/* after a pause: the whole tail anew, as if the comet had been watched all along; it leaves no wisp */
static void comet_rebuild(const tail_pt *p, int shape, float e) {
  tp_n = 0;
  for (int n = 60; n >= 0; n--) { tail_pt q = comet_past(p, n * TAIL_S / 60, shape, e); comet_push(&q, 0); }
}

/* the comet strikes the lattice as it crosses it: when its head enters a new triangle, the star it did not have before
   sheds a sheaf. That is what sends filaments across the whole picture while the melody rests */
static cell co_cell;
static void comet_strike(float e, uint32_t lc, uint32_t mc, float g) {
  const tail_pt *h = &TP[(tp_n - 1) & (TAIL_N - 1)];
  float x, y; strand_xy(h, h, 0, 0, 0, &x, &y);
  cell c = cell_at(x, y);
  if (c.i == co_cell.i && c.j == co_cell.j && c.major == co_cell.major) return;
  int vi[3], vj[3], oi[3], oj[3]; cell_verts(c, vi, vj); cell_verts(co_cell, oi, oj); co_cell = c;
  for (int k = 0; k < 3; k++) {
    int had = 0; for (int m = 0; m < 3; m++) if (oi[m] == vi[k] && oj[m] == vj[k]) had = 1;
    int n = (int)(11 * vd_minf(1.3f, g) * (0.3f + 0.7f * e));
    if (had || n < 1) continue;
    float vx, vy; vertex_xy(vi[k], vj[k], d_wob, &vx, &vy);
    sheaf(vx, vy, n, 9, note_colour(lc, pc_at(vi[k], vj[k])), mc);
    return;                                     /* one star at a time, also after a leap */
  }
}

/* the first picture already has its past: the comet's last seconds and the filaments shed along them,
   each stretch faded by its age */
#define PREROLL_S 4.0f
#define PREROLL_DT (1.0f / 15)
#define PREROLL_CHORD_S 3.0f                    /* the chord that sounds began this long ago */
static void preroll(const tail_pt *p, float e, float f, int shape, const tri *t, uint32_t mc, float mood, float drone_g) {
  /* a fast SHAPE strikes far more stars: thinner sheaves, so the first frame's work stays bounded */
  float strike_g = drone_g * vd_minf(1, 7.0f / (SHAPES[shape][0] + SHAPES[shape][1]));
  tp_n = 0;
  for (int n = (int)(PREROLL_S / PREROLL_DT + 0.5f); n >= 0; n--) {
    float age = n * PREROLL_DT, fade = lm_exp2(-age / LIGHT_HALF_LIFE);
    tail_pt q = comet_past(p, age, shape, e);
    comet_push(&q, WISP_LEVEL * drone_g * fade);
    comet_strike(e, p->rgb, mc, strike_g);
    if (n == (int)(PREROLL_CHORD_S / PREROLL_DT + 0.5f)) for (int k = 0; k < 3; k++) {
      float x, y; vertex_xy(t->vi[k], t->vj[k], d_wob, &x, &y);
      sheaf(x, y, 12, 9, note_colour(p->rgb, pc_at(t->vi[k], t->vj[k])), mc);
    }
    if (n > 0) dust_step(PREROLL_DT, e, mood, f, 0.5f, fade, 1);
  }
}

/* the pad light's trail, by arc length too: it circles for ever in one triangle, and a stamp a frame would dig in */
#define PAD_LEVEL_LIGHT 70.0f
static void stamp_pad(float x, float y, uint32_t rgb, float g) {
  float dx = x - d_padx, dy = y - d_pady, len = vd_sqrt(dx * dx + dy * dy);
  if (d_have && len < 2 * SIDE && g > 0) {
    float c[3]; channels(rgb, 0, c);
    d_pad_left = stroke(&EXPO, light_x(d_padx), light_y(d_pady), light_x(x), light_y(y), d_pad_left, stamp_step(len), 3, c,
                        PAD_LEVEL_LIGHT * g);
  }
  d_padx = x; d_pady = y;
}

/* the canvas has moved by (dx, dy): what came nearer an edge takes the weight of its new place (canvas_gain) */
static void canvas_edges(int dx, int dy) {
  int nx = dx < 0 ? -dx : dx, ny = dy < 0 ? -dy : dy;
  for (int d = 0; d < CANVAS_EDGE; d++) {
    uint32_t kx = (uint32_t)(65536 * (d + 0.5f) / vd_minf(CANVAS_EDGE, d + nx + 0.5f));
    uint32_t ky = (uint32_t)(65536 * (d + 0.5f) / vd_minf(CANVAS_EDGE, d + ny + 0.5f));
    int x = dx > 0 ? d : LW - 1 - d, y = dy > 0 ? d : LH - 1 - d;
    for (int ch = 0; ch < 3; ch++) {
      uint16_t *row = LB[ch] + y * LW;
      if (nx) for (int q = 0; q < LH; q++) LB[ch][q * LW + x] = (uint16_t)(LB[ch][q * LW + x] * kx >> 16);
      if (ny) for (int q = 0; q < LW; q++) row[q] = (uint16_t)(row[q] * ky >> 16);
    }
  }
}

/* the light buffer follows the camera by whole pixels: what was painted stays where it was on the lattice */
static void shift_light(int dx, int dy) {   /* in light pixels */
  size_t row = LW * sizeof(uint16_t);
  for (int ch = 0; ch < 3; ch++) {
    uint16_t *p = LB[ch];
    if (dx >= LW || -dx >= LW || dy >= LH || -dy >= LH) { memset(p, 0, sizeof LB[0]); continue; }
    if (dx) for (int y = 0; y < LH; y++) {
      uint16_t *q = p + y * LW;
      int n = dx > 0 ? dx : -dx;
      memmove(dx > 0 ? q : q + n, dx > 0 ? q + n : q, row - (size_t)n * 2);
      memset(dx > 0 ? q + LW - n : q, 0, (size_t)n * 2);
    }
    if (dy) {
      int n = dy > 0 ? dy : -dy;
      memmove(dy > 0 ? p : p + n * LW, dy > 0 ? p + n * LW : p, (size_t)(LH - n) * row);
      memset(dy > 0 ? p + (LH - n) * LW : p, 0, (size_t)n * row);
    }
  }
  for (int q = 0; q < NDUST; q++) { DU[q].x -= dx * LS; DU[q].y -= dy * LS; }
  if (d_canvas_g > 0) canvas_edges(dx, dy);
}

/* the header's words (the chord's or the page's name on the left, the mood on the right) and the hint of a sleeping or
   stopped box are read over the light: around them it is held down to HUSH_KEEP, with a soft edge HUSH_EDGE px wide. barlume.c says where they end (last frame's) */
#define HUSH_KEEP 0.14f
#define HUSH_Y 30                               /* the words' last row */
#define HUSH_EDGE 20.0f
static int hush_l = 110, hush_r = 420;          /* x: the end of the left words, the start of the right one */
static int hush_hint;                           /* half the width of the hint in the picture's middle; 0: none */
#define HINT_Y 200                              /* the hint's first row, and its height */
#define HINT_H 18
static float hush_side(float past) {            /* px past a word's edge → 1 on the word, 0 beyond the soft edge */
  float u = vd_clamp(1 - past / HUSH_EDGE, 0, 1);
  return u * u * (3 - 2 * u);
}

/* the light fades by fq / 65536 and goes onto the picture, in one pass. Hue-preserving: the brightest channel m goes
   through the tone map F(m) = 235 · (1 − e^(−(m / (128 · 140))^1.25)) (a gentle S: wisps stay faint, lines burn) and the
   other two keep their ratio to it, so a crossing of trails glows brighter in its own colour. Colours that cross grey
   each other, so faint light is made a little more vivid and only the brightest hearts go pale (vivid): the depth between
   the two is what makes it look like light. What lies under it gives way as the light rises (× 1 − F / 255): the sum
   stays within the display's range without a clamp, which would bleach it. It is rounded up: rounded down, the faintest
   light would cost the ground one of RGB565's steps and draw a dark rim around every trail */
static void show_light(uint16_t *fb, uint32_t fq) {
  static uint16_t hush[W / LS], hint[W / LS];   /* how much a column's light is held down on the words' rows, the hint's, Q8 */
  for (int x = 0; x < W / LS; x++) {
    hush[x] = (uint16_t)(256 * (1 - HUSH_KEEP) * vd_maxf(hush_side(x * LS - hush_l), hush_side(hush_r - x * LS)));
    hint[x] = hush_hint ? (uint16_t)(256 * (1 - HUSH_KEEP) * hush_side(vd_absf((float)(x * LS - W / 2)) - hush_hint)) : 0;
  }
  for (int y = 0; y < LH; y++) {
    uint16_t *l0 = LB[0] + y * LW, *l1 = LB[1] + y * LW, *l2 = LB[2] + y * LW;
    int inside = y >= MY && y < LH - MY, g0 = (y - MY) * (W / LS) - MX;   /* g0 + x: the glow's pixel, inside the picture */
    uint32_t held = (uint32_t)(256 * hush_side((y - MY) * LS - HUSH_Y));
    uint32_t hinted = hush_hint ? (uint32_t)(256 * hush_side(vd_maxf(HINT_Y - (y - MY) * LS, (y - MY) * LS - HINT_Y - HINT_H))) : 0;
    for (int x = 0; x < LW; x++) {
      int in = inside && x >= MX && x < LW - MX;   /* the margin only fades */
      uint32_t r = l0[x], g = l1[x], b = l2[x], glow = in ? (uint32_t)(GB[0][g0 + x] | GB[1][g0 + x] | GB[2][g0 + x]) : 0;
      if (!(r | g | b | glow)) continue;
      r = (r * fq) >> 16; g = (g * fq) >> 16; b = (b * fq) >> 16;
      l0[x] = (uint16_t)r; l1[x] = (uint16_t)g; l2[x] = (uint16_t)b;
      if (!in) continue;
      if (glow) { r += GB[0][g0 + x]; g += GB[1][g0 + x]; b += GB[2][g0 + x]; }
      uint32_t m = r > g ? r : g; if (b > m) m = b;
      if (m < 64) continue;                     /* under half a level: nothing to see */
      if (m > 65535) {                          /* both layers full */
        uint32_t k = 0xFFFFFFFFu / m;
        r = r * k >> 16; g = g * k >> 16; b = b * k >> 16; m = 65535;
      }
      uint32_t v = vivid[m >> 6];               /* the hue stays; only the distance from m, the brightest, is scaled */
      uint32_t dr = (m - r) * v >> 8, dg = (m - g) * v >> 8, db = (m - b) * v >> 8;
      r = dr < m ? m - dr : 0; g = dg < m ? m - dg : 0; b = db < m ? m - db : 0;
      uint32_t t = tone[m >> 6];
      if (held) t = t * (256 - (held * hush[x - MX] >> 8)) >> 8;
      if (hinted) t = t * (256 - (hinted * hint[x - MX] >> 8)) >> 8;
      uint32_t under = 255 - ((m * t) >> TONE_BITS);
      r = (r * t) >> TONE_BITS; g = (g * t) >> TONE_BITS; b = (b * t) >> TONE_BITS;
      for (int yy = 0; yy < LS; yy++) for (int xx = 0; xx < LS; xx++) {
        uint16_t *p = fb + ((y - MY) * LS + yy) * W + (x - MX) * LS + xx;
        uint32_t c = *p, r8 = (((c >> 8 & 248) * under + 255) >> 8) + r, g8 = (((c >> 3 & 252) * under + 255) >> 8) + g,
                 b8 = (((c << 3 & 248) * under + 255) >> 8) + b;
        *p = VIBE_RGB(r8, g8, b8);
      }
    }
  }
  memset(GB, 0, sizeof GB);
}

/* the drone's breathing 0..1: the same 11 s and 13 s LFOs drone_render reads off the audio flow's clock (drone_lfo,
   lume_shared.h), so the halo breathes with what is heard without another shared value */
static float drone_breath(uint32_t samples) {
  float a, b;
  drone_lfo(samples, &a, &b);
  return 0.5f + 0.25f * (vd_sin(a) + vd_sin(b));
}

/* the wind brings dust in where it enters the picture: a sheaf from a point on the border where the flow
   field points inwards – a few tries, then the gust passes by (a calm frame) */
static void dust_blow(float mood, float f, int n, uint32_t rgb, uint32_t mc) {
  for (int tries = 0; tries < 4; tries++) {
    uint32_t rr = vd_rand();
    int edge = (int)(rr & 3);
    float u = (rr >> 2 & 1023) / 1023.0f, x = edge == 0 ? 1 : edge == 1 ? W - 2 : u * W, y = edge < 2 ? u * PH : edge == 2 ? 1 : PH - 2;
    float a = flow_at(x, y, mood, f), vx = vd_sin(a + 0.25f), vy = vd_sin(a);
    float in = edge == 0 ? vx : edge == 1 ? -vx : edge == 2 ? vy : -vy;   /* the flow along the inward normal */
    if (in < 0.3f) continue;
    sheaf(x, y, n, 22, rgb, mc);
    return;
  }
}

static void light_init(float sr) {
  d_sr = sr;
  /* a restored session starts from a clean, pre-rolled picture: the audio flow has put its orbit back to the start */
  d_have = 0; d_samples = 0; d_time = d_orbit = d_wobt = d_faded = d_canvas_s = 0; d_clear = 0; d_wi = d_wj = 0; HR.age = 0; FF.have = 0; d_toast = 0; ev_r = ev_w;
  for (int k = 0; k < NRING; k++) RP[k].age = 0;
  for (int q = 0; q < NDUST; q++) DU[q].life = 0;
  memset(LB, 0, sizeof LB);
  for (int i = 0; i <= 256; i++) bell[i] = lm_exp2(-7 * (i / 256.0f) * (i / 256.0f));
  for (int i = 0; i < 1024; i++) {
    float m = (i + 0.5f) * 64;
    float hot = vd_clamp((m / 128 - 130) / 330, 0, 1);
    vivid[i] = (uint16_t)(256 * (VIVID_LOW + (VIVID_HOT - VIVID_LOW) * hot));
    tone[i] = (uint16_t)(TONE_MAX * (1 - lm_exp2(-1.442695f * vd_pow(m / (128 * TONE_KNEE), 1.25f))) / m * (1 << TONE_BITS));
  }
}

/* CLEAR: the exposure, the grains and the rings go; what sounds now draws itself anew */
static void light_wipe(void) {
  d_clear = 0; HR.age = 0; d_canvas_s = 0;
  memset(LB, 0, sizeof LB);
  for (int k = 0; k < NRING; k++) RP[k].age = 0;
  for (int q = 0; q < NDUST; q++) DU[q].life = 0;
}
/* what is left of the exposure after dt, in 1/65536 */
static uint32_t light_fade(float dt, int canvas) {
  if (!canvas) { d_faded = 0; return (uint32_t)(lm_exp2(-dt / LIGHT_HALF_LIFE) * 65536.0f); }
  d_faded += dt;
  if (d_faded < CANVAS_STEP) return 65536;
  float owed = d_faded; d_faded = 0;
  return (uint32_t)(lm_exp2(-owed / CANVAS_HALF_LIFE) * 65536.0f);
}

/* ---- the frame ---------------------------------------------------------------------------------------------------- */
/* what the parts of the picture read, taken once a frame */
static struct {
  float dt, e, mood, f, gust, wob, lx, ly;      /* lx, ly: the pad light on screen */
  float run, dim;                               /* the brake (1 turning … 0 stopped) and how it dims the light (to a half) */
  float drone_g, pad_g, mel_g, noise_g;         /* how bright each layer's path is: its level × the energy */
  int asleep, first, pause;                     /* pause: HOME was open, the window closed: what was missed is not shown */
  uint32_t mc, lc, bg;                          /* the mood's, the light's and the ground's colour */
  tri t;                                        /* the triad that sounds */
} FR;

static void period_shift(float *x, float *y, int di, int dj) { *x += (di + dj * 0.5f) * SIDE; *y -= dj * HH; }

/* the harmony's safety net moved it by a whole period (walker_wrap, cell_period_shift): whatever stands on the lattice
   moves with it, so nothing on screen jumps or sweeps. sh_cell, sh_lx / sh_ly and sh_ox / sh_oy are read apart: should the
   wrap fall between two of the reads, the light sits a period off the chord for one frame, and one of the comet's points
   stays up to 240 px off in its tail for 3 s – a window of a microsecond, not worth a lock. A ring pushed in the blocks
   before the wrap but read after it lands a period away, off screen (one ring lost) */
static void follow_wrap(cell chord) {
  int di, dj;
  if (!d_have || !cell_period_shift(d_cell, chord, &di, &dj)) return;
  period_shift(&d_camx, &d_camy, di, dj);
  cam_ix = ifloor(d_camx / LS); cam_iy = ifloor(d_camy / LS);
  d_wi += di; d_wj += dj;                       /* the stars' wobble and the flow field */
  for (int k = 0; k < NRING; k++) { RP[k].i += di; RP[k].j += dj; }
  HR.i += di; HR.j += dj;
  FF.i += di; FF.j += dj; period_shift(&FF.x0, &FF.y0, di, dj);
  period_shift(&d_padx, &d_pady, di, dj);
  for (int k = 0; k < TAIL_N; k++) period_shift(&TP[k].cx, &TP[k].cy, di, dj);
  co_cell.i += di; co_cell.j += dj;
}

/* the camera glides (0.6 s) to the sounding chord; the exposure moves with it */
static void follow_camera(cell chord) {
  float cx, cy, k = 1 - lm_exp2(-FR.dt / 0.6f * 1.442695f); cell_centre(chord, &cx, &cy);
  if (!d_have) { d_camx = cx; d_camy = cy; }
  d_camx += (cx - d_camx) * k; d_camy += (cy - d_camy) * k;
  int ix = ifloor(d_camx / LS), iy = ifloor(d_camy / LS);
  if (d_have && (ix != cam_ix || iy != cam_iy)) shift_light(ix - cam_ix, iy - cam_iy);
  cam_ix = ix; cam_iy = iy;
}

/* the comet: its newest point (or its whole past), what it strikes, its tail */
static void draw_comet(int shape, float ox, float oy, float phx, float phy) {
  /* its centre leans with the mood by up to 270 px, further than the picture reaches: it stays near enough to the camera
     for the whole sweep (± 108 × 71 px at the default energy) to be seen in every mood */
  ox = d_camx + vd_clamp(ox - d_camx, -120, 120); oy = d_camy + vd_clamp(oy - d_camy, -45, 45);
  tail_pt here = { d_orbit, phx, phy, ox, oy, radius_of(FR.e), lace_of(FR.f), FR.lc };
  if (FR.first) preroll(&here, FR.e, FR.f, shape, &FR.t, FR.mc, FR.mood, FR.drone_g);
  else if (FR.pause) comet_rebuild(&here, shape, FR.e);
  else {
    const tail_pt *old = &TP[(tp_n - 1) & (TAIL_N - 1)];
    float gone = d_orbit - old->t;
    if (gone > 1.0f / 80) {                     /* no sooner: TAIL_N points hold the whole tail on a fast display too */
      here.r = old->r + (here.r - old->r) * (1 - lm_exp2(-gone / 0.15f));   /* wound at once, it swings out, not jumps */
      comet_push(&here, WISP_LEVEL * FR.drone_g);
      comet_strike(FR.e, FR.lc, FR.mc, FR.drone_g);
    }
  }
  comet_draw(d_orbit, COMET_LEVEL * FR.drone_g);
}

/* what the music did since the last frame (the event ring): every note rings its star in its colour; a melody note's, the
   firefly hops there (the firefly is the melody's; an ornament only glints) */
static void take_events(void) {
  uint32_t w = ev_w; VIBE_ACQUIRE();
  if (w - ev_r > EV_N) ev_r = w - EV_N;         /* the plugin with its window closed never drew: skip, never replay */
  for (; ev_r != w; ev_r++) {
    uint32_t v = ev_ring[ev_r & (EV_N - 1)];
    int kind = (int)(v & 7), i = (int)(v >> 3 & 127) - 64, j = (int)(v >> 10 & 127) - 64, pc = (int)(v >> 24 & 15) % 12;
    int ornament = (int)(v >> 28 & 3);
    uint32_t nc = note_colour(FR.lc, pc);
    if (kind == EV_HOME) {   /* a key moved home: the large ripple from its star, the toast (not a note heard) */
      if (!FR.pause) { HR.i = i; HR.j = j; HR.age = 0.0001f; HR.rgb = nc; }
      d_toast = 2.0f; d_toast_pc = pc;
      continue;
    }
    if (!ornament) d_last_pc = pc;
    if (FR.pause) continue;                     /* heard while nobody watched: no burst of old notes */
    ring_add(i, j, (float)(v >> 17 & 127) / 127.0f, nc, FR.mc, kind == EV_KEY ? RG_KEY : ornament ? RG_ORN : RG_NOTE);
    if (kind == EV_PLUCK && !ornament) firefly_hop(i, j, nc);
  }
}

/* the dust the held layers shed: the chord's, as much as the PAD sounds – a sheaf from each star when it changes, then a
   few grains now and then – and the wind's, sheaves ∝ the noise level × the gust; asleep or stopped, none */
static void shed_dust(int chord_new) {
  float vx, vy;
  if (chord_new && !FR.first) for (int k = 0; k < 3; k++) {
    vertex_xy(FR.t.vi[k], FR.t.vj[k], FR.wob, &vx, &vy);
    sheaf(vx, vy, (int)(18 * FR.pad_g), 9, note_colour(FR.lc, pc_at(FR.t.vi[k], FR.t.vj[k])), FR.mc);
  }
  if (FR.asleep || FR.run < 1) return;
  du_star += FR.pad_g * FR.dt / 0.9f;
  if (du_star >= 1) {
    int k = (int)(vd_rand() % 3); vertex_xy(FR.t.vi[k], FR.t.vj[k], FR.wob, &vx, &vy);
    du_star = 0; sheaf(vx, vy, 6, 6, note_colour(FR.lc, pc_at(FR.t.vi[k], FR.t.vj[k])), FR.mc);
  }
  du_acc += 6.0f * FR.noise_g * (0.15f + 0.85f * FR.gust) * FR.dt;
  if (du_acc >= 1) { du_acc = 0; dust_blow(FR.mood, FR.f, 9, note_colour(FR.lc, d_last_pc), FR.mc); }
}

/* the lit triangle with its Sierpinski: FRACTAL's levels, descending towards the light */
static void draw_triangle(void) {
  float px[3], py[3], w[3]; int depth = (int)(FR.f * 5.99f);
  for (int k = 0; k < 3; k++) { vertex_xy(FR.t.vi[k], FR.t.vj[k], FR.wob, &px[k], &py[k]); w[k] = FR.t.w[k]; }
  vg_tri(px[0], py[0], px[1], py[1], px[2], py[2], vg_mix(FR.bg, FR.lc, 0.16f + 0.10f * FR.e));
  for (int d = 1; d <= depth; d++) {
    float mx[3], my[3]; int c = -1;             /* m[k] = the middle of the side opposite corner k */
    for (int k = 0; k < 3; k++) {
      mx[k] = (px[(k + 1) % 3] + px[(k + 2) % 3]) * 0.5f; my[k] = (py[(k + 1) % 3] + py[(k + 2) % 3]) * 0.5f;
      if (w[k] > 0.5f) c = k;
    }
    uint32_t col = vg_mix(FR.bg, FR.lc, 0.25f + 0.13f * d);
    for (int k = 0; k < 3; k++) vg_line(mx[k], my[k], mx[(k + 1) % 3], my[(k + 1) % 3], 1, col);
    if (c < 0) for (int k = 0; k < 3; k++) { px[k] = mx[k]; py[k] = my[k]; w[k] = 1 - 2 * w[k]; }
    else {
      int a = (c + 1) % 3, b = (c + 2) % 3;
      px[a] = mx[b]; py[a] = my[b]; px[b] = mx[a]; py[b] = my[a];
      w[c] = 2 * w[c] - 1; w[a] *= 2; w[b] *= 2;
    }
    if (d == depth) vg_tri(px[0], py[0], px[1], py[1], px[2], py[2], vg_mix(FR.bg, FR.lc, 0.55f));
  }
}

/* the home star (the home minor triad's root) breathes with the drone: a halo r 10–16 px, as bright as the drone's level;
   asleep or stopped it rests (the picture is still) */
static void draw_home_star(uint32_t now) {
  cell hc = cell_unpack(sh_home);
  float hx, hy, b = FR.asleep ? 0.5f : 0.5f + (drone_breath(now) - 0.5f) * FR.run, amt = (0.25f + 0.15f * b) * (0.4f + 0.6f * P[PR_DRONE]);
  vertex_xy(hc.i, hc.j + 1, FR.wob, &hx, &hy);
  if (hx <= -20 || hx >= W + 20 || hy <= -20 || hy >= PH + 20) return;
  vg_circle(hx, hy, 10 + 6 * b, vg_mix(FR.bg, FR.mc, amt * 0.6f));
  vg_circle(hx, hy, 6 + 4 * b, vg_mix(FR.bg, FR.mc, amt));
}

/* the lattice, lit like a lantern around the pad light: its lines, then its stars with their hearts and names */
static float lantern(float x, float y) {
  float d2 = (x - FR.lx) * (x - FR.lx) + (y - FR.ly) * (y - FR.ly);
  return (0.07f + 0.93f / (1 + d2 / 6500.0f)) * (0.35f + 0.65f * FR.e) * FR.dim;
}
static void draw_lattice(void) {
  static const int NB[3][2] = { { 1, 0 }, { 0, 1 }, { 1, -1 } };
  int j0 = row_j0();
  for (int j = j0 - 3; j <= j0 + 3; j++) for (int i = row_i0(j) - 5; i <= row_i0(j) + 5; i++) {
    float vx, vy; vertex_xy(i, j, FR.wob, &vx, &vy);
    if (vx < -70 || vx > W + 70) continue;
    uint32_t col = vg_mix(FR.bg, FR.mc, 0.10f + lantern(vx, vy) * 0.6f);
    for (int q = 0; q < 3; q++) {
      float ux, uy; vertex_xy(i + NB[q][0], j + NB[q][1], FR.wob, &ux, &uy);
      vg_line(vx, vy, ux, uy, 1, col);
    }
  }
  for (int j = j0 - 3; j <= j0 + 3; j++) for (int i = row_i0(j) - 5; i <= row_i0(j) + 5; i++) {
    float vx, vy, w = 0; vertex_xy(i, j, FR.wob, &vx, &vy);
    if (vx < -20 || vx > W + 20 || vy < 4 || vy > PH - 4) continue;
    float lit = lantern(vx, vy), flash = star_flash(i, j);
    for (int k = 0; k < 3; k++) if (FR.t.vi[k] == i && FR.t.vj[k] == j) w = FR.t.w[k];
    uint32_t nc = note_colour(FR.lc, pc_at(i, j));   /* a star of the triad wears its note's colour, an idle one the mood's */
    vg_circle(vx, vy, 1.6f + 2.0f * w, w > 0 ? vg_mix(FR.bg, nc, 0.5f + 0.5f * w) : vg_mix(FR.bg, FR.mc, 0.10f + 0.6f * lit));
    if (w > 0) heart(vx, vy, 11 + 12 * w, nc, (0.8f + 1.6f * w) * (0.25f + 0.75f * P[PR_PAD]) * (0.3f + 0.7f * FR.e));
    if ((lit > 0.3f || flash > 0.05f) && vy > 40 && vy < PH - 22) {   /* its name; it flashes when its note sounds */
      float name = lit > 0.3f ? 0.3f + 0.6f * lit : 0;
      vg_text(NOTE[pc_at(i, j)], (int)vx, (int)vy + 8, VG_SMALL, vg_mix(FR.bg, nc, vd_minf(1, name + (1 - name) * flash)), VG_CENTER);
    }
  }
}

/* the whole picture y 0..235; returns the triad that sounds, with the light's weights (for the words) */
static void light_draw(uint16_t *fb, int dim, tri *tout, uint32_t *lc_out) {
  float llx = sh_lx, lly = sh_ly, ox = sh_ox, oy = sh_oy, phx = sh_dphx, phy = sh_dphy;   /* side by side: follow_wrap */
  cell chord = cell_unpack(sh_cell);
  int shape = (int)(P[PR_SHAPE] + 0.5f);
  shape = shape < 0 ? 0 : shape > 6 ? 6 : shape;
  uint32_t now = sh_samples;
  FR.e = sh_energy; FR.mood = sh_mood; FR.f = P[PR_FRACTAL]; FR.gust = sh_gust; FR.asleep = sh_state == ST_ASLEEP;
  FR.dt = (float)(now - d_samples) / d_sr; d_samples = now;
  FR.pause = FR.dt > 0.5f; FR.first = !d_have;
  if (FR.pause) FR.dt = 0.5f;
  FR.run = sh_run; FR.dim = 0.5f + 0.5f * FR.run;
  d_time += FR.dt; d_orbit += FR.dt * FR.run;
  if (!FR.asleep) d_wobt += FR.dt * FR.run * FR.e * (1 / 0.85f);   /* it slows as the spring runs down: asleep the picture is still */
  FR.wob = d_wob = 0.5f + 5.0f * P[PR_WEAR] + 3.0f * (1 - FR.e);
  float lively = (0.3f + 0.7f * FR.e) * FR.dim;
  FR.drone_g = (0.4f + 0.6f * P[PR_DRONE]) * lively;
  FR.drone_g /= (0.4f + 0.6f * 0.55f) * (0.3f + 0.7f * 0.85f);   /* 1 at the defaults: DRONE 0.55, energy 0.85 */
  FR.pad_g = P[PR_PAD] * lively; FR.mel_g = P[PR_MELODY] * lively; FR.noise_g = P[PR_NOISE] * lively;

  int canvas = P[PR_CANVAS] > 0.5f;
  d_canvas_s = canvas ? d_canvas_s + FR.dt : 0;
  d_canvas_g = canvas ? vd_maxf(0.35f, 1 / (1 + d_canvas_s / 30)) : 0;
  follow_wrap(chord);
  int chord_new = !d_have || chord.i != d_cell.i || chord.j != d_cell.j || chord.major != d_cell.major;
  d_cell = chord;
  follow_camera(chord);
  cell_tri(chord, llx, lly, &FR.t);
  FR.lx = W / 2 + llx - d_camx; FR.ly = PH / 2 + lly - d_camy;
  FR.mc = mood_colour(FR.mood); FR.lc = light_colour(FR.mc, FR.t.major);
  FR.bg = vg_mix(0x05060A, FR.mc, 0.10f + 0.06f * FR.e);

  /* the light: every path paints into the two layers */
  if (d_clear) light_wipe();
  draw_comet(shape, ox, oy, phx, phy);
  /* the pad light's trail, in the chord root's colour, as bright as the PAD; a muted pad leaves none */
  stamp_pad(llx, lly, note_colour(FR.lc, FR.t.root), FR.pause ? 0 : FR.pad_g);
  d_have = 1;
  ring_shed = SHED_MAX;
  take_events();
  firefly_step(FR.dt, FR.mel_g);
  shed_dust(chord_new);
  dust_step(FR.dt, FR.e, FR.mood, FR.f, FR.gust, 1, 0);
  d_toast = vd_maxf(0, d_toast - FR.dt);

  /* what lies under it: the ground, the triangle, the lattice */
  for (int b = 0; b < 24; b++) vg_rect(0, b * 10, W, b == 23 ? PH - 230 : 10, vg_mix(FR.bg, 0x030305, b / 23.0f));
  draw_triangle();
  draw_home_star(now);
  draw_lattice();
  draw_rings(FR.dt);                            /* after the lattice: its names flash by the rings' ages of this frame */
  if (FF.have) {   /* the firefly: a small bright point, vg_mix(note colour, lc, 0.3), as bright as its level */
    float fx, fy; firefly_pos(&fx, &fy);
    heart(fx + W / 2 - d_camx, fy + PH / 2 - d_camy, 9, vg_mix(FF.rgb, FR.lc, 0.3f), FR.mel_g);
  }
  heart(FR.lx, FR.ly, 10, FR.lc, 0.6f * (0.4f + 0.6f * P[PR_PAD]) * lively);   /* the pad light's halo */
  /* the first frame does not fade: the pre-roll has faded itself */
  show_light(fb, FR.first ? 65536 : light_fade(FR.dt, canvas));
  vg_circle(FR.lx, FR.ly, 2.5f, 0xFFFFFF);      /* the white core: the only white on screen */
  if (dim) vg_rect_a(0, 0, W, PH, 0x000000, 0.30f);
  *tout = FR.t; *lc_out = FR.lc;
}

#endif
