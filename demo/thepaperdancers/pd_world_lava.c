/* The Paper Dancers: the lava level

   demo/thepaperdancers/pd_world_lava.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A plain of dark violet crust under a dusk sky. A river of gold lava winds along the formation's way with a red rim
   round it, bubbles swell at its edges, pools churn beside it, and the crust round the lava glows warm. Embers rise
   from the ground through the formation, ash drifts high up, and three volcanoes smoulder on the horizon under a
   pale moon. Colours: crust 2A0F3D, rim FF3B1F, pool FFC23B, glow FFF3A0, sky 3B0A5C. Where each blob of lava is, and
   how the hidden pictures map onto the ground, is pd_world_lava.h.

   THE LAVA (include/sh4der_blobs.h). Every blob is one soft quad, added up by the PVR in a 256 x 256 render target over
   an opaque quad of alpha 0, with the write control register's alpha threshold set for that render only, so the
   target's one alpha bit says "the sum is at or over the threshold": blobs close together join. There are two
   targets: the pool at PDL_POOL_THRESHOLD and the rim at the lower PDL_RIM_THRESHOLD. They take turns, one drawn per
   frame (PDL_TURNS), so each frame waits for one small render, not two; the other target is the one drawn a frame
   before, and lands on the right ground because the screen looks it up with the camera it was drawn with.

   ON SCREEN, per frame:
     opaque          the sky's bands, the stars, the moon, the volcanoes, the haze band under the horizon, then the
                     crust: a grid fixed to the world, its corners nudged and each plate a flat colour, so the ground
                     is a scrolling mosaic of low-polygon plates
     punch-through   the embers and the ash (include/sh4der_motes.h)
     translucent     the rim target, then the pool target, each through the screen grid over the cells with lava in
                     them; the pool's colour is its offset colour plus the target's added-up colours, gold at the edge
                     and pale yellow where blobs pile up; then each blob's glow on the crust, a soft quad blended as a
                     screen (1 - the colour under it, then added), which lights the dark crust and barely touches the
                     lava
   The ground and everything on it sit just in front of the background plane (pd_world_lava.h's PDL_Z_*), so the models,
   the specks, the shadows and the effects are never hidden by them, and the shadows fall on the lava too.

   THE CURVE. The plain is drawn on a small planet (pd_curve.h, radius PDL_CURVE_R): flat out to 20 m from the point
   under the eye, then falling away. Each corner of the crust is pulled back onto the farthest ground the eye can see
   when it lies past it, and lowered by the drop at its place. Each corner of the overlay grid is followed down to the
   bent ground (pd_curve_ray), which gives the flat world point the lava's pictures are looked up at; past the bent
   horizon the corner is all haze. The pictures themselves are made on the flat ground, so a picture drawn a frame
   earlier still fits. A blob's glow is lowered by the drop under the blob. The volcanoes stand on the bent horizon and
   the moon keeps its height over it; the haze band shows between the bent horizon and the flat one.

   VIDEO MEMORY: the two targets (128 KB each), the blob texture (4 KB) and the specks' mask (512 B). Palette bank
   PD_BANK_WORLD holds the blobs' falloff, written once at init. */

#include <kos.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#include "pd.h"
#include "pd_world_lava.h"
#include "pd_curve.h"
#include "sh4der_guard.h"
#include "sh4der_pvrx.h"

#define PDL_TURNS        1                  /* 1: the two targets take turns, one per frame; 0: both every frame */
#define PDL_HALO_NEAR    10.0f              /* metres: a blob's glow fades in from here to PDL_HALO_NEAR + 6 */
#define PDL_HALO_FAR     78.0f              /* no glow past this */
#define PDL_HALO_MAX_PX  240.0f             /* a glow's half size on screen at most: a glow is fill, and the nearest would cover the screen */
#define PDL_MARK_PX      12.0f              /* a grid cell takes the lava overlays when a blob's quad comes this near */
#define PDL_ROW_MAX      40u                /* the longest row a strip is sent from */
#define PDL_CURVE_R      700.0f             /* metres: the planet's radius as it looks (pd_curve_planet) */
#define PDL_CURVE_START  20.0f              /* metres from the point under the eye where the ground starts to fall */
#define PDL_CURVE_SIDE   1.0f               /* a round planet */

enum { PDL_RIM, PDL_POOL };                 /* the two targets */

