/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 13 (BIO INVADER: white blood cells hunting germs) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A small infection seen down a microscope, from a splinter's crack to healed tissue (the story, the looks and the
 * geometry are demo/pvrhacks/ph_bio.h). Every frame the PVR draws four pictures of its own before the screen:
 *
 *   1. The tissue's map: one flat cone per tissue cell and per germ into a 256 x 256 RGB565 target, the depth test
 *      keeping the nearest (include/sh4der_cells.h), with table fog read from each pixel's 1/w: the fog table is dark
 *      far from every cell's middle (the membranes) and very near it (the nucleus), clear between.
 *   2. The cells' bodies, their membranes and their nuclei: soft blobs added up in three 256 x 256 ARGB1555 targets and
 *      cut by the write control register's alpha threshold (include/sh4der_blobs.h). The membrane is the bodies' own
 *      blobs cut lower, so it is a little larger; the nuclei are lobes of their own.
 *
 * Then the screen, seen through a round eyepiece: the tissue's map on the field, the vessel and its red cells, the
 * crack; where a white cell squeezes through the vessel's wall, its outline glows through the wall (the X-ray order of
 * the opaque list, include/sh4der_xray.h); the damage (an 8-bit texture whose palette is rewritten every frame: a burn
 * that spreads from each colony and runs back as it heals); the alarm's rings (include/sh4der_ripple.h); the three
 * targets on top, shown only in the 8 x 8 tiles a blob touches; and the haze, drawn with fog mode 2: cells drifting
 * above the tissue, the mist of fluid and, when the focus is off the tissue, a sheet over it, each fading by its own
 * depth through a fog table with its clear band at the focal depth (include/sh4der_fogcurve.h). The focus is pulled by
 * rewriting that table.
 *
 * Top right: the tissue's map and the cells' bodies as the PVR drew them. Every 2 seconds a band of 16 rows of the
 * bodies' target is read back (a different band each time, so the frame never waits for the whole picture) and
 * measured against the expected result worked out on the SH-4 (the dials line). The check: the tissue's map (which
 * cone owns each pixel; the membranes and nuclei from the fog table) and the bodies' alpha bit, read back whole and
 * compared with the expected result.
 *
 * Keys: A stops and starts the story's clock; X the look (a stained slide, fluorescence, phase contrast); Y what is
 * drawn (everything, the tissue only, the cells only); left and right the act before and after; up and down move the
 * focus.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "ph_frame.h"
#include "ph_bio.h"
#include "sh4der_xray.h"
#include "sh4der_pvrx.h"

#define S13_READ_EVERY 120u                 /* frames between read-backs outside the check, with the breakdowns on */
#define S13_BAND_ROWS  16u                  /* rows of the bodies' target in one read-back outside the check */
#define S13_LIVE_STEP  4u                   /* pixels between samples of the live measure, across and down the band */
#define S13_CODES_OK   2u                   /* the fog's blend may round differently: this many 6-bit codes allowed */
#define S13_MARGIN_PX  1.5f                 /* pixels this near a border between cones belong to the chip's fill rule */
#define S13_FADE_S     1.5f                 /* seconds a change of look takes, on the frame's clock (it runs while the story is stopped) */
#define S13_BANK_BURN  2u                   /* the burn's two palette banks: the damage, and the glow at its edge */
#define S13_BANK_GLOW  3u

enum { S13_T_CELLS, S13_T_RIM, S13_T_BODY, S13_T_NUC, S13_TARGETS };

static pvr_ptr_t target[S13_TARGETS], tex_blob, tex_burn, tex_ring;
static pvr_poly_hdr_t hdr_cone[2], hdr_add, hdr_clear;                       /* the targets' passes */
static pvr_poly_hdr_t hdr_floor, hdr_op, hdr_ghost;                          /* the screen's opaque list */
static pvr_poly_hdr_t hdr_burn, hdr_glow, hdr_ring, hdr_rim, hdr_body, hdr_nuc, hdr_tadd, hdr_tblend, hdr_haze, hdr_thumb;
static uint16_t rb[PHI_TW * PHI_TW] __attribute__((aligned(32)));
static float sample;

