/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 2 (PAPER SQUADRON) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * Eight paper darts weave in a V over a scrolling floor at golden hour. The SH-4 turns none of their corners. Each dart's
 * views are stored at load (include/sh4der_bakeview.h): for every corner, its x, y and depth at 16 turns by 9 tilts, as
 * bytes in three palette textures, and each face's light in a fourth. Every frame:
 *
 *   1. One quad a row of corners goes into a 64 x 64 render target, its texture coordinates set between the four stored
 *      views nearest the dart's turn and tilt. The PVR's bilinear filter blends them: each pixel is one corner, turned.
 *   2. The target comes back to RAM by DMA (sh4der_pvrx_vram_download).
 *   3. Each corner's screen place is two look-ups in its dart's tables (sh4der_bakeview_table); each face's colour is its
 *      light byte through the material's table. Faces turned away are dropped.
 *   4. The screen: the sky, the floor and the darts opaque; the darts' shadows, the true outline (A) and the target itself
 *      (top right, three times its size) translucent.
 *
 * The check: the target read back against the expected result of the filter worked out on the SH-4 (phc_model_target),
 * pixel by pixel, in three cases, and each corner against the true projection. The filter rules come from a description
 * of the hardware; this is the test of them.
 *
 * Keys: A the true outline; X every corner reads the next corner's pixel; Y 16 or 8 turns; left and right the filter's weight bits;
 * up and down the bits read back.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_craft.h"
#include "sh4der_pvrx.h"

static pvr_ptr_t tex[PHC_KN][PHC_TN], target;
static pvr_poly_hdr_t hdr_row[PHC_KN][PHC_TN], hdr_op, hdr_blob, hdr_thumb;
static uint16_t rb[PHC_TW * PHC_TW] __attribute__((aligned(32)));
static uint16_t rb_model[PHC_TW * PHC_TW];
static float sample, half;
static unsigned half_offset;

static struct {
    phc_dial_t d;
    int wire, free;
    float err_max, err_sum;                 /* the corners against the true projection, since the overlay's last rewrite */
    unsigned err_n, dma_fail, rtt_fail;
} s2;

/* PLAY ALL's script: a the turns (PHC_K16 or PHC_K8), b the weight bits, c the late read, d the outline */
static const ph_cue_t cue[] = {
    { PHC_K16, 5, 0, 0, { "Eight paper darts weave in a V.", "The main processor (SH-4) works out none of them." } },
    { PHC_K16, 5, 0, 0, { "The graphics chip (PVR) blends each corner", "from pictures of the dart, stored at start-up." } },
    { PHC_K16, 5, 0, 1, { "Yellow: the true shape, worked out the usual", "way on the main processor, to compare." } },
    { PHC_K16, 5, 0, 0, { "Every corner of every dart is blended by the chip,", "pixel by pixel. The main processor does none of it." } },
    { PHC_K8,  5, 0, 0, { "Half the stored views: 8 instead of 16.", "The darts wobble a little more." } },
    { PHC_K16, 0, 0, 0, { "Weights rounded to whole views:", "the darts jump from view to view." } },
    { PHC_K16, 5, 1, 0, { "Read one pixel over, and every corner", "takes its neighbour's place." } },
    { PHC_K16, 5, 0, 0, { "Back to 16 views, full weights.", "Next: a check of the picture." } },
};

static void s2_fini(void) {
    unsigned k, t;

    for (k = 0; k < PHC_KN; k++)
        for (t = 0; t < PHC_TN; t++) {
            if (tex[k][t]) pvr_mem_free(tex[k][t]);
            tex[k][t] = NULL;
        }
    if (target) pvr_mem_free(target);
    target = NULL;
}

