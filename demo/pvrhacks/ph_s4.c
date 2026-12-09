/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 4 (ICE FLOES) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A floor of ice floes drifts toward the camera, the floes jostling, with icebergs on the horizon. The floes are drawn
 * by the PVR every frame from 32 drifting points (include/sh4der_cells.h):
 *
 *   1. One flat cone a point goes into a 256 x 256 render target: 1/w highest at the point, lower toward the rim, one
 *      colour. With the depth compare GREATER and the write on, each pixel keeps the nearest point's cone and colour.
 *      Points near an edge are drawn again across it, so the picture tiles.
 *   2. Table fog is on in the cones' header. The fog table is read with each pixel's 1/w, which is its distance to the
 *      nearest point: far from every point, between the floes, the pixel turns the water's blue.
 *   3. The screen: the sky and the bergs, then the floor, a grid of quads textured with the picture four times across,
 *      scrolling toward the camera and fading into the haze. The picture itself is top right, at half its size.
 *
 * Every 2 seconds a sixteenth of the picture is read back and measured against the expected result worked out on the
 * SH-4 (the dials line). The check: the picture read back against the expected result in three cases.
 *
 * Keys: A the seams; X the cones' sides; Y the cells' style (even, uneven slopes, stop-motion); left and right the fog
 * table (soft, thin, bands); up and down the depth range squeezed or not.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_cells.h"
#include "sh4der_pvrx.h"

#define S4_READ_EVERY 120u                  /* frames between read-backs outside the check, with the breakdowns on */
#define S4_LIVE_STEP  16u                   /* pixels between samples of the live measure */
#define S4_CODES_OK   2u                    /* the fog's blend may round differently: this many 6-bit codes allowed */
#define S4_MARGIN_PX  1.5f                  /* pixels this near a border belong to the chip's fill rule */

static const unsigned s4_sides[] = { 16u, 6u, 4u, 32u, 3u };

static pvr_ptr_t target;
static pvr_poly_hdr_t hdr_cone[2], hdr_op, hdr_floor, hdr_thumb;
static uint16_t rb[PHV_TW * PHV_TW] __attribute__((aligned(32)));
static float tbl[SH4DER_CELLS_TABLE];
static float sample;

static struct {
    phv_dial_t d;
    unsigned side_at, table, loaded;        /* loaded: the table in the chip (PHV_TABLE_N + 1: none yet) */
    int seams;
    unsigned frames, live_wrong, live_n, live_worst;
    unsigned dma_fail, rtt_fail;
} s4;

/* PLAY ALL's script: a the sides, b the style, c the table (PHV_TABLE_N: seams off), d squeezed */
static const ph_cue_t cue[] = {
    { 16, PHV_STYLE_EVEN,   PHV_TABLE_N,     0, { "Ice floes drift toward you. Each floe is a cone.", "The chip keeps the nearest cone at each pixel." } },
    { 16, PHV_STYLE_EVEN,   PHV_TABLE_N,     0, { "The chip draws the floes from 32 points, every frame.", "There are no seams between them yet." } },
    { 16, PHV_STYLE_EVEN,   PHV_TABLE_SOFT,  0, { "Seams on: the fog table darkens each pixel by", "its distance from the nearest point." } },
    { 4,  PHV_STYLE_EVEN,   PHV_TABLE_SOFT,  0, { "Four sides per cone: the floes turn into", "squares and diamonds." } },
    { 6,  PHV_STYLE_EVEN,   PHV_TABLE_SOFT,  0, { "Six sides per cone: the floes turn into", "a honeycomb." } },
    { 16, PHV_STYLE_UNEVEN, PHV_TABLE_SOFT,  0, { "Each cone gets its own slope: some floes", "grow at the cost of their neighbours." } },
    { 16, PHV_STYLE_STEP,   PHV_TABLE_SOFT,  0, { "The points move only every eighth frame:", "the floes jump, like stop-motion." } },
    { 16, PHV_STYLE_EVEN,   PHV_TABLE_BANDS, 0, { "The fog table in bands: rings of equal", "distance round each point." } },
    { 16, PHV_STYLE_EVEN,   PHV_TABLE_N,     1, { "Depth squeezed into a thin slice: the chip runs", "out of depth steps, so the borders jag." } },
    { 16, PHV_STYLE_EVEN,   PHV_TABLE_N,     0, { "Back to round cones with no seams.", "Next: a check of the picture." } },
};