static struct {
    phi_dial_t d;
    float clock;                            /* free play's story time */
    float play_t0;                          /* PLAY ALL: the frame's clock when the caption's act began; -1 until its first frame */
    unsigned play_act;                      /* PLAY ALL: the act of the caption on screen */
    int paused;
    unsigned look_to;                       /* the look being faded to, from d.look_a */
    float fade_k;                           /* how far the fade has gone, 0 .. 1 */
    unsigned frames, live_band, live_wrong, live_n, live_unsure;
    int seam_black;                         /* the check's second case: membranes in black */
    unsigned dma_fail, rtt_fail;
} s13;

static const char *const s13_look_name[PHI_LOOKS] = { "STAINED", "FLUORESCENT", "PHASE" };
static const char *const s13_act_name[PHI_ACTS] = {
    "THE BREACH", "GERMS MULTIPLY", "THE ALARM", "STICKY WALLS", "THROUGH THE WALL", "THE HUNT",
    "TAGGED", "ENGULFED", "THE CLEAN-UP", "THE BILL", "HEALING", "NOT SHOWN",
};
static const char *const s13_act_line[PHI_ACTS] = {
    "focus by fog mode 2: each layer fades by its own depth",
    "germs: two blobs each, cut at a threshold: they pinch apart",
    "the alarm: rings from one bump texture, one number each",
    "the vessel: lining cells with dark seams; sticky spots light",
    "inside the wall the cell glows through: the X-ray order",
    "the membrane is the same blobs cut at a lower threshold",
    "tags settle on every germ that is still free",
    "engulf: two arms meet behind the germ; the threshold seals it",
    "a macrophage: one big set of blobs that grows as it eats",
    "the damage: a palette burn spreading from the colonies",
    "healing: the palette burn runs back, the mist lifts",
    "out of focus: the fog table moves the focal plane",
};

/* PLAY ALL's script: a the act, b the look */
static const ph_cue_t cue[] = {
    { 1,  PHI_LOOK_STAIN, 0, 0, { "A splinter breaks the skin. Germs from the", "surface now have a way in." } },
    { 2,  PHI_LOOK_STAIN, 0, 0, { "Bacteria split in two about every 20 minutes:", "one becomes thousands." } },
    { 3,  PHI_LOOK_STAIN, 0, 0, { "Guard cells sense the germs and call for help.", "Blood vessels open: red and swollen." } },
    { 4,  PHI_LOOK_STAIN, 0, 0, { "The lining of the vessel turns sticky.", "Passing white cells catch on it and roll." } },
    { 5,  PHI_LOOK_STAIN, 0, 0, { "A white cell sticks, flattens and squeezes", "through a gap in the wall." } },
    { 6,  PHI_LOOK_STAIN, 0, 0, { "It follows the germs' chemical trail, always", "moving up the stronger side." } },
    { 7,  PHI_LOOK_GLOW,  0, 0, { "Within minutes, proteins in the blood tag the germs", "with handles the white cell can grab." } },
    { 8,  PHI_LOOK_GLOW,  0, 0, { "The white cell wraps its skin round a germ,", "seals it in a bubble and kills it." } },
    { 9,  PHI_LOOK_STAIN, 0, 0, { "Later, big slow cells (macrophages) eat the germs", "left over and the dead white cells." } },
    { 10, PHI_LOOK_STAIN, 0, 0, { "The bill: swelling, heat and pus, mostly dead", "white cells and fluid." } },
    { 11, PHI_LOOK_STAIN, 0, 0, { "The tissue heals. Some clues reach the lymph", "nodes, so next time the reply is faster." } },
    { 12, PHI_LOOK_STAIN, 0, 0, { "Not shown: T and B cells, clotting, pain nerves", "and many other helpers." } },
};

static void s13_fini(void) {
    unsigned i;

    for (i = 0; i < S13_TARGETS; i++) { if (target[i]) pvr_mem_free(target[i]); target[i] = NULL; }
    if (tex_blob) pvr_mem_free(tex_blob);
    if (tex_burn) pvr_mem_free(tex_burn);
    if (tex_ring) pvr_mem_free(tex_ring);
    tex_blob = tex_burn = tex_ring = NULL;
}