static struct {
    pvr_ptr_t tex, mask, target[2];
    pdl_map_t map[2];                       /* the camera each target was last drawn with */
    int drawn[2];                           /* 1 when that target holds a finished picture */
    int motes;                              /* 1 when the specks' header compiled */
    unsigned frame;
    float t, gy;
    unsigned nb;
    pdl_blob_t blob[PDL_BLOBS_MAX];
    sh4der_motes_params_t embers, ash;
} lv;

static pvr_poly_hdr_t hdr_add, hdr_clear, hdr_show[2], hdr_halo, hdr_sky, hdr_crust;
static uint8_t  blob_idx[SH4DER_BLOBS_TEX * SH4DER_BLOBS_TEX] __attribute__((aligned(32)));
static uint16_t mask_px[SH4DER_MOTES_MASK_SIDE * SH4DER_MOTES_MASK_SIDE] __attribute__((aligned(32)));
static pdl_strip6_t strip[PDL_BLOBS_MAX];
static sh4der_sqsend_rec_t crust[PDL_GROUND_ROWS][PDL_GROUND_COLS];
static sh4der_sqsend_rec_t over[2][PDL_GRID_ROWS + 1u][PDL_GRID_COLS + 1u];
static sh4der_sqsend_rec_t quad[2][16];     /* a small shape's two rows */
static sh4der_motes_draw_t specks[SH4DER_MOTES_DRAW_MAX] __attribute__((aligned(32)));

/* ---- sending: strips between two rows of records, through the store queues ---- */

typedef struct { uint32_t sq; } pdl_send_t;

static void send_begin(pdl_send_t *s, const pvr_poly_hdr_t *hdr) {
    pvr_prim((void *)hdr, sizeof *hdr);
    s->sq = sh4der_sqsend_begin();
}

static void send_end(pdl_send_t *s) {
    sh4der_sqsend_end(s->sq);
}

/* One strip that zigzags between row0 and row1 (cols records each). Triangles with no screen area are dropped
   (sh4der_strip_rows_keep); when all are kept the strip goes out in one call, otherwise each run that is left goes out
   as its own strip through pvr_prim. The rows' flags are set for the call and put back, so a row can be shared by the
   strips above and below it. */
static __attribute__((noinline)) void send_rows(pdl_send_t *s, sh4der_sqsend_rec_t *row0, sh4der_sqsend_rec_t *row1, unsigned cols) {
    uint8_t keep[2u * PDL_ROW_MAX];
    unsigned ntri, kept, t = 0u, first, len, i;

    if (cols < 2u || cols > PDL_ROW_MAX) return;
    ntri = 2u * (cols - 1u);
    kept = sh4der_strip_rows_keep(&row0[0].x, &row1[0].x, 8u, cols, SH4DER_GUARD_MIN_AREA2_PX, keep);
    if (!kept) return;
    if (kept == ntri) {
        row1[cols - 1u].flags = SH4DER_SQSEND_CMD_EOL;
        s->sq = sh4der_sqsend_ground(s->sq, row0, row1, cols);
        row1[cols - 1u].flags = SH4DER_SQSEND_CMD_VTX;
        return;
    }
    sh4der_sqsend_end(s->sq);
    while ((len = sh4der_strip_run(keep, ntri, &t, &first)) > 0u)
        for (i = first; i < first + len + 2u; i++) {
            const sh4der_sqsend_rec_t *r = (i & 1u) ? &row1[i >> 1] : &row0[i >> 1];
            pvr_vertex_t v;

            v.flags = i == first + len + 1u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v.x = r->x; v.y = r->y; v.z = r->z; v.u = r->u; v.v = r->v;
            v.argb = r->argb; v.oargb = r->oargb;
            pvr_prim(&v, sizeof v);
        }
    s->sq = sh4der_sqsend_begin();
}

static inline void rec_set(sh4der_sqsend_rec_t *r, float x, float y, float z, uint32_t rgb) {
    r->flags = SH4DER_SQSEND_CMD_VTX;
    r->x = x; r->y = y; r->z = z;
    r->u = r->v = 0.0f;
    r->argb = 0xff000000u | rgb;
    r->oargb = 0u;
}

