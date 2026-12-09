/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 10 (DUSK CONVOY: grass, sand and haze from the mip level) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * Three hover craft race over open ground at dusk toward a low sun. The ground turns from grass to sand to the orange
 * haze of the horizon, and the SH-4 colours no vertex for it (include/sh4der_mipmask.h):
 *
 *   1. The ground is one 256 x 256 mipmapped texture whose nine levels are different pictures, not smaller copies:
 *      grass at the two largest, sand in the middle, the haze colour at the smallest.
 *   2. For each pixel the PVR picks a level from how fast the texture's coordinates change on screen, which grows with
 *      distance and with a slanting view. So the near ground shows the grass and the far ground the haze.
 *   3. Each headlight's beam is one quad whose u runs across it and v along it; the texture is a table of the beam's
 *      light at every place (a 2-D curve of the two interpolated values), so slats, rays and rings cost no vertex.
 *
 * Top right: what each level holds, the PVR's own pick of level 0 to 8 in each square, and the beam's table. Every 2
 * seconds one case of the check is drawn into a 256 x 128 target, read back and compared with the expected result
 * worked out on the SH-4 (the dials line). The check: three cases.
 *
 * Keys: X the look (horizon, rainbow, whispering floor); Y the filter (bilinear, trilinear, point); left and right the
 * mip bias; up and down the beam's shape; A the headlights.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_mip.h"
#include "sh4der_guard.h"
#include "sh4der_pvrx.h"

#define S10_READ_EVERY 120u                 /* frames between read-backs outside the check, with the breakdowns on */
#define S10_BEAMS_OFF  0x80u                /* a cue's d: the headlights off */
#define S10_LAD        36.0f                /* a square of the level ladder, pixels */
#define S10_LIVE_ROWS  4u                   /* the sample outside the check compares every fourth row */

static const char *const look_name[PHM_LOOKS] = { "HORIZON", "RAINBOW", "WHISPER" };
static const char *const filter_name[PHM_FILTERS] = { "BILINEAR", "TRILINEAR", "POINT" };
static const char *const shape_name[SH4DER_MIPMASK_SHAPES] = { "SOFT", "SLATS", "RAYS", "RINGS" };
static const char *const case_name[PHM_CK_N] = { "floor, bias 1.00", "turned, bias 0.50", "slatted beam" };

static pvr_ptr_t tex_pic, tex_rain, tex_tab[SH4DER_MIPMASK_SHAPES], target;
static pvr_poly_hdr_t hdr_op, hdr_floor[2], hdr_ladder, hdr_beam[SH4DER_MIPMASK_SHAPES], hdr_ck[PHM_CK_N];
static uint16_t rb[PHM_CK_W * PHM_CK_H] __attribute__((aligned(32))), rb2[PHM_CK_W * PHM_CK_H] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t quad[4] __attribute__((aligned(32)));
static const uint16_t order4[4] = { 0, 1, 2, 3 };

/* one read-back against the expected result. Floors: the pixels counted, those too close to call, the wrong ones (the
   level read differs), each level's counts and the worst level's share. Beam: the pixels, those at a step of the
   table (either side allowed), the wrong ones. Both: the first wrong pixel with the value expected and read, and two
   ways to tell where a wrong pixel comes from: a second download that differs, and the marker left after one */
typedef struct {
    unsigned n, close, wrong, fx, fy, want, got, again, mark;
    unsigned band_n[PHM_LEVELS], band_wrong[PHM_LEVELS];
    float worst;                            /* the worst level's wrong share */
} s10_read_t;

static struct {
    phm_dial_t d;
    unsigned slot;                          /* the look held in tex_pic */
    unsigned frames, live_case;
    s10_read_t live;
    unsigned dma_fail, rtt_fail;
} s10;

static int passed(unsigned ck, const s10_read_t *r);

