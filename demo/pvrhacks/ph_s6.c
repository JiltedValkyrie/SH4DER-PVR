/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 6 (LIGHT RINGS: rain on a frozen pond) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * Rain on a frozen pond at dusk. Every drop leaves a set of ripples that runs out from where it landed and fades. The
 * PVR's bump unit draws the waves (include/sh4der_ripple.h):
 *
 *   1. At load, a 128 x 128 bump texture holds a pattern of rings: each texel's direction byte is its distance from
 *      the middle, a wave every 16 texels. Nothing writes it again.
 *   2. Each drop is a disc on the ice in the translucent list, with that texture. The bump unit gives each pixel a
 *      cosine of (the texel's phase - Q), with Q one number per polygon, taken from the drop's age: the crests sit
 *      where the phase equals Q, so as Q grows they run outward.
 *   3. The SH-4 sets only the disc's vertex alphas: a band that travels out from the middle and fades, so the waves
 *      show only inside it. The waves are added to the ice, pale cyan, scaled by the level.
 *
 * Top right: one disc of the pattern, flat, at full strength: the bump unit's own output. Every 2 seconds one texel row
 * of the pattern is drawn 1 : 1 into a small render target at 32 values of Q, read back and measured against the
 * expected result worked out on the SH-4 (the dials line). The check: the same, in three cases.
 *
 * Keys: A the travelling band; X the pattern (rings, spiral, stripes, two centres); Y point sampling with a short wave;
 * left and right the waves' speed; up and down the contrast.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include <ksma_fill.h>
#include "ph_frame.h"
#include "ph_rain.h"
#include "sh4der_pvrx.h"

#define S6_READ_EVERY 120u                  /* frames between read-backs outside the check, with the breakdowns on */
#define S6_CODES_OK   2u                    /* 6-bit codes the console's wave may sit off a true cosine */
#define S6_MARK       0x5aa5u               /* rb's fill before each download */

enum { S6_BAND_OFF = 1, S6_POINT = 2 };     /* a cue's flags */

static pvr_ptr_t tex[PHR_TEX_N], ice, target;
static pvr_poly_hdr_t hdr_ring[PHR_TEX_N][2], hdr_op, hdr_floor;   /* [pattern][filtered] */
static uint16_t rb[PHR_TW * PHR_CK_ROWS] __attribute__((aligned(32))), rb2[PHR_TW * PHR_CK_ROWS] __attribute__((aligned(32)));

/* one read-back: the largest difference, the same against the squared level, the pixels over S6_CODES_OK off and the
   first of them, how many were measured; and three ways to tell where a wrong pixel comes from: a second download
   that differs from the first, the marker still there after the download, a wrong pixel right when read from video
   memory directly by the SH-4 */
typedef struct { unsigned n, most, most_sq, wrong, fx, fy, again, mark, direct; } s6_read_t;

static struct {
    phr_dial_t d;
    unsigned frames;
    s6_read_t live;
    unsigned dma_fail, rtt_fail;
} s6;

/* PLAY ALL's script: a the speed + 8 (waves per second), b the contrast x 4, c the pattern, d the flags */
static const ph_cue_t cue[] = {
    { 11, 2, SH4DER_RIPPLE_CIRCLES, 0,           { "Rain falls on a frozen pond. Each drop makes", "rings that run out, from one fixed texture." } },
    { 11, 2, SH4DER_RIPPLE_CIRCLES, 0,           { "The chip reads one number per drop", "and moves its rings from that." } },
    { 11, 2, SH4DER_RIPPLE_CIRCLES, S6_BAND_OFF, { "Band off: the whole pond shows its waves at once.", "Without the band, the rings do not travel out." } },
    { 5,  2, SH4DER_RIPPLE_CIRCLES, S6_BAND_OFF, { "The number counts down: the waves run inward,", "back to the drop." } },
    { 8,  2, SH4DER_RIPPLE_CIRCLES, 0,           { "The number held: the waves stand still.", "Only the band moves across them." } },
    { 11, 4, SH4DER_RIPPLE_CIRCLES, 0,           { "Full contrast: hard bright bands with black", "troughs between them." } },
    { 11, 2, SH4DER_RIPPLE_SPIRAL,  S6_BAND_OFF, { "A spiral: the angle is added to the distance,", "so the rings turn round the drop." } },
    { 11, 2, SH4DER_RIPPLE_TWO,     S6_BAND_OFF, { "Two drops added together: still lines appear", "where their rings cancel out." } },
    { 11, 2, SH4DER_RIPPLE_STRIPES, S6_BAND_OFF, { "Stripes that tile: bars that scroll across", "each set of rings." } },
    { 11, 2, SH4DER_RIPPLE_CIRCLES, S6_POINT,    { "Smoothing off: each wave is only three texture", "dots wide, so the rings jump and shimmer." } },
    { 11, 2, SH4DER_RIPPLE_CIRCLES, 0,           { "Back to the rain on the pond.", "Next: a check of the picture." } },
};

/* 1 / PHR_TW, computed at load: the ripple check's reciprocal of the pattern side. */
static float phr_inv_tw;

static void s6_fini(void) {
    unsigned i;

    for (i = 0; i < PHR_TEX_N; i++) { if (tex[i]) pvr_mem_free(tex[i]); tex[i] = NULL; }
    if (ice) pvr_mem_free(ice);
    if (target) pvr_mem_free(target);
    ice = target = NULL;
}

static int s6_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned i, f;

    phr_inv_tw = shz_invf((float)PHR_TW);

    for (i = 0; i < PHR_TEX_N; i++) tex[i] = NULL;
    ice = target = NULL;
    if (!phr_init()) return 0;
    for (i = 0; i < PHR_TEX_N; i++) {
        tex[i] = pvr_mem_malloc(sizeof phr_tex[i]);
        if (!tex[i]) { s6_fini(); return 0; }
        /* twiddled already: a PVR DMA copy */
        if (sh4der_pvrx_txr_upload(tex[i], phr_tex[i], sizeof phr_tex[i]) != 0) {
            s6_fini();
            return 0;
        }
        for (f = 0; f < 2u; f++) sh4der_ripple_hdr(&hdr_ring[i][f], tex[i], PHR_TW, f ? PVR_FILTER_BILINEAR : PVR_FILTER_NONE);
    }
    ice = pvr_mem_malloc(sizeof phr_ice);
    target = pvr_mem_malloc(sizeof rb);
    if (!ice || !target) { s6_fini(); return 0; }
    if (sh4der_pvrx_txr_upload(ice, phr_ice, sizeof phr_ice) != 0) { s6_fini(); return 0; }

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky and the pines */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, PHR_IT, PHR_IT, ice, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.specular = PVR_SPECULAR_ENABLE;     /* the haze rides in the offset colour */
    cxt.txr.env = PVR_TXRENV_MODULATE;
    pvr_poly_compile(&hdr_floor, &cxt);
    return sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_ring[0][1]);
}

