/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 5 (LAVA POOL) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A pool of lava on the floor of a volcano's crater at dusk. The lava is 12 soft blobs that drift, swell and shrink,
 * joining where they meet and parting again. The PVR does the joining (include/sh4der_blobs.h):
 *
 *   1. Each blob is one quad with a soft round palette texture, added into a 256 x 256 render target (blend one and
 *      one) over an opaque quad that clears its alpha to 0: where blobs overlap, their alphas and colours add, held
 *      at 255.
 *   2. The target is written as ARGB1555 with the write control register's alpha threshold set: its one alpha bit is
 *      1 where the sum is at or over the threshold. Two blobs close together cross it in the gap between them: they join.
 *   3. The same blobs go into a second target at a lower threshold: the same shapes, a little larger, a crust. The two
 *      targets take turns, one per frame, so each frame waits for one target's render, not two.
 *   4. The screen: the sky and the crater, then the crust's target and the lava's on the pool's square, in the
 *      translucent list blended by their alpha bit. The lava's target is top right at half its size.
 *
 * Every 2 seconds a sixteenth of the lava's target is read back and measured against the expected result worked out
 * on the SH-4 (the dials line). The check: the target read back against the expected result in three cases.
 *
 * Keys: A the crust; X the palette's curve; Y the targets filtered or point sampled on screen; left and right the
 * threshold; up and down the blobs' strength.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_lava.h"
#include "sh4der_pvrx.h"

#define S5_READ_EVERY 120u                  /* frames between read-backs outside the check, with the breakdowns on */
#define S5_LIVE_STEP  16u                   /* pixels between samples of the live measure */
#define S5_STRENGTH   180u                  /* the blobs' strength to start with */

enum { S5_RIM_OFF = 1, S5_POINT = 2 };      /* a cue's flags */

static pvr_ptr_t tex, target[2];            /* the crust's target, the lava's */
static pvr_poly_hdr_t hdr_add, hdr_clear, hdr_op, hdr_show[2][2];   /* [target][filtered] */
static uint16_t rb[PHL_TW * PHL_TW] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t pool_scr[8] __attribute__((aligned(32)));
static const ph_poly_t pool_poly[2] = { { 0u, 4u, 0u }, { 4u, 4u, 1u } };
static float sample;

static struct {
    phl_dial_t d;
    unsigned loaded;                        /* the curve in the palette (SH4DER_BLOBS_CURVES: none yet) */
    unsigned frames, live_wrong, live_n, live_unsure;
    int crust_ok;                           /* the crust's target holds this run's blobs */
    unsigned dma_fail, rtt_fail;
} s5;

/* PLAY ALL's script: a the threshold, b the strength, c the curve, d the flags */
static const ph_cue_t cue[] = {
    { 128, 180, SH4DER_BLOBS_SMOOTH, 0,          { "Dark crust plates float on a lava lake.", "Each plate is a soft blob; the chip adds them up." } },
    { 128, 180, SH4DER_BLOBS_SMOOTH, 0,          { "The chip keeps one yes-or-no bit per pixel:", "is the sum of the blobs over 128?" } },
    { 64,  180, SH4DER_BLOBS_SMOOTH, 0,          { "Threshold 64: the plates swell and run together", "into one crust." } },
    { 200, 180, SH4DER_BLOBS_SMOOTH, 0,          { "Threshold 200: only the thickest crust shows,", "and the plates pull apart." } },
    { 224, 255, SH4DER_BLOBS_SMOOTH, 0,          { "Full strength: the sums reach 255, and close", "plates fuse into one flat top." } },
    { 128, 180, SH4DER_BLOBS_SHARP,  0,          { "A sharper curve: plates join only when they touch.", "" } },
    { 128, 180, SH4DER_BLOBS_LINEAR, 0,          { "A softer curve: plates reach out and", "join from further away." } },
    { 128, 200, SH4DER_BLOBS_STEPS,  0,          { "A stepped palette: the edges jump from one", "ring to the next." } },
    { 128, 180, SH4DER_BLOBS_SMOOTH, S5_RIM_OFF, { "Glow off. The glowing edge is the same plates,", "cut at a lower level (96)." } },
    { 128, 180, SH4DER_BLOBS_SMOOTH, S5_POINT,   { "Smoothing off: you can see the steps of", "the chip's 256 x 256 picture." } },
    { 128, 180, SH4DER_BLOBS_SMOOTH, 0,          { "Back to the lava lake, with its glowing edges.", "Next: a check of the picture." } },
};