/* an untextured header for the screen's translucent list, depth GEQUAL with no write: blended or added */
static void tr_col(pvr_poly_hdr_t *hd, int add) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = add ? PVR_BLEND_ONE : PVR_BLEND_INVSRCALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(hd, &cxt);
}

/* the burn's texture under one palette bank: blended (the damage) or added (the glow) */
static void burn_hdr(pvr_poly_hdr_t *hd, unsigned bank, int add) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(bank) | PVR_TXRFMT_TWIDDLED,
                     PHI_BURN_TEX, PHI_BURN_TEX, tex_burn, PVR_FILTER_BILINEAR);
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = add ? PVR_BLEND_ONE : PVR_BLEND_INVSRCALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(hd, &cxt);
}

static int s13_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned i;

    for (i = 0; i < S13_TARGETS; i++) target[i] = NULL;
    tex_blob = tex_burn = tex_ring = NULL;
    if (!phi_init()) return 0;
    for (i = 0; i < S13_TARGETS; i++) target[i] = pvr_mem_malloc(PHI_TW * PHI_TW * 2u);
    tex_blob = pvr_mem_malloc(SH4DER_BLOBS_TEX * SH4DER_BLOBS_TEX);
    tex_burn = pvr_mem_malloc(PHI_BURN_TEX * PHI_BURN_TEX);
    tex_ring = pvr_mem_malloc(sizeof phi_ring_tex);
    for (i = 0; i < S13_TARGETS; i++) if (!target[i]) { s13_fini(); return 0; }
    if (!tex_blob || !tex_burn || !tex_ring) { s13_fini(); return 0; }
    pvr_txr_load_ex(phi_btex, tex_blob, SH4DER_BLOBS_TEX, SH4DER_BLOBS_TEX, PVR_TXRLOAD_8BPP);   /* twiddled as it loads */
    pvr_txr_load_ex(phi_burn_idx, tex_burn, PHI_BURN_TEX, PHI_BURN_TEX, PVR_TXRLOAD_8BPP);
    pvr_txr_load(phi_ring_tex, tex_ring, sizeof phi_ring_tex);                                   /* twiddled as written */
    sample = (PVR_GET(PVR_HALF_OFFSET) & 1u) ? 0.5f : 0.0f;

    sh4der_cells_hdr(&hdr_cone[0], 0);
    sh4der_cells_hdr(&hdr_cone[1], 1);
    sh4der_blobs_hdr_add(&hdr_add, tex_blob, SH4DER_BLOBS_TEX, SH4DER_BLOBS_BANK);
    sh4der_pvrx_clear_hdr(&hdr_clear, PVR_LIST_OP_POLY);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PHI_TW, PHI_TW, target[S13_T_CELLS], PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    pvr_poly_compile(&hdr_floor, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the vessel, the crack, the eyepiece */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    pvr_poly_compile(&hdr_op, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* a white cell's outline, only where the wall is in front of it */
    cxt.gen.culling = PVR_CULLING_NONE;
    if (!sh4der_xray_cxt(&cxt, SH4DER_XRAY_HIDDEN)) { s13_fini(); return 0; }
    pvr_poly_compile(&hdr_ghost, &cxt);

    burn_hdr(&hdr_burn, S13_BANK_BURN, 0);
    burn_hdr(&hdr_glow, S13_BANK_GLOW, 1);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_BUMP | PVR_TXRFMT_TWIDDLED, SH4DER_RIPPLE_TEX, SH4DER_RIPPLE_TEX, tex_ring, PVR_FILTER_BILINEAR);
    cxt.gen.specular = 1;                   /* the rings blended, not added, so they show on a pale slide too */
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_INVSRCALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_ring, &cxt);
    sh4der_blobs_hdr_show(&hdr_rim, target[S13_T_RIM], PHI_TW, PHI_TW, PVR_FILTER_BILINEAR, 1);
    sh4der_blobs_hdr_show(&hdr_body, target[S13_T_BODY], PHI_TW, PHI_TW, PVR_FILTER_BILINEAR, 0);
    sh4der_blobs_hdr_show(&hdr_nuc, target[S13_T_NUC], PHI_TW, PHI_TW, PVR_FILTER_BILINEAR, 1);
    tr_col(&hdr_tadd, 1);
    tr_col(&hdr_tblend, 0);
    sh4der_fogcurve_sheet_hdr(&hdr_haze, 0, PVR_DEPTHCMP_GEQUAL);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PHI_TW, PHI_TW, target[S13_T_CELLS], PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_thumb, &cxt);
    {                                       /* every header, or the scene does not run (and gives its memory back) */
        const pvr_poly_hdr_t *const all[] = { &hdr_cone[0], &hdr_cone[1], &hdr_add, &hdr_clear, &hdr_floor, &hdr_op, &hdr_ghost,
                                              &hdr_burn, &hdr_glow, &hdr_ring, &hdr_rim, &hdr_body, &hdr_nuc, &hdr_tadd, &hdr_tblend,
                                              &hdr_haze, &hdr_thumb };

        for (i = 0; i < sizeof all / sizeof all[0]; i++)
            if (!sh4der_poly_hdr_ok((const uint32_t *)all[i])) { s13_fini(); return 0; }
    }
    return 1;
}

