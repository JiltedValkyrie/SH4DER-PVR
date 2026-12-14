/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 3 (TOY BLOCKS) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * Sixty-four toy blocks ride a conveyor toward the camera under a high sun, hopping and turning as they go. The SH-4
 * works out none of their faces' light. Every frame:
 *
 *   1. For each block, the sun is turned into the block's own frame and packed into one word (include/sh4der_bumplit.h).
 *   2. One quad a block goes into a 64 x 64 render target through the PVR's bump unit, over five texels that hold the
 *      directions of the block's five upper faces. The unit lights each texel: each pixel is one face's light. A second
 *      quad, one pixel, lights the bottom with a flat word (a bump texel cannot point down).
 *   3. The screen: the sky, the sand and the belt, then each face that looks toward the eye, textured from its own pixel
 *      of the target with the block's paint as its colour. The shadows and the target itself (top right, six times its
 *      size) are translucent.
 *
 * Every 30 frames the target is read back by DMA and measured against the expected result worked out on the SH-4 and
 * against the true light (the dials line). The check: the read-back against the expected result (phb_model_target) in
 * three cases.
 *
 * Keys: A where the faces' light comes from (the target, the target filtered, the SH-4's true light); X each block lit
 * from its own direction; Y the sun's angle to each block kept to a few steps (the sun itself never moves); left and right the strength; up and down the lift.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_blocks.h"
#include "sh4der_pvrx.h"

#define S3_READ_EVERY 30u                   /* frames between read-backs outside the check, with the breakdowns on */
#define S3_THUMB      6.0f                  /* the target's picture, this many times its size */

enum { S3_FACE_PVR, S3_FACE_SMOOTH, S3_FACE_TRUE, S3_FACE_N };

static pvr_ptr_t bump, target;
static pvr_poly_hdr_t hdr_bump, hdr_op, hdr_face[2], hdr_blob, hdr_thumb;
static uint16_t rb[PHB_RT * PHB_RT] __attribute__((aligned(32)));
static uint16_t rb_model[PHB_RT * PHB_RT];

static struct {
    phb_dial_t d;
    unsigned face, frames, worst_model, worst_true, reads;
    unsigned dma_fail, rtt_fail;
} s3;

/* PLAY ALL's script: a spin, b angle steps, c the faces' source (S3_FACE_*), d the strength in tenths */
static const ph_cue_t cue[] = {
    { 0, 0, S3_FACE_PVR,    5,  { "Sixty-four blocks ride the belt. The main", "processor (SH-4) works out none of their light." } },
    { 0, 0, S3_FACE_PVR,    5,  { "Each block is one flat square. The chip lights its", "five faces from a small picture of the light." } },
    { 0, 0, S3_FACE_PVR,    5,  { "Each face reads its brightness from that picture,", "which the chip draws once a frame." } },
    { 0, 0, S3_FACE_TRUE,   5,  { "The same light, worked out on the main processor to compare.", "The faces should look the same." } },
    { 0, 0, S3_FACE_PVR,    10, { "Full strength: a face turned away from the sun", "goes black." } },
    { 1, 0, S3_FACE_PVR,    5,  { "Each block is lit from its own direction, so", "the light no longer agrees with the sun." } },
    { 0, 4, S3_FACE_PVR,    5,  { "The sun stays put, but its angle on each block", "is rounded to four steps, so the tops jump." } },
    { 0, 0, S3_FACE_SMOOTH, 5,  { "The picture is smoothed: each face blends into", "the light of the next face." } },
    { 0, 0, S3_FACE_PVR,    5,  { "Back to the first look: half-lit shadows.", "Next: a check of the picture." } },
};

/* 1 / PHB_TW, computed at load: the bump quads' reciprocal of the texture side. */
static float phb_inv_tw;
/* 1 / PHB_RT, computed at load: the thumbnail divides by the render target side each frame. */
static float phb_inv_rt;

static void s3_fini(void) {
    if (bump) pvr_mem_free(bump);
    if (target) pvr_mem_free(target);
    bump = target = NULL;
}

