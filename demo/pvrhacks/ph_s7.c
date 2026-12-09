/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 7 (FILM NEGATIVES: a harbour at noon) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A harbour at noon: a blue sea, green hills, a wooden pier and five sailing boats. Over it one translucent polygon
 * turns the picture under it into a film negative (include/sh4der_negative.h). The PVR blends that polygon's colour c
 * with the colour d already in the tile as c x (1 - d) + d x (zero, or 1 - c):
 *
 *   - white over zero: 255 - d in every channel, a full negative;
 *   - grey a over (1 - c): part way from the picture to its negative;
 *   - one primary over (1 - c): that channel inverted, the other two kept;
 *   - a tint over zero: tint x (1 - d), the orange base of colour-negative film.
 *
 * The layer takes a shape: the whole screen, an iris that opens and closes, a wipe from the bottom, or the sea alone
 * (the sea's own polygons, cut at a slanted edge that sweeps across the screen, sent again in the translucent list with
 * depth compare GEQUAL, so only where the sea is the nearest thing). The iris, the wipe, the sea's edge and the fade's
 * share move by themselves, open and close every PHN_SHAPE_S seconds, until A holds them.
 *
 * Top right: 32 flat cells with the layer over their right half. Every 2 seconds the check's cells are drawn into a
 * 256 x 256 target with a case's layer over them, read back and compared to the bit with the expected result worked
 * out on the SH-4 (the dials line). The check: the same, in three cases.
 *
 * Keys: X the look (the mask look once per tint); Y the shape; A holds the shape and the fade still or lets them move;
 * left and right the fade's share; up and down the opening (both hold).
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_neg.h"
#include "sh4der_pvrx.h"

#define S7_READ_EVERY 120u                  /* frames between read-backs outside the check, with the breakdowns on */
#define S7_LAYER_Z    2.0f                  /* the layer's depth: nearer than the world, farther than the thumbnail */

static const uint32_t tints[3] = { SH4DER_NEGATIVE_ORANGE, SH4DER_NEGATIVE_CYAN, SH4DER_NEGATIVE_SEPIA };
static const char *const tint_name[3] = { "ORANGE", "CYAN", "SEPIA" };
static const char *const look_name[SH4DER_NEGATIVE_LOOKS] = { "FULL", "FADE", "RED", "GREEN", "BLUE", "MASK" };
static const char *const shape_name[PHN_SHAPES] = { "SCREEN", "IRIS", "WIPE", "SEA ONLY" };
static const char *const case_name[PHN_CK_N] = { "full", "fade bands", "mask and red" };

static pvr_ptr_t target;
static pvr_poly_hdr_t hdr_op, hdr_neg[2], hdr_neg_ge[2];       /* [mix] */
static uint16_t rb[PHN_TW * PHN_TW] __attribute__((aligned(32))), rb2[PHN_TW * PHN_TW] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t iris[SH4DER_NEGATIVE_SIDES_MAX] __attribute__((aligned(32)));

/* one read-back against the expected result: the wrong pixels and the first of them, and three ways to tell where a
   wrong pixel comes from: a second download that differs from the first (the copy, not the picture), the marker the
   buffer was filled with still there after the download (a part never written), and a wrong pixel that is right when
   read from video memory directly by the SH-4 (again the copy) */
typedef struct { unsigned n, wrong, fx, fy; uint16_t want, got; unsigned again, mark, direct; } s7_read_t;

#define S7_MARK 0x5aa5u                     /* rb's fill before each download */

static struct {
    phn_dial_t d;
    unsigned tint;
    int hold;                               /* the shape and the fade held still, not moved by the clock */
    float clk;                              /* the shapes' own clock, stopped while held */
    unsigned frames, live_case;
    s7_read_t live;
    unsigned dma_fail, rtt_fail;
} s7;

