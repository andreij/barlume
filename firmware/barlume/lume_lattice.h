/*
 * lume_lattice.h – pure maths, shared by both flows: the Tonnetz (A minor at home), its cells (triads), the PLR moves
 * and their next-step table, the self-similar (Weierstrass) path of FRACTAL (the sound's) and the orbit's rates. No SDK
 * calls beyond vd_* maths; the only state is the next-step table, written once in vibe_on_init.
 */
#ifndef LUME_LATTICE_H
#define LUME_LATTICE_H
#include "vibe_dsp.h"

#define SIDE 64.0f                    /* a triangle's side, px */
#define HH (SIDE * 0.8660254f)        /* its height */

static const int SHAPES[7][2] = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 3, 5 }, { 4, 5 }, { 5, 7 }, { 7, 9 } };

typedef struct { int vi[3], vj[3]; float w[3]; int major, root; } tri;
/* a cell = one triangle = one triad. Major (i, j): vertices (i, j) root, (i+1, j) fifth, (i, j+1) major third.
   Minor (i, j): (i, j+1) root, (i+1, j) minor third, (i+1, j+1) fifth. */
typedef struct { int i, j, major; } cell;

static int ifloor(float x) { int i = (int)x; return i - (x < i); }

/* the pitch class of vertex (i, j): i steps fifths, j steps major thirds; (0, 0) = A */
static int pc_at(int i, int j) { int m = (9 + 7 * i + 4 * j) % 12; return m < 0 ? m + 12 : m; }

/* a vertex in lattice coordinates (px; y grows downwards as on the display, so j up = y down) */
static float vx_of(int i, int j) { return (i + j * 0.5f) * SIDE; }
static float vy_of(int j) { return -j * HH; }

static void cell_verts(cell c, int vi[3], int vj[3]) {
  if (c.major) { vi[0] = c.i; vj[0] = c.j; vi[1] = c.i + 1; vj[1] = c.j; vi[2] = c.i; vj[2] = c.j + 1; }
  else { vi[0] = c.i; vj[0] = c.j + 1; vi[1] = c.i + 1; vj[1] = c.j; vi[2] = c.i + 1; vj[2] = c.j + 1; }
}
static int cell_root(cell c) { return c.major ? pc_at(c.i, c.j) : pc_at(c.i, c.j + 1); }
static int cell_id(cell c) { return cell_root(c) + (c.major ? 0 : 12); }   /* 0..11 major, 12..23 minor (root) */
static void cell_centre(cell c, float *x, float *y) {
  int vi[3], vj[3]; cell_verts(c, vi, vj);
  *x = (vx_of(vi[0], vj[0]) + vx_of(vi[1], vj[1]) + vx_of(vi[2], vj[2])) * (1.0f / 3.0f);
  *y = (vy_of(vj[0]) + vy_of(vj[1]) + vy_of(vj[2])) * (1.0f / 3.0f);
}
static cell cell_at(float x, float y) {   /* the triangle a point lies in */
  float j = -y / HH, i = x / SIDE - j * 0.5f;
  int fi = ifloor(i), fj = ifloor(j);
  cell c = { fi, fj, (i - fi) + (j - fj) < 1 };
  return c;
}

/* a cell in one 32-bit value (for the other flow): i and j as 12-bit offsets, the mode in bit 24 */
static uint32_t cell_pack(cell c) { return (uint32_t)((c.i + 2048) & 4095) | (uint32_t)((c.j + 2048) & 4095) << 12 | (uint32_t)(c.major & 1) << 24; }
static cell cell_unpack(uint32_t v) { cell c = { (int)(v & 4095) - 2048, (int)(v >> 12 & 4095) - 2048, (int)(v >> 24 & 1) }; return c; }

/* the triad of cell c with the barycentric weights of the point (x, y) – the pad light – clamped to the triangle.
   One function for both flows: the pad's voice levels (audio) and the lit corners and Sierpinski (picture) agree. */
static void cell_tri(cell c, float x, float y, tri *t) {
  float jj = -y / HH, a = x / SIDE - jj * 0.5f - c.i, b = jj - c.j, s = 0;
  cell_verts(c, t->vi, t->vj);
  if (c.major) { t->w[0] = 1 - a - b; t->w[1] = a; t->w[2] = b; }
  else { t->w[0] = 1 - a; t->w[1] = 1 - b; t->w[2] = a + b - 1; }
  for (int k = 0; k < 3; k++) { t->w[k] = vd_clamp(t->w[k], 0, 1); s += t->w[k]; }
  for (int k = 0; k < 3; k++) t->w[k] = s > 1e-6f ? t->w[k] / s : 1.0f / 3.0f;
  t->major = c.major; t->root = cell_root(c);
}