static void bg(uint32_t rgb) {
    pvr_set_bg_color((float)((rgb >> 16) & 255u) / 255.0f, (float)((rgb >> 8) & 255u) / 255.0f, (float)(rgb & 255u) / 255.0f);
}

static void s13_enter(int mode) {
    memset(&s13, 0, sizeof s13);
    s13.d.look_a = s13.d.look_b = s13.look_to = PHI_LOOK_STAIN;
    s13.d.view = PHI_VIEW_ALL;
    s13.d.look_k = s13.fade_k = 1.0f;
    s13.paused = 0;
    (void)mode;
    vid_set_dithering(false);               /* the read-back must hold the targets' bits, not a dither of them */
    ph_wait_idle();
    sh4der_blobs_palette(SH4DER_BLOBS_BANK, SH4DER_BLOBS_SMOOTH);   /* also sets the palette format to ARGB8888 */
}

static void s13_leave(void) {
    vid_set_dithering(true);
    ph_wait_idle();
    bg(0x000000u);
}

/* a fade to another look: from the look most of the screen shows now */
static void start_look(unsigned look) {
    if (look == s13.look_to) return;
    if (s13.fade_k >= 0.5f) s13.d.look_a = s13.look_to;
    s13.look_to = look;
    s13.fade_k = 0.0f;
}

static void s13_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    s13.play_act = (now->a ? now->a - 1u : 0u) % PHI_ACTS;
    s13.play_t0 = -1.0f;                    /* the act starts with the next frame */
    if (!before) { s13.d.look_a = s13.d.look_b = s13.look_to = now->b % PHI_LOOKS; s13.fade_k = 1.0f; return; }
    start_look(now->b % PHI_LOOKS);
}

static void s13_key(unsigned hit) {
    const unsigned act = phi_act_of(s13.clock);

    if (hit & CONT_A) s13.paused = !s13.paused;
    if (hit & CONT_X) start_look((s13.look_to + 1u) % PHI_LOOKS);
    if (hit & CONT_Y) s13.d.view = (s13.d.view + 1u) % PHI_VIEWS;
    if (hit & CONT_DPAD_RIGHT) s13.clock = act + 1u < PHI_ACTS - 1u ? phi_act_t[act + 1u] : 0.0f;
    if (hit & CONT_DPAD_LEFT) s13.clock = s13.clock - phi_act_t[act] > 1.0f || act == 0u ? phi_act_t[act] : phi_act_t[act - 1u];
    if ((hit & CONT_DPAD_UP) && s13.d.focus < 0.6f) s13.d.focus += 0.05f;
    if ((hit & CONT_DPAD_DOWN) && s13.d.focus > -0.3f) s13.d.focus -= 0.05f;
}