/* a four-cornered shape on screen, top edge (x0 .. x1 at y0), bottom edge (x2 .. x3 at y1), a colour at each edge */
static __attribute__((noinline)) void send_trap(pdl_send_t *s, float x0, float x1, float y0, float x2, float x3, float y1, float z, uint32_t top, uint32_t bottom) {
    rec_set(&quad[0][0], x0, y0, z, top);
    rec_set(&quad[0][1], x1, y0, z, top);
    rec_set(&quad[1][0], x2, y1, z, bottom);
    rec_set(&quad[1][1], x3, y1, z, bottom);
    send_rows(s, quad[0], quad[1], 2u);
}

/* send_trap with its seven numbers in an array, in the same order */
static __attribute__((noinline)) void send_trapv(pdl_send_t *s, const float g[7], uint32_t top, uint32_t bottom) {
    rec_set(&quad[0][0], g[0], g[2], g[6], top);
    rec_set(&quad[0][1], g[1], g[2], g[6], top);
    rec_set(&quad[1][0], g[3], g[5], g[6], bottom);
    rec_set(&quad[1][1], g[4], g[5], g[6], bottom);
    send_rows(s, quad[0], quad[1], 2u);
}

/* a round disc on screen, as a strip of slices from its top to its bottom */
static __attribute__((noinline)) void send_disc(pdl_send_t *s, float cx, float cy, float r, unsigned n, float z, uint32_t rgb) {
    unsigned k;

    if (n > 16u) n = 16u;
    for (k = 0; k < n; k++) {
        float sn, cs;

        sh4der_sincos_(3.14159265f * ((float)k + 0.5f) * sh4der_recip_pos_((float)n), &sn, &cs);
        rec_set(&quad[0][k], cx - r * sn, cy - r * cs, z, rgb);
        rec_set(&quad[1][k], cx + r * sn, cy - r * cs, z, rgb);
    }
    send_rows(s, quad[0], quad[1], n);
}

/* a direction's place on screen (as far away as the sky); 0 when it is not ahead of the camera */
static int dir_screen(const pd_cam_t *c, const float d[3], float *sx, float *sy) {
    const float df = sh4der_dot3_(d, c->view.f);
    float inv;

    if (df < 0.2f) return 0;
    inv = sh4der_recip_pos_(df);
    *sx = 320.0f + c->focal * sh4der_dot3_(d, c->view.r) * inv;
    *sy = 240.0f - c->focal * sh4der_dot3_(d, c->view.u) * inv;
    return 1;
}

/* the unit direction at a bearing (radians from straight ahead, toward +x) and an elevation */
static void dir_at(float az, float el, float d[3]) {
    float sa, ca, se, ce;

    sh4der_sincos_(az, &sa, &ca);
    sh4der_sincos_(el, &se, &ce);
    d[0] = sa * ce; d[1] = se; d[2] = -ca * ce;
}

/* ---- the targets ---- */

/* one target: its alpha cleared to 0, every blob added, the threshold set for its render only. The register also
   sets the pack mode, so it changes only while no render runs, and goes back before the next render. */