/* the neo-Riemannian moves: each keeps two notes and moves one by a semitone or a tone.
   P (parallel) keeps root + fifth, L (leading tone) the third + fifth of a major, R (relative) the root + third of a major */
enum { MV_P, MV_L, MV_R };
static cell cell_move(cell c, int m) {
  cell n = c; n.major = !c.major;
  if (c.major) { if (m == MV_P) n.j--; else if (m == MV_R) n.i--; }
  else { if (m == MV_P) n.j++; else if (m == MV_R) n.i++; }
  return n;
}

/* The next-step table for walks that never undo. Each of P, L and R undoes itself, so the immediate undo X -> Y -> X is
   a move taken twice in a row; a walk that never repeats its last move never sounds it, not even across changes of
   two moves, because the PLR group has no relation of length 4 without a repeated letter (PL has order 3, PR 4, LR 12:
   the shortest way back is the six chords around a shared note). nb_next[l + 1][a][b] = the first move of the
   shortest such walk from triad a to triad b when the last move was l (-1: none), -1 when a == b; nb_dist its length.
   Built once in vibe_on_init by breadth-first search over (triad, last move). */
static int8_t nb_next[4][24][24], nb_dist[4][24][24];

static cell cell_of_id(int id) {   /* a cell of that triad: pc_at(i, 0) runs through all 12 pitch classes */
  int i = 0;
  while (pc_at(i, 0) != id % 12) i++;
  cell c = { i, id < 12 ? 0 : -1, id < 12 };
  return c;
}
static void plr_init(void) {
  for (int l0 = 0; l0 < 4; l0++) for (int a = 0; a < 24; a++) {
    int8_t seen[24][4], first[24][4];
    int queue[96], head = 0, tail = 0;   /* a state = triad * 4 + (last move + 1) */
    for (int b = 0; b < 24; b++) { nb_next[l0][a][b] = -1; nb_dist[l0][a][b] = -1; for (int l = 0; l < 4; l++) seen[b][l] = -1; }
    seen[a][l0] = 0; first[a][l0] = -1; nb_dist[l0][a][a] = 0; queue[tail++] = a * 4 + l0;
    while (head < tail) {
      int u = queue[head] / 4, lu = queue[head] % 4; head++;
      for (int m = 0; m < 3; m++) {
        if (m == lu - 1) continue;   /* never the move just taken */
        int v = cell_id(cell_move(cell_of_id(u), m));
        if (seen[v][m + 1] >= 0) continue;
        seen[v][m + 1] = (int8_t)(seen[u][lu] + 1);
        first[v][m + 1] = first[u][lu] < 0 ? (int8_t)m : first[u][lu];   /* the walk's first move is inherited */
        if (nb_dist[l0][a][v] < 0) { nb_dist[l0][a][v] = seen[v][m + 1]; nb_next[l0][a][v] = first[v][m + 1]; }
        queue[tail++] = v * 4 + m + 1;
      }
    }
  }
}

/* The pad's voicing of a new triad (range A2-C4, MIDI 45-60): each voice takes one of the triad's notes, the
   assignment that moves the voices least (the sum of the squared leaps), never out of the range and never a leap of
   more than PAD_LEAP semitones. A PLR change so moves one voice by a semitone or a tone while the other two hold; only
   where the walk has carried the chord to an edge of the range do the voices fan back in together (the LR cycle climbs
   an octave every 24 changes, so held voices cannot stay put for ever). From PAD_START every reachable voicing and
   every change of one or two moves has such an assignment (checked by walking them all). */