static void s4_fini(void) {
    if (target) pvr_mem_free(target);
    target = NULL;
}

static int s4_init(void) {
    pvr_poly_cxt_t cxt;

    target = NULL;
    if (!phv_init()) return 0;
    target = pvr_mem_malloc(PHV_TW * PHV_TW * 2u);
    if (!target) return 0;
    sample = (PVR_GET(PVR_HALF_OFFSET) & 1u) ? 0.5f : 0.0f;
    sh4der_cells_hdr(&hdr_cone[0], 0);
    sh4der_cells_hdr(&hdr_cone[1], 1);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky and the bergs */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PHV_TW, PHV_TW, target, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.specular = PVR_SPECULAR_ENABLE;     /* the haze rides in the offset colour */
    cxt.txr.env = PVR_TXRENV_MODULATE;
    pvr_poly_compile(&hdr_floor, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PHV_TW, PHV_TW, target, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_thumb, &cxt);
    return sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_cone[1]);
}

static void seam_colour(uint32_t rgb) {
    phv_fog_rgb = rgb;
    pvr_fog_table_color(1.0f, (float)((rgb >> 16) & 255u) / 255.0f, (float)((rgb >> 8) & 255u) / 255.0f, (float)(rgb & 255u) / 255.0f);
}

/* the fog table into the chip, only while it draws nothing (a table changed under a render changes that render) */
static void load_table(void) {
    if (s4.loaded == s4.table) return;
    ph_wait_idle();
    phv_table(s4.table, tbl);
    pvr_fog_far_depth(SH4DER_CELLS_FAR);
    pvr_fog_table_custom(tbl);
    s4.loaded = s4.table;
}

static void s4_enter(int mode) {
    (void)mode;
    s4.d.sides = SH4DER_CELLS_SIDES; s4.d.style = PHV_STYLE_EVEN; s4.d.squeeze = 0; s4.d.ids = 0;
    s4.side_at = 0u;
    s4.table = PHV_TABLE_SOFT;
    s4.loaded = PHV_TABLE_N + 1u;
    s4.seams = 0;                           /* the floes touch: no seam lines until A turns them on */
    s4.frames = s4.live_wrong = s4.live_n = s4.live_worst = 0u;
    vid_set_dithering(false);               /* the read-back must hold the cones' bytes, not a dither of them */
    pvr_set_bg_color((float)((PHV_C_SEAM >> 16) & 255u) / 255.0f, (float)((PHV_C_SEAM >> 8) & 255u) / 255.0f, (float)(PHV_C_SEAM & 255u) / 255.0f);
    ph_wait_idle();
    seam_colour(PHV_C_SEAM);
    load_table();
}

static void s4_leave(void) {
    vid_set_dithering(true);
    pvr_set_bg_color(0.0f, 0.0f, 0.0f);
}

static void s4_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    unsigned i;

    (void)before;
    s4.d.sides = now->a;
    for (i = 0; i < sizeof s4_sides / sizeof s4_sides[0]; i++) if (s4_sides[i] == now->a) s4.side_at = i;
    s4.d.style = now->b;
    s4.seams = now->c < PHV_TABLE_N;
    if (s4.seams) s4.table = now->c;
    s4.d.squeeze = now->d;
}

static void s4_key(unsigned hit) {
    if (hit & CONT_A) s4.seams = !s4.seams;
    if (hit & CONT_X) { s4.side_at = (s4.side_at + 1u) % (sizeof s4_sides / sizeof s4_sides[0]); s4.d.sides = s4_sides[s4.side_at]; }
    if (hit & CONT_Y) s4.d.style = (s4.d.style + 1u) % PHV_STYLE_N;
    if (hit & CONT_DPAD_RIGHT) s4.table = (s4.table + 1u) % PHV_TABLE_N;
    if (hit & CONT_DPAD_LEFT) s4.table = (s4.table + PHV_TABLE_N - 1u) % PHV_TABLE_N;
    if (hit & CONT_DPAD_UP) s4.d.squeeze = 1;
    if (hit & CONT_DPAD_DOWN) s4.d.squeeze = 0;
}