static int s3_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned f;

    bump = target = NULL;
    if (!phb_init()) return 0;
    bump = pvr_mem_malloc(sizeof phb_bump);
    target = pvr_mem_malloc(PHB_RT * PHB_RT * 2u);
    if (!bump || !target) { s3_fini(); return 0; }
    if (sh4der_pvrx_txr_upload(bump, phb_bump, sizeof phb_bump) != 0) { s3_fini(); return 0; }
    sh4der_bumplit_hdr(&hdr_bump, bump, PHB_TW, PHB_TW);
    phb_inv_tw = shz_invf((float)PHB_TW);
    phb_inv_rt = shz_invf((float)PHB_RT);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky, the ground, the belt and the true-light faces */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);

    for (f = 0; f < 2u; f++) {              /* the faces: their pixel of the target times the paint */
        pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PHB_RT, PHB_RT, target,
                         f ? PVR_FILTER_BILINEAR : PVR_FILTER_NONE);
        cxt.gen.culling = PVR_CULLING_NONE;   /* faces turned away are dropped on the SH-4 */
        cxt.txr.env = PVR_TXRENV_MODULATE;
        pvr_poly_compile(&hdr_face[f], &cxt);
    }

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* the shadows, lying on the belt */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_blob, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PHB_RT, PHB_RT, target, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_thumb, &cxt);
    return sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_bump);
}

static void s3_enter(int mode) {
    (void)mode;
    s3.d.h = SH4DER_BUMPLIT_STRENGTH; s3.d.lift = SH4DER_BUMPLIT_LIFT;
    s3.d.spin = 0; s3.d.steps = 0u; s3.d.smooth = 0;
    s3.face = S3_FACE_PVR;
    s3.frames = s3.reads = 0u;
    s3.worst_model = s3.worst_true = 0u;
    vid_set_dithering(false);               /* the read-back must hold the unit's bytes, not a dither of them */
    pvr_set_bg_color(0.83f, 0.91f, 0.98f);
}

static void s3_leave(void) { vid_set_dithering(true); }

static void s3_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    (void)before;
    s3.d.spin = now->a;
    s3.d.steps = now->b;
    s3.face = now->c;
    s3.d.smooth = s3.face == S3_FACE_SMOOTH;
    s3.d.h = (float)now->d * 0.1f;
    s3.d.lift = 0.0f;
}

static void s3_key(unsigned hit) {
    if (hit & CONT_A) { s3.face = (s3.face + 1u) % S3_FACE_N; s3.d.smooth = s3.face == S3_FACE_SMOOTH; }
    if (hit & CONT_X) s3.d.spin = !s3.d.spin;
    if (hit & CONT_Y) s3.d.steps = s3.d.steps == 0u ? 8u : s3.d.steps == 8u ? 4u : 0u;
    if ((hit & CONT_DPAD_RIGHT) && s3.d.h < 0.95f) s3.d.h += 0.1f;
    if ((hit & CONT_DPAD_LEFT) && s3.d.h > 0.05f) s3.d.h -= 0.1f;
    if ((hit & CONT_DPAD_UP) && s3.d.lift < 0.45f) s3.d.lift += 0.05f;
    if ((hit & CONT_DPAD_DOWN) && s3.d.lift > 0.025f) s3.d.lift -= 0.05f;
    if (s3.d.lift < 0.025f) s3.d.lift = 0.0f;
}

static void s3_hud(char *route, char *line, char *dials) {
    static const char *const src[S3_FACE_N] = { "PVR LIGHT", "PVR LIGHT FILTERED", "SH-4 LIGHT" };

    snprintf(route, PH_LINE + 1u, "3 TOY BLOCKS  %s", src[s3.face]);
    if (s3.face == S3_FACE_TRUE)       snprintf(line, PH_LINE + 1u, "worked out on the SH-4, a dot product a face, to compare");
    else if (s3.d.spin)                snprintf(line, PH_LINE + 1u, "each block lit from its own direction: the light is wrong");
    else if (s3.d.steps)               snprintf(line, PH_LINE + 1u, "fixed sun; its angle to each block in %u steps: tops jump", s3.d.steps % 100u);
    else if (s3.face == S3_FACE_SMOOTH) snprintf(line, PH_LINE + 1u, "the target filtered: each face blends into the next");
    else                               snprintf(line, PH_LINE + 1u, "one bump quad a block lights its five faces, a pixel each");
    snprintf(dials, PH_LINE + 1u, "strength %.1f  lift %.2f  read back: expected %u, true %u codes",
             (double)s3.d.h, (double)s3.d.lift, s3.worst_model, s3.worst_true);
}

