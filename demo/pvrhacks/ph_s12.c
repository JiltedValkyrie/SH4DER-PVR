/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 12 (NEON GRID: a floor placed by the PVR's divide) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A neon grid at sunset: magenta lines on a black floor scroll toward the camera under a banded sun, with a small craft
 * gliding ahead. The SH-4 never divides to place the grid's 256 corners. Each frame:
 *
 *   1. For each corner, the SH-4 turns its place in the camera's frame into two numbers per screen axis, p and q
 *      (include/sh4der_quaddiv.h: a multiply and two adds), and puts them on a one-pixel triangle as its 1/w: p on the
 *      pixel's left edge, q on its right. The PVR's perspective-correct texture interpolation works out U = q / (p + q)
 *      at the pixel's centre: where x / z (or y / z) sits in the divider's range.
 *   2. The triangles are point sampled from a function texture (1,024 steps across, twiddled so that U can repeat) into
 *      a 64 x 32 render target: x and y of every corner. With two textures a second triangle per number wraps U eight
 *      times across the texture: the low bits of an answer in 8,192 steps.
 *   3. The target comes back to RAM by DMA (sh4der_pvrx_vram_download) and its pixels are the corners' screen places.
 *      The grid is drawn from them; the SH-4's own divide is a thin cyan wire over it.
 *
 * Top right: the target, three times its size: coarse x and y on the left, the fine pass on the right.
 * The check: in three cases, every corner read back against the SH-4's own divide (1 pixel allowed with one texture,
 * 0.2 with two), and every pixel against the texel an exact interpolation would pick.
 *
 * Keys: X one texture or two; Y the coarse table's steps (1,024, 256, 64, 16); A the dolly zoom; left and right draw the
 * grid from an older read-back (0, 3, 8 or 15 frames); up and down set the zoom by hand.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_div.h"
#include "sh4der_pvrx.h"
#include "sh4der_guard.h"

#define S12_ERR_FRAMES 60u                  /* the dials' worst error is over this many frames */

static const unsigned steps_of[SH4DER_QUADDIV_ROWS] = { 1024u, 256u, 64u, 16u };

static pvr_ptr_t target, ftex;
static pvr_poly_hdr_t hdr_op, hdr_div[2], hdr_add, hdr_blend, hdr_thumb;
static uint16_t rb[PHD_TW * PHD_TH] __attribute__((aligned(32)));
static uint16_t texels[SH4DER_QUADDIV_TW * SH4DER_QUADDIV_TH] __attribute__((aligned(32)));
static phd_grid_t ring[PHD_LAG_MAX];

static struct {
    phd_dial_t d;
    int held;                               /* the zoom set by hand, not swung */
    float zclk;                             /* the dolly's own clock */
    unsigned at, filled;                    /* the ring's newest read-back, and how many it holds */
    float wx[S12_ERR_FRAMES], wy[S12_ERR_FRAMES];
    unsigned frames, n_in;
    unsigned dma_fail, rtt_fail;
} s12;

/* PLAY ALL's script: a one texture or two, b the coarse table's row, c the dolly zoom, d the lag */
static const ph_cue_t cue[] = {
    { 0, 0, 0, 0, { "A neon grid at sunset. The main processor (SH-4)", "never divides to place a corner on the screen." } },
    { 0, 0, 0, 0, { "Each corner is a sliver one pixel wide, carrying", "two numbers, p and q, that give its position." } },
    { 0, 0, 0, 0, { "The chip's texture unit divides for us:", "U = q / (p + q), which is x over z." } },
    { 0, 0, 0, 0, { "Magenta: the chip's answer, read back.", "Cyan: the main processor's own divide, for comparison." } },
    { 0, 2, 0, 0, { "A table of 64 steps: the grid snaps to", "steps, like a pencil sketch." } },
    { 0, 0, 0, 2, { "Drawn eight frames late: the magenta grid", "trails behind the cyan one." } },
    { 1, 0, 0, 0, { "The fine pass wraps the answer eight times:", "8,192 steps across each range." } },
    { 1, 0, 1, 0, { "A dolly zoom: the camera backs off while the lens", "narrows, so the grid keeps its size." } },
    { 0, 0, 0, 0, { "Back to the grid.", "Next: a check of every corner." } },
};