static int s2_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned k, t;

    memset(tex, 0, sizeof tex);
    target = NULL;
    if (!phc_init()) return 0;
    for (k = 0; k < PHC_KN; k++)
        for (t = 0; t < PHC_TN; t++) {
            tex[k][t] = pvr_mem_malloc(SH4DER_BAKEVIEW_SIDE * SH4DER_BAKEVIEW_SIDE);
            if (!tex[k][t]) { s2_fini(); return 0; }
            pvr_txr_load(phc_tex[k][t], tex[k][t], SH4DER_BAKEVIEW_SIDE * SH4DER_BAKEVIEW_SIDE);
            sh4der_bakeview_hdr(&hdr_row[k][t], tex[k][t], 0u);
        }
    target = pvr_mem_malloc(PHC_TW * PHC_TW * 2u);
    if (!target) { s2_fini(); return 0; }
    sh4der_bakeview_palette(0u);

    /* pixel p's sample sits at p + 0.5 when bit 0 of HALF_OFFSET is set; texel centres sit half a texel in when bit 2 is */
    half_offset = PVR_GET(PVR_HALF_OFFSET);
    sample = (half_offset & 1u) ? 0.5f : 0.0f;
    half = (half_offset & 4u) ? 0.5f : 0.0f;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky, the floor and the darts: faces turned away are dropped on the SH-4 */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* the shadows, lying on the floor */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_blob, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PHC_TW, PHC_TW, target, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_thumb, &cxt);
    return sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_row[PHC_K16][PHC_TX]);
}

static void s2_enter(int mode) {
    s2.d.keys = PHC_K16; s2.d.frac_bits = 5u; s2.d.drop = 0u; s2.d.shift = 0u;
    s2.wire = 0;
    s2.free = mode == PH_MODE_FREE;
    s2.err_max = s2.err_sum = 0.0f;
    s2.err_n = 0u;
    vid_set_dithering(false);               /* the read-back must hold the filter's bytes, not a dither of them */
    pvr_set_bg_color(0.95f, 0.72f, 0.48f);
}

static void s2_leave(void) { vid_set_dithering(true); }

static void s2_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    (void)before;
    s2.d.keys = now->a; s2.d.frac_bits = now->b; s2.d.shift = now->c; s2.d.drop = 0u;
    s2.wire = now->d;
}

static void s2_key(unsigned hit) {
    if (hit & CONT_A) s2.wire = !s2.wire;
    if (hit & CONT_X) s2.d.shift = !s2.d.shift;
    if (hit & CONT_Y) s2.d.keys = s2.d.keys == PHC_K16 ? PHC_K8 : PHC_K16;
    if ((hit & CONT_DPAD_RIGHT) && s2.d.frac_bits < 5u) s2.d.frac_bits++;
    if ((hit & CONT_DPAD_LEFT) && s2.d.frac_bits > 0u) s2.d.frac_bits--;
    if ((hit & CONT_DPAD_UP) && s2.d.drop > 0u) s2.d.drop--;
    if ((hit & CONT_DPAD_DOWN) && s2.d.drop < 4u) s2.d.drop++;
}

static void s2_hud(char *route, char *line, char *dials) {
    const float mean = s2.err_n ? s2.err_sum / (float)s2.err_n : 0.0f;

    snprintf(route, PH_LINE + 1u, "2 PAPER SQUADRON  %s TURNS%s", s2.d.keys == PHC_K16 ? "16" : "8", s2.wire ? "  OUTLINE" : "");
    if (s2.d.shift)               snprintf(line, PH_LINE + 1u, "each corner reads its neighbour's pixel: the shape falls apart");
    else if (s2.d.frac_bits < 5u) snprintf(line, PH_LINE + 1u, "weights cut to %u bits: the darts step between stored views", s2.d.frac_bits);
    else if (s2.d.drop)           snprintf(line, PH_LINE + 1u, "%u bits read back: corners land on a coarser grid", 6u - s2.d.drop);
    else if (s2.d.keys == PHC_K8) snprintf(line, PH_LINE + 1u, "8 turns x 9 tilts stored: the filter blends the four nearest");
    else                          snprintf(line, PH_LINE + 1u, "16 turns x 9 tilts stored: the filter blends the four nearest");
    snprintf(dials, PH_LINE + 1u, "weights %u bits  read %u bits  off true %.1f px, worst %.1f",
             s2.d.frac_bits, 6u - s2.d.drop, (double)mean, (double)s2.err_max);
    s2.err_max = s2.err_sum = 0.0f;
    s2.err_n = 0u;
}