/* PLAY ALL's script: a the look, b the filter, c the mip bias code, d the beam's shape (S10_BEAMS_OFF: none) */
static const ph_cue_t cue[] = {
    { PHM_LOOK_HORIZON, PHM_FILTER_BILINEAR,  4, SH4DER_MIPMASK_SLAT, { "A convoy at dusk over grass, sand and haze.", "No corner of the ground is coloured." } },
    { PHM_LOOK_HORIZON, PHM_FILTER_BILINEAR,  4, SH4DER_MIPMASK_SLAT, { "Each mip level (a smaller copy of the ground)", "is picked by the chip, one for every pixel." } },
    { PHM_LOOK_RAINBOW, PHM_FILTER_POINT,     4, S10_BEAMS_OFF,       { "Each level in its own colour: the bands stay put", "while the ground races by." } },
    { PHM_LOOK_RAINBOW, PHM_FILTER_POINT,     2, S10_BEAMS_OFF,       { "Mip bias 0.50: the chip picks sharper levels.", "The bands slide away from us." } },
    { PHM_LOOK_RAINBOW, PHM_FILTER_POINT,     8, S10_BEAMS_OFF,       { "Mip bias 2.00: the chip picks blurrier levels.", "The bands come nearer." } },
    { PHM_LOOK_RAINBOW, PHM_FILTER_TRILINEAR, 4, S10_BEAMS_OFF,       { "Trilinear: drawn in two passes, each level", "blends smoothly into the next." } },
    { PHM_LOOK_HORIZON, PHM_FILTER_TRILINEAR, 4, SH4DER_MIPMASK_SOFT, { "Each headlight is one flat shape. Its shape comes", "from a small table, read across and along." } },
    { PHM_LOOK_HORIZON, PHM_FILTER_TRILINEAR, 4, SH4DER_MIPMASK_RAY,  { "The shape is all in the table: rays, slats or", "rings. No extra corners are sent." } },
    { PHM_LOOK_WHISPER, PHM_FILTER_BILINEAR,  4, SH4DER_MIPMASK_RING, { "Any picture on any level: these words show", "only at their own distance." } },
    { PHM_LOOK_HORIZON, PHM_FILTER_BILINEAR,  4, SH4DER_MIPMASK_SLAT, { "Back to the convoy.", "Next: a check of the picture." } },
};

static void s10_fini(void) {
    unsigned i;

    if (tex_pic) pvr_mem_free(tex_pic);
    if (tex_rain) pvr_mem_free(tex_rain);
    if (target) pvr_mem_free(target);
    for (i = 0; i < SH4DER_MIPMASK_SHAPES; i++) { if (tex_tab[i]) pvr_mem_free(tex_tab[i]); tex_tab[i] = NULL; }
    tex_pic = tex_rain = target = NULL;
}

static int s10_init(void) {
    const unsigned bytes = sh4der_mipmask_bytes(PHM_TEX);
    pvr_poly_cxt_t cxt;
    unsigned i;

    tex_pic = tex_rain = target = NULL;
    for (i = 0; i < SH4DER_MIPMASK_SHAPES; i++) tex_tab[i] = NULL;
    if (!phm_init()) return 0;
    tex_pic = pvr_mem_malloc(bytes);
    tex_rain = pvr_mem_malloc(bytes);
    target = pvr_mem_malloc(sizeof rb);
    for (i = 0; i < SH4DER_MIPMASK_SHAPES; i++) tex_tab[i] = pvr_mem_malloc(sizeof phm_table[i]);
    for (i = 0; i < SH4DER_MIPMASK_SHAPES; i++) if (!tex_tab[i]) break;
    if (!tex_pic || !tex_rain || !target || i < SH4DER_MIPMASK_SHAPES) { s10_fini(); return 0; }
    pvr_txr_load(phm_pic_of(PHM_LOOK_HORIZON), tex_pic, bytes);
    pvr_txr_load(phm_rain, tex_rain, bytes);
    s10.slot = PHM_LOOK_HORIZON;
    for (i = 0; i < SH4DER_MIPMASK_SHAPES; i++) {
        pvr_txr_load(phm_table[i], tex_tab[i], sizeof phm_table[i]);
        sh4der_mipmask_curve_hdr(&hdr_beam[i], tex_tab[i], PHM_CT, PVR_FILTER_BILINEAR);
    }

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky, the mesas, the posts and the craft */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);

    /* the check: the rainbow point sampled as it is, at each floor case's bias; the slatted table point sampled */
    sh4der_mipmask_hdr(&hdr_ck[PHM_CK_FLOOR], tex_rain, PHM_TEX, SH4DER_MIPMASK_POINT, phm_ck_bias(PHM_CK_FLOOR), 1);
    sh4der_mipmask_hdr(&hdr_ck[PHM_CK_TURNED], tex_rain, PHM_TEX, SH4DER_MIPMASK_POINT, phm_ck_bias(PHM_CK_TURNED), 1);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, PHM_CT, PHM_CT, tex_tab[PHM_CK_SHAPE], PVR_FILTER_NONE);
    cxt.txr.env = PVR_TXRENV_DECAL;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_ck[PHM_CK_BEAM], &cxt);
    sh4der_mipmask_hdr(&hdr_floor[0], tex_pic, PHM_TEX, SH4DER_MIPMASK_TRI_A, SH4DER_MIPMASK_BIAS_ONE, 1);
    sh4der_mipmask_hdr(&hdr_floor[1], tex_pic, PHM_TEX, SH4DER_MIPMASK_TRI_B, SH4DER_MIPMASK_BIAS_ONE, 1);
    for (i = 0; i < PHM_CK_N; i++) if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_ck[i])) break;
    if (i < PHM_CK_N || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_beam[0]) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_floor[0]) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_floor[1])) {
        s10_fini();                         /* the frame calls no fini for a scene that failed: give the video memory back */
        return 0;
    }
    return 1;
}