/* the top line fits the 64 columns at its longest: "13 BIO INVADER  5 THROUGH THE WALL  FLUORESCENT  TISSUE  STOPPED" */
static void s13_hud(char *route, char *line, char *dials) {
    static const char *const vname[PHI_VIEWS] = { "", "  TISSUE", "  CELLS" };
    const unsigned act = phi_f.act % PHI_ACTS;

    snprintf(route, PH_LINE + 1u, "13 BIO INVADER  %u %s  %s%s%s", act + 1u, s13_act_name[act], s13_look_name[s13.look_to % PHI_LOOKS],
             vname[s13.d.view % PHI_VIEWS], s13.paused ? "  STOPPED" : "");
    if (s13.d.view == PHI_VIEW_TISSUE)     snprintf(line, PH_LINE + 1u, "cones and the fog table: membranes and nuclei from 1/w");
    else if (s13.d.view == PHI_VIEW_CELLS) snprintf(line, PH_LINE + 1u, "blobs cut at 3 thresholds: membrane, body and nucleus");
    else                                   snprintf(line, PH_LINE + 1u, "%s", s13_act_line[act]);
    snprintf(dials, PH_LINE + 1u, "focus %.2f  read back: %u of %u off, %u too close", (double)phi_f.zf, s13.live_wrong, s13.live_n, s13.live_unsure);
}

/* the tissue's map: every cone into its target, with the seam table's fog unless the cones show their numbers */
static int cells_pass(int fog) {
    if (ph_scene_begin_rtt(target[S13_T_CELLS], PHI_TW, PHI_TW, PHI_TW) < 0) { s13.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_cone[fog], phi_cpoly, phi_ncpoly, phi_cone, 0u);
    pvr_list_finish();
    ph_scene_finish();
    return 1;
}

/* one blob target: its alpha cleared to 0, the blobs added up, the threshold set for its render only. The register
   also sets the pack mode, so it changes only while no render runs, and goes back before the next render */