/* the PVR's pass: every row quad into the target, one header a texture */
static int target_pass(void) {
    unsigned tx, i;

    if (ph_scene_begin_rtt(target, PHC_TW, PHC_TW, PHC_TW) < 0) { s2.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    for (tx = 0; tx < PHC_TN; tx++) {
        int sent = 0;

        for (i = 0; i < phc_nrows; i++) {
            if (phc_rows[i].tex != tx) continue;
            if (!sent) { pvr_prim(&hdr_row[s2.d.keys][tx], sizeof hdr_row[0][0]); sent = 1; }
            sh4der_bakeview_send_row(&phc_rows[i].q);
        }
    }
    pvr_list_finish();
    ph_scene_finish();
    return 1;
}

/* the target, three times its size, top right: only the rows a frame uses */
static void thumb_draw(void) {
    const float rows = (float)phc_target_rows(s2.d.keys), x0 = 444.0f, y0 = 56.0f, x1 = x0 + 3.0f * (float)PHC_TW, y1 = y0 + 3.0f * rows;
    pvr_vertex_t v[4];
    unsigned i;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x1 + 4.0f, y1 + 4.0f, 8.0f, 0xc0140c24u);
    pvr_prim(&hdr_thumb, sizeof hdr_thumb);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x1 : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = 9.0f;
        v[i].u = (i & 1u) ? 1.0f : 0.0f;
        v[i].v = (i & 2u) ? rows / (float)PHC_TW : 0.0f;
        v[i].argb = 0xffffc070u;            /* amber: the greys read as the PVR's own work */
        v[i].oargb = 0;
    }
    pvr_prim(v, sizeof v);
}

