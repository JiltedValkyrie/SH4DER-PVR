/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 9 (NEON STREET: the colour clamp and the blends) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A neon street at night, driven down on rails (demo/pvrhacks/ph_clamp.h). Every street polygon has the colour clamp
 * on (include/sh4der_clampblend.h): two registers hold a floor and a ceiling for A, R, G and B, and the chip holds each
 * pixel's colour between them before it blends. A preset sets them, between renders only, faded from one preset to the
 * next over S9_FADE_S seconds:
 *
 *   - the film print lifts every black to 0.08 and softens every white to 0.92;
 *   - a floor per channel tints every black (indigo), or lifts red alone (red shadows);
 *   - the cars' shadows are black, blended by their alpha, with the clamp on: the colour floor tints them and the alpha
 *     ceiling stops them short of black.
 *
 * The glows are screen-blended (one, 1 - the glow): where they overlap they approach white and never clip; added
 * instead, they clip to flat patches; the roulette steps them through all 64 pairs of factors. Over the street a
 * layer: a bright pass by subtraction (invert, add a grey, invert: only what is brighter than the grey is left), or a
 * one-frame negative on every second beat.
 *
 * Top right: a grey ramp plain, through the clamp, and under a black shade through the clamp, at the preset of the
 * moment. Every 2 seconds one case of the check is drawn into a 256 x 256 target, read back and compared to the bit with
 * the expected result worked out on the SH-4 (the dials line). The check: the same, in three cases.
 *
 * Keys: X the clamp preset; Y the glows' blend; left and right the roulette's pair; A the layer; up and down the bright
 * pass's level.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_clamp.h"
#include "sh4der_guard.h"
#include "sh4der_pvrx.h"

#define S9_READ_EVERY 120u                  /* frames between read-backs outside the check, with the breakdowns on */
#define S9_FADE_S     0.6f                  /* seconds from one clamp preset to the next */
#define S9_LAYER_Z    3.0f                  /* the full-screen layers: nearer than the street, farther than the overlay */
#define S9_BRIGHT_MAX 0.62f                 /* the bright pass's level at the end of its PLAY ALL ramp */
#define S9_PAIR_HZ    1.6f                  /* the roulette's steps per second in PLAY ALL */

static const char *const glow_name[PHC_GLOWS] = { "SCREEN GLOW", "ADDED GLOW", "ROULETTE" };
static const char *const case_name[PHC_CK_N] = { "clamp ramp", "screen", "subtract" };

static pvr_ptr_t target;
static pvr_poly_hdr_t hdr_world, hdr_op_plain, hdr_tr_plain, hdr_tr_clamp, hdr_shade, hdr_screen, hdr_add, hdr_pair;
static uint16_t rb[PHC_TW * PHC_TW] __attribute__((aligned(32))), rb2[PHC_TW * PHC_TW] __attribute__((aligned(32)));
static uint16_t want_row[PHC_TW];         /* the expected colours of the row being compared */

/* one read-back against the expected result: the wrong pixels and the first of them, and three ways to tell where a
   wrong pixel comes from: a second download that differs from the first (the copy, not the picture), the marker the
   buffer was filled with still there after the download (a part never written), and a wrong pixel that is right when
   read from video memory directly by the SH-4 (again the copy) */
typedef struct { unsigned n, wrong, fx, fy; uint16_t want, got; unsigned again, mark, direct; } s9_read_t;

#define S9_MARK 0x5aa5u                     /* rb's fill before each download */

static struct {
    phc_dial_t d;
    unsigned from;                          /* the preset the clamp fades from */
    float fade;                             /* 0 .. 1 of the way from `from` to d.clamp */
    uint32_t lo, hi;                        /* what the registers hold now */
    unsigned pair_hdr;                      /* the pair hdr_pair was compiled for */
    unsigned pair0;                         /* the roulette's first pair in PLAY ALL */
    float cue_t;                            /* when the cue of the moment began */
    unsigned frames, live_case;
    s9_read_t live;
    unsigned dma_fail, rtt_fail, glow_drop;
} s9;