/* the PVR's pass: a bump quad over each block's upper faces, a flat one over its bottom */
static int target_pass(void) {
    unsigned k;

    if (ph_scene_begin_rtt(target, PHB_RT, PHB_RT, PHB_RT) < 0) { s3.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr_bump, sizeof hdr_bump);
    for (k = 0; k < PHB_N; k++) {
        const phb_block_t *b = &phb_f.b[k];
        unsigned x, y;

        phb_patch(k, &x, &y);
        sh4der_bumplit_quad((float)x, (float)y, (float)(x + PHB_UP), (float)(y + 1u),
                            phb_inv_tw, phb_inv_tw, b->word);
        sh4der_bumplit_quad((float)(x + PHB_F_BOTTOM), (float)y, (float)(x + PHB_F_BOTTOM + 1u),
                            (float)(y + 1u), phb_inv_tw, phb_inv_tw, b->bottom);
    }
    pvr_list_finish();
    ph_scene_finish();
    return 1;
}

/* the used part of the target, top right */
static void thumb_draw(void) {
    const float w = 32.0f, h = (float)(PHB_N / 4u), x1 = 636.0f, x0 = x1 - S3_THUMB * w, y0 = 56.0f, y1 = y0 + S3_THUMB * h;
    pvr_vertex_t v[4];
    unsigned i;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x1 + 4.0f, y1 + 4.0f, 8.0f, 0xc0182030u);
    pvr_prim(&hdr_thumb, sizeof hdr_thumb);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x1 : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = 9.0f;
        v[i].u = (i & 1u) ? w * phb_inv_rt : 0.0f;
        v[i].v = (i & 2u) ? h * phb_inv_rt : 0.0f;
        v[i].argb = 0xffffc070u;            /* amber: the greys read as the PVR's own work */
        v[i].oargb = 0;
    }
    pvr_prim(v, sizeof v);
}

/* the target to RAM, and against the model and the truth */
static void read_back(void) {
    uint64_t a = timer_us_gettime64();
    unsigned n;

    if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s3.dma_fail++; return; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    phb_model_target(rb_model);
    phb_compare(rb, rb_model, &s3.d, &s3.worst_model, &s3.worst_true, &n);
    s3.reads++;
}

static void s3_frame(float t, float dt, int mode) {
    int drawn;

    (void)dt;
    phb_build(t, &s3.d);
    drawn = target_pass();
    ph_wait_idle();                         /* the screen's scene follows the target's; its faces read it */
    if (drawn && (mode == PH_MODE_CHECK || (ph_tech && s3.frames % S3_READ_EVERY == 0u))) read_back();
    s3.frames++;
    if (s3.face == S3_FACE_TRUE && mode != PH_MODE_CHECK) phb_true_colours(&s3.d);
    shz_xmtrx_load_4x4(&phb_f.mtx);
    ksma_pvr_project(phb_v.scr, phb_v.src, phb_nv_world);
    phb_after_project();

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_op, phb_poly, phb_npoly, phb_v.scr, PHB_P_SKY);
    ph_send(&hdr_op, phb_poly, phb_npoly, phb_v.scr, PHB_P_GROUND);
    ph_send(&hdr_op, phb_poly, phb_npoly, phb_v.scr, PHB_P_BELT);
    if (s3.face == S3_FACE_TRUE && mode != PH_MODE_CHECK) ph_send(&hdr_op, phb_poly, phb_npoly, phb_v.scr, PHB_P_BLOCK);
    else ph_send(&hdr_face[s3.d.smooth], phb_poly, phb_npoly, phb_v.scr, PHB_P_BLOCK);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    ph_send(&hdr_blob, phb_poly, phb_npoly, phb_v.scr, PHB_P_BLOB);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) thumb_draw();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