static void s4_hud(char *route, char *line, char *dials) {
    static const char *const tname[PHV_TABLE_N] = { "SOFT SEAMS", "THIN SEAMS", "BANDS" };
    static const char *const sname[PHV_STYLE_N] = { "EVEN", "UNEVEN", "STOP-MOTION" };
    const int fog = s4.seams && !s4.d.squeeze;

    snprintf(route, PH_LINE + 1u, "4 ICE FLOES  %u SIDES  %s  %s", s4.d.sides % 100u, sname[s4.d.style % PHV_STYLE_N],
             fog ? tname[s4.table % PHV_TABLE_N] : "NO SEAMS");
    if (s4.d.squeeze)                         snprintf(line, PH_LINE + 1u, "depth 1 .. 0.9999: too few depth steps, the borders jag");
    else if (s4.d.style == PHV_STYLE_UNEVEN)  snprintf(line, PH_LINE + 1u, "each cone its own slope: steep ones lose ground");
    else if (s4.d.style == PHV_STYLE_STEP)    snprintf(line, PH_LINE + 1u, "points moved every %u frames: stop-motion", PHV_STEP_FR);
    else if (!fog)                            snprintf(line, PH_LINE + 1u, "nearest point only: the depth test keeps the highest cone");
    else if (s4.table == PHV_TABLE_BANDS)     snprintf(line, PH_LINE + 1u, "the fog table read as a distance: contour rings");
    else                                      snprintf(line, PH_LINE + 1u, "fog table on 1/w: far from every point turns to water");
    snprintf(dials, PH_LINE + 1u, "read back: %u of %u samples off, worst %u codes", s4.live_wrong, s4.live_n, s4.live_worst);
}

/* the PVR's pass: every cone into the target */
static int target_pass(int fog) {
    if (ph_scene_begin_rtt(target, PHV_TW, PHV_TW, PHV_TW) < 0) { s4.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_cone[fog], phv_cpoly, phv_ncpoly, phv_cone, 0u);
    pvr_list_finish();
    ph_scene_finish();
    return 1;
}

static void thumb_draw(void) {
    const float x1 = 636.0f, x0 = x1 - 128.0f, y0 = 56.0f, y1 = y0 + 128.0f;
    pvr_vertex_t v[4];
    unsigned i;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x1 + 4.0f, y1 + 4.0f, 8.0f, 0xc0102040u);
    pvr_prim(&hdr_thumb, sizeof hdr_thumb);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x1 : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = 9.0f;
        v[i].u = (i & 1u) ? 1.0f : 0.0f;
        v[i].v = (i & 2u) ? 1.0f : 0.0f;
        v[i].argb = 0xffffffffu;
        v[i].oargb = 0;
    }
    pvr_prim(v, sizeof v);
}

/* the target to RAM; 0 when it did not come */
static int read_target(void) {
    uint64_t a = timer_us_gettime64();

    if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s4.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    return 1;
}

/* the read-back against the model every `step` pixels, away from the borders: samples off by more than S4_CODES_OK in
   green, the worst difference, the samples measured */
static void measure(unsigned step, int fog, unsigned *wrong, unsigned *worst, unsigned *n) {
    unsigned x, y;

    *wrong = *worst = *n = 0u;
    for (y = step / 2u; y < PHV_TW; y += step)
        for (x = step / 2u; x < PHV_TW; x += step) {
            int border, none;
            const uint16_t m = phv_model_pixel(&s4.d, tbl, fog, x, y, sample, S4_MARGIN_PX, &border, &none);
            const unsigned a = (rb[y * PHV_TW + x] >> 5) & 63u, b = (m >> 5) & 63u, ra = rb[y * PHV_TW + x] >> 11, rm = m >> 11;
            const unsigned dg = a > b ? a - b : b - a, dr = ra > rm ? ra - rm : rm - ra;
            const unsigned d = dg > 2u * dr ? dg : 2u * dr;   /* red counted in green's 6-bit steps */

            if (border || none) continue;
            (*n)++;
            if (d > *worst) *worst = d;
            if (d > S4_CODES_OK) (*wrong)++;
        }
}