/* PLAY ALL's script: a the clamp preset, b the glows' blend, c the layer, d the roulette's first pair */
static const ph_cue_t cue[] = {
    { PHC_CLAMP_OFF,    PHC_GLOW_ADD,      PHC_LAYER_NONE,     0u, { "Neon glows added the usual way.", "Where they overlap, they go flat white." } },
    { PHC_CLAMP_OFF,    PHC_GLOW_SCREEN,   PHC_LAYER_NONE,     0u, { "The screen blend mixes the glow with the street.", "Blended this way, the glow never goes flat." } },
    { PHC_CLAMP_FILM,   PHC_GLOW_SCREEN,   PHC_LAYER_NONE,     0u, { "The colour clamp: each pixel is kept between a", "dark floor and a bright ceiling." } },
    { PHC_CLAMP_INDIGO, PHC_GLOW_SCREEN,   PHC_LAYER_NONE,     0u, { "One floor for each colour: every black in the", "street becomes a dark indigo." } },
    { PHC_CLAMP_RED,    PHC_GLOW_SCREEN,   PHC_LAYER_NONE,     0u, { "Only red is lifted, so the shadows are red,", "never black." } },
    { PHC_CLAMP_FILM,   PHC_GLOW_SCREEN,   PHC_LAYER_BRIGHT,   0u, { "Three layers take away: invert, add grey, invert.", "Only the brightest neon light is left." } },
    { PHC_CLAMP_FILM,   PHC_GLOW_ROULETTE, PHC_LAYER_NONE,     9u, { "Blend roulette: the glows cycle through 64", "ways of mixing the colours." } },
    { PHC_CLAMP_INDIGO, PHC_GLOW_SCREEN,   PHC_LAYER_NEGATIVE, 0u, { "On every second beat, one frame turns the street", "into a negative." } },
    { PHC_CLAMP_FILM,   PHC_GLOW_SCREEN,   PHC_LAYER_NONE,     0u, { "Back to the street: the colour grade, the glows", "and the cars, all together." } },
};

static void s9_fini(void) {
    if (target) pvr_mem_free(target);
    target = NULL;
}

static void pair_compile(unsigned pair) {
    sh4der_clampblend_hdr(&hdr_pair, PVR_LIST_TR_POLY, (pair >> 3) & 7u, pair & 7u, 0);
    s9.pair_hdr = pair & 63u;
}

static int s9_init(void) {
    target = NULL;
    if (!phc_init()) return 0;

    sh4der_clampblend_hdr(&hdr_world, PVR_LIST_OP_POLY, 0u, 0u, 1);          /* the street, through the clamp */
    sh4der_clampblend_hdr(&hdr_op_plain, PVR_LIST_OP_POLY, 0u, 0u, 0);       /* the check's plain cells */
    sh4der_clampblend_hdr(&hdr_tr_plain, PVR_LIST_TR_POLY, SH4DER_CLAMPBLEND_ONE, SH4DER_CLAMPBLEND_ZERO, 0);
    sh4der_clampblend_hdr(&hdr_tr_clamp, PVR_LIST_TR_POLY, SH4DER_CLAMPBLEND_ONE, SH4DER_CLAMPBLEND_ZERO, 1);
    (void)sh4der_clampblend_hdr_named(&hdr_shade, SH4DER_CLAMPBLEND_SHADE, 1);
    (void)sh4der_clampblend_hdr_named(&hdr_screen, SH4DER_CLAMPBLEND_SCREEN, 0);
    (void)sh4der_clampblend_hdr_named(&hdr_add, SH4DER_CLAMPBLEND_ADD, 0);
    pair_compile(SH4DER_CLAMPBLEND_ONE * 8u + SH4DER_CLAMPBLEND_INV_OTHER);
    if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_world) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_op_plain) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_tr_plain) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_tr_clamp) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_shade) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_screen) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_add) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_pair))
        return 0;                           /* nothing held yet: a scene that cannot run is never given fini */
    target = pvr_mem_malloc(sizeof rb);
    return target != NULL;
}

/* the registers to (lo, hi), waiting first for any render that reads them */
static void regs_load(uint32_t lo, uint32_t hi) {
    if (lo == s9.lo && hi == s9.hi) return;
    ph_wait_idle();
    sh4der_clampblend_set(lo, hi);
    s9.lo = lo;
    s9.hi = hi;
}

