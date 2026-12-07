/* SH4DER-PVR: a Dreamcast compile check of inline routines no demo calls
   dc_inline_check.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   A header-only routine is compiled only where something calls it, so one that no Dreamcast program calls can break the
   console compiler unseen. `make dc` compiles this file with kos-cc at -O1, -O2, -O3 and -Os, with and without -ffast-math,
   and links nothing: a compile that fails stops the build. Add a call here for each inline routine that no demo calls on the
   Dreamcast. Wiki: wiki/methods/host-build-shells.md
*/

#include "sh4der_impact.h"
#include "sh4der_shake.h"
#include "sh4der_depthfade.h"
#include <kosmaths/ksma_exp.h>

typedef struct { sh4der_impact_t im; sh4der_shake_params_t shake; sh4der_shake_kick_params_t kick; } dc_inline_check_t;

/* Each through a struct (the parameters read from memory) and through a copy (held in registers). */
void dc_inline_check_impact(const dc_inline_check_t *h, const float eye[3], sh4der_shake_t *out) {
    sh4der_impact_shake(&h->im, &h->shake, eye, out);
}

void dc_inline_check_impact_copy(const dc_inline_check_t *h, const float eye[3], sh4der_shake_t *out) {
    const sh4der_shake_params_t p = h->shake;

    sh4der_impact_shake(&h->im, &p, eye, out);
}

int dc_inline_check_shake(const dc_inline_check_t *h, float strength, float age, float dist, uint32_t seed, sh4der_shake_t *out) {
    return sh4der_shake_at(&h->shake, strength, age, dist, seed, out);
}

int dc_inline_check_kick(const dc_inline_check_t *h, float strength, float side, float age, uint32_t seed, sh4der_shake_t *out) {
    return sh4der_shake_kick_at(&h->kick, strength, side, age, seed, out);
}

/* The exponentials alone, and four in one function (as a sum of falloffs holds them). */
float dc_inline_check_exp(float p) {
    return ksma_expf(p) + ksma_exp2f(p);
}

float dc_inline_check_exp4(const float *p, float k) {
    return ksma_expf(-p[0] * k) + ksma_expf(-p[1] * k) + ksma_expf(-p[2] * k) + ksma_expf(-p[3] * k);
}

/* The depth fade's halo values and one map vertex (the library's .c calls neither). */
int dc_inline_check_depthfade(sh4der_depthfade_halo_t *h, pvr_vertex_t *v, float depth, float sx, float sy, float inv_w) {
    sh4der_depthfade_map_vertex(v, 1, sx, sy, inv_w);
    return sh4der_depthfade_halo_prepare(h, depth) + (int)sh4der_depthfade_alpha(depth, 0.1f, 1);
}