/* PLAY ALL's script: a the look, b the shape, c the tint */
static const ph_cue_t cue[] = {
    { SH4DER_NEGATIVE_FULL, PHN_SHAPE_IRIS, 0, 0, { "A harbour at noon. A round window over the", "picture turns what is under it negative." } },
    { SH4DER_NEGATIVE_FULL, PHN_SHAPE_FULL, 0, 0, { "Now the whole screen is covered. Each colour", "turns into its opposite (255 minus its value)." } },
    { SH4DER_NEGATIVE_FADE, PHN_SHAPE_FULL, 0, 0, { "Grey covers the screen: the negative fades in", "part way, mixed with the picture." } },
    { SH4DER_NEGATIVE_RED,  PHN_SHAPE_WIPE, 0, 0, { "Only red is turned negative; green and blue", "stay. A band wipes up from the bottom." } },
    { SH4DER_NEGATIVE_BLUE, PHN_SHAPE_WIPE, 0, 0, { "Only blue is turned negative: the sky goes green", "and the white sails turn yellow." } },
    { SH4DER_NEGATIVE_MASK, PHN_SHAPE_FULL, 0, 0, { "An orange layer over the negative: the look of", "colour film, with its orange mask." } },
    { SH4DER_NEGATIVE_MASK, PHN_SHAPE_SEA,  1, 0, { "The sea's shapes are drawn a second time in the", "same place: only the sea turns." } },
    { SH4DER_NEGATIVE_FULL, PHN_SHAPE_SEA,  0, 0, { "The boats and the pier are nearer to us,", "so the negative does not reach them." } },
    { SH4DER_NEGATIVE_FADE, PHN_SHAPE_FULL, 0, 0, { "Back to the harbour, part way negative.", "Next: a check of the picture." } },
};

static void s7_fini(void) {
    if (target) pvr_mem_free(target);
    target = NULL;
}

static int s7_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned m;

    target = NULL;
    if (!phn_init()) return 0;
    target = pvr_mem_malloc(sizeof rb);
    if (!target) return 0;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the world, the sky and the check's cells */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);
    for (m = 0; m < 2u; m++) {
        sh4der_negative_hdr(&hdr_neg[m], (int)m, PVR_DEPTHCMP_ALWAYS);
        sh4der_negative_hdr(&hdr_neg_ge[m], (int)m, PVR_DEPTHCMP_GEQUAL);
    }
    return sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_neg[1]) &&
           sh4der_poly_hdr_ok((const uint32_t *)&hdr_neg_ge[1]);
}

static void s7_enter(int mode) {
    (void)mode;
    s7.d.look = SH4DER_NEGATIVE_FULL; s7.d.a = 1.0f; s7.d.shape = PHN_SHAPE_IRIS; s7.d.size = 0.0f;
    s7.tint = 0u; s7.d.tint = tints[0];
    s7.hold = 0; s7.clk = 0.0f;
    s7.frames = s7.live_case = 0u;
    memset(&s7.live, 0, sizeof s7.live);
    vid_set_dithering(false);               /* the read-back must hold the blend's bits, not a dither of them */
    pvr_set_bg_color(0.0f, 0.0f, 0.0f);
}

static void s7_leave(void) {
    vid_set_dithering(true);
}

static void s7_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    (void)before;
    s7.d.look = now->a % SH4DER_NEGATIVE_LOOKS;
    s7.d.shape = now->b % PHN_SHAPES;
    s7.tint = now->c % 3u;
    s7.d.tint = tints[s7.tint];
    s7.hold = 0;
}

/* let the shapes move again from where they were held: the clock put where phn_size_at gives the held opening */
static void s7_release(void) {
    s7.hold = 0;
    s7.clk = shz_acosf(1.0f - 2.0f * sh4der_sat_(s7.d.size)) * (PHN_SHAPE_S / (2.0f * PH_PI));
}

static void s7_key(unsigned hit) {
    if (hit & CONT_X) {                     /* the looks, the mask look once per tint */
        if (s7.d.look == SH4DER_NEGATIVE_MASK && s7.tint + 1u < 3u) s7.tint++;
        else { s7.d.look = (s7.d.look + 1u) % SH4DER_NEGATIVE_LOOKS; s7.tint = 0u; }
        s7.d.tint = tints[s7.tint];
    }
    if (hit & CONT_Y) s7.d.shape = (s7.d.shape + 1u) % PHN_SHAPES;
    if (hit & CONT_A) { if (s7.hold) s7_release(); else s7.hold = 1; }
    if (hit & (CONT_DPAD_LEFT | CONT_DPAD_RIGHT)) {
        s7.hold = 1;
        s7.d.a = sh4der_clamp_(s7.d.a + ((hit & CONT_DPAD_RIGHT) ? 0.125f : -0.125f), 0.0f, 1.0f);
    }
    if (hit & (CONT_DPAD_UP | CONT_DPAD_DOWN)) {
        s7.hold = 1;
        s7.d.size = sh4der_clamp_(s7.d.size + ((hit & CONT_DPAD_UP) ? 0.125f : -0.125f), 0.0f, 1.0f);
    }
}