static void s9_enter(int mode) {
    (void)mode;
    s9.d.clamp = PHC_CLAMP_FILM; s9.d.glow = PHC_GLOW_SCREEN; s9.d.layer = PHC_LAYER_NONE; s9.d.level = 0.4f;
    s9.d.pair = SH4DER_CLAMPBLEND_ONE * 8u + SH4DER_CLAMPBLEND_INV_OTHER;
    s9.from = s9.d.clamp; s9.fade = 1.0f; s9.pair0 = 0u; s9.cue_t = 0.0f;
    s9.frames = s9.live_case = s9.glow_drop = 0u;
    memset(&s9.live, 0, sizeof s9.live);
    ph_wait_idle();
    s9.lo = phc_preset[s9.d.clamp].floor; s9.hi = phc_preset[s9.d.clamp].ceil;
    sh4der_clampblend_set(s9.lo, s9.hi);
    vid_set_dithering(true);                /* on for the screen; the check turns it off for its own renders */
    pvr_set_bg_color(0.0f, 0.0f, 0.0f);
}

static void s9_leave(void) {
    ph_wait_idle();
    s9.lo = SH4DER_CLAMPBLEND_OPEN_FLOOR; s9.hi = SH4DER_CLAMPBLEND_OPEN_CEIL;
    sh4der_clampblend_set(s9.lo, s9.hi);
}

/* a new preset: the fade starts from whichever of the two presets the registers are nearer now */
static void clamp_to(unsigned preset) {
    if (preset == s9.d.clamp) return;
    if (s9.fade >= 0.5f) s9.from = s9.d.clamp;
    s9.d.clamp = preset % PHC_CLAMPS;
    s9.fade = 0.0f;
}

static void s9_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    if (before) clamp_to(now->a % PHC_CLAMPS);
    else { s9.d.clamp = s9.from = now->a % PHC_CLAMPS; s9.fade = 1.0f; }   /* the first cue starts on its grade */
    s9.d.glow = now->b % PHC_GLOWS;
    s9.d.layer = now->c % PHC_LAYERS;
    s9.pair0 = now->d & 63u;
    s9.d.pair = s9.pair0;
    s9.d.level = 0.0f;
    s9.cue_t = -1.0f;                       /* the first frame of the cue sets it, from the frame's clock */
}

static void s9_key(unsigned hit) {
    if (hit & CONT_X) clamp_to((s9.d.clamp + 1u) % PHC_CLAMPS);
    if (hit & CONT_Y) s9.d.glow = (s9.d.glow + 1u) % PHC_GLOWS;
    if (hit & (CONT_DPAD_LEFT | CONT_DPAD_RIGHT)) {
        s9.d.glow = PHC_GLOW_ROULETTE;
        s9.d.pair = (s9.d.pair + ((hit & CONT_DPAD_RIGHT) ? 1u : 63u)) & 63u;
    }
    if (hit & CONT_A) s9.d.layer = (s9.d.layer + 1u) % PHC_LAYERS;
    if (hit & (CONT_DPAD_UP | CONT_DPAD_DOWN)) {
        s9.d.layer = PHC_LAYER_BRIGHT;
        s9.d.level = sh4der_clamp_(s9.d.level + ((hit & CONT_DPAD_UP) ? 0.05f : -0.05f), 0.0f, 1.0f);
    }
}