static void s10_enter(int mode) {
    (void)mode;
    s10.d.look = PHM_LOOK_HORIZON; s10.d.filter = PHM_FILTER_BILINEAR; s10.d.bias = SH4DER_MIPMASK_BIAS_ONE;
    s10.d.shape = SH4DER_MIPMASK_SLAT; s10.d.beams = 1;
    s10.frames = s10.live_case = 0u;
    memset(&s10.live, 0, sizeof s10.live);
    vid_set_dithering(false);               /* the read-back must hold the texels' colours, not a dither of them */
    pvr_set_bg_color(0.0f, 0.0f, 0.0f);
}

static void s10_leave(void) {
    vid_set_dithering(true);
}

static void s10_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    (void)before;
    s10.d.look = now->a % PHM_LOOKS;
    s10.d.filter = now->b % PHM_FILTERS;
    s10.d.bias = now->c >= 1u && now->c <= 15u ? now->c : SH4DER_MIPMASK_BIAS_ONE;
    s10.d.beams = !(now->d & S10_BEAMS_OFF);
    if (s10.d.beams) s10.d.shape = now->d % SH4DER_MIPMASK_SHAPES;
}

static void s10_key(unsigned hit) {
    if (hit & CONT_X) s10.d.look = (s10.d.look + 1u) % PHM_LOOKS;
    if (hit & CONT_Y) s10.d.filter = (s10.d.filter + 1u) % PHM_FILTERS;
    if (hit & CONT_A) s10.d.beams = !s10.d.beams;
    if ((hit & CONT_DPAD_RIGHT) && s10.d.bias < 15u) s10.d.bias++;
    if ((hit & CONT_DPAD_LEFT) && s10.d.bias > 1u) s10.d.bias--;
    if (hit & CONT_DPAD_UP) s10.d.shape = (s10.d.shape + 1u) % SH4DER_MIPMASK_SHAPES;
    if (hit & CONT_DPAD_DOWN) s10.d.shape = (s10.d.shape + SH4DER_MIPMASK_SHAPES - 1u) % SH4DER_MIPMASK_SHAPES;
}