static void target_pass(unsigned k, const pd_cam_t *cam) {
    static const unsigned threshold[2] = { PDL_RIM_THRESHOLD, PDL_POOL_THRESHOLD };
    pdl_send_t s;
    unsigned i, n = 0u;
    uint32_t saved;

    pdl_map_make(&lv.map[k], cam);
    for (i = 0; i < lv.nb; i++)
        if (pdl_blob_strip(&lv.map[k], &lv.blob[i], lv.gy, &strip[n])) n++;
    if (sh4der_pvrx_scene_begin_rtt(lv.target[k], PDL_TW, PDL_TW, PDL_TW) < 0) { lv.drawn[k] = 0; return; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    (void)sh4der_pvrx_clear(&hdr_clear, 0.0f, 0.0f, (float)PDL_TW, (float)PDL_TW, 0u);   /* colour 0 and alpha 0 */
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (n) {
        send_begin(&s, &hdr_add);
        for (i = 0; i < n; i++) send_rows(&s, strip[i].l, strip[i].r, 3u);
        send_end(&s);
    }
    pvr_list_finish();
    (void)sh4der_pvrx_wait_render_done_poll(SH4DER_PVRX_WAIT_US);   /* no render runs while the register changes */
    saved = sh4der_blobs_threshold_begin(threshold[k]);
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    sh4der_blobs_threshold_end(saved);
    lv.drawn[k] = 1;
}

/* ---- the level's calls ---- */

static void lava_fini(void) {
    unsigned k;

    for (k = 0; k < 2u; k++) { if (lv.target[k]) pvr_mem_free(lv.target[k]); lv.target[k] = NULL; lv.drawn[k] = 0; }
    if (lv.tex) pvr_mem_free(lv.tex);
    if (lv.mask) pvr_mem_free(lv.mask);
    lv.tex = lv.mask = NULL;
    lv.motes = 0;
}

static int lava_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned k;

    pd_curve_planet(PDL_CURVE_R, PDL_CURVE_START, PDL_CURVE_SIDE);
    memset(&lv, 0, sizeof lv);
    lv.tex = pvr_mem_malloc(SH4DER_BLOBS_TEX * SH4DER_BLOBS_TEX);
    lv.mask = pvr_mem_malloc(SH4DER_MOTES_MASK_SIDE * SH4DER_MOTES_MASK_SIDE * 2u);
    for (k = 0; k < 2u; k++) lv.target[k] = pvr_mem_malloc(PDL_TW * PDL_TW * 2u);
    if (!lv.tex || !lv.mask || !lv.target[0] || !lv.target[1]) { lava_fini(); return 0; }

    sh4der_blobs_texels(blob_idx, SH4DER_BLOBS_TEX);
    pvr_txr_load_ex(blob_idx, lv.tex, SH4DER_BLOBS_TEX, SH4DER_BLOBS_TEX, PVR_TXRLOAD_8BPP);   /* twiddled as it loads */
    sh4der_motes_mask_make(mask_px);
    pvr_txr_load_ex(mask_px, lv.mask, SH4DER_MOTES_MASK_SIDE, SH4DER_MOTES_MASK_SIDE, PVR_TXRLOAD_16BPP);
    sh4der_blobs_palette(PD_BANK_WORLD, PDL_CURVE);

    sh4der_blobs_hdr_add(&hdr_add, lv.tex, SH4DER_BLOBS_TEX, PD_BANK_WORLD);
    sh4der_pvrx_clear_hdr(&hdr_clear, PVR_LIST_OP_POLY);
    for (k = 0; k < 2u; k++) sh4der_blobs_hdr_show(&hdr_show[k], lv.target[k], PDL_TW, PDL_TW, PVR_FILTER_BILINEAR, 1);

    /* the glow: the blob texture's falloff in the vertex colour, blended as a screen */
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(PD_BANK_WORLD) | PVR_TXRFMT_TWIDDLED,
                     SH4DER_BLOBS_TEX, SH4DER_BLOBS_TEX, lv.tex, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.blend.src = PVR_BLEND_INVDESTCOLOR;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_halo, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky, the moon, the volcanoes: smooth */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_sky, &cxt);
    cxt.gen.shading = false;                /* the crust: each plate one flat colour */
    pvr_poly_compile(&hdr_crust, &cxt);

    lv.motes = sh4der_motes_init_masked(lv.mask, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_TWIDDLED);
    pdl_embers_params(&lv.embers);
    pdl_ash_params(&lv.ash);
    lv.gy = pd_world_lava.ground_y;

    if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_add) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_clear) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_show[0]) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_show[1]) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_halo) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_sky) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_crust)) { lava_fini(); return 0; }
    return 1;
}

static void lava_step(float t, float dt, const pd_scroll_t *s) {
    (void)dt;
    lv.t = t;
    lv.gy = s->ground_y;
}

/* the blobs at this frame's time, then the targets: both on the first frame, then one per frame in turn */
static void lava_pre_pass(const pd_cam_t *cam) {
    unsigned k;

    lv.nb = pdl_field(lv.t, cam->eye[2], cam->eye[2] + 12.0f, cam->eye[2] - PDL_RIVER_FAR, lv.blob, PDL_BLOBS_MAX);
    for (k = 0; k < 2u; k++)
        if (!lv.drawn[k] || !PDL_TURNS || (lv.frame & 1u) == k) target_pass(k, cam);
    lv.frame++;
}

/* ---- the opaque list ---- */

/* the sky's bands from the horizon up, and the haze band from the horizon down (the ground's far edge, and anything
   the crust's grid leaves uncovered) */