static void s9_hud(char *route, char *line, char *dials) {
    const phc_preset_t *p = &phc_preset[s9.d.clamp % PHC_CLAMPS];

    if (s9.d.layer == PHC_LAYER_BRIGHT)
        snprintf(route, PH_LINE + 1u, "9 NEON STREET  %s  %s  BRIGHT %.2f", p->name, glow_name[s9.d.glow % PHC_GLOWS], (double)s9.d.level);
    else if (s9.d.layer == PHC_LAYER_NEGATIVE)
        snprintf(route, PH_LINE + 1u, "9 NEON STREET  %s  %s  BEAT", p->name, glow_name[s9.d.glow % PHC_GLOWS]);
    else
        snprintf(route, PH_LINE + 1u, "9 NEON STREET  %s  %s", p->name, glow_name[s9.d.glow % PHC_GLOWS]);
    if (s9.d.layer == PHC_LAYER_BRIGHT)
        snprintf(line, PH_LINE + 1u, "invert, add %.2f, invert: max(street - %.2f, 0)", (double)s9.d.level, (double)s9.d.level);
    else if (s9.d.layer == PHC_LAYER_NEGATIVE)
        snprintf(line, PH_LINE + 1u, "every second beat, one frame: white x (1 - street)");
    else if (s9.d.glow == PHC_GLOW_ROULETTE)
        snprintf(line, PH_LINE + 1u, "pair %2u: glow x %s + street x %s", s9.d.pair & 63u,
                 phc_src_name[(s9.d.pair >> 3) & 7u], phc_dst_name[s9.d.pair & 7u]);
    else if (s9.d.glow == PHC_GLOW_ADD)
        snprintf(line, PH_LINE + 1u, "glow x 1 + street x 1: held at 255, flat white");
    else
        snprintf(line, PH_LINE + 1u, "%s", p->says);
    if (!s9.live.n)
        snprintf(dials, PH_LINE + 1u, "read back every 2 s: the first one comes with the next frame");
    else if (s9.live.wrong)
        snprintf(dials, PH_LINE + 1u, "%s: %u off, %u,%u want %04x got %04x A%u M%u D%u", case_name[s9.live_case % PHC_CK_N],
                 s9.live.wrong, s9.live.fx, s9.live.fy, s9.live.want, s9.live.got, s9.live.again, s9.live.mark, s9.live.direct);
    else
        snprintf(dials, PH_LINE + 1u, "read back, %s: 0 of %u off the expected result", case_name[s9.live_case % PHC_CK_N], s9.live.n);
}

/* ---- the check: a case's cells and layers into the target, with the check's own floor and ceiling ---- */

static void check_cells(unsigned ck) {
    unsigned i, j;

    if (ck == PHC_CK_CLAMP) {
        for (j = 0; j < 3u; j++)
            for (i = 0; i < PHC_RAMP_N; i++)
                ph_rect(j == 1u ? &hdr_world : &hdr_op_plain, phc_edge(i, PHC_RAMP_N), phc_band_y[j], phc_edge(i + 1u, PHC_RAMP_N),
                        phc_band_y[j + 1u], 1.0f, 0xff000000u | phc_ramp(i) * 0x010101u);
    } else if (ck == PHC_CK_SCREEN) {
        for (i = 0; i < PHC_SCR_N; i++)
            ph_rect(&hdr_op_plain, phc_edge(i, PHC_SCR_N), 0.0f, phc_edge(i + 1u, PHC_SCR_N), (float)PHC_TW, 1.0f, 0xff000000u | phc_scr_under(i));
    } else {
        for (j = 0; j < PHC_SUB_ROWS; j++)
            for (i = 0; i < PHC_SUB_COLS; i++)
                ph_rect(&hdr_op_plain, phc_edge(i, PHC_SUB_COLS), phc_edge(j, PHC_SUB_ROWS), phc_edge(i + 1u, PHC_SUB_COLS),
                        phc_edge(j + 1u, PHC_SUB_ROWS), 1.0f, 0xff000000u | phc_sub_cell[j * PHC_SUB_COLS + i]);
    }
}

/* the translucent layers, at depths one after another so the sorted list keeps their order */
static void check_layers(unsigned ck) {
    const float tw = (float)PHC_TW;
    unsigned r;

    if (ck == PHC_CK_CLAMP) {
        ph_rect(&hdr_shade, 0.0f, phc_band_y[2], tw, tw, 2.0f, 0xff000000u);
    } else if (ck == PHC_CK_SCREEN) {
        for (r = 0; r < PHC_SCR_N; r++)
            ph_rect(&hdr_screen, 0.0f, phc_edge(r, PHC_SCR_N), tw, phc_edge(r + 1u, PHC_SCR_N), 2.0f, 0xff000000u | phc_scr_over(r));
    } else {
        ph_rect(&ph_hdr_invert, 0.0f, 0.0f, tw, tw, 2.0f, 0xffffffffu);
        ph_rect(&hdr_add, 0.0f, 0.0f, tw, tw, 2.01f, 0xff000000u | PHC_CK_SUB);
        ph_rect(&ph_hdr_invert, 0.0f, 0.0f, tw, tw, 2.02f, 0xffffffffu);
    }
}

