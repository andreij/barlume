/*
 * lume_math.h – exact decay factors. The SDK's vd_exp2 is off just below every integer (its polynomial gives p(1) =
 * 1.99983, so 2^-ε = 0.999915 instead of ≈ 1). A decay applied per
 * sample or per block, vd_exp2(-dt / T) or vd_coef(T, sr), then runs several times too fast, and by how much depends on
 * the sample rate and the block size. Every decay, smoothing and envelope factor in BARLUME comes from here instead.
 */
#ifndef LUME_MATH_H
#define LUME_MATH_H
#include "vibe_dsp.h"

/* 2^x, relative error < 3e-7 everywhere: x = n + f with n the nearest integer (|f| ≤ 0.5), e^(f ln 2) by its Taylor
   series to the 6th power (|f ln 2| ≤ 0.35, so the first term left out is < 1.3e-7), 2^n straight into the exponent */
static float lm_exp2(float x) {
  if (!(x > -126.0f)) return 0.0f;             /* very small: 0 (inputs are checked with lm_isfinite where they enter) */
  if (x > 126.0f) x = 126.0f;
  int n = (int)(x + (x < 0 ? -0.5f : 0.5f));
  float y = (x - (float)n) * 0.69314718f;
  float p = 1 + y * (1 + y * (0.5f + y * (0.16666667f + y * (0.041666667f + y * (0.0083333333f + y * 0.0013888889f)))));
  union { float f; uint32_t i; } b; b.i = (uint32_t)(n + 127) << 23;
  return p * b.f;
}

/* Is x a finite number? The build uses -ffast-math, which lets the compiler assume no NaN or infinity exists: `x == x`
   and isnan() / __builtin_isfinite compile to a constant. A bit test of the float's bits survives; the volatile union is
   defensive – it keeps any later optimiser from reasoning about the value. Exponent all ones = NaN or ±infinity. Every
   float that comes from outside (events, the host's transport) passes here first. */
static int lm_isfinite(float x) {
  volatile union { float f; uint32_t i; } b;
  b.f = x;
  return (b.i & 0x7F800000u) != 0x7F800000u;
}
static int lm_isfinite_d(double x) {   /* the same for the host's beat positions (doubles) */
  volatile union { double f; uint64_t i; } b;
  b.f = x;
  return (b.i & 0x7FF0000000000000ull) != 0x7FF0000000000000ull;
}

/* the per-sample factor that leaves 1/e after `seconds` (what vd_coef promises) */
static float lm_coef(float seconds, float sr) { return seconds <= 0 ? 0 : lm_exp2(-1.4426950f / (seconds * sr)); }

#endif