static void s6_enter(int mode) {
    (void)mode;
    s6.d.speed = 3.0f; s6.d.h = SH4DER_RIPPLE_CONTRAST; s6.d.pattern = SH4DER_RIPPLE_CIRCLES; s6.d.band = 1; s6.d.point = 0;
    s6.frames = 0u;
    KSMA_ZERO_OBJECT(&s6.live);
    vid_set_dithering(false);               /* the read-back must hold the levels, not a dither of them */
    pvr_set_bg_color(0.0f, 0.0f, 0.0f);     /* the check target's background: black */
}

static void s6_leave(void) {
    vid_set_dithering(true);
}

static void s6_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    (void)before;
    s6.d.speed = (float)now->a - 8.0f;
    s6.d.h = (float)now->b * 0.25f;
    s6.d.pattern = now->c;
    s6.d.band = !(now->d & S6_BAND_OFF);
    s6.d.point = (now->d & S6_POINT) != 0;
}

static void s6_key(unsigned hit) {
    if (hit & CONT_A) s6.d.band = !s6.d.band;
    if (hit & CONT_X) s6.d.pattern = (s6.d.pattern + 1u) % SH4DER_RIPPLE_PATTERNS;
    if (hit & CONT_Y) s6.d.point = !s6.d.point;
    if ((hit & CONT_DPAD_RIGHT) && s6.d.speed < 8.0f) s6.d.speed += 1.0f;
    if ((hit & CONT_DPAD_LEFT) && s6.d.speed > -4.0f) s6.d.speed -= 1.0f;
    if ((hit & CONT_DPAD_UP) && s6.d.h < 1.0f) s6.d.h += 0.25f;
    if ((hit & CONT_DPAD_DOWN) && s6.d.h > 0.25f) s6.d.h -= 0.25f;
}