static void s7_hud(char *route, char *line, char *dials) {
    const unsigned l = s7.d.look % SH4DER_NEGATIVE_LOOKS;
    const char *held = s7.hold ? "  HELD" : "";

    if (l == SH4DER_NEGATIVE_MASK)
        snprintf(route, PH_LINE + 1u, "7 FILM NEGATIVES  MASK %s  %s%s", tint_name[s7.tint], shape_name[s7.d.shape % PHN_SHAPES], held);
    else if (l == SH4DER_NEGATIVE_FADE)
        snprintf(route, PH_LINE + 1u, "7 FILM NEGATIVES  FADE %.3f  %s%s", (double)s7.d.a, shape_name[s7.d.shape % PHN_SHAPES], held);
    else
        snprintf(route, PH_LINE + 1u, "7 FILM NEGATIVES  %s  %s%s", look_name[l], shape_name[s7.d.shape % PHN_SHAPES], held);
    if (s7.d.shape == PHN_SHAPE_SEA)       snprintf(line, PH_LINE + 1u, "the sea's polygons again, depth GEQUAL: only the sea");
    else if (l == SH4DER_NEGATIVE_FULL)    snprintf(line, PH_LINE + 1u, "white x (1 - screen) + screen x 0: every channel 255 - d");
    else if (l == SH4DER_NEGATIVE_FADE)    snprintf(line, PH_LINE + 1u, "a (1 - d) + (1 - a) d: at a half every pixel is grey");
    else if (l == SH4DER_NEGATIVE_MASK)    snprintf(line, PH_LINE + 1u, "tint x (1 - d): the base of colour-negative film");
    else                                   snprintf(line, PH_LINE + 1u, "one primary, (1 - c) kept: one channel inverted");
    if (s7.live.wrong)
        snprintf(dials, PH_LINE + 1u, "%s: %u off, %u,%u want %04x got %04x A%u M%u D%u", case_name[s7.live_case % PHN_CK_N],
                 s7.live.wrong, s7.live.fx, s7.live.fy, s7.live.want, s7.live.got, s7.live.again, s7.live.mark, s7.live.direct);
    else
        snprintf(dials, PH_LINE + 1u, "read back, %s: 0 of %u off the expected result", case_name[s7.live_case % PHN_CK_N], s7.live.n);
}

/* ---- the check: the cells, then a case's layer over them, into the target ---- */

static void check_layer(unsigned ck) {
    unsigned b;

    if (ck == PHN_CK_FULL) {
        ph_rect(&hdr_neg[0], 0.0f, 0.0f, (float)PHN_TW, (float)PHN_TW, S7_LAYER_Z, 0xffffffffu);
    } else if (ck == PHN_CK_FADE) {
        for (b = 0; b < 3u; b++)
            ph_rect(&hdr_neg[1], 0.0f, phn_band_y[b], (float)PHN_TW, phn_band_y[b + 1u], S7_LAYER_Z,
                    sh4der_negative_argb(SH4DER_NEGATIVE_FADE, phn_band_a[b], 0u));
    } else {
        ph_rect(&hdr_neg[0], 0.0f, 0.0f, 128.0f + PHN_EDGE, (float)PHN_TW, S7_LAYER_Z, 0xff000000u | SH4DER_NEGATIVE_ORANGE);
        ph_rect(&hdr_neg[1], 128.0f + PHN_EDGE, 0.0f, (float)PHN_TW, (float)PHN_TW, S7_LAYER_Z, 0xffff0000u);
    }
}