static void s12_fini(void) {
    if (target) pvr_mem_free(target);
    if (ftex) pvr_mem_free(ftex);
    target = ftex = NULL;
}

/* every divide's triangle has its area: the layout is fixed, so it is checked once */
static int tris_ok(void) {
    unsigned pass, a, v;

    for (pass = 0; pass < 2u; pass++)
        for (a = 0; a < 2u; a++)
            for (v = 0; v < PHD_NV; v++) {
                const sh4der_sqsend_rec_t *r = phd_tri[pass][a][v];

                if (!sh4der_tri_area_px_ok(r[0].x, r[0].y, r[1].x, r[1].y, r[2].x, r[2].y, SH4DER_GUARD_MIN_AREA2_PX)) return 0;
            }
    return 1;
}

static int s12_init(void) {
    pvr_poly_cxt_t cxt;

    target = ftex = NULL;
    if (!phd_init() || !tris_ok()) return 0;
    target = pvr_mem_malloc(sizeof rb);
    ftex = pvr_mem_malloc(sizeof texels);
    if (!target || !ftex) { s12_fini(); return 0; }
    sh4der_quaddiv_texels(texels);
    pvr_txr_load(texels, ftex, sizeof texels);
    sh4der_quaddiv_hdr(&hdr_div[0], ftex, 1u);
    sh4der_quaddiv_hdr(&hdr_div[1], ftex, SH4DER_QUADDIV_FINE);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky, the sun, the mountains, the floor and the craft */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* the lines' light: added, behind the craft */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_add, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* the SH-4's wire: blended, behind the craft */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_blend, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PHD_TW, PHD_TH, target, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_thumb, &cxt);

    if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_div[0]) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_div[1]) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_add) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_blend) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_thumb)) {
        s12_fini();                         /* a scene that cannot run gets no fini from the frame: give its memory back */
        return 0;
    }
    return 1;
}

static void s12_enter(int mode) {
    (void)mode;
    memset(&s12, 0, sizeof s12);
    s12.d.k = 1.0f;
    phd_set_row(0u);
    vid_set_dithering(false);               /* the read-back must hold the texel's bits, not a dither of them */
    pvr_set_bg_color(0.0f, 0.0f, 0.0f);
}

static void s12_leave(void) {
    vid_set_dithering(true);
}

static void s12_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    (void)before;
    s12.d.fine = now->a & 1u;
    s12.d.row = now->b % SH4DER_QUADDIV_ROWS;
    phd_set_row(s12.d.row);
    if ((now->c & 1u) && !s12.d.dolly) s12.zclk = 0.0f;
    s12.d.dolly = now->c & 1u;
    s12.d.lag = now->d % PHD_LAGS;
    s12.held = 0;
}

static void s12_key(unsigned hit) {
    if (hit & CONT_X) s12.d.fine = !s12.d.fine;
    if (hit & CONT_Y) { s12.d.row = (s12.d.row + 1u) % SH4DER_QUADDIV_ROWS; phd_set_row(s12.d.row); }
    if (hit & CONT_A) {
        s12.d.dolly = !s12.d.dolly;
        s12.held = 0;
        s12.zclk = 0.0f;
    }
    if ((hit & CONT_DPAD_LEFT) && s12.d.lag > 0u) s12.d.lag--;
    if ((hit & CONT_DPAD_RIGHT) && s12.d.lag + 1u < PHD_LAGS) s12.d.lag++;
    if (hit & (CONT_DPAD_UP | CONT_DPAD_DOWN)) {
        s12.held = 1;
        s12.d.dolly = 0u;
        s12.d.k = sh4der_clamp_(s12.d.k + ((hit & CONT_DPAD_UP) ? 0.1f : -0.1f), 1.0f, PHD_ZOOM_MAX);
    }
}

static float worst_(const float *w) {
    float m = 0.0f;
    unsigned i;

    for (i = 0; i < S12_ERR_FRAMES; i++) m = shz_fmaxf(m, w[i]);
    return m;
}