static void s6_hud(char *route, char *line, char *dials) {
    static const char *const pname[SH4DER_RIPPLE_PATTERNS] = { "RINGS", "SPIRAL", "STRIPES", "TWO CENTRES" };

    snprintf(route, PH_LINE + 1u, "6 LIGHT RINGS  %s  SPEED %+d  CONTRAST %.2f", s6.d.point ? "SHORT WAVE" : pname[s6.d.pattern % SH4DER_RIPPLE_PATTERNS],
             (int)s6.d.speed, (double)s6.d.h);
    if (s6.d.point)                                   snprintf(line, PH_LINE + 1u, "point sampled, a wave every 3 texels: aliasing");
    else if (s6.d.speed == 0.0f)                      snprintf(line, PH_LINE + 1u, "Q held: the waves stand still inside the band");
    else if (s6.d.speed < 0.0f)                       snprintf(line, PH_LINE + 1u, "Q counting down: the waves run inward");
    else if (s6.d.pattern == SH4DER_RIPPLE_TWO)       snprintf(line, PH_LINE + 1u, "two ring sets added: amplitude in the elevation");
    else if (s6.d.pattern == SH4DER_RIPPLE_SPIRAL)    snprintf(line, PH_LINE + 1u, "the angle added to the phase: a spiral that turns");
    else if (s6.d.pattern == SH4DER_RIPPLE_STRIPES)   snprintf(line, PH_LINE + 1u, "the phase along x: bars that scroll and tile");
    else if (!s6.d.band)                              snprintf(line, PH_LINE + 1u, "band off: the PVR's waves over the whole disc");
    else                                              snprintf(line, PH_LINE + 1u, "level = 0.5 + 0.5 cos(phase - Q), Q from each drop's age");
    if (s6.live.wrong)
        snprintf(dials, PH_LINE + 1u, "read back: %u off, most %u, first %u,%u A%u M%u D%u", s6.live.wrong, s6.live.most,
                 s6.live.fx, s6.live.fy, s6.live.again, s6.live.mark, s6.live.direct);
    else
        snprintf(dials, PH_LINE + 1u, "read back: at most %u of 63 off the expected (%u if squared)", s6.live.most, s6.live.most_sq);
}

/* one texel row of the pattern 1 : 1 into the target, one target row per value of Q */
static int check_pass(const phr_dial_t *d) {
    unsigned y;

    if (ph_scene_begin_rtt(target, PHR_TW, PHR_CK_ROWS, PHR_TW) < 0) { s6.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_TR_POLY);
    pvr_prim(&hdr_ring[phr_tex_of(d)][0], sizeof hdr_ring[0][0]);
    for (y = 0; y < PHR_CK_ROWS; y++)
        sh4der_ripple_check_row((float)y, PHR_ROW, PHR_TW, phr_inv_tw,
                                sh4der_ripple_word(d->h, y * 8u));
    pvr_list_finish();
    ph_scene_finish();
    ph_wait_idle();
    return 1;
}