static int check_pass(unsigned ck) {
    unsigned i, j;

    if (ph_scene_begin_rtt(target, PHN_TW, PHN_TW, PHN_TW) < 0) { s7.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    for (j = 0; j < PHN_CK_ROWS; j++)
        for (i = 0; i < PHN_CK_COLS; i++) {
            float x0, y0, x1, y1;

            phn_cell_rect(i, j, &x0, &y0, &x1, &y1);
            ph_rect(&hdr_op, x0, y0, x1, y1, 1.0f, 0xff000000u | phn_cell[j * PHN_CK_COLS + i]);
        }
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    check_layer(ck);
    pvr_list_finish();
    ph_scene_finish();
    ph_wait_idle();
    return 1;
}

/* the target downloaded twice, each time into a buffer filled with S7_MARK first; only the first download is timed */
static int read_target(void) {
    uint64_t a;
    unsigned i;

    pvr_wait_render_done();                 /* returns at once when no render is busy */
    for (i = 0; i < PHN_TW * PHN_TW; i++) rb[i] = rb2[i] = S7_MARK;
    a = timer_us_gettime64();
    if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s7.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    if (sh4der_pvrx_vram_download(rb2, target, sizeof rb2, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s7.dma_fail++; return 0; }
    return 1;
}

/* every pixel of the read-back against the expected result, to the bit; the first wrong one kept; each wrong one also
   read straight from video memory by the SH-4 through the uncached area the target's address is in */
static void measure(unsigned ck, s7_read_t *r) {
    const volatile uint16_t *vram = (const volatile uint16_t *)target;
    unsigned x, y;

    memset(r, 0, sizeof *r);
    for (y = 0; y < PHN_TW; y++)
        for (x = 0; x < PHN_TW; x++) {
            const unsigned i = y * PHN_TW + x;
            const uint16_t got = rb[i], want = phn_ck_model(ck, x, y, 0.5f);

            r->again += rb2[i] != got;
            r->mark += got == S7_MARK && want != S7_MARK;
            if (got != want) {
                r->direct += vram[i] == want;
                if (r->wrong++ == 0u) { r->fx = x; r->fy = y; r->want = want; r->got = got; }
            }
            r->n++;
        }
}

/* ---- the screen ---- */

static void layer_draw(uint32_t argb, int mix) {
    unsigned n;
    float h;

    switch (s7.d.shape) {
    case PHN_SHAPE_IRIS:
        n = sh4der_negative_iris(iris, SH4DER_NEGATIVE_IRIS_SIDES, 320.0f, 240.0f, phn_iris_r(s7.d.size), S7_LAYER_Z, argb);
        if (!n) return;
        pvr_prim(&hdr_neg[mix], sizeof hdr_neg[mix]);
        pvr_prim(iris, n * sizeof iris[0]);
        return;
    case PHN_SHAPE_WIPE:
        h = phn_wipe_h(s7.d.size);
        if (h >= 1.0f) ph_rect(&hdr_neg[mix], 0.0f, 480.0f - h, 640.0f, 480.0f, S7_LAYER_Z, argb);
        return;
    case PHN_SHAPE_SEA:                     /* the sea's polygons cut at the drifting edge, in the sea's own plane */
        phn_cut_sea(phn_cut_edge(s7.d.size), argb);
        ph_send(&hdr_neg_ge[mix], phn_cut_poly, phn_ncut, phn_cut, 0u);
        return;
    default:
        ph_rect(&hdr_neg[mix], 0.0f, 0.0f, 640.0f, 480.0f, S7_LAYER_Z, argb);
    }
}

/* top right: the check's cells, the layer over their right half */
static void thumb_draw(uint32_t argb, int mix) {
    const float x0 = 508.0f, y0 = 56.0f, c = 16.0f;
    unsigned i, j;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x0 + 8.0f * c + 4.0f, y0 + 4.0f * c + 4.0f, 7.0f, 0xf0101018u);
    for (j = 0; j < PHN_CK_ROWS; j++)
        for (i = 0; i < PHN_CK_COLS; i++)
            ph_rect(&ph_hdr_blend, x0 + c * (float)i, y0 + c * (float)j, x0 + c * (float)(i + 1u), y0 + c * (float)(j + 1u), 8.0f,
                    0xff000000u | phn_cell[j * PHN_CK_COLS + i]);
    ph_rect(&hdr_neg[mix], x0 + 4.0f * c, y0, x0 + 8.0f * c, y0 + 4.0f * c, 9.0f, argb);
}

/* out of line: inlined into s7_check with its constant time, the SH-4 compiler stops with an internal error at -O3 with
   fast maths */
static __attribute__((noinline)) void s7_frame(float t, float dt, int mode) {
    uint32_t argb;
    int mix;

    if (mode != PH_MODE_CHECK && ph_tech && s7.frames % S7_READ_EVERY == 0u) {
        s7.live_case = (s7.frames / S7_READ_EVERY) % PHN_CK_N;
        if (check_pass(s7.live_case) && read_target()) measure(s7.live_case, &s7.live);
    }
    s7.frames++;
    if (!s7.hold) {
        s7.clk += dt;
        if (s7.clk >= PHN_SHAPE_S) s7.clk -= PHN_SHAPE_S;
        s7.d.size = s7.d.a = phn_size_at(s7.clk);
    }
    argb = sh4der_negative_argb(s7.d.look, s7.d.a, s7.d.tint);
    mix = sh4der_negative_mixes(s7.d.look);

    phn_build(t);
    shz_xmtrx_load_4x4(&phn_f.mtx);
    ksma_pvr_project(phn_v.scr, phn_v.src, phn_nv_world);
    phn_after_project();

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_op, phn_poly, phn_npoly, phn_v.scr, PHN_P_SKY);
    ph_send(&hdr_op, phn_poly, phn_npoly, phn_v.scr, PHN_P_HILL);
    pvr_prim(&hdr_op, sizeof hdr_op);
    pvr_prim(phn_sun, sizeof phn_sun);
    ph_send(&hdr_op, phn_poly, phn_npoly, phn_v.scr, PHN_P_SEA);
    ph_send(&hdr_op, phn_poly, phn_npoly, phn_v.scr, PHN_P_PIER);
    ph_send(&hdr_op, phn_poly, phn_npoly, phn_v.scr, PHN_P_BOAT);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    layer_draw(argb, mix);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) thumb_draw(argb, mix);
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