typedef struct {
    float t; phb_dial_t d; const char *what;
    unsigned used, differ, most, fx, fy, seen, model, worst_true;
} ck_case_t;

static ck_case_t ck[3] = {
    { 3.0f,  { 0.5f, 0.0f, 0, 0u, 0 }, "half-lit, 3 s",     0, 0, 0, 0, 0, 0, 0, 0 },
    { 8.5f,  { 1.0f, 0.0f, 0, 0u, 0 }, "full strength, 8.5 s", 0, 0, 0, 0, 0, 0, 0, 0 },
    { 12.0f, { 0.5f, 0.2f, 1, 0u, 0 }, "lift, spin, 12 s",  0, 0, 0, 0, 0, 0, 0, 0 },
};
static unsigned ck_dma_fail, ck_rtt_fail;

#define S3_CODES_OK 3u                      /* the console's curve is not a true cosine: this many 6-bit codes allowed */

static void s3_check(void) {
    const phb_dial_t keep = s3.d;
    const unsigned face = s3.face;
    unsigned c, f, k, i;

    s3.dma_fail = s3.rtt_fail = 0u;
    s3.face = S3_FACE_PVR;
    for (c = 0; c < 3u; c++) {
        ck_case_t *q = &ck[c];

        s3.d = q->d;
        for (f = 0; f < 2u; f++) {
            ph_frame_wait();
            s3_frame(q->t, 0.0f, PH_MODE_CHECK);
        }
        q->worst_true = s3.worst_true;
        q->used = q->differ = q->most = 0u;
        for (k = 0; k < PHB_N; k++) {
            unsigned x, y;

            phb_patch(k, &x, &y);
            for (i = 0; i < PHB_F_N; i++) {
                const unsigned at = y * PHB_RT + x + i, a = (rb[at] >> 5) & 63u, b = (rb_model[at] >> 5) & 63u;
                const unsigned d = a > b ? a - b : b - a;

                q->used++;
                if (d > q->most) q->most = d;
                if (d <= S3_CODES_OK) continue;
                if (!q->differ) { q->fx = x + i; q->fy = y; q->seen = a; q->model = b; }
                q->differ++;
            }
        }
        ph_ui.check_pass[c] = q->differ == 0u && s3.dma_fail == 0u && s3.rtt_fail == 0u;
    }
    ck_dma_fail = s3.dma_fail;
    ck_rtt_fail = s3.rtt_fail;
    ph_ui.check_n = 3u;
    ph_ui.check_done = 1u;
    s3.d = keep;
    s3.face = face;
}

static void s3_report(void) {
    unsigned c;

    ph_say("TOY BLOCKS: the bump unit's light against the expected result");
    ph_say("Each case: one bump quad per block drawn into the 64 x 64");
    ph_say("target, read back by DMA, against the unit's level worked out");
    ph_say("on the SH-4 with a true cosine. Wrong: pixels more than %u", S3_CODES_OK);
    ph_say("green codes (of 63) off. Most: the largest difference seen.");
    ph_say("True: the worst against the real lighting (spin makes it big).");
    ph_say(" ");
    for (c = 0; c < 3u; c++) {
        const ck_case_t *q = &ck[c];

        ph_say("%-21s used %u  wrong %u  most %u  true %u  %s", q->what, q->used, q->differ, q->most, q->worst_true,
               q->differ ? "FAIL" : "PASS");
        if (q->differ) ph_say("    first wrong pixel (%u, %u): screen %u, expected %u", q->fx, q->fy, q->seen, q->model);
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_blocks = {
    "3 TOY BLOCKS", "faces lit by the bump unit, not the SH-4",
    "A light from  X spin  Y angle steps  <> strength  ^v lift",
    cue, sizeof cue / sizeof cue[0],
    s3_init, s3_fini, s3_enter, s3_leave, s3_cue_to, s3_key, s3_hud, s3_frame, s3_check, s3_report,
};