/* the target downloaded twice, each time into a buffer filled with S6_MARK first; only the first download is timed */
static int read_target(void) {
    uint64_t a;
    unsigned i;

    pvr_wait_render_done();                 /* returns at once when no render is busy */
    for (i = 0; i < PHR_TW * PHR_CK_ROWS; i++) rb[i] = rb2[i] = S6_MARK;
    a = timer_us_gettime64();
    if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s6.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    if (sh4der_pvrx_vram_download(rb2, target, sizeof rb2, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s6.dma_fail++; return 0; }
    return 1;
}

/* a read-back pixel's green against the expected one (a true cosine); *d2 the same against the squared level */
static unsigned off_(const phr_dial_t *d, unsigned x, unsigned y, uint16_t px, unsigned *d2) {
    const unsigned s = (px >> 5) & 63u, m = (phr_model_pixel(d, x, y, 0) >> 5) & 63u, m2 = (phr_model_pixel(d, x, y, 1) >> 5) & 63u;

    *d2 = s > m2 ? s - m2 : m2 - s;
    return s > m ? s - m : m - s;
}

static void measure(const phr_dial_t *d, s6_read_t *r) {
    const volatile uint16_t *vram = (const volatile uint16_t *)target;
    unsigned x, y, d2, dv;

    KSMA_ZERO_OBJECT(r);
    for (y = 0; y < PHR_CK_ROWS; y++)
        for (x = 0; x < PHR_TW; x++) {
            const unsigned i = y * PHR_TW + x, dm = off_(d, x, y, rb[i], &d2);

            if (dm > r->most) r->most = dm;
            if (d2 > r->most_sq) r->most_sq = d2;
            r->again += rb2[i] != rb[i];
            r->mark += rb[i] == S6_MARK;
            if (dm > S6_CODES_OK) {
                r->direct += off_(d, x, y, vram[i], &dv) <= S6_CODES_OK;
                if (r->wrong++ == 0u) { r->fx = x; r->fy = y; }
            }
            r->n++;
        }
}

/* top right: the whole pattern flat at full strength, Q from the clock */
static void thumb_draw(float t) {
    const float x1 = 636.0f, x0 = x1 - 128.0f, y0 = 56.0f, y1 = y0 + 128.0f;
    const uint32_t w = sh4der_ripple_word(s6.d.h, sh4der_ripple_q(t, s6.d.speed));
    pvr_vertex_t v[4];
    unsigned i;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x1 + 4.0f, y1 + 4.0f, 8.0f, 0xf0101018u);
    pvr_prim(&hdr_ring[phr_tex_of(&s6.d)][!s6.d.point], sizeof hdr_ring[0][0]);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x1 : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = 9.0f;
        v[i].u = (i & 1u) ? 1.0f : 0.0f;
        v[i].v = (i & 2u) ? 1.0f : 0.0f;
        v[i].argb = 0xff000000u | PHR_C_RIPPLE;
        v[i].oargb = w;
    }
    pvr_prim(v, sizeof v);
}

static void s6_frame(float t, float dt, int mode) {
    (void)dt;
    if (mode != PH_MODE_CHECK && ph_tech && s6.frames % S6_READ_EVERY == 0u && check_pass(&s6.d) && read_target()) measure(&s6.d, &s6.live);
    s6.frames++;
    phr_build(t, &s6.d);
    shz_xmtrx_load_4x4(&phr_f.mtx);
    ksma_pvr_project(phr_v.scr, phr_v.src, phr_nv_world);
    ksma_pvr_project(phr_g.scr, phr_g.src, phr_ndisc * SH4DER_RIPPLE_VERTS);
    phr_after_project();

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_op, phr_poly, phr_npoly, phr_v.scr, PHR_P_SKY);
    ph_send(&hdr_op, phr_poly, phr_npoly, phr_v.scr, PHR_P_PINE);
    ph_send(&hdr_floor, phr_poly, phr_npoly, phr_v.scr, PHR_P_FLOOR);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    ph_send(&hdr_ring[phr_tex_of(&s6.d)][!s6.d.point], phr_rpoly, phr_nrpoly, phr_rs, 0u);
    ph_send(&ph_hdr_add, phr_poly, phr_npoly, phr_v.scr, PHR_P_STREAK);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) thumb_draw(t);
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