static void s10_hud(char *route, char *line, char *dials) {
    const unsigned l = s10.d.look % PHM_LOOKS;

    snprintf(route, PH_LINE + 1u, "10 DUSK CONVOY  %s  %s  BIAS %.2f  %s", look_name[l], filter_name[s10.d.filter % PHM_FILTERS],
             (double)s10.d.bias * 0.25, s10.d.beams ? shape_name[s10.d.shape % SH4DER_MIPMASK_SHAPES] : "BEAMS OFF");
    if (s10.d.bias < SH4DER_MIPMASK_BIAS_ONE)       snprintf(line, PH_LINE + 1u, "mip bias under 1: sharper levels, the bands move away");
    else if (s10.d.bias > SH4DER_MIPMASK_BIAS_ONE)  snprintf(line, PH_LINE + 1u, "mip bias over 1: blurrier levels, the bands come nearer");
    else if (s10.d.filter == PHM_FILTER_TRILINEAR)  snprintf(line, PH_LINE + 1u, "trilinear: a second pass adds the next level, blended");
    else if (s10.d.filter == PHM_FILTER_POINT)      snprintf(line, PH_LINE + 1u, "point sampled: one texel of the level the PVR picked");
    else if (l == PHM_LOOK_RAINBOW)                 snprintf(line, PH_LINE + 1u, "each level one colour: the PVR's pick per pixel, shown");
    else if (l == PHM_LOOK_WHISPER)                 snprintf(line, PH_LINE + 1u, "each level a word or a face, seen at its own distance");
    else                                            snprintf(line, PH_LINE + 1u, "the mip level per pixel picks grass, sand or haze");
    if (!s10.live.n)
        snprintf(dials, PH_LINE + 1u, "read back, %s: nothing read (%u downloads failed)", case_name[s10.live_case % PHM_CK_N], s10.dma_fail);
    else if (!s10.live.wrong)
        snprintf(dials, PH_LINE + 1u, "read back, %s: PASS, 0 of %u off the expected", case_name[s10.live_case % PHM_CK_N], s10.live.n);
    else
        snprintf(dials, PH_LINE + 1u, "read back, %s: %s, %u of %u off, first %u,%u", case_name[s10.live_case % PHM_CK_N],
                 passed(s10.live_case % PHM_CK_N, &s10.live) ? "PASS" : "FAIL", s10.live.wrong, s10.live.n, s10.live.fx, s10.live.fy);
}

/* ---- the check: one quad over the target ---- */

static int check_pass(unsigned ck) {
    phm_ck_quad(ck, quad);
    if (ph_scene_begin_rtt(target, PHM_CK_W, PHM_CK_H, PHM_CK_W) < 0) { s10.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr_ck[ck], sizeof hdr_ck[ck]);
    pvr_prim(quad, sizeof quad);
    pvr_list_finish();
    ph_scene_finish();
    ph_wait_idle();
    return 1;
}