/* a number of 0 .. 99.99 as hundredths, for "%u.%02u" */
static unsigned cents_(float x) {
    return (unsigned)(sh4der_clamp_(x, 0.0f, 99.99f) * 100.0f + 0.5f) % 10000u;
}

static void s12_hud(char *route, char *line, char *dials) {
    const unsigned lag = phd_lags[s12.d.lag % PHD_LAGS] % 100u, steps = steps_of[s12.d.row % SH4DER_QUADDIV_ROWS] % 10000u;
    const unsigned k = cents_(s12.d.k), wx = cents_(worst_(s12.wx)), wy = cents_(worst_(s12.wy));

    snprintf(route, PH_LINE + 1u, "12 NEON GRID  %s  %u STEPS  LAG %u  ZOOM %u.%02u%s", s12.d.fine ? "TWO TEXTURES" : "ONE TEXTURE",
             steps, lag, k / 100u, k % 100u, s12.held ? " HELD" : "");
    if (lag)                       snprintf(line, PH_LINE + 1u, "drawn %u frames late: the magenta grid trails the cyan", lag);
    else if (s12.d.k > 1.01f)      snprintf(line, PH_LINE + 1u, "lens x%u.%02u, camera backed off: the craft keeps its size", k / 100u, k % 100u);
    else if (s12.d.fine)           snprintf(line, PH_LINE + 1u, "a second triangle wraps U 8 times: 8,192 steps per range");
    else if (s12.d.row)            snprintf(line, PH_LINE + 1u, "a table of %u steps: the corners snap to a coarse lattice", steps);
    else                           snprintf(line, PH_LINE + 1u, "U = q / (p + q) at each pixel: the texture unit divides");
    snprintf(dials, PH_LINE + 1u, "PVR off the SH-4, worst of 60 frames: x %u.%02u y %u.%02u px", wx / 100u, wx % 100u,
             wy / 100u, wy % 100u);
}

/* ---- the divide pass and its read-back ---- */

static int target_pass(void) {
    if (ph_scene_begin_rtt(target, PHD_TW, PHD_TH, PHD_TW) < 0) { s12.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr_div[0], sizeof hdr_div[0]);
    pvr_prim(phd_tri[0], sizeof phd_tri[0]);
    if (s12.d.fine) {
        pvr_prim(&hdr_div[1], sizeof hdr_div[1]);
        pvr_prim(phd_tri[1], sizeof phd_tri[1]);
    }
    pvr_list_finish();
    ph_scene_finish();
    return 1;
}

static int read_back(void) {
    uint64_t a;

    pvr_wait_render_done();                 /* returns at once when no render is busy */
    a = timer_us_gettime64();
    if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s12.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    return 1;
}

/* ---- the screen ---- */

/* top right: the target, three times its size, its used rows only */
static void thumb_draw(void) {
    const float x0 = 436.0f, y0 = 56.0f, x1 = x0 + 3.0f * (float)PHD_TW, y1 = y0 + 3.0f * 16.0f;
    pvr_vertex_t v[4];
    unsigned i;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x1 + 4.0f, y1 + 4.0f, 8.0f, 0xe00d0322u);
    pvr_prim(&hdr_thumb, sizeof hdr_thumb);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x1 : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = 9.0f;
        v[i].u = (i & 1u) ? 1.0f : 0.0f;
        v[i].v = (i & 2u) ? 16.0f / (float)PHD_TH : 0.0f;
        v[i].argb = 0xffffffffu;
        v[i].oargb = 0;
    }
    pvr_prim(v, sizeof v);
    ph_rect(&ph_hdr_blend, x0 + 1.5f * (float)PHD_TW - 1.0f, y0, x0 + 1.5f * (float)PHD_TW + 1.0f, y1, 9.5f, 0xc0ff2bd6u);
}

/* out of line, as the other scenes' frames: the SH-4 compiler at -O3 with fast maths is kept from inlining it into the
   check with its constant time */