static void s2_frame(float t, float dt, int mode) {
    (void)dt;
    phc_build(t, &s2.d, sample, half);
    if (target_pass()) {
        uint64_t a;

        ph_wait_idle();
        a = timer_us_gettime64();
        if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) s2.dma_fail++;
        ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    }
    phc_route(&s2.d, rb);
    if (phc_err_max > s2.err_max) s2.err_max = phc_err_max;
    s2.err_sum += phc_err_sum;
    s2.err_n += phc_err_n;
    if (s2.wire && mode != PH_MODE_CHECK) phc_wire();
    shz_xmtrx_load_4x4(&phc_f.mtx);
    ksma_pvr_project(phc_v.scr, phc_v.src, phc_nv);

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_op, phc_spoly, phc_nspoly, phc_s, PHC_P_SKY);
    ph_send(&hdr_op, phc_poly, phc_npoly, phc_v.scr, PHC_P_FLOOR);
    ph_send(&hdr_op, phc_spoly, phc_nspoly, phc_s, PHC_P_CRAFT);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    ph_send(&hdr_blob, phc_poly, phc_npoly, phc_v.scr, PHC_P_BLOB);
    if (mode != PH_MODE_CHECK) {
        if (s2.wire) ph_send(&ph_hdr_blend, phc_spoly, phc_nspoly, phc_s, PHC_P_WIRE);
        if (ph_tech && !ph_ui.bare) thumb_draw();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

typedef struct {
    float t; unsigned keys; const char *what;
    unsigned used, differ, off1, most, fx, fy, seen, model;
    float worst, mean;
} ck_case_t;

static ck_case_t ck[3] = {
    { 2.0f,  PHC_K16, "16 turns, 2 s",  0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f },
    { 9.5f,  PHC_K16, "16 turns, 9.5 s", 0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f },
    { 17.0f, PHC_K8,  "8 turns, 17 s",  0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f },
};
static unsigned ck_dma_fail, ck_rtt_fail;

static void s2_check(void) {
    const phc_dial_t keep = s2.d;
    const int wire = s2.wire;
    unsigned c, f, i, p;

    s2.dma_fail = s2.rtt_fail = 0u;
    s2.wire = 0;
    for (c = 0; c < 3u; c++) {
        ck_case_t *k = &ck[c];

        s2.d.keys = k->keys; s2.d.frac_bits = 5u; s2.d.drop = 0u; s2.d.shift = 0u;
        for (f = 0; f < 2u; f++) {
            ph_frame_wait();
            s2_frame(k->t, 0.0f, PH_MODE_CHECK);
        }
        k->worst = phc_err_max;
        k->mean = phc_err_n ? phc_err_sum / (float)phc_err_n : 0.0f;
        phc_model_target(&s2.d, rb_model, sample, half);   /* the model of the rows just drawn */
        k->used = k->differ = k->off1 = k->most = 0u;
        for (i = 0; i < phc_nrows; i++) {
            const unsigned x0 = (unsigned)phc_rows[i].q.x0, y0 = (unsigned)phc_rows[i].q.y0;

            for (p = 0; p < phc_lay[k->keys].across; p++) {
                const unsigned at = y0 * PHC_TW + x0 + p;
                const unsigned a = sh4der_bakeview_g6_565(rb[at]), b = sh4der_bakeview_g6_565(rb_model[at]);
                const unsigned d = a > b ? a - b : b - a;

                k->used++;
                if (!d) continue;
                if (!k->differ) { k->fx = x0 + p; k->fy = y0; k->seen = a; k->model = b; }
                k->differ++;
                k->off1 += d == 1u;
                if (d > k->most) k->most = d;
            }
        }
        ph_ui.check_pass[c] = k->differ == 0u && s2.dma_fail == 0u && s2.rtt_fail == 0u;
    }
    ck_dma_fail = s2.dma_fail;
    ck_rtt_fail = s2.rtt_fail;
    ph_ui.check_n = 3u;
    ph_ui.check_done = 1u;
    s2.d = keep;
    s2.wire = wire;
}

static void s2_report(void) {
    unsigned c;

    ph_say("PAPER SQUADRON: the blended views against the expected result");
    ph_say("Each case: the row quads drawn into the 64 x 64 target, read");
    ph_say("back by DMA, against the PVR's filter worked out on the SH-4");
    ph_say("(5-bit weights, each blend cut by a shift). Wrong: pixels");
    ph_say("whose 6 green bits differ (expect 0). Off by one: those 1");
    ph_say("apart.");
    ph_say("HALF_OFFSET %u: pixel sample at +%.1f, texel centre at +%.1f", half_offset, (double)sample, (double)half);
    ph_say(" ");
    for (c = 0; c < 3u; c++) {
        const ck_case_t *k = &ck[c];

        ph_say("%-16s used %u  wrong %u  off by one %u  most %u  %s", k->what, k->used, k->differ, k->off1, k->most, k->differ ? "FAIL" : "PASS");
        if (k->differ) ph_say("    first wrong pixel (%u, %u): screen %u, expected %u", k->fx, k->fy, k->seen, k->model);
        ph_say("    corners against the true shape: worst %.1f px, mean %.2f px", (double)k->worst, (double)k->mean);
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_squadron = {
    "2 PAPER SQUADRON", "darts turned by the texture filter, not the SH-4",
    "A outline  X off by one  Y turns  <> weight bits  ^v read bits",
    cue, sizeof cue / sizeof cue[0],
    s2_init, s2_fini, s2_enter, s2_leave, s2_cue_to, s2_key, s2_hud, s2_frame, s2_check, s2_report,
};
