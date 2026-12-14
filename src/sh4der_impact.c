/* SH4DER-PVR: bullet and rocket impacts, the KallistiOS draw

   sh4der_impact.c
   Wiki page: wiki/effects/impact.md
   Maturity: wiki/features.md
   The effect: a shot kicks up dust and sparks and leaves a hole; a rocket
     flashes, burns, smokes, throws debris, rings the ground and scorches it.
   Use it for: any hit on flat ground that wants a few dozen particles and a
     mark, with no lighting.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
*/

/* The events, the particles, the walk and the sheet are sh4der_impact.h (host tested). This file is the PVR side: three polygon
   headers and the sheet loaded once into the caller's video memory (made in a RAM buffer here), and 4 vertices a
   quad through pvr_prim. Per frame, TA: at most three headers on the translucent list and one on the punch-through list, and
   SH4DER_IMPACT_QUADS_MAX x 4 vertices. A header is sent only before its first
   quad. Both guards of sh4der_guard.h: an uncompiled header draws nothing, a triangle with no screen area is not sent.
   Compiles to nothing off the Dreamcast. */

#ifdef _arch_dreamcast

#include <kos.h>
#include <ksma_fill.h>
#include <ksma_twiddle.h>
#include "sh4der_impact.h"
#include "sh4der_pvrx.h"

static pvr_poly_hdr_t impact_hdr[3] __attribute__((aligned(32)));   /* by blend: ADD, BLEND, PUNCH */
static uint16_t impact_sheet_ram[SH4DER_IMPACT_SHEET * SH4DER_IMPACT_SHEET] __attribute__((aligned(32)));
static uint16_t impact_sheet_twid[SH4DER_IMPACT_SHEET * SH4DER_IMPACT_SHEET]
    __attribute__((aligned(32)));

/* The sheet in the PVR's twiddled order: texel (x, y) goes to the bits of y and x interleaved. */
static void impact_sheet_twiddle(void) {
    unsigned x, y;

    for (y = 0; y < SH4DER_IMPACT_SHEET; y++)
        for (x = 0; x < SH4DER_IMPACT_SHEET; x++)
            impact_sheet_twid[ksma_twiddle_spread(y) | (ksma_twiddle_spread(x) << 1)] =
                impact_sheet_ram[y * SH4DER_IMPACT_SHEET + x];
}

int sh4der_impact_init(void *vram) {
    static const int list[3] = { PVR_LIST_TR_POLY, PVR_LIST_TR_POLY, PVR_LIST_PT_POLY };
    pvr_poly_cxt_t c;
    unsigned k;

    if (!vram) { ksma_zero_bytes(impact_hdr, sizeof(impact_hdr)); return 0; }
    sh4der_impact_sheet(impact_sheet_ram);
    impact_sheet_twiddle();
    if (sh4der_pvrx_txr_upload((pvr_ptr_t)vram, impact_sheet_twid,
                               sizeof(impact_sheet_twid)) != 0) {
        ksma_zero_bytes(impact_hdr, sizeof(impact_hdr));
        return 0;
    }
    for (k = 0; k < 3u; k++) {
        pvr_poly_cxt_txr(&c, list[k], PVR_TXRFMT_ARGB4444, SH4DER_IMPACT_SHEET, SH4DER_IMPACT_SHEET, (pvr_ptr_t)vram, PVR_FILTER_BILINEAR);
        if (k == SH4DER_IMPACT_ADD) { c.blend.src = PVR_BLEND_SRCALPHA; c.blend.dst = PVR_BLEND_ONE; }
        if (k == SH4DER_IMPACT_BLEND) { c.blend.src = PVR_BLEND_SRCALPHA; c.blend.dst = PVR_BLEND_INVSRCALPHA; }
        c.depth.comparison = PVR_DEPTHCMP_GEQUAL;               /* hidden behind the world */
        if (k != SH4DER_IMPACT_PUNCH) c.depth.write = PVR_DEPTHWRITE_DISABLE;   /* a translucent quad never hides anything */
        c.gen.culling = PVR_CULLING_NONE;
        c.txr.env = PVR_TXRENV_MODULATEALPHA;                   /* texture x vertex colour, alpha too */
        c.txr.uv_clamp = PVR_UVCLAMP_UV;
        pvr_poly_compile(&impact_hdr[k], &c);
    }
    return 1;
}

/* One walk (a blend and a form) sent under its header. */
static unsigned impact_send(const sh4der_impact_t *im, const sh4der_spark_view_t *view, const sh4der_spark_screen_t *screen,
                            sh4der_impact_budget_t *budget, uint32_t blend, uint32_t flat) {
    sh4der_impact_iter_t it;
    sh4der_spark_vtx_t q[4];
    unsigned sent = 0;
    int k, hdr_sent = 0;

    if (!sh4der_poly_hdr_ok((const uint32_t *)(const void *)&impact_hdr[blend])) return 0;
    it.blend = blend;
    it.flat = flat;
    it.slot = 0u;
    it.layer = 0u;
    it.i = 0u;
    while (sh4der_impact_next(im, view, budget, &it, q)) {
        float p[4][3];

        for (k = 0; k < 4; k++) { p[k][0] = q[k].x; p[k][1] = q[k].y; p[k][2] = q[k].z; }
        if (!sh4der_tri_area_ok(p[0], p[1], p[2], view->near_z, SH4DER_GUARD_MIN_AREA2)
            || !sh4der_tri_area_ok(p[1], p[2], p[3], view->near_z, SH4DER_GUARD_MIN_AREA2)) continue;   /* both halves or nothing */
        if (!hdr_sent) { pvr_prim(&impact_hdr[blend], sizeof(impact_hdr[blend])); hdr_sent = 1; }
        for (k = 0; k < 4; k++) {
            pvr_vertex_t v;
            const float iz = shz_invf(q[k].z);

            v.flags = k == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.x = shz_fmaf(q[k].x * iz, view->focal_px, screen->cx);
            v.y = shz_fmaf(q[k].y * iz, -screen->focal_y_px, screen->cy);
            v.z = sh4der_spark_depth(screen, iz);
            v.u = q[k].u; v.v = q[k].v;
            v.argb = q[k].argb; v.oargb = 0;
            pvr_prim(&v, sizeof(v));
        }
        sent++;
    }
    return sent;
}

unsigned sh4der_impact_draw_tr(const sh4der_impact_t *im, const sh4der_spark_view_t *view, const sh4der_spark_screen_t *screen,
                               sh4der_impact_budget_t *budget) {
    if (!im || !view || !screen || !budget) return 0;
    return impact_send(im, view, screen, budget, SH4DER_IMPACT_BLEND, 1u)    /* the marks on the ground */
         + impact_send(im, view, screen, budget, SH4DER_IMPACT_BLEND, 0u)    /* dust and smoke over them */
         + impact_send(im, view, screen, budget, SH4DER_IMPACT_ADD, 2u);     /* the light over both */
}

unsigned sh4der_impact_draw_pt(const sh4der_impact_t *im, const sh4der_spark_view_t *view, const sh4der_spark_screen_t *screen,
                               sh4der_impact_budget_t *budget) {
    unsigned sent;

    if (!im || !view || !screen || !budget) return 0;
    sent = impact_send(im, view, screen, budget, SH4DER_IMPACT_PUNCH, 2u);
    budget->punch = 0u;                                                   /* what was held and not drawn goes back */
    return sent;
}

#endif /* _arch_dreamcast */