static __attribute__((noinline)) void s12_frame(float t, float dt, int mode) {
    const phd_grid_t *g;
    unsigned lag;
    float ex, ey;
    int sent;

    if (!s12.held) {
        if (s12.d.dolly) { s12.zclk += dt; s12.d.k = phd_zoom_at(s12.zclk); }
        else s12.d.k += (1.0f - s12.d.k) * sh4der_sat_(3.0f * dt);
    }
    phd_build_divides(t, s12.d.k);
    s12.at = (s12.at + 1u) % PHD_LAG_MAX;
    sent = target_pass();
    phd_build_world(t);                     /* while the PVR renders the target */
    if (sent) ph_wait_idle();
    if (sent && read_back()) phd_decode(rb, s12.d.fine, &ring[s12.at]);
    else { ring[s12.at] = phd_now; memset(ring[s12.at].ok, 0, sizeof ring[s12.at].ok); }
    if (s12.filled < PHD_LAG_MAX) s12.filled++;
    s12.n_in = phd_err(&ring[s12.at], &ex, &ey);
    s12.wx[s12.frames % S12_ERR_FRAMES] = ex;
    s12.wy[s12.frames % S12_ERR_FRAMES] = ey;
    s12.frames++;
    lag = mode == PH_MODE_CHECK ? 0u : phd_lags[s12.d.lag % PHD_LAGS];
    if (lag + 1u > s12.filled) lag = s12.filled - 1u;
    g = &ring[(s12.at + PHD_LAG_MAX - lag) % PHD_LAG_MAX];
    phd_lines(g, 1);
    shz_xmtrx_load_4x4(&phd_f.mtx);
    ksma_pvr_project(phd_w.scr, phd_w.src, phd_nw);
    phd_craft_edges();

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_op, phd_poly, phd_np, phd_s, PHD_P_SKY);
    ph_send(&hdr_op, phd_poly, phd_np, phd_s, PHD_P_SUN);
    ph_send(&hdr_op, phd_poly, phd_np, phd_s, PHD_P_MTN);
    ph_send(&hdr_op, phd_poly, phd_np, phd_s, PHD_P_FLOOR);
    ph_send(&hdr_op, phd_wpoly, phd_nwp, phd_w.scr, PHD_W_CRAFT);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    ph_send(&hdr_add, phd_poly, phd_np, phd_s, PHD_P_STAR);
    ph_send(&hdr_add, phd_poly, phd_np, phd_s, PHD_P_HAZE);
    ph_send(&hdr_add, phd_poly, phd_np, phd_s, PHD_P_GLOW);
    ph_send(&hdr_add, phd_poly, phd_np, phd_s, PHD_P_CORE);
    ph_send(&hdr_blend, phd_poly, phd_np, phd_s, PHD_P_WIRE);
    ph_send(&hdr_add, phd_wpoly, phd_nwp, phd_w.scr, PHD_W_FLAME);
    ph_send(&hdr_add, phd_poly, phd_np, phd_s, PHD_P_EDGE);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) thumb_draw();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

typedef struct { float t; unsigned fine, row; float k, tol; const char *what; } s12_case_t;
typedef struct { unsigned n, codes, exact, one, more; float wx, wy, mean; int pass; } s12_res_t;

static const s12_case_t cases[3] = {
    { 3.0f,  0u, 0u, 1.0f, PHD_TOL1, "one texture" },
    { 3.0f,  1u, 0u, 1.0f, PHD_TOL2, "two textures" },
    { 11.0f, 1u, 3u, 1.6f, PHD_TOL2, "two, 16 steps, zoom 1.6" },
};
static s12_res_t res[3];
static unsigned ck_dma_fail, ck_rtt_fail;

/* steps between a pixel read back and the one expected: texels over the step's width, round the texture for the fine pass */
static unsigned steps_off_(uint16_t got, uint16_t want, unsigned pass, unsigned row) {
    const unsigned m = pass ? 1u : 1u << (2u * row);
    unsigned d = (got >> 6) > (want >> 6) ? (unsigned)(got >> 6) - (unsigned)(want >> 6) : (unsigned)(want >> 6) - (unsigned)(got >> 6);

    if (pass && d > SH4DER_QUADDIV_TW / 2u) d = SH4DER_QUADDIV_TW - d;
    return (d + m / 2u) / m;
}