static s7_read_t ck[PHN_CK_N];
static unsigned ck_dma_fail, ck_rtt_fail;

static void s7_check(void) {
    const phn_dial_t keep = s7.d;
    unsigned c;

    s7.dma_fail = s7.rtt_fail = 0u;
    for (c = 0; c < PHN_CK_N; c++) {
        ph_frame_wait();
        s7_frame(3.0f, 0.0f, PH_MODE_CHECK);
        ph_wait_idle();
        memset(&ck[c], 0, sizeof ck[c]);
        if (check_pass(c) && read_target()) measure(c, &ck[c]);
        ph_ui.check_pass[c] = ck[c].n > 0u && ck[c].wrong == 0u && s7.dma_fail == 0u && s7.rtt_fail == 0u;
    }
    ck_dma_fail = s7.dma_fail;
    ck_rtt_fail = s7.rtt_fail;
    ph_ui.check_n = PHN_CK_N;
    ph_ui.check_done = 1u;
    s7.d = keep;
}

static void s7_report(void) {
    unsigned c;

    ph_say("FILM NEGATIVES: the PVR's blend against the expected result");
    ph_say("Each case: 32 flat cells drawn into a %u x %u target, a", PHN_TW, PHN_TW);
    ph_say("layer over them, read back by DMA, every pixel against the");
    ph_say("result worked out on the SH-4, to the bit: the 8-bit blend");
    ph_say("(255 counts as 256, each product shifted down 8, held at");
    ph_say("255), then the 565 pack.");
    ph_say("Full: white, the zero factor. Fade bands: grey 0.25, 0.5,");
    ph_say("0.75 over the 1 - c factor. Mask and red: orange over the");
    ph_say("zero factor on the left, red over 1 - c on the right.");
    ph_say(" ");
    for (c = 0; c < PHN_CK_N; c++) {
        const s7_read_t *q = &ck[c];

        if (q->wrong) {
            ph_say("%-13s n %u  wrong %u  first %u,%u want %04x got %04x  FAIL", case_name[c], q->n, q->wrong, q->fx, q->fy,
                   q->want, q->got);
            ph_say("  second download differs %u, marker left %u, right read directly %u", q->again, q->mark, q->direct);
        } else
            ph_say("%-13s n %u  wrong 0  %s", case_name[c], q->n, q->n ? "PASS" : "FAIL");
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_negative = {
    "7 FILM NEGATIVES", "the picture turned negative by one polygon's blend",
    "X look  Y shape  A hold  <> fade  ^v opening",
    cue, sizeof cue / sizeof cue[0],
    s7_init, s7_fini, s7_enter, s7_leave, s7_cue_to, s7_key, s7_hud, s7_frame, s7_check, s7_report,
};