static __attribute__((noinline)) void sky_bands(pdl_send_t *s, const pd_cam_t *c) {
    static const float off[5] = { 0.0f, 18.0f, 56.0f, 150.0f, 900.0f };   /* pixels above the horizon */
    const uint32_t band[5] = { PDL_C_HAZE, pdl_mix(PDL_C_HAZE, PDL_C_SKY, 0.55f), PDL_C_SKY, PDL_C_ZENITH, PDL_C_ZENITH };
    const float hl = pdl_horizon_y(c, -8.0f), hr = pdl_horizon_y(c, 648.0f);
    unsigned k;

    for (k = 0; k + 1u < 5u; k++) {
        rec_set(&quad[0][0], -8.0f, hl - off[k + 1u], PDL_Z_SKY, band[k + 1u]);
        rec_set(&quad[0][1], 648.0f, hr - off[k + 1u], PDL_Z_SKY, band[k + 1u]);
        rec_set(&quad[1][0], -8.0f, hl - off[k], PDL_Z_SKY, band[k]);
        rec_set(&quad[1][1], 648.0f, hr - off[k], PDL_Z_SKY, band[k]);
        send_rows(s, quad[0], quad[1], 2u);
    }
    send_trap(s, -8.0f, 648.0f, shz_fminf(hl, hr) - 1.0f, -8.0f, 648.0f, 488.0f, PDL_Z_BACK, PDL_C_HAZE, PDL_C_HAZE);
}

/* stars in the dark part of the sky, twinkling */
static __attribute__((noinline)) void sky_stars(pdl_send_t *s, const pd_cam_t *c) {
    float d[3], x, y, x2;
    unsigned k;

    for (k = 0; k < 28u; k++) {             /* stars in the dark part of the sky, twinkling */
        float tw, tc;

        dir_at(1.3f * (pdl_rand((int)k, 0, 70u) - 0.5f), 0.04f + 0.30f * pdl_rand((int)k, 1, 71u), d);
        if (!dir_screen(c, d, &x, &y) || y > pdl_horizon_y(c, x) - 22.0f) continue;
        sh4der_sincos_(lv.t * (1.5f + 2.0f * pdl_rand((int)k, 2, 72u)) + 6.2831853f * pdl_rand((int)k, 3, 73u), &tw, &tc);
        x2 = pdl_rand((int)k, 4, 74u) < 0.3f ? 1.5f : 1.0f;
        send_trap(s, x - x2, x + x2, y - x2, x - x2, x + x2, y + x2, PDL_Z_STAR, pdl_mix(PDL_C_SKY, PDL_C_GLOW, 0.5f + 0.35f * tw),
                  pdl_mix(PDL_C_SKY, PDL_C_GLOW, 0.5f + 0.35f * tw));
    }
}

/* the moon, rising: a halo, the disc and two darker seas, its lower part behind the haze band under the horizon */
static __attribute__((noinline)) void sky_moon(pdl_send_t *s, const pd_cam_t *c) {
    float d[3], x, y;

    dir_at(-0.22f, 0.045f, d);
    if (dir_screen(c, d, &x, &y)) {
        const float r = 0.055f * c->focal;

        y += pd_curve_arc_y(x) - pdl_horizon_y(c, x);   /* the same height over the bent horizon */

        send_disc(s, x, y, 1.65f * r, 14u, PDL_Z_MOON, pdl_mix(PDL_C_SKY, PDL_C_GLOW, 0.14f));
        send_disc(s, x, y, r, 14u, PDL_Z_MOON + 0.000002f, pdl_mix(PDL_C_SKY, PDL_C_GLOW, 0.84f));
        send_disc(s, x - 0.32f * r, y - 0.18f * r, 0.34f * r, 8u, PDL_Z_MOON + 0.000004f, pdl_mix(PDL_C_SKY, PDL_C_GLOW, 0.66f));
        send_disc(s, x + 0.35f * r, y + 0.30f * r, 0.22f * r, 6u, PDL_Z_MOON + 0.000004f, pdl_mix(PDL_C_SKY, PDL_C_GLOW, 0.70f));
    }
}