static int check_pass(unsigned ck) {
    const uint32_t lo = s9.lo, hi = s9.hi;
    int ok = 1;

    ph_wait_idle();                         /* no render reads the registers while they change */
    vid_set_dithering(false);               /* the read-back must hold the blend's bits, not a dither of them */
    sh4der_clampblend_set(PHC_CK_FLOOR, PHC_CK_CEIL);
    if (ph_scene_begin_rtt(target, PHC_TW, PHC_TW, PHC_TW) < 0) { s9.rtt_fail++; ok = 0; }
    else {
        pvr_list_begin(PVR_LIST_OP_POLY);
        check_cells(ck);
        pvr_list_finish();
        pvr_list_begin(PVR_LIST_TR_POLY);
        check_layers(ck);
        pvr_list_finish();
        ph_scene_finish();
    }
    ph_wait_idle();
    vid_set_dithering(true);
    sh4der_clampblend_set(lo, hi);
    return ok;
}

/* the target downloaded into a buffer filled with S9_MARK first, and with `twice` (the check) a second time into
   another, to tell a bad copy from a bad picture; only the first download is timed. The read every 2 seconds downloads
   once, so it holds the frame up as little as it can */
static int read_target(int twice) {
    uint64_t a;
    unsigned i;

    pvr_wait_render_done();                 /* returns at once when no render is busy */
    for (i = 0; i < PHC_TW * PHC_TW; i++) rb[i] = S9_MARK;
    if (twice) for (i = 0; i < PHC_TW * PHC_TW; i++) rb2[i] = S9_MARK;
    a = timer_us_gettime64();
    if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s9.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    if (twice && sh4der_pvrx_vram_download(rb2, target, sizeof rb2, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s9.dma_fail++; return 0; }
    return 1;
}

/* every pixel of the read-back against the expected result, to the bit, a row at a time (phc_ck_row, worked out again
   only when the row of cells changes); the first wrong one kept; each wrong one also read straight from video memory
   by the SH-4 through the uncached area the target's address is in */
static void measure(unsigned ck, s9_read_t *r, int twice) {
    const volatile uint16_t *vram = (const volatile uint16_t *)target;
    unsigned x, y, key = ~0u;

    memset(r, 0, sizeof *r);
    for (y = 0; y < PHC_TW; y++) {
        const unsigned k = phc_ck_rowkey(ck, y, 0.5f);

        if (k != key) { key = k; phc_ck_row(ck, y, 0.5f, want_row); }
        for (x = 0; x < PHC_TW; x++) {
            const unsigned i = y * PHC_TW + x;
            const uint16_t got = rb[i], want = want_row[x];

            if (twice) r->again += rb2[i] != got;
            r->mark += got == S9_MARK && want != S9_MARK;
            if (got != want) {
                r->direct += vram[i] == want;
                if (r->wrong++ == 0u) { r->fx = x; r->fy = y; r->want = want; r->got = got; }
            }
            r->n++;
        }
    }
}

/* ---- the screen ---- */

/* the glows, each a core strip and a ring strip after one header; a glow too small to draw is left out */
static void glows_draw(const pvr_poly_hdr_t *hdr) {
    unsigned g;

    if (!phc_nglow) return;
    pvr_prim((void *)hdr, sizeof *hdr);
    for (g = 0; g < phc_nglow; g++) {
        const sh4der_sqsend_rec_t *r = &phc_glow[g * PHC_GLOW_RECS];
        const float a[3] = { r[0].x, r[0].y, 1.0f }, b[3] = { r[1].x, r[1].y, 1.0f }, c[3] = { r[2].x, r[2].y, 1.0f };

        if (!sh4der_tri_area_ok(a, b, c, 0.5f, SH4DER_GUARD_MIN_AREA2_PX)) { s9.glow_drop++; continue; }
        pvr_prim((void *)r, PHC_GLOW_RECS * sizeof r[0]);
    }
}

/* top right: the ramp plain, through the clamp, and under a black shade through the clamp */
static void thumb_draw(void) {
    const float x0 = 496.0f, y0 = 58.0f, w = 4.0f, h = 12.0f;
    unsigned i;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x0 + 32.0f * w + 4.0f, y0 + 3.0f * h + 4.0f, 7.0f, 0xf0101018u);
    for (i = 0; i < PHC_RAMP_N; i++) {
        const uint32_t g = 0xff000000u | phc_ramp(i) * 0x010101u;
        const float xa = x0 + w * (float)i, xb = xa + w;

        ph_rect(&hdr_tr_plain, xa, y0, xb, y0 + h, 8.0f, g);
        ph_rect(&hdr_tr_clamp, xa, y0 + h, xb, y0 + 2.0f * h, 8.0f, g);
        ph_rect(&hdr_tr_plain, xa, y0 + 2.0f * h, xb, y0 + 3.0f * h, 8.0f, g);
    }
    ph_rect(&hdr_shade, x0, y0 + 2.0f * h, x0 + 32.0f * w, y0 + 3.0f * h, 8.5f, 0xff000000u);
}