static void s5_fini(void) {
    unsigned i;

    for (i = 0; i < 2u; i++) { if (target[i]) pvr_mem_free(target[i]); target[i] = NULL; }
    if (tex) pvr_mem_free(tex);
    tex = NULL;
}

static int s5_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned i, f;

    tex = target[0] = target[1] = NULL;
    if (!phl_init()) return 0;
    tex = pvr_mem_malloc(SH4DER_BLOBS_TEX * SH4DER_BLOBS_TEX);
    target[0] = pvr_mem_malloc(PHL_TW * PHL_TW * 2u);
    target[1] = pvr_mem_malloc(PHL_TW * PHL_TW * 2u);
    if (!tex || !target[0] || !target[1]) { s5_fini(); return 0; }
    pvr_txr_load_ex(phl_idx, tex, SH4DER_BLOBS_TEX, SH4DER_BLOBS_TEX, PVR_TXRLOAD_8BPP);   /* twiddled as it loads */
    sample = (PVR_GET(PVR_HALF_OFFSET) & 1u) ? 0.5f : 0.0f;
    sh4der_blobs_hdr_add(&hdr_add, tex, SH4DER_BLOBS_TEX, SH4DER_BLOBS_BANK);
    sh4der_pvrx_clear_hdr(&hdr_clear, PVR_LIST_OP_POLY);
    for (i = 0; i < 2u; i++)
        for (f = 0; f < 2u; f++)
            sh4der_blobs_hdr_show(&hdr_show[i][f], target[i], PHL_TW, PHL_TW, f ? PVR_FILTER_BILINEAR : PVR_FILTER_NONE, i == 0u);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky, the rock and the boulders */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);
    return sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_add) &&
           sh4der_poly_hdr_ok((const uint32_t *)&hdr_clear);
}

/* the palette's curve, only while the chip draws nothing (a palette changed under a render changes that render) */
static void load_curve(void) {
    if (s5.loaded == s5.d.curve) return;
    ph_wait_idle();
    sh4der_blobs_palette(SH4DER_BLOBS_BANK, s5.d.curve);
    s5.loaded = s5.d.curve;
}

static void s5_enter(int mode) {
    (void)mode;
    s5.d.threshold = SH4DER_BLOBS_THRESHOLD; s5.d.strength = S5_STRENGTH; s5.d.curve = SH4DER_BLOBS_SMOOTH;
    s5.d.rim = 1; s5.d.point = 0;
    s5.loaded = SH4DER_BLOBS_CURVES;
    s5.frames = s5.live_wrong = s5.live_n = s5.live_unsure = 0u;
    s5.crust_ok = 0;
    vid_set_dithering(false);               /* the read-back must hold the target's bits, not a dither of them */
    pvr_set_bg_color(0.0f, 0.0f, 0.0f);     /* the targets' background colour; their alpha comes from the clear quad */
    load_curve();
}

static void s5_leave(void) {
    vid_set_dithering(true);
}

static void s5_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    (void)before;
    s5.d.threshold = now->a;
    s5.d.strength = now->b;
    s5.d.curve = now->c;
    s5.d.rim = !(now->d & S5_RIM_OFF);
    s5.d.point = (now->d & S5_POINT) != 0;
}

static void s5_key(unsigned hit) {
    if (hit & CONT_A) s5.d.rim = !s5.d.rim;
    if (hit & CONT_X) s5.d.curve = (s5.d.curve + 1u) % SH4DER_BLOBS_CURVES;
    if (hit & CONT_Y) s5.d.point = !s5.d.point;
    if ((hit & CONT_DPAD_RIGHT) && s5.d.threshold < 240u) s5.d.threshold += 16u;
    if ((hit & CONT_DPAD_LEFT) && s5.d.threshold > 16u) s5.d.threshold -= 16u;
    if (hit & CONT_DPAD_UP) s5.d.strength = s5.d.strength > 239u ? 255u : s5.d.strength + 16u;
    if ((hit & CONT_DPAD_DOWN) && s5.d.strength > 64u) s5.d.strength -= 16u;
}