/* the volcanoes on the horizon: a dark cone, a crater that pulses, lava down two flanks */
static __attribute__((noinline)) void sky_peaks(pdl_send_t *s, const pd_cam_t *c) {
    static const struct { float az, half, high; } peak[3] = {
        { -0.42f, 0.15f, 0.050f }, { 0.06f, 0.24f, 0.072f }, { 0.40f, 0.12f, 0.042f },
    };
    const uint32_t streak = pdl_mix(PDL_C_RIM, PDL_C_PEAK, 0.7f);
    float d[3], x, y, x2, y2;
    unsigned k;

    for (k = 0; k < 3u; k++) {
        const float half = peak[k].half * c->focal, high = peak[k].high * c->focal;
        float g[4][7], pulse, pc, base;
        uint32_t crater;
        unsigned i;

        dir_at(peak[k].az, 0.0f, d);
        if (!dir_screen(c, d, &x, &y)) continue;
        base = pd_curve_arc_y(x) + 2.0f;   /* on the bent horizon */
        y2 = base - high;
        x2 = 0.16f * half;
        sh4der_sincos_(lv.t * (1.1f + 0.4f * (float)k) + (float)k, &pulse, &pc);
        crater = pdl_mix(PDL_C_RIM, PDL_C_POOL, 0.5f + 0.5f * pulse);
        /* each row: the top edge's two ends and height, the bottom edge's two ends and height, the depth key */
        g[0][0] = x - x2;         g[0][1] = x + x2;         g[0][2] = y2;
        g[0][3] = x - half;       g[0][4] = x + half;       g[0][5] = base;               g[0][6] = PDL_Z_PEAK;
        g[1][0] = x - 0.8f * x2;  g[1][1] = x + 0.8f * x2;  g[1][2] = y2 - 0.12f * high;
        g[1][3] = x - x2;         g[1][4] = x + x2;         g[1][5] = y2 + 0.5f;          g[1][6] = PDL_Z_PEAK + 0.000003f;
        g[2][0] = x - 0.55f * x2; g[2][1] = x - 0.25f * x2; g[2][2] = y2;
        g[2][3] = x - 0.45f * half - 1.0f; g[2][4] = x - 0.45f * half; g[2][5] = y2 + 0.55f * high; g[2][6] = PDL_Z_PEAK + 0.000002f;
        g[3][0] = x + 0.2f * x2;  g[3][1] = x + 0.5f * x2;  g[3][2] = y2;
        g[3][3] = x + 0.3f * half; g[3][4] = x + 0.3f * half + 1.0f; g[3][5] = y2 + 0.4f * high; g[3][6] = PDL_Z_PEAK + 0.000002f;
        for (i = 0; i < 4u; i++)
            send_trapv(s, g[i], i == 0u ? PDL_C_PEAK : i == 1u ? crater : PDL_C_RIM, i == 0u ? PDL_C_PEAK : i == 1u ? PDL_C_RIM : streak);
    }
}

/* the crust: rows of the world's grid from just ahead of the eye out to PDL_GROUND_FAR or the farthest ground the eye
   can see, each corner nudged and coloured by its plate, pulled back onto that farthest ground when it lies past it,
   lowered by the curve's drop, and faded into the haze with distance. Row k is computed as wide as row k + 1 needs, so
   the strip between them has every corner in both. */
static __attribute__((noinline)) void crust_draw(pdl_send_t *s, const pd_cam_t *c) {
    const float ez = c->eye[2], far = shz_fminf(PDL_GROUND_FAR, pd_curve.reach);
    const int iz0 = (int)sh4der_floor_((ez - PDL_GROUND_NEAR) * (1.0f / PDL_CELL_Z));
    int lo[PDL_GROUND_ROWS], ok[PDL_GROUND_ROWS];
    unsigned ncol[PDL_GROUND_ROWS], nrow = 0u, k, j;

    for (k = 0; k < PDL_GROUND_ROWS; k++) {
        const int iz = iz0 - (int)k;
        const float z = (float)iz * PDL_CELL_Z, ahead = ez - z;
        const float half = 0.68f * (ahead + PDL_CELL_Z) + 8.0f, rx = pdl_river_x(z);
        int hi;

        if (ahead > far + PDL_CELL_Z) break;
        lo[k] = (int)sh4der_floor_((c->eye[0] - half) * (1.0f / PDL_CELL_X));
        hi = (int)sh4der_floor_((c->eye[0] + half) * (1.0f / PDL_CELL_X)) + 1;
        if (hi - lo[k] + 1 > (int)PDL_GROUND_COLS) hi = lo[k] + (int)PDL_GROUND_COLS - 1;
        ncol[k] = (unsigned)(hi - lo[k] + 1);
        ok[k] = 1;
        for (j = 0; j < ncol[k]; j++) {
            float p[3], scr[3], depth;
            const uint32_t tone = pdl_crust_corner(lo[k] + (int)j, iz, lv.gy, rx, p);

            pd_curve_hold(&p[0], &p[2]);
            p[1] -= pd_curve_drop(p[0], p[2]);
            depth = sh4der_chase_cam_point(&c->view, p, scr);
            if (depth < c->near) ok[k] = 0;
            rec_set(&crust[k][j], scr[0], scr[1], PDL_Z_GROUND,
                    pdl_mix(tone, PDL_C_HAZE, pdl_haze(sh4der_sqrt_(sh4der_len2_(p[0] - c->eye[0], p[2] - ez)))));
        }
        nrow++;
    }
    for (k = 0; k + 1u < nrow; k++) {
        const int off = lo[k] - lo[k + 1u];
        unsigned n = ncol[k];

        if (!ok[k] || !ok[k + 1u] || off < 0) continue;
        if ((unsigned)off + n > ncol[k + 1u]) n = ncol[k + 1u] - (unsigned)off;
        send_rows(s, crust[k], &crust[k + 1u][off], n);
    }
}