#define PAD_LO 45
#define PAD_HI 60
#define PAD_LEAP 7
static const int PAD_START[3] = { 48, 52, 57 };   /* A minor as C3 E3 A3: mid-range, so the first moves step, not fan */
static void voice_lead(const int old[3], const int pcs[3], int out[3]) {
  static const int8_t PERM[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };
  int best = -1;
  for (int p = 0; p < 6; p++) {
    int cost = 0, nn[3], k;
    for (k = 0; k < 3; k++) {
      int o = old[k], up = o + ((pcs[PERM[p][k]] - o) % 12 + 12) % 12, dn = up - 12;   /* the note at or above, below */
      int ok_up = up <= PAD_HI && up - o <= PAD_LEAP, ok_dn = dn >= PAD_LO && o - dn <= PAD_LEAP;
      if (!ok_up && !ok_dn) break;
      nn[k] = ok_up && (!ok_dn || up - o <= o - dn) ? up : dn;
      cost += (nn[k] - o) * (nn[k] - o);
    }
    if (k < 3 || (best >= 0 && cost >= best)) continue;
    best = cost; out[0] = nn[0]; out[1] = nn[1]; out[2] = nn[2];
  }
  if (best < 0)   /* never reached (see above); kept so that a voicing is always defined: the root position at A2 */
    for (int k = 0; k < 3; k++) out[k] = PAD_LO + (pcs[k] + 3) % 12;
}

/* the cell of triad id whose centre lies nearest to (x, y): the lattice repeats every triad (every 12 fifths, every
   3 major thirds), so a new home is anchored on the copy nearest the chord that sounds */
static cell cell_nearest(int id, float x, float y) {
  cell best = cell_of_id(id), c0 = cell_at(x, y);
  float bd = 1e30f;
  for (int j = c0.j - 4; j <= c0.j + 4; j++)
    for (int i = c0.i - 7; i <= c0.i + 7; i++) {
      cell c = { i, j, id < 12 };
      if (cell_id(c) != id) continue;
      float cx, cy; cell_centre(c, &cx, &cy);
      float d = (cx - x) * (cx - x) + (cy - y) * (cy - y);
      if (d < bd) { bd = d; best = c; }
    }
  return best;
}

/* The picture's snap rule (light_draw): from the chord a it drew last to the chord b now, the part of the move that is
   whole periods of the lattice – the same triads 12 fifths and / or 3 major thirds on, what the harmony's safety net
   does (walker_wrap) – in *di, *dj; 1 when there is one. A change (one or two PLR moves) moves i and j by one at most,
   so a wrap is told apart even when a change falls in the same frame: the change is what is left over. A draw that
   stalls through more than two moves (a host that stops drawing for a while) may read a long walk as a wrap and snap
   the camera: harmless, the picture is periodic and the next frame is right again. */
static int round_div(int x, int d) { return x >= 0 ? (x + d / 2) / d : -((-x + d / 2) / d); }
static int cell_period_shift(cell a, cell b, int *di, int *dj) {
  *di = 12 * round_div(b.i - a.i, 12); *dj = 3 * round_div(b.j - a.j, 3);
  return *di || *dj;
}

/* the vertex of pitch class pc nearest to (x, y) (lattice coordinates) */
static void nearest_pc(int pc, float x, float y, int *bi, int *bj) {
  float jc = -y / HH, ic = x / SIDE - jc * 0.5f, best = 1e9f;
  int i0 = ifloor(ic), j0 = ifloor(jc);
  *bi = i0; *bj = j0;
  for (int j = j0 - 3; j <= j0 + 3; j++)
    for (int i = i0 - 6; i <= i0 + 6; i++) {
      if (pc_at(i, j) != pc) continue;
      float vx = (i + j * 0.5f) * SIDE - x, vy = -j * HH - y, d = vx * vx + vy * vy;
      if (d < best) { best = d; *bi = i; *bj = j; }
    }
}

/* the self-similar path: a sine plus copies at 3x, 9x, 27x the speed, amplitudes 0.36^k * f (27x only above
   f = 0.66, faded in so it never jumps), normalised by 1 + 0.4 f – frills on frills, never a knot */
static float wpath(float ph, float f) {
  float s = vd_sin(ph), a = f, m = 1;
  for (int k = 1; k <= 3; k++) {
    a *= 0.36f; m *= 3;
    float g = k < 3 ? a : a * vd_clamp((f - 0.66f) * 3.0f, 0, 1);
    float q = ph * m + k * 0.19f; q -= ifloor(q);
    s += g * vd_sin(q);
  }
  return s / (1 + 0.4f * f);
}

/* how fast the orbit's two phases turn, in turns a second: 1 / 9 at full energy (0.3 of that when the spring is spent)
   × the SHAPE pair, and a slow precession on y, so the figure never closes. The audio flow turns the phases, the picture
   draws their past */
static void orbit_rate(int shape, float e, float *vx, float *vy) {
  float sp = (0.3f + 0.7f * e) / 9.0f;
  *vx = SHAPES[shape][0] * sp; *vy = SHAPES[shape][1] * sp + 1.0f / 97.0f;
}

#endif