typedef struct {
    float h; unsigned pattern; const char *what;
    s6_read_t r;
} ck_case_t;

static ck_case_t ck[3] = {
    { 0.5f, SH4DER_RIPPLE_CIRCLES, "rings, contrast 0.5", { 0 } },
    { 0.5f, SH4DER_RIPPLE_TWO,     "two centres, 0.5",    { 0 } },
    { 1.0f, SH4DER_RIPPLE_SPIRAL,  "spiral, contrast 1",  { 0 } },
};
static unsigned ck_dma_fail, ck_rtt_fail;

static void s6_check(void) {
    const phr_dial_t keep = s6.d;
    unsigned c;

    s6.dma_fail = s6.rtt_fail = 0u;
    for (c = 0; c < 3u; c++) {
        ck_case_t *q = &ck[c];

        s6.d.h = q->h; s6.d.pattern = q->pattern; s6.d.point = 0; s6.d.band = 1;
        ph_frame_wait();
        s6_frame(3.0f, 0.0f, PH_MODE_CHECK);
        ph_wait_idle();
        KSMA_ZERO_OBJECT(&q->r);
        if (check_pass(&s6.d) && read_target()) measure(&s6.d, &q->r);
        ph_ui.check_pass[c] = q->r.n > 0u && q->r.wrong == 0u && s6.dma_fail == 0u && s6.rtt_fail == 0u;
    }
    ck_dma_fail = s6.dma_fail;
    ck_rtt_fail = s6.rtt_fail;
    ph_ui.check_n = 3u;
    ph_ui.check_done = 1u;
    s6.d = keep;
}

static void s6_report(void) {
    unsigned c;

    ph_say("LIGHT RINGS: the PVR's waves against the expected result");
    ph_say("Each case: texel row %u of the pattern drawn 1 : 1, point", PHR_ROW);
    ph_say("sampled, into a %u x %u target, one target row per value", PHR_TW, PHR_CK_ROWS);
    ph_say("of Q (0, 8 .. 248), read back by DMA, every pixel's green");
    ph_say("(of 63) against the result worked out on the SH-4: white");
    ph_say("times the level K1 + K3 cos S cos(R - Q), a true cosine.");
    ph_say("Most: the largest difference. Squared: the same if the");
    ph_say("texture's colour were the level too. Wrong: over %u codes", S6_CODES_OK);
    ph_say("off.");
    ph_say(" ");
    for (c = 0; c < 3u; c++) {
        const ck_case_t *q = &ck[c];

        ph_say("%-20s n %u  most %u  squared %u  wrong %u  %s", q->what, q->r.n, q->r.most, q->r.most_sq, q->r.wrong,
               q->r.wrong || !q->r.n ? "FAIL" : "PASS");
        if (q->r.wrong)
            ph_say("  first %u,%u; second download differs %u, marker left %u, right read directly %u", q->r.fx, q->r.fy,
                   q->r.again, q->r.mark, q->r.direct);
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_rain = {
    "6 LIGHT RINGS", "rain rings moved by one number per drop",
    "A band  X pattern  Y short wave  <> speed  ^v contrast",
    cue, sizeof cue / sizeof cue[0],
    s6_init, s6_fini, s6_enter, s6_leave, s6_cue_to, s6_key, s6_hud, s6_frame, s6_check, s6_report,
};