static void s5_hud(char *route, char *line, char *dials) {
    static const char *const cname[SH4DER_BLOBS_CURVES] = { "SMOOTH", "LINEAR", "SHARP", "STEPS" };

    snprintf(route, PH_LINE + 1u, "5 LAVA POOL  THRESHOLD %u  STRENGTH %u  %s", s5.d.threshold % 1000u, s5.d.strength % 1000u,
             cname[s5.d.curve % SH4DER_BLOBS_CURVES]);
    if (s5.d.point)                              snprintf(line, PH_LINE + 1u, "point sampled: the target's pixels show as steps");
    else if (!s5.d.rim)                          snprintf(line, PH_LINE + 1u, "crust off: only the lava's target is drawn");
    else if (s5.d.curve == SH4DER_BLOBS_STEPS)   snprintf(line, PH_LINE + 1u, "palette in six steps: the edges jump ring to ring");
    else if (s5.d.curve == SH4DER_BLOBS_SHARP)   snprintf(line, PH_LINE + 1u, "sharp falloff: blobs join only when close");
    else if (s5.d.curve == SH4DER_BLOBS_LINEAR)  snprintf(line, PH_LINE + 1u, "soft falloff: blobs join from further away");
    else if (s5.d.strength >= 240u)              snprintf(line, PH_LINE + 1u, "the sums held at 255: piled blobs flatten");
    else                                         snprintf(line, PH_LINE + 1u, "alpha bit = sum at or over %u; crust at %u", s5.d.threshold, phl_rim_threshold(s5.d.threshold));
    snprintf(dials, PH_LINE + 1u, "read back: %u of %u samples off, %u too close to call", s5.live_wrong, s5.live_n, s5.live_unsure);
}

/* one target: its alpha cleared to 0, the blobs added up, the threshold set for its render only. The two waits are
   both needed: the register also sets the pack mode, so it changes only while no render runs, and goes back before
   the screen's render */
static int target_pass(pvr_ptr_t t, unsigned threshold) {
    uint32_t saved;

    if (ph_scene_begin_rtt(t, PHL_TW, PHL_TW, PHL_TW) < 0) { s5.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    (void)sh4der_pvrx_clear(&hdr_clear, 0.0f, 0.0f, (float)PHL_TW, (float)PHL_TW, 0u);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    ph_send(&hdr_add, phl_bpoly, PHL_N, phl_brec, 0u);
    pvr_list_finish();
    ph_wait_render_done();                  /* no render runs while the register changes */
    saved = sh4der_blobs_threshold_begin(threshold);
    ph_scene_finish();
    ph_wait_idle();
    sh4der_blobs_threshold_end(saved);
    return 1;
}

static void thumb_draw(void) {
    const float x1 = 636.0f, x0 = x1 - 128.0f, y0 = 56.0f, y1 = y0 + 128.0f;
    pvr_vertex_t v[4];
    unsigned i, l;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x1 + 4.0f, y1 + 4.0f, 8.0f, 0xc0101018u);
    for (l = s5.d.rim ? 0u : 1u; l < 2u; l++) {
        pvr_prim(&hdr_show[l][0], sizeof hdr_show[l][0]);
        for (i = 0; i < 4u; i++) {
            v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v[i].x = (i & 1u) ? x1 : x0;
            v[i].y = (i & 2u) ? y1 : y0;
            v[i].z = 9.0f + (float)l;
            v[i].u = (i & 1u) ? 1.0f : 0.0f;
            v[i].v = (i & 2u) ? 1.0f : 0.0f;
            v[i].argb = l ? 0xffffffffu : 0xff000000u;
            v[i].oargb = l ? 0u : 0xff000000u | PHL_C_CRACK;
        }
        pvr_prim(v, sizeof v);
    }
}