/* the target downloaded twice, each time into a buffer filled with PHM_CK_MARK first; only the first download is timed */
static int read_target(void) {
    uint64_t a;
    unsigned i;

    pvr_wait_render_done();                 /* returns at once when no render is busy */
    for (i = 0; i < PHM_CK_W * PHM_CK_H; i++) rb[i] = rb2[i] = PHM_CK_MARK;
    a = timer_us_gettime64();
    if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s10.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    if (sh4der_pvrx_vram_download(rb2, target, sizeof rb2, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s10.dma_fail++; return 0; }
    return 1;
}

static void wrong_(s10_read_t *r, unsigned x, unsigned y, unsigned want, unsigned got) {
    if (r->wrong++ == 0u) { r->fx = x; r->fy = y; r->want = want; r->got = got; }
}

/* the read-back against the expected result, every step-th row: a floor's level, or the beam's texel */
static void measure(unsigned ck, s10_read_t *r, unsigned step) {
    unsigned x, y, l;
    float k[2] = { 0.0f, 0.0f };

    memset(r, 0, sizeof *r);
    phm_ck_quad(ck, quad);
    if (ck != PHM_CK_BEAM) phm_ck_k(ck, quad, k);
    for (y = 0; y < PHM_CK_H; y += step)
        for (x = 0; x < PHM_CK_W; x++) {
            const unsigned i = y * PHM_CK_W + x;
            const uint16_t got = rb[i];

            r->again += rb2[i] != got;
            r->mark += got == PHM_CK_MARK;
            if (ck == PHM_CK_BEAM) {
                uint16_t alt[3];
                unsigned na, a, ok;
                const uint16_t want = phm_ck_beam_pixel(x, y, alt, &na);

                ok = got == want;
                for (a = 0; a < na; a++) ok |= got == alt[a];
                r->close += na > 0u;
                r->n++;
                if (!ok) wrong_(r, x, y, want, got);
            } else {
                int close;
                const unsigned want = phm_ck_level(ck, k, x, y, &close), lv = phm_level_of(got);

                if (close) { r->close++; continue; }
                r->n++;
                r->band_n[want]++;
                if (lv != want) { r->band_wrong[want]++; wrong_(r, x, y, want, lv); }
            }
        }
    for (l = 0; l < PHM_LEVELS; l++)
        if (r->band_n[l]) {
            const float s = sh4der_div_((float)r->band_wrong[l], (float)r->band_n[l]);

            if (s > r->worst) r->worst = s;
        }
}

/* a case passes with every floor level's wrong share at most PHM_CK_BAND (the level rule comes from skmp's console tests,
   not from a read-back of ours, so a few pixels are allowed), and the beam with no pixel wrong */
static int passed(unsigned ck, const s10_read_t *r) {
    return r->n > 0u && (ck == PHM_CK_BEAM ? r->wrong == 0u : r->worst <= PHM_CK_BAND);
}

/* ---- the screen ---- */

/* the beams: each four records in strip order, both triangles judged on screen */
static void beams_draw(void) {
    uint32_t sq;
    unsigned i;

    if (!s10.d.beams || !phm_nbeam) return;
    pvr_prim(&hdr_beam[s10.d.shape % SH4DER_MIPMASK_SHAPES], sizeof hdr_beam[0]);
    sq = sh4der_sqsend_begin();
    for (i = 0; i < phm_nbeam; i++) {
        const sh4der_sqsend_rec_t *v = &phm_b.scr[phm_bpoly[i].off];

        if (!sh4der_tri_area_px_ok(v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y, SH4DER_GUARD_MIN_AREA2_PX) ||
            !sh4der_tri_area_px_ok(v[1].x, v[1].y, v[2].x, v[2].y, v[3].x, v[3].y, SH4DER_GUARD_MIN_AREA2_PX)) continue;
        sq = sh4der_sqsend_model(sq, v, order4, 4u);
    }
    sh4der_sqsend_end(sq);
}

/* top right: nine squares, each the PVR's own pick of one level (its footprint 1.5 x 2^level texels per pixel), and the
   beam's table under them, flat */
static void thumb_op(void) {
    const float x0 = 512.0f, y0 = 56.0f;
    unsigned l, i;

    sh4der_mipmask_hdr(&hdr_ladder, s10.d.look == PHM_LOOK_RAINBOW ? tex_rain : tex_pic, PHM_TEX, SH4DER_MIPMASK_POINT, SH4DER_MIPMASK_BIAS_ONE, 1);
    pvr_prim(&hdr_ladder, sizeof hdr_ladder);
    for (l = 0; l < PHM_LEVELS; l++) {
        const float sx = x0 + (S10_LAD + 4.0f) * (float)(l % 3u), sy = y0 + (S10_LAD + 4.0f) * (float)(l / 3u);
        const float span = S10_LAD * 1.5f * (float)(1u << l) * (1.0f / (float)PHM_TEX);

        for (i = 0; i < 4u; i++) {
            quad[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            quad[i].x = sx + ((i & 1u) ? S10_LAD : 0.0f);
            quad[i].y = sy + ((i & 2u) ? S10_LAD : 0.0f);
            quad[i].z = 8.0f;
            quad[i].u = (i & 1u) ? span : 0.0f;
            quad[i].v = (i & 2u) ? 0.0f : span;
            quad[i].argb = 0xffffffffu;
            quad[i].oargb = 0u;
        }
        pvr_prim(quad, sizeof quad);
    }
}

static void thumb_tr(void) {
    const float x0 = 512.0f, y0 = 56.0f, w = 3.0f * S10_LAD + 8.0f, tx = x0 + 0.5f * (w - (float)PHM_CT), ty = y0 + w + 8.0f;
    unsigned i;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x0 + w + 4.0f, ty + (float)PHM_CT + 4.0f, 7.0f, 0xf0101018u);
    pvr_prim(&hdr_beam[s10.d.shape % SH4DER_MIPMASK_SHAPES], sizeof hdr_beam[0]);
    for (i = 0; i < 4u; i++) {
        quad[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        quad[i].x = tx + ((i & 1u) ? (float)PHM_CT : 0.0f);
        quad[i].y = ty + ((i & 2u) ? (float)PHM_CT : 0.0f);
        quad[i].z = 9.0f;
        quad[i].u = (i & 1u) ? 1.0f : 0.0f;
        quad[i].v = (i & 2u) ? 0.0f : 1.0f;     /* the lamp at the bottom */
        quad[i].argb = 0xff000000u | PHM_C_BEAM;
        quad[i].oargb = 0u;
    }
    pvr_prim(quad, sizeof quad);
}

/* out of line, as the other scenes' frames: called from s10_check with a constant time */
static __attribute__((noinline)) void s10_frame(float t, float dt, int mode) {
    const unsigned look = s10.d.look % PHM_LOOKS, tri = s10.d.filter == PHM_FILTER_TRILINEAR;
    const unsigned mode_a = tri ? SH4DER_MIPMASK_TRI_A : s10.d.filter == PHM_FILTER_POINT ? SH4DER_MIPMASK_POINT : SH4DER_MIPMASK_BILINEAR;
    const pvr_ptr_t ground = look == PHM_LOOK_RAINBOW ? tex_rain : tex_pic;

    (void)dt;
    if (mode != PH_MODE_CHECK && ph_tech && s10.frames % S10_READ_EVERY == 0u) {
        s10.live_case = (s10.frames / S10_READ_EVERY) % PHM_CK_N;
        if (check_pass(s10.live_case) && read_target()) measure(s10.live_case, &s10.live, S10_LIVE_ROWS);
    }
    s10.frames++;
    if (look != PHM_LOOK_RAINBOW && look != s10.slot) {   /* the picture texture swapped, once no render reads it */
        ph_wait_idle();
        pvr_txr_load(phm_pic_of(look), tex_pic, sh4der_mipmask_bytes(PHM_TEX));
        s10.slot = look;
    }
    sh4der_mipmask_hdr(&hdr_floor[0], ground, PHM_TEX, mode_a, s10.d.bias, 1);
    sh4der_mipmask_hdr(&hdr_floor[1], ground, PHM_TEX, SH4DER_MIPMASK_TRI_B, s10.d.bias, 1);

    phm_build(t, &s10.d);
    shz_xmtrx_load_4x4(&phm_f.mtx);
    ksma_pvr_project(phm_v.scr, phm_v.src, phm_nv_world);
    if (phm_nbeam) ksma_pvr_project(phm_b.scr, phm_b.src, phm_nbeam * 4u);
    phm_after_project();

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_op, phm_poly, phm_npoly, phm_v.scr, PHM_P_SKY);
    pvr_prim(&hdr_op, sizeof hdr_op);
    pvr_prim(phm_sun, sizeof phm_sun);
    ph_send(&hdr_op, phm_poly, phm_npoly, phm_v.scr, PHM_P_MESA);
    ph_send(&hdr_floor[0], phm_poly, phm_npoly, phm_v.scr, PHM_P_FLOOR);
    ph_send(&hdr_op, phm_poly, phm_npoly, phm_v.scr, PHM_P_POST);
    ph_send(&hdr_op, phm_poly, phm_npoly, phm_v.scr, PHM_P_CRAFT);
    ph_send(&hdr_op, phm_poly, phm_npoly, phm_v.scr, PHM_P_GLOW);
    if (mode != PH_MODE_CHECK && ph_tech && !ph_ui.bare) thumb_op();
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (tri) ph_send(&hdr_floor[1], phm_poly, phm_npoly, phm_v.scr, PHM_P_FLOOR);
    ph_send(&ph_hdr_blend, phm_poly, phm_npoly, phm_v.scr, PHM_P_SHADOW);
    beams_draw();
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) thumb_tr();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

static s10_read_t ck[PHM_CK_N];
static unsigned ck_dma_fail, ck_rtt_fail;

static void s10_check(void) {
    const phm_dial_t keep = s10.d;
    unsigned c;

    s10.dma_fail = s10.rtt_fail = 0u;
    for (c = 0; c < PHM_CK_N; c++) {
        ph_frame_wait();
        s10_frame(3.0f, 0.0f, PH_MODE_CHECK);
        ph_wait_idle();
        memset(&ck[c], 0, sizeof ck[c]);
        if (check_pass(c) && read_target()) measure(c, &ck[c], 1u);
        ph_ui.check_pass[c] = passed(c, &ck[c]) && s10.dma_fail == 0u && s10.rtt_fail == 0u;
    }
    ck_dma_fail = s10.dma_fail;
    ck_rtt_fail = s10.rtt_fail;
    ph_ui.check_n = PHM_CK_N;
    ph_ui.check_done = 1u;
    s10.d = keep;
}

static void s10_report(void) {
    unsigned c, l;

    ph_say("DUSK CONVOY: the PVR's mip level and 2-D curve against the");
    ph_say("expected result. Each case: one quad over a %u x %u target,", PHM_CK_W, PHM_CK_H);
    ph_say("point sampled, read back by DMA, every pixel compared.");
    ph_say("Floors: the rainbow texture (each level its own colour) on");
    ph_say("a floor in perspective; each pixel's level against the rule");
    ph_say("worked out on the SH-4 (K per polygon from the planes at the");
    ph_say("screen origin, times w x w, cut to 8 bits). Pixels within %u", PHM_CK_CLOSE);
    ph_say("steps of a level's edge are too close to call. A pass: each");
    ph_say("level at most %.0f %% wrong. Beam: the slatted table through", (double)(PHM_CK_BAND * 100.0f));
    ph_say("a beam in perspective, each pixel against the table at its");
    ph_say("place; at a step of the table either side counts. A pass:");
    ph_say("0 wrong.");
    ph_say(" ");
    for (c = 0; c < PHM_CK_N; c++) {
        const s10_read_t *q = &ck[c];

        if (c == PHM_CK_BEAM)
            ph_say("%-18s n %u  at a step %u  wrong %u  %s", case_name[c], q->n, q->close, q->wrong, passed(c, q) ? "PASS" : "FAIL");
        else {
            ph_say("%-18s n %u  too close %u  wrong %u  worst level %.1f %%  %s", case_name[c], q->n, q->close, q->wrong,
                   (double)(q->worst * 100.0f), passed(c, q) ? "PASS" : "FAIL");
            ph_say("  pixels per level 0..8: %u %u %u %u %u %u %u %u %u", q->band_n[0], q->band_n[1], q->band_n[2], q->band_n[3],
                   q->band_n[4], q->band_n[5], q->band_n[6], q->band_n[7], q->band_n[8]);
            if (q->wrong) {
                char s[PH_LINE + 1u];
                unsigned at = 0u;

                at += (unsigned)snprintf(s, sizeof s, "  wrong per level:");
                for (l = 0; l < PHM_LEVELS && at < PH_LINE; l++) at += (unsigned)snprintf(s + at, sizeof s - at, " %u", q->band_wrong[l]);
                ph_say("%s", s);
            }
        }
        if (q->wrong && c == PHM_CK_BEAM)
            ph_say("  first %u,%u want texel %04x got %04x; second download differs %u, marker left %u", q->fx, q->fy,
                   q->want, q->got, q->again, q->mark);
        else if (q->wrong)
            ph_say("  first %u,%u want level %u got %u (9: no level's colour); second download differs %u, marker left %u",
                   q->fx, q->fy, q->want, q->got, q->again, q->mark);
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_mip = {
    "10 DUSK CONVOY", "ground and beams from the PVR's mip level and a table",
    "X look  Y filter  <> mip bias  ^v beam  A lights",
    cue, sizeof cue / sizeof cue[0],
    s10_init, s10_fini, s10_enter, s10_leave, s10_cue_to, s10_key, s10_hud, s10_frame, s10_check, s10_report,
};