static void lava_draw_op(const pd_cam_t *cam) {
    pdl_send_t s;

    send_begin(&s, &hdr_sky);
    if (pdl_horizon_y(cam, 320.0f) > -1000.0f) {   /* none when the camera looks straight down */
        sky_bands(&s, cam);
        sky_stars(&s, cam);
        sky_moon(&s, cam);
        sky_peaks(&s, cam);
    }
    send_end(&s);
    send_begin(&s, &hdr_crust);
    crust_draw(&s, cam);
    send_end(&s);
}

/* ---- the punch-through list: embers and ash ---- */

static void lava_draw_pt(const pd_cam_t *cam) {
    sh4der_motes_emitter_t em[PDL_MOTE_EMITTERS];
    sh4der_spark_view_t view;
    const sh4der_spark_screen_t screen = sh4der_spark_screen_make(320.0f, 240.0f, cam->focal);
    unsigned ne, n;

    if (!lv.motes) return;
    pdl_motes_view(cam, &view);
    ne = pdl_mote_cells(cam, lv.gy, em, PDL_MOTE_EMITTERS);
    n = sh4der_motes_collect(&lv.embers, em, ne, lv.t, &view, &screen, specks);
    (void)sh4der_motes_draw_masked(specks, n, 1, &view, &screen);
    n = sh4der_motes_collect(&lv.ash, em, ne, lv.t, &view, &screen, specks);
    (void)sh4der_motes_draw_masked(specks, n, 1, &view, &screen);
}

/* ---- the translucent list: the lava, then its glow ---- */