static void measure(const s12_case_t *c, s12_res_t *r) {
    const phd_grid_t *g = &ring[s12.at];
    double sum = 0.0;
    unsigned v, axis, pass;

    memset(r, 0, sizeof *r);
    for (v = 0; v < PHD_NV; v++) {
        for (pass = 0; pass <= c->fine; pass++)
            for (axis = 0; axis < 2u; axis++) {
                const unsigned s = steps_off_(rb[phd_px(pass, axis, v)], phd_expect(v, axis, pass, c->row), pass, c->row);

                r->codes++;
                if (s == 0u) r->exact++; else if (s == 1u) r->one++; else r->more++;
            }
        if (g->ok[v]) {
            float x, y, ex, ey;

            phd_true(v, &x, &y);
            ex = sh4der_abs_(g->x[v] - x);
            ey = sh4der_abs_(g->y[v] - y);
            r->wx = shz_fmaxf(r->wx, ex);
            r->wy = shz_fmaxf(r->wy, ey);
            sum += (double)ex + (double)ey;
            r->n++;
        }
    }
    r->mean = r->n ? (float)(sum / (2.0 * (double)r->n)) : 0.0f;
    r->pass = r->n > 0u && r->wx <= c->tol && r->wy <= c->tol;
}

static void s12_check(void) {
    const phd_dial_t keep = s12.d;
    const int keep_held = s12.held;
    unsigned c;

    s12.dma_fail = s12.rtt_fail = 0u;
    for (c = 0; c < 3u; c++) {
        s12.d.fine = cases[c].fine;
        s12.d.row = cases[c].row;
        phd_set_row(cases[c].row);
        s12.d.k = cases[c].k;
        s12.held = 1;
        ph_frame_wait();
        s12_frame(cases[c].t, 0.0f, PH_MODE_CHECK);
        ph_wait_idle();
        measure(&cases[c], &res[c]);
        res[c].pass = res[c].pass && s12.dma_fail == 0u && s12.rtt_fail == 0u;
        ph_ui.check_pass[c] = (unsigned)res[c].pass;
    }
    ck_dma_fail = s12.dma_fail;
    ck_rtt_fail = s12.rtt_fail;
    ph_ui.check_n = 3u;
    ph_ui.check_done = 1u;
    s12.d = keep;
    s12.held = keep_held;
    phd_set_row(keep.row);
}

static void s12_report(void) {
    unsigned c;

    ph_say("NEON GRID: the PVR's divide against the SH-4's");
    ph_say("Each case: the grid's 256 corners, x and y each a one-pixel");
    ph_say("triangle with 1/w = p on its left and q on its right, point");
    ph_say("sampled from a 1,024-step table into a 64 x 32 target, read");
    ph_say("back by DMA. Each corner's place against the SH-4's own");
    ph_say("divide: 1 pixel allowed with one texture, 0.2 with two (a");
    ph_say("second triangle wrapping U 8 times). Each pixel against the");
    ph_say("texel an exact q / (p + q) picks: exact, 1 step off, more.");
    ph_say("Worst x and y, and the mean, in pixels:");
    ph_say(" ");
    for (c = 0; c < 3u; c++) {
        const s12_res_t *q = &res[c];

        ph_say("%-23s %3u corners  x %.3f y %.3f  %s", cases[c].what, q->n % 1000u, (double)shz_fminf(q->wx, 99.0f),
               (double)shz_fminf(q->wy, 99.0f), q->pass ? "PASS" : "FAIL");
        ph_say("  mean %.3f px  pixels %u: exact %u, 1 off %u, more %u", (double)shz_fminf(q->mean, 99.0f), q->codes, q->exact,
               q->one, q->more);
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_divide = {
    "12 NEON GRID", "a floor placed by the texture unit's divide, not the SH-4's",
    "X textures  Y steps  A dolly  <> lag  ^v zoom",
    cue, sizeof cue / sizeof cue[0],
    s12_init, s12_fini, s12_enter, s12_leave, s12_cue_to, s12_key, s12_hud, s12_frame, s12_check, s12_report,
};