static void s4_frame(float t, float dt, int mode) {
    const int fog = s4.seams && !s4.d.squeeze;
    int drawn;

    (void)dt;
    if (fog) load_table();
    phv_build(t, &s4.d);
    drawn = target_pass(fog);
    ph_wait_idle();                         /* the floor reads the target */
    if (drawn && mode != PH_MODE_CHECK && ph_tech && s4.frames % S4_READ_EVERY == 0u && read_target())
        measure(S4_LIVE_STEP, fog, &s4.live_wrong, &s4.live_worst, &s4.live_n);
    s4.frames++;
    shz_xmtrx_load_4x4(&phv_f.mtx);
    ksma_pvr_project(phv_v.scr, phv_v.src, phv_nv_world);
    phv_after_project();

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_op, phv_poly, phv_npoly, phv_v.scr, PHV_P_SKY);
    ph_send(&hdr_op, phv_poly, phv_npoly, phv_v.scr, PHV_P_BERG);
    ph_send(&hdr_floor, phv_poly, phv_npoly, phv_v.scr, PHV_P_FLOOR);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) thumb_draw();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

typedef struct {
    float t; unsigned sides, style; int ids, fog; const char *what;
    unsigned n, wrong, worst;
} ck_case_t;

static ck_case_t ck[3] = {
    { 3.0f,  16u, PHV_STYLE_EVEN,   1, 0, "which point, 16 sides", 0, 0, 0 },
    { 9.0f,  16u, PHV_STYLE_EVEN,   2, 1, "seam fog, white cells", 0, 0, 0 },
    { 21.0f, 6u,  PHV_STYLE_UNEVEN, 1, 0, "which point, 6 uneven", 0, 0, 0 },
};
static unsigned ck_dma_fail, ck_rtt_fail;

static void s4_check(void) {
    const phv_dial_t keep = s4.d;
    const int seams = s4.seams;
    unsigned c, f;

    s4.dma_fail = s4.rtt_fail = 0u;
    for (c = 0; c < 3u; c++) {
        ck_case_t *q = &ck[c];

        s4.d.sides = q->sides; s4.d.style = q->style; s4.d.squeeze = 0; s4.d.ids = q->ids;
        s4.seams = q->fog;
        s4.table = PHV_TABLE_SOFT;
        if (q->fog) { ph_wait_idle(); seam_colour(0x000000u); }
        for (f = 0; f < 2u; f++) {
            ph_frame_wait();
            s4_frame(q->t, 0.0f, PH_MODE_CHECK);
        }
        q->n = q->wrong = q->worst = 0u;
        if (read_target()) measure(2u, q->fog, &q->wrong, &q->worst, &q->n);
        if (q->fog) { ph_wait_idle(); seam_colour(PHV_C_SEAM); }
        ph_ui.check_pass[c] = q->n > 0u && q->wrong == 0u && s4.dma_fail == 0u && s4.rtt_fail == 0u;
    }
    ck_dma_fail = s4.dma_fail;
    ck_rtt_fail = s4.rtt_fail;
    ph_ui.check_n = 3u;
    ph_ui.check_done = 1u;
    s4.d = keep;
    s4.seams = seams;
}

static void s4_report(void) {
    unsigned c;

    ph_say("ICE FLOES: the cones' picture against the expected result");
    ph_say("Each case: the cones drawn into the 256 x 256 target, read");
    ph_say("back by DMA, every other pixel against the result worked out");
    ph_say("on the SH-4 (the nearest point under the cone's polygon");
    ph_say("distance, the wrap included; the fog table read as the chip");
    ph_say("reads it). Pixels within %.1f of a border are left out.", (double)S4_MARGIN_PX);
    ph_say("Wrong: more than %u green codes (of 63) off. Pixel sample at", S4_CODES_OK);
    ph_say("+%.1f.", (double)sample);
    ph_say(" ");
    for (c = 0; c < 3u; c++) {
        const ck_case_t *q = &ck[c];

        ph_say("%-22s measured %u  wrong %u  worst %u  %s", q->what, q->n, q->wrong, q->worst, q->wrong || !q->n ? "FAIL" : "PASS");
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_floes = {
    "4 ICE FLOES", "cells from the depth test and the fog table",
    "A seams  X sides  Y style  <> fog table  ^v squeeze depth",
    cue, sizeof cue / sizeof cue[0],
    s4_init, s4_fini, s4_enter, s4_leave, s4_cue_to, s4_key, s4_hud, s4_frame, s4_check, s4_report,
};