static void lava_draw_tr(const pd_cam_t *cam) {
    static pdl_ellipse_t e[PDL_BLOBS_MAX];
    static int seen[PDL_BLOBS_MAX];
    const float top = pdl_horizon_top(cam);
    float gy[PDL_GRID_ROWS + 1u];
    uint16_t mark[PDL_GRID_ROWS];
    pdl_send_t s;
    unsigned i, k, j, o;

    if (top >= 478.0f) return;
    pdl_grid_rows(top, gy);
    memset(mark, 0, sizeof mark);

    /* which grid cells a blob's quad reaches: only those take the lava overlays */
    for (i = 0; i < lv.nb; i++) {
        float x0, x1, y0, y1;
        int j0, j1;

        seen[i] = pdl_blob_screen(&cam->view, &lv.blob[i], lv.gy - pd_curve_drop(lv.blob[i].x, lv.blob[i].z), &e[i]);
        if (!seen[i]) continue;
        x0 = e[i].x - e[i].rx - PDL_MARK_PX; x1 = e[i].x + e[i].rx + PDL_MARK_PX;
        y0 = e[i].y - e[i].up - PDL_MARK_PX; y1 = e[i].y + e[i].down + PDL_MARK_PX;
        if (x1 < 0.0f || x0 > 640.0f || y1 < top || y0 > 480.0f) continue;
        j0 = x0 < 0.0f ? 0 : (int)(x0 * (1.0f / 64.0f));
        j1 = x1 >= 640.0f ? (int)PDL_GRID_COLS - 1 : (int)(x1 * (1.0f / 64.0f));
        for (k = 0; k < PDL_GRID_ROWS; k++)
            if (gy[k + 1u] >= y0 && gy[k] <= y1) mark[k] |= (uint16_t)(((2u << j1) - 1u) & ~((1u << j0) - 1u));
    }

    /* the grid's corners: each followed down to the bent ground, and the flat point under it looked up in both
       targets; past the bent horizon, all haze */
    for (k = 0; k <= PDL_GRID_ROWS; k++)
        for (j = 0; j <= PDL_GRID_COLS; j++) {
            const float sx = 64.0f * (float)j;
            float p[3] = { 0.0f, 0.0f, 0.0f }, u, v, h = 1.0f;

            if (pd_curve_ray(cam, sx, gy[k], p)) {
                h = pdl_haze(sh4der_sqrt_(sh4der_len2_(p[0] - cam->eye[0], p[2] - cam->eye[2])));
                p[1] = lv.gy;                   /* the pictures hold the flat ground */
            }

            for (o = 0; o < 2u; o++) {
                sh4der_sqsend_rec_t *r = &over[o][k][j];

                if (h >= 1.0f || !pdl_map_uv(&lv.map[o], p, &u, &v)) u = v = 0.0f;
                r->flags = SH4DER_SQSEND_CMD_VTX;
                r->x = sx; r->y = gy[k];
                r->z = o == PDL_RIM ? PDL_Z_RIM : PDL_Z_POOL;
                r->u = u; r->v = v;
                if (o == PDL_RIM) {         /* a flat red where the bit is 1 */
                    r->argb = 0xff000000u;
                    r->oargb = 0xff000000u | pdl_mix(PDL_C_RIM, PDL_C_HAZE, h);
                } else {                    /* gold, plus the target's added colours: pale where blobs pile up */
                    r->argb = 0xff000000u | pdl_scale(PDL_POOL_GAIN * 0x010101u, 1.0f - h);
                    r->oargb = 0xff000000u | pdl_mix(PDL_C_POOL_BASE, PDL_C_HAZE, h);
                }
            }
        }
    for (o = 0; o < 2u; o++) {
        if (!lv.drawn[o]) continue;
        send_begin(&s, &hdr_show[o]);
        for (k = 0; k < PDL_GRID_ROWS; k++)
            for (j = 0; j < PDL_GRID_COLS; ) {
                unsigned j1;

                if (!(mark[k] & (1u << j))) { j++; continue; }
                for (j1 = j; j1 + 1u < PDL_GRID_COLS && (mark[k] & (1u << (j1 + 1u))); j1++) {}
                send_rows(&s, &over[o][k][j], &over[o][k + 1u][j], j1 - j + 2u);
                j = j1 + 1u;
            }
        send_end(&s);
    }

    /* the glow on the crust round the lava */
    send_begin(&s, &hdr_halo);
    for (i = 0, k = 0; i < lv.nb && k < PDL_BLOBS_MAX; i++) {
        const pdl_ellipse_t *q = &e[i];
        float kk;

        if (!seen[i] || !lv.blob[i].halo || q->depth > PDL_HALO_FAR) continue;
        kk = lv.blob[i].k * pdl_smooth((q->depth - PDL_HALO_NEAR) * (1.0f / 6.0f)) * (1.0f - pdl_haze(q->depth));
        if (kk < 0.02f) continue;
        pdl_strip6(&strip[k], q->x, q->y, shz_fminf(PDL_HALO_SCALE * q->rx, PDL_HALO_MAX_PX), shz_fminf(PDL_HALO_SCALE * q->up, PDL_HALO_MAX_PX),
                   shz_fminf(PDL_HALO_SCALE * q->down, PDL_HALO_MAX_PX), PDL_Z_HALO, 0xff000000u | pdl_scale(PDL_C_HALO, kk), 0u);
        if (strip[k].l[0].x > 640.0f || strip[k].r[0].x < 0.0f || strip[k].l[2].y < 0.0f || strip[k].l[0].y > 480.0f) continue;
        send_rows(&s, strip[k].l, strip[k].r, 3u);
        k++;
    }
    send_end(&s);
}

const pd_world_t pd_world_lava = {
    "LAVA",
    { PDL_C_CRUST, PDL_C_RIM, PDL_C_POOL, PDL_C_SKY, PDL_C_GLOW, 0x2bf0d0u },
    PDL_C_SKY,                              /* what the PVR clears the screen to */
    PDL_C_HAZE,                             /* the horizon's haze: far things fade to it */
    0.0f,
    lava_init, lava_fini, lava_step, lava_pre_pass, lava_draw_op, lava_draw_pt, lava_draw_tr,
};