static int blob_pass(pvr_ptr_t t, const ph_poly_t *poly, unsigned n, const sh4der_sqsend_rec_t *rec, unsigned threshold) {
    uint32_t saved;

    if (ph_scene_begin_rtt(t, PHI_TW, PHI_TW, PHI_TW) < 0) { s13.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    (void)sh4der_pvrx_clear(&hdr_clear, 0.0f, 0.0f, (float)PHI_TW, (float)PHI_TW, 0u);
    pvr_list_finish();
    if (n) {                                /* with no blobs (the tissue alone) the finish sends KallistiOS's blank list */
        pvr_list_begin(PVR_LIST_TR_POLY);
        ph_send(&hdr_add, poly, n, rec, 0u);
        pvr_list_finish();
    }
    ph_wait_render_done();                  /* no render runs while the register changes */
    saved = sh4der_blobs_threshold_begin(threshold);
    ph_scene_finish();
    ph_wait_idle();
    sh4der_blobs_threshold_end(saved);
    return 1;
}

/* the burn's two banks (only while no render runs: a palette changed under a render changes that render) */
static void load_burn(void) {
    unsigned i;

    for (i = 0; i < 256u; i++) {
        pvr_set_pal_entry(S13_BANK_BURN * 256u + i, phi_f.pal[0][i]);
        pvr_set_pal_entry(S13_BANK_GLOW * 256u + i, phi_f.pal[1][i]);
    }
}

/* rows y0 .. y1 - 1 of a target to the same rows of rb (the PVR idle); 0 when they did not come */
static int read_rows(unsigned which, unsigned y0, unsigned y1) {
    const uint64_t a = timer_us_gettime64();
    const uint32_t row = PHI_TW * 2u;       /* 512 bytes, a multiple of 32 */

    if (sh4der_pvrx_vram_download(&rb[y0 * PHI_TW], (pvr_ptr_t)((uint8_t *)target[which] + y0 * row), (y1 - y0) * row,
                                  SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s13.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    return 1;
}

static int read_target(unsigned which) { return read_rows(which, 0u, PHI_TW); }

/* the bodies' alpha bits in rows y0 .. y1 - 1 against the expected ones every `step` pixels: wrong, too close to call,
   measured */
static void measure_body(unsigned step, unsigned y0, unsigned y1, unsigned *wrong, unsigned *unsure_n, unsigned *n) {
    unsigned x, y;

    *wrong = *unsure_n = *n = 0u;
    for (y = y0 + step / 2u; y < y1; y += step)
        for (x = step / 2u; x < PHI_TW; x += step) {
            int unsure;
            const int want = phi_model_bit(PHI_THR_BODY, x, y, sample, &unsure, NULL);

            if (unsure) { (*unsure_n)++; continue; }
            (*n)++;
            if ((int)(rb[y * PHI_TW + x] >> 15) != want) (*wrong)++;
        }
}

/* the tissue's map against the expected one every `step` pixels: off by more than `codes` in green (red counted in
   green's steps), the worst difference, the pixels left out because they lie on a border between cones, the pixels
   measured */
static void measure_cells(unsigned step, int fog, unsigned codes, unsigned *wrong, unsigned *worst, unsigned *close_n, unsigned *n) {
    unsigned x, y;

    *wrong = *worst = *close_n = *n = 0u;
    for (y = step / 2u; y < PHI_TW; y += step)
        for (x = step / 2u; x < PHI_TW; x += step) {
            int border, none;
            const uint16_t m = phi_model_cell(&s13.d, fog, s13.seam_black ? 0u : phi_f.c[PHI_C_SEAM], x, y, sample, S13_MARGIN_PX, &border, &none);
            const unsigned a = (rb[y * PHI_TW + x] >> 5) & 63u, b = (m >> 5) & 63u, ra = rb[y * PHI_TW + x] >> 11, rm = m >> 11;
            const unsigned dg = a > b ? a - b : b - a, dr = ra > rm ? ra - rm : rm - ra;
            const unsigned d = dg > 2u * dr ? dg : 2u * dr;

            if (border || none) { (*close_n)++; continue; }
            (*n)++;
            if (d > *worst) *worst = d;
            if (d > codes) (*wrong)++;
        }
}

static void thumb(const pvr_poly_hdr_t *hd, float y0, int offset) {
    const float x1 = 634.0f, x0 = x1 - 96.0f, y1 = y0 + 96.0f;
    pvr_vertex_t v[4];
    unsigned i;

    pvr_prim((void *)hd, sizeof *hd);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x1 : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = 9.0f;
        v[i].u = (i & 1u) ? 1.0f : 0.0f;
        v[i].v = (i & 2u) ? 1.0f : 0.0f;
        v[i].argb = offset ? 0xff000000u : 0xffffffffu;
        v[i].oargb = offset ? 0xff000000u | phi_f.c[PHI_C_MEMBRANE] : 0u;
    }
    pvr_prim(v, sizeof v);
}

static void thumbs(void) {
    ph_rect(&ph_hdr_blend, 534.0f, 52.0f, 638.0f, 256.0f, 8.0f, 0xc0101018u);
    thumb(&hdr_thumb, 56.0f, 0);
    thumb(&hdr_body, 156.0f, 0);
}

/* the story's time for this frame: PLAY ALL's clock, or free play's own (stopped by A, looping before the last card) */
static float story_time(float t, float dt, int mode) {
    if (mode != PH_MODE_FREE) {             /* PLAY ALL: the caption's act from its start; its last picture is held until A */
        float st, end;

        if (s13.play_t0 < 0.0f) s13.play_t0 = t;
        st = phi_act_t[s13.play_act] + (t - s13.play_t0);
        end = phi_act_t[s13.play_act + 1u] - 0.001f;
        return st < end ? st : end;
    }
    if (!s13.paused) s13.clock += dt;
    if (s13.clock >= PHI_LOOP_S) s13.clock -= PHI_LOOP_S;
    if (s13.clock < 0.0f) s13.clock = 0.0f;
    return s13.clock;
}

static void s13_frame(float t, float dt, int mode) {
    const int ids = s13.d.ids;
    float st;
    int drawn;

    st = story_time(t, dt, mode);
    s13.fade_k = sh4der_sat_(s13.fade_k + dt * (1.0f / S13_FADE_S));
    if (s13.fade_k >= 1.0f) s13.d.look_a = s13.look_to;
    s13.d.look_b = s13.look_to;
    s13.d.look_k = s13.fade_k;
    phi_build(st, &s13.d);                  /* while the last frame's render still runs */

    ph_wait_idle();                         /* the fog table, the palette and the background change only between renders */
    sh4der_fogcurve_load(phi_seam_tbl, PHI_SEAM_FAR, s13.seam_black ? 0u : phi_f.c[PHI_C_SEAM]);
    bg(s13.seam_black ? 0u : phi_f.c[PHI_C_SEAM]);
    load_burn();
    drawn = cells_pass(ids != 1);
    drawn = blob_pass(target[S13_T_RIM], phi_bpoly, phi_nbody, phi_brec, PHI_THR_RIM) && drawn;
    drawn = blob_pass(target[S13_T_BODY], phi_bpoly, phi_nbody, phi_brec, PHI_THR_BODY) && drawn;
    drawn = blob_pass(target[S13_T_NUC], phi_nupoly, phi_nnuc, phi_nrec, PHI_THR_NUC) && drawn;
    if (!drawn) ph_wait_idle();             /* a refused pass skipped its waits: the passes before it may still render */
    sh4der_fogcurve_load(phi_f.haze_tbl, PHI_HAZE_FAR, phi_f.haze_rgb);
    bg(0x000000u);
    if (drawn && mode != PH_MODE_CHECK && ph_tech && s13.frames % S13_READ_EVERY == 1u) {
        const unsigned y0 = (s13.live_band++ % (PHI_TW / S13_BAND_ROWS)) * S13_BAND_ROWS;

        if (read_rows(S13_T_BODY, y0, y0 + S13_BAND_ROWS))
            measure_body(S13_LIVE_STEP, y0, y0 + S13_BAND_ROWS, &s13.live_wrong, &s13.live_unsure, &s13.live_n);
    }
    s13.frames++;

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_floor, phi_poly, phi_npoly, phi_v, PHI_P_FLOOR);
    ph_send(&hdr_op, phi_poly, phi_npoly, phi_v, PHI_P_OP);
    ph_send(&hdr_ghost, phi_poly, phi_npoly, phi_v, PHI_P_GHOST);
    ph_send(&hdr_op, phi_poly, phi_npoly, phi_v, PHI_P_EYE);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    ph_send(&hdr_burn, phi_poly, phi_npoly, phi_v, PHI_P_BURN);
    ph_send(&hdr_glow, phi_poly, phi_npoly, phi_v, PHI_P_GLOW);
    ph_send(&hdr_ring, phi_rpoly, phi_nrpoly, phi_rv, 0u);
    ph_send(&hdr_rim, phi_poly, phi_npoly, phi_v, PHI_P_RIM);
    ph_send(&hdr_body, phi_poly, phi_npoly, phi_v, PHI_P_BODY);
    ph_send(&hdr_nuc, phi_poly, phi_npoly, phi_v, PHI_P_NUC);
    ph_send(&hdr_tadd, phi_poly, phi_npoly, phi_v, PHI_P_ADD);
    ph_send(&hdr_tblend, phi_poly, phi_npoly, phi_v, PHI_P_BLEND);
    ph_send(&hdr_haze, phi_poly, phi_npoly, phi_v, PHI_P_HAZE);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) thumbs();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

enum { CK_IDS, CK_SEAMS, CK_BODY };

typedef struct {
    float t; unsigned kind; const char *what;
    unsigned n, close_n, wrong, worst;
    int pass;
} ck_case_t;

static ck_case_t ck[3] = {
    { 20.0f, CK_IDS,   "map, which cone",  0, 0, 0, 0, 0 },
    { 20.0f, CK_SEAMS, "map, seams",       0, 0, 0, 0, 0 },
    { 46.0f, CK_BODY,  "bodies, alpha",    0, 0, 0, 0, 0 },
};
static unsigned ck_dma_fail, ck_rtt_fail;

static void s13_check(void) {
    const phi_dial_t keep = s13.d;
    const unsigned keep_to = s13.look_to;
    const float keep_k = s13.fade_k;
    unsigned c, f;

    s13.dma_fail = s13.rtt_fail = 0u;
    for (c = 0; c < 3u; c++) {
        ck_case_t *q = &ck[c];
        const unsigned dma0 = s13.dma_fail, rtt0 = s13.rtt_fail;

        s13.d.look_a = s13.d.look_b = s13.look_to = PHI_LOOK_STAIN;
        s13.d.look_k = s13.fade_k = 1.0f;
        s13.d.view = PHI_VIEW_ALL;
        s13.d.focus = 0.0f;
        s13.d.ids = q->kind == CK_IDS ? 1 : q->kind == CK_SEAMS ? 2 : 0;
        s13.seam_black = q->kind == CK_SEAMS;
        for (f = 0; f < 2u; f++) {
            ph_frame_wait();
            s13_frame(q->t, 0.0f, PH_MODE_CHECK);
        }
        ph_wait_idle();
        q->n = q->close_n = q->wrong = q->worst = 0u;
        if (q->kind == CK_BODY) { if (read_target(S13_T_BODY)) measure_body(2u, 0u, PHI_TW, &q->wrong, &q->close_n, &q->n); }
        else if (read_target(S13_T_CELLS))
            measure_cells(2u, q->kind == CK_SEAMS, q->kind == CK_SEAMS ? S13_CODES_OK : 0u, &q->wrong, &q->worst, &q->close_n, &q->n);
        q->pass = q->n > 0u && q->wrong == 0u && s13.dma_fail == dma0 && s13.rtt_fail == rtt0;
        ph_ui.check_pass[c] = (unsigned)q->pass;
    }
    ck_dma_fail = s13.dma_fail;
    ck_rtt_fail = s13.rtt_fail;
    ph_ui.check_n = 3u;
    ph_ui.check_done = 1u;
    s13.d = keep;
    s13.look_to = keep_to;
    s13.fade_k = keep_k;
    s13.seam_black = 0;
}

/* every line fits the result page's 64 columns */
static void s13_report(void) {
    unsigned c;

    ph_say("BIO INVADER: three hidden pictures the PVR drew, read back by");
    ph_say("DMA and compared at every other pixel with the expected result");
    ph_say("worked out on the SH-4.");
    ph_say("Map, which cone: each cone of the tissue in its own colour, no");
    ph_say("fog. Each pixel must name the cone nearest it, exactly.");
    ph_say("Map, seams: white cones in black fog. The membranes and nuclei");
    ph_say("must be within %u green codes (of 63) of the fog table, read as", S13_CODES_OK);
    ph_say("the chip reads it. Pixels within %.1f of a border between two", (double)S13_MARGIN_PX);
    ph_say("cones are too close to call in both map cases.");
    ph_say("Bodies, alpha: each pixel's alpha bit must equal the blobs' sum");
    ph_say("against the threshold %u. A sum within 2 levels, plus one per", PHI_THR_BODY);
    ph_say("blob, is too close to call. Pixel sample at +%.1f.", (double)sample);
    ph_say(" ");
    ph_say("case               pixels  close  wrong  worst");
    for (c = 0; c < 3u; c++) {
        const ck_case_t *q = &ck[c];

        ph_say("%-17s %7u %6u %6u %6u  %s", q->what, q->n, q->close_n, q->wrong, q->worst, q->pass ? "PASS" : "FAIL");
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_bio = {
    "13 BIO INVADER", "white cells hunt germs: six PVR tricks at once",
    "A stop  X look  Y layers  <> act  ^v focus",
    cue, sizeof cue / sizeof cue[0],
    s13_init, s13_fini, s13_enter, s13_leave, s13_cue_to, s13_key, s13_hud, s13_frame, s13_check, s13_report,
};