/* the dials that move by themselves: the clamp's fade, and in PLAY ALL the bright pass's ramp and the roulette */
static void dials_step(float t, float dt, int mode) {
    uint32_t lo, hi;

    if (s9.fade < 1.0f) s9.fade = sh4der_sat_(s9.fade + dt * (1.0f / S9_FADE_S));
    if (mode == PH_MODE_PLAY) {
        float k;

        if (s9.cue_t < 0.0f) s9.cue_t = t;
        ph_smooth_((t - s9.cue_t) * (1.0f / 2.5f), &k);
        if (s9.d.layer == PHC_LAYER_BRIGHT) s9.d.level = S9_BRIGHT_MAX * k;
        if (s9.d.glow == PHC_GLOW_ROULETTE)
            s9.d.pair = (s9.pair0 + (unsigned)sh4der_floor_((t - s9.cue_t) * S9_PAIR_HZ)) & 63u;
    }
    if (s9.d.glow == PHC_GLOW_ROULETTE && s9.d.pair != s9.pair_hdr) pair_compile(s9.d.pair);
    {
        float k;

        ph_smooth_(s9.fade, &k);
        phc_clamp_mix(s9.from, s9.d.clamp, k, &lo, &hi);
    }
    regs_load(lo, hi);
}

/* out of line: inlined into s9_check with its constant time, the SH-4 compiler can stop with an internal error at -O3
   with fast maths */
static __attribute__((noinline)) void s9_frame(float t, float dt, int mode) {
    const pvr_poly_hdr_t *glow = s9.d.glow == PHC_GLOW_ADD ? &hdr_add : s9.d.glow == PHC_GLOW_ROULETTE ? &hdr_pair : &hdr_screen;

    if (mode != PH_MODE_CHECK && ph_tech && s9.frames % S9_READ_EVERY == 0u) {
        s9.live_case = (s9.frames / S9_READ_EVERY) % PHC_CK_N;
        if (check_pass(s9.live_case) && read_target(0)) measure(s9.live_case, &s9.live, 0);
    }
    s9.frames++;
    dials_step(t, dt, mode);

    phc_build(t);
    if (s9.d.layer == PHC_LAYER_NEGATIVE) phc_glow_gain(phc_beat_gain(t));
    shz_xmtrx_load_4x4(&phc_f.mtx);
    ksma_pvr_project(phc_v.scr, phc_v.src, phc_nv_world);
    phc_after_project();

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_world, phc_poly, phc_npoly, phc_v.scr, PHC_P_SKY);
    ph_send(&hdr_world, phc_poly, phc_npoly, phc_v.scr, PHC_P_WORLD);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    ph_send(&hdr_shade, phc_poly, phc_npoly, phc_v.scr, PHC_P_SHADE);
    ph_send(&hdr_screen, phc_poly, phc_npoly, phc_v.scr, PHC_P_POOL);
    glows_draw(glow);
    if (s9.d.layer == PHC_LAYER_BRIGHT) {
        const unsigned g = (unsigned)(sh4der_sat_(s9.d.level) * 255.0f + 0.5f);

        ph_rect(&ph_hdr_invert, 0.0f, 0.0f, 640.0f, 480.0f, S9_LAYER_Z, 0xffffffffu);
        ph_rect(&hdr_add, 0.0f, 0.0f, 640.0f, 480.0f, S9_LAYER_Z + 0.01f, 0xff000000u | g * 0x010101u);
        ph_rect(&ph_hdr_invert, 0.0f, 0.0f, 640.0f, 480.0f, S9_LAYER_Z + 0.02f, 0xffffffffu);
    } else if (s9.d.layer == PHC_LAYER_NEGATIVE && phc_beat_flash(t))
        ph_rect(&ph_hdr_invert, 0.0f, 0.0f, 640.0f, 480.0f, S9_LAYER_Z, 0xffffffffu);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) thumb_draw();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