/* the lava's target to RAM; 0 when it did not come */
static int read_target(void) {
    uint64_t a = timer_us_gettime64();

    if (sh4der_pvrx_vram_download(rb, target[1], sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s5.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    return 1;
}

/* the read-back's alpha bits against the expected ones every `step` pixels: wrong, too close to call, measured */
static void measure(unsigned step, unsigned *wrong, unsigned *unsure_n, unsigned *n) {
    unsigned x, y;

    *wrong = *unsure_n = *n = 0u;
    for (y = step / 2u; y < PHL_TW; y += step)
        for (x = step / 2u; x < PHL_TW; x += step) {
            int unsure;
            const int want = phl_model_bit(s5.d.threshold, x, y, sample, &unsure, NULL);

            if (unsure) { (*unsure_n)++; continue; }
            (*n)++;
            if ((int)(rb[y * PHL_TW + x] >> 15) != want) (*wrong)++;
        }
}

/* the crust's target on even frames and the lava's on odd ones, with the crust on; both in the check, on a crust's
   first frame and with the crust off the lava's every frame. The world is built and projected first, while the last
   frame's render still runs */
static void s5_frame(float t, float dt, int mode) {
    const int both = mode == PH_MODE_CHECK || (s5.d.rim && !s5.crust_ok);
    const int crust = s5.d.rim && (both || (s5.frames & 1u) == 0u), lava = !s5.d.rim || both || (s5.frames & 1u);
    int drawn = 1;

    (void)dt;
    load_curve();
    phl_build(t, &s5.d);
    shz_xmtrx_load_4x4(&phl_f.mtx);
    ksma_pvr_project(phl_v.scr, phl_v.src, phl_nv_world);
    ksma_pvr_project(pool_scr, &phl_pool[0][0], 8u);
    phl_after_project();
    if (crust) s5.crust_ok = drawn = target_pass(target[0], phl_rim_threshold(s5.d.threshold));
    if (!s5.d.rim) s5.crust_ok = 0;
    if (lava) drawn = target_pass(target[1], s5.d.threshold) && drawn;
    if (drawn && lava && mode != PH_MODE_CHECK && ph_tech && s5.frames % S5_READ_EVERY == 1u && read_target())
        measure(S5_LIVE_STEP, &s5.live_wrong, &s5.live_unsure, &s5.live_n);
    s5.frames++;

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_op, phl_poly, phl_npoly, phl_v.scr, PHL_P_SKY);
    ph_send(&hdr_op, phl_poly, phl_npoly, phl_v.scr, PHL_P_ROCK);
    ph_send(&hdr_op, phl_poly, phl_npoly, phl_v.scr, PHL_P_FLOOR);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (s5.d.rim) ph_send(&hdr_show[0][!s5.d.point], pool_poly, 2u, pool_scr, 0u);
    ph_send(&hdr_show[1][!s5.d.point], pool_poly, 2u, pool_scr, 1u);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) thumb_draw();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

typedef struct {
    float t; unsigned threshold, strength, curve; const char *what;
    unsigned n, unsure, wrong;
} ck_case_t;

static ck_case_t ck[3] = {
    { 3.0f,  128u, 180u, SH4DER_BLOBS_SMOOTH, "lava at 128, smooth", 0, 0, 0 },
    { 3.0f,  96u,  180u, SH4DER_BLOBS_SMOOTH, "crust at 96, smooth", 0, 0, 0 },
    { 27.0f, 128u, 230u, SH4DER_BLOBS_STEPS,  "lava at 128, steps",  0, 0, 0 },
};
static unsigned ck_dma_fail, ck_rtt_fail;

static void s5_check(void) {
    const phl_dial_t keep = s5.d;
    unsigned c, f;

    s5.dma_fail = s5.rtt_fail = 0u;
    for (c = 0; c < 3u; c++) {
        ck_case_t *q = &ck[c];

        s5.d.threshold = q->threshold; s5.d.strength = q->strength; s5.d.curve = q->curve; s5.d.rim = 1; s5.d.point = 0;
        for (f = 0; f < 2u; f++) {
            ph_frame_wait();
            s5_frame(q->t, 0.0f, PH_MODE_CHECK);
        }
        ph_wait_idle();
        q->n = q->unsure = q->wrong = 0u;
        if (read_target()) measure(2u, &q->wrong, &q->unsure, &q->n);
        ph_ui.check_pass[c] = q->n > 0u && q->wrong == 0u && s5.dma_fail == 0u && s5.rtt_fail == 0u;
    }
    ck_dma_fail = s5.dma_fail;
    ck_rtt_fail = s5.rtt_fail;
    ph_ui.check_n = 3u;
    ph_ui.check_done = 1u;
    s5.d = keep;
}

static void s5_report(void) {
    unsigned c;

    ph_say("LAVA POOL: the blobs' target against the expected result");
    ph_say("Each case: the blobs added into the 256 x 256 target with");
    ph_say("its alpha threshold set, read back by DMA, every other");
    ph_say("pixel's alpha bit against the result worked out on the");
    ph_say("SH-4 (each blob's texture filtered in floats, times its");
    ph_say("strength, summed and held at 255). A pixel whose sum is");
    ph_say("within 2 levels, plus one per blob, of the threshold is");
    ph_say("too close to call and left out.");
    ph_say("Wrong: the bit differs. Pixel sample at +%.1f.", (double)sample);
    ph_say(" ");
    for (c = 0; c < 3u; c++) {
        const ck_case_t *q = &ck[c];

        ph_say("%-20s measured %u  close %u  wrong %u  %s", q->what, q->n, q->unsure, q->wrong, q->wrong || !q->n ? "FAIL" : "PASS");
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_lava = {
    "5 LAVA POOL", "metaballs from an add and an alpha threshold",
    "A crust  X curve  Y filter  <> threshold  ^v strength",
    cue, sizeof cue / sizeof cue[0],
    s5_init, s5_fini, s5_enter, s5_leave, s5_cue_to, s5_key, s5_hud, s5_frame, s5_check, s5_report,
};
