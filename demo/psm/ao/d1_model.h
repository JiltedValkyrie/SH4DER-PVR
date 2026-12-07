/* SH4DER-PVR: the depth fade spike's names for the library's depthfade maths (include/sh4der_depthfade.h)

   demo/psm/ao/d1_model.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

   d1_spike.c and its host test call these names; each one is the library's call. The maths, its tuning and its
   explanation are in include/sh4der_depthfade.h. */

#ifndef D1_MODEL_H
#define D1_MODEL_H

#include "sh4der_depthfade.h"

#define D1_FADE SH4DER_DEPTHFADE_FADE
#define D1_TURN SH4DER_DEPTHFADE_TURN
#define D1_Q_SHIFT SH4DER_DEPTHFADE_Q_SHIFT

static inline float d1_u(float depth) { return sh4der_depthfade_u(depth); }
static inline unsigned d1_code(float depth) { return sh4der_depthfade_code(depth); }
static inline unsigned d1_q(float depth) { return sh4der_depthfade_q(depth); }
static inline unsigned d1_level(unsigned k1, unsigned k3, unsigned d) { return sh4der_depthfade_level(k1, k3, d); }
static inline unsigned d1_fade(float halo_depth, float behind, int with_far) { return sh4der_depthfade_alpha(halo_depth, behind, with_far); }
static inline float d1_tilt_depth(float x0, float x1, float d0, float d1, float x) { return sh4der_depthfade_span_depth(x0, x1, d0, d1, x); }
static inline int d1_diff(unsigned a, unsigned b) { return sh4der_depthfade_diff(a, b); }

#endif /* D1_MODEL_H */