static s9_read_t ck[PHC_CK_N];
static unsigned ck_dma_fail, ck_rtt_fail;

static void s9_check(void) {
    const phc_dial_t keep = s9.d;
    unsigned c;

    s9.dma_fail = s9.rtt_fail = 0u;
    for (c = 0; c < PHC_CK_N; c++) {
        ph_frame_wait();
        s9_frame(3.0f, 0.0f, PH_MODE_CHECK);
        ph_wait_idle();
        memset(&ck[c], 0, sizeof ck[c]);
        if (check_pass(c) && read_target(1)) measure(c, &ck[c], 1);
        ph_ui.check_pass[c] = ck[c].n > 0u && ck[c].wrong == 0u && s9.dma_fail == 0u && s9.rtt_fail == 0u;
    }
    ck_dma_fail = s9.dma_fail;
    ck_rtt_fail = s9.rtt_fail;
    ph_ui.check_n = PHC_CK_N;
    ph_ui.check_done = 1u;
    s9.d = keep;
}

static void s9_report(void) {
    unsigned c;

    ph_say("NEON STREET: the PVR's clamp and blends against the expected");
    ph_say("result. Each case: flat cells drawn into a %u x %u target,", PHC_TW, PHC_TW);
    ph_say("layers over them, read back by DMA, every pixel against the");
    ph_say("result worked out on the SH-4, to the bit: the clamp");
    ph_say("(max(min(c, ceiling), floor) per channel), the 8-bit blend");
    ph_say("(255 counts as 256, each product shifted down 8, held at");
    ph_say("255), then the 565 pack.");
    ph_say("Clamp ramp: 32 greys as drawn, through the clamp, and under a");
    ph_say("black shade through it. Floor %02x %02x %02x, ceiling %02x %02x %02x,",
           (unsigned)(PHC_CK_FLOOR >> 16) & 255u, (unsigned)(PHC_CK_FLOOR >> 8) & 255u, (unsigned)PHC_CK_FLOOR & 255u,
           (unsigned)(PHC_CK_CEIL >> 16) & 255u, (unsigned)(PHC_CK_CEIL >> 8) & 255u, (unsigned)PHC_CK_CEIL & 255u);
    ph_say("alpha ceiling %02x: the deepest the shade may go.", (unsigned)(PHC_CK_CEIL >> 24));
    ph_say("Screen: 16 colours under 16 screen-blended colours.");
    ph_say("Subtract: 32 colours, invert, add %02x %02x %02x, invert.",
           (unsigned)(PHC_CK_SUB >> 16) & 255u, (unsigned)(PHC_CK_SUB >> 8) & 255u, (unsigned)PHC_CK_SUB & 255u);
    ph_say(" ");
    for (c = 0; c < PHC_CK_N; c++) {
        const s9_read_t *q = &ck[c];

        if (q->wrong) {
            ph_say("%-11s n %u  wrong %u  first %u,%u want %04x got %04x  FAIL", case_name[c], q->n, q->wrong, q->fx, q->fy,
                   q->want, q->got);
            ph_say("  second download differs %u, marker left %u, right read directly %u", q->again, q->mark, q->direct);
        } else
            ph_say("%-11s n %u  wrong 0  %s", case_name[c], q->n, q->n ? "PASS" : "FAIL");
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say("glows too small to send %u", s9.glow_drop);
    ph_say(" ");
}

const ph_scene_t ph_scene_clamp = {
    "9 NEON STREET", "a floor and a ceiling on every pixel, and the screen blend",
    "X clamp  Y glow  <> blend pair  A layer  ^v bright level",
    cue, sizeof cue / sizeof cue[0],
    s9_init, s9_fini, s9_enter, s9_leave, s9_cue_to, s9_key, s9_hud, s9_frame, s9_check, s9_report,
};
