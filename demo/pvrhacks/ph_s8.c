/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 8 (FOG SHAFT: a canyon at sunset) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A canyon at sunset, flown down on rails, with shafts of sun falling through notches in its left rim and five paper
 * darts flying ahead. Everything soft in it comes from the PVR's fog unit (include/sh4der_fogcurve.h):
 *
 *   - the fog table is one curve of distance, loaded only while no render runs. The floor and the walls use table fog,
 *     so they fade into the peach haze toward the horizon;
 *   - two haze sheets over the floor and every sunbeam (a see-through box along the sun's travel) use fog mode 2: the
 *     pixel's colour is the fog colour and its alpha the table's value at the pixel's own depth. The table is 0 near
 *     the camera, so a beam fades away as the camera flies into it, with no glare;
 *   - the darts use per-vertex fog toward white: when a dart flies into a beam, the flash's amount goes into each
 *     corner's offset alpha, nose first. Their haze by distance is in their vertex colour, from the same table.
 *
 * Top right: the table as a graph, near on the left, far on the right. Every 2 seconds a sheet in mode 2 whose 1/w runs
 * over nearly eight halvings of the distance is drawn into a 128 x 256 target with the scene's table, read back and
 * compared with the table as the chip reads it (the dials line). The check: the same with a layered curve, with the
 * far depth halved, and a quad in per-vertex fog.
 *
 * The fog registers change only while the PVR is idle: when the table must change (a new curve or far depth, or the
 * rings moving), the frame is built first and the wait for the PVR comes just before the load, so the SH-4's work
 * still runs beside the last frame's render.
 *
 * Keys: A flashes every dart; X the curve (smooth, layers, rings); Y what the fog does (all, the beams and sheets flat,
 * the world without table fog); left and right the far depth; up and down the flight speed.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_fog.h"
#include "sh4der_guard.h"
#include "sh4der_pvrx.h"

#define S8_READ_EVERY  120u                 /* frames between read-backs outside the check, with the breakdowns on */
#define S8_RING_RATE   0.8f                 /* table entries the rings move per metre flown */
#define S8_SPEED_STEP  3.0f
#define S8_SPEED_MAX   18.0f
#define S8_GRAPH_X     500.0f
#define S8_GRAPH_Y     56.0f
#define S8_MARK        0x5aa5u              /* the read-back buffer's fill before each download */
#define S8_FIRE        0x80u                /* in a cue's c: flash every dart as the cue starts */

static const float fars[] = { 32.0f, 48.0f, 64.0f, 96.0f, 128.0f, 192.0f, 256.0f };
#define S8_FARS        (sizeof fars / sizeof fars[0])
#define S8_FAR_DEFAULT 4u                   /* 128 m: SH4DER_FOGCURVE_FAR */

static const char *const kind_name[SH4DER_FOGCURVE_KINDS] = { "SMOOTH", "LAYERS", "RINGS" };
static const char *const show_name[PHF_SHOWS] = { "", "  FLAT", "  NO TABLE FOG" };
static const char *const case_name[PHF_CK_N] = { "layers", "far 64", "vertex fog" };

static pvr_ptr_t target, white;
static pvr_poly_hdr_t hdr_world[2], hdr_dart, hdr_sheet[2], hdr_shaft[2];   /* [0] no fog, [1] the fog way */
static uint16_t rb[PHF_TW * PHF_TH] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t ck_v[4u * 2u * PHF_STRIPS] __attribute__((aligned(32)));
static ph_poly_t ck_poly[2u * PHF_STRIPS];
static sh4der_sqsend_rec_t run_v[2u * SH4DER_FOGCURVE_TABLE] __attribute__((aligned(32)));

/* one read-back against the expected result */
typedef struct { unsigned n, wrong, slope, worst, mark, fx, fy, want, got; int bias; } s8_read_t;

static struct {
    unsigned kind, far_i, show;
    float speed, s, shift;
    unsigned l_kind, l_far;                 /* what the chip holds (l_kind past the kinds: nothing yet) */
    float l_shift;
    float tbl[SH4DER_FOGCURVE_TABLE], far;
    unsigned frames;
    s8_read_t live;
    unsigned dma_fail, rtt_fail;
} s8;

/* PLAY ALL's script: a the curve, b the far depth's step, c what the fog does, d the speed in metres per second */
static const ph_cue_t cue[] = {
    { SH4DER_FOGCURVE_SMOOTH, 4, PHF_SHOW_ALL,           9,  { "A canyon at sunset. The haze is one curve", "of fog: thicker the farther away." } },
    { SH4DER_FOGCURVE_SMOOTH, 4, PHF_SHOW_ALL,           9,  { "Each sunbeam is a see-through box, drawn in fog", "mode 2: the fog depends on each pixel's own depth." } },
    { SH4DER_FOGCURVE_SMOOTH, 4, PHF_SHOW_ALL,           9,  { "Its see-through amount is read from the fog", "table at each pixel: the main processor does no work." } },
    { SH4DER_FOGCURVE_SMOOTH, 4, PHF_SHOW_ALL,           9,  { "Near the camera the table is 0, so a beam", "fades out as we fly into it." } },
    { SH4DER_FOGCURVE_SMOOTH, 4, PHF_SHOW_ALL | S8_FIRE, 9,  { "A dart in a beam flashes white.", "Each corner of the dart gets its own fog." } },
    { SH4DER_FOGCURVE_LAYERS, 2, PHF_SHOW_ALL,           9,  { "Four steps of fog, and the far depth halved:", "the haze comes in layers." } },
    { SH4DER_FOGCURVE_RINGS,  4, PHF_SHOW_ALL,           12, { "Bands in the fog table move a little each frame:", "the rings rush toward us." } },
    { SH4DER_FOGCURVE_SMOOTH, 4, PHF_SHOW_FLAT,          9,  { "Without mode 2, a beam is a flat slab of light,", "as bright near as far." } },
    { SH4DER_FOGCURVE_SMOOTH, 4, PHF_SHOW_ALL,           9,  { "Back to the haze.", "Next: a check of the fog table." } },
};

static void s8_fini(void) {
    if (target) pvr_mem_free(target);
    if (white) pvr_mem_free(white);
    target = white = NULL;
}

static int s8_init(void) {
    static uint16_t texels[8u * 8u] __attribute__((aligned(32)));
    pvr_poly_cxt_t cxt;
    unsigned i;

    target = white = NULL;
    phf_init();
    target = pvr_mem_malloc(sizeof rb);
    white = pvr_mem_malloc(sizeof texels);
    if (!target || !white) { s8_fini(); return 0; }
    for (i = 0; i < 8u * 8u; i++) texels[i] = 0xffffu;   /* white: twiddled or not, the same */
    pvr_txr_load(texels, white, sizeof texels);

    for (i = 0; i < 2u; i++) {
        pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the world, the sky and the check's ground */
        cxt.gen.culling = PVR_CULLING_NONE;
        cxt.gen.fog_type = i ? PVR_FOG_TABLE : PVR_FOG_DISABLE;
        pvr_poly_compile(&hdr_world[i], &cxt);
    }
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, 8, 8, white, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.shading = PVR_SHADE_GOURAUD;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    sh4der_fogcurve_flash_cxt(&cxt);            /* the darts: per-vertex fog, the amount in the offset alpha */
    pvr_poly_compile(&hdr_dart, &cxt);
    sh4der_fogcurve_sheet_hdr(&hdr_sheet[1], 0, PVR_DEPTHCMP_GEQUAL);
    sh4der_fogcurve_sheet_hdr(&hdr_shaft[1], 1, PVR_DEPTHCMP_GEQUAL);
    for (i = 0; i < 2u; i++) {                  /* the flat sheet and beam: their vertex alpha, no fog */
        pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
        cxt.gen.culling = PVR_CULLING_NONE;
        cxt.blend.src = PVR_BLEND_SRCALPHA;
        cxt.blend.dst = i ? PVR_BLEND_ONE : PVR_BLEND_INVSRCALPHA;
        cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(i ? &hdr_shaft[0] : &hdr_sheet[0], &cxt);
    }
    if (sh4der_poly_hdr_ok((const uint32_t *)&hdr_world[0]) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_world[1]) &&
        sh4der_poly_hdr_ok((const uint32_t *)&hdr_dart) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_sheet[0]) &&
        sh4der_poly_hdr_ok((const uint32_t *)&hdr_sheet[1]) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_shaft[0]) &&
        sh4der_poly_hdr_ok((const uint32_t *)&hdr_shaft[1]))
        return 1;
    s8_fini();
    return 0;
}

/* the scene's table worked out on the SH-4 when its curve, far depth or rings moved; 1 when the chip must take it
   (table_load), which marks it as held */
static int table_make(int force) {
    sh4der_fogcurve_t c;

    if (!force && s8.l_kind == s8.kind && s8.l_far == s8.far_i && (s8.kind != SH4DER_FOGCURVE_RINGS || s8.l_shift == s8.shift))
        return 0;
    sh4der_fogcurve_init(&c, s8.kind);
    c.shift = s8.shift;
    s8.far = sh4der_fogcurve_far_held(fars[s8.far_i % S8_FARS]);
    sh4der_fogcurve_table(&c, s8.far, s8.tbl);
    s8.l_kind = s8.kind; s8.l_far = s8.far_i; s8.l_shift = s8.shift;
    return 1;
}

/* the scene's table and haze colour into the chip, once the PVR is idle */
static void table_load(void) {
    ph_wait_idle();
    sh4der_fogcurve_load(s8.tbl, s8.far, PHF_C_HAZE);
}

static void s8_enter(int mode) {
    (void)mode;
    s8.kind = SH4DER_FOGCURVE_SMOOTH; s8.far_i = S8_FAR_DEFAULT; s8.show = PHF_SHOW_ALL;
    s8.speed = PHF_SPEED; s8.s = s8.shift = 0.0f;
    s8.frames = 0u;
    memset(&s8.live, 0, sizeof s8.live);
    s8.dma_fail = s8.rtt_fail = 0u;
    phf_init();
    pvr_set_bg_color((float)((PHF_C_HAZE >> 16) & 255u) * (1.0f / 255.0f), (float)((PHF_C_HAZE >> 8) & 255u) * (1.0f / 255.0f),
                     (float)(PHF_C_HAZE & 255u) * (1.0f / 255.0f));
    ph_wait_idle();
    sh4der_fogcurve_vertex_rgb(PHF_C_FLASH);
    (void)table_make(1);
    table_load();
}

static void s8_leave(void) {
    vid_set_dithering(true);
}

static void s8_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    (void)before;
    s8.kind = now->a % SH4DER_FOGCURVE_KINDS;
    s8.far_i = now->b % S8_FARS;
    s8.show = (now->c & ~S8_FIRE) % PHF_SHOWS;
    s8.speed = (float)now->d;
    if (now->c & S8_FIRE) phf_d.fire = 1;
}

static void s8_key(unsigned hit) {
    if (hit & CONT_A) phf_d.fire = 1;
    if (hit & CONT_X) s8.kind = (s8.kind + 1u) % SH4DER_FOGCURVE_KINDS;
    if (hit & CONT_Y) s8.show = (s8.show + 1u) % PHF_SHOWS;
    if ((hit & CONT_DPAD_RIGHT) && s8.far_i + 1u < S8_FARS) s8.far_i++;
    if ((hit & CONT_DPAD_LEFT) && s8.far_i > 0u) s8.far_i--;
    if (hit & CONT_DPAD_UP) s8.speed = sh4der_clamp_(s8.speed + S8_SPEED_STEP, 0.0f, S8_SPEED_MAX);
    if (hit & CONT_DPAD_DOWN) s8.speed = sh4der_clamp_(s8.speed - S8_SPEED_STEP, 0.0f, S8_SPEED_MAX);
}

static void s8_hud(char *route, char *line, char *dials) {
    snprintf(route, PH_LINE + 1u, "8 FOG SHAFT  %s  FAR %u M  %u M/S%s", kind_name[s8.kind % SH4DER_FOGCURVE_KINDS],
             (unsigned)fars[s8.far_i % S8_FARS], (unsigned)s8.speed, show_name[s8.show % PHF_SHOWS]);
    if (s8.show == PHF_SHOW_FLAT)        snprintf(line, PH_LINE + 1u, "no mode 2: a fixed alpha, no fade by distance, glare up close");
    else if (s8.show == PHF_SHOW_NOFOG)  snprintf(line, PH_LINE + 1u, "no table fog on the world: the canyon ends in a hard edge");
    else if (s8.kind == SH4DER_FOGCURVE_LAYERS) snprintf(line, PH_LINE + 1u, "the table in %u steps: haze in layers, beams in slices", SH4DER_FOGCURVE_STEPS);
    else if (s8.kind == SH4DER_FOGCURVE_RINGS)  snprintf(line, PH_LINE + 1u, "bands in the table, moved every frame: rings rush in");
    else                                 snprintf(line, PH_LINE + 1u, "mode 2: alpha = the table at each pixel's own depth");
    if (s8.dma_fail || s8.rtt_fail)
        snprintf(dials, PH_LINE + 1u, "read back failed: downloads %u, target scenes refused %u", s8.dma_fail, s8.rtt_fail);
    else if (!s8.live.n)
        snprintf(dials, PH_LINE + 1u, "read back: none yet");
    else if (s8.live.mark)
        snprintf(dials, PH_LINE + 1u, "read back: %u pixels never written by the download", s8.live.mark);
    else if (s8.live.wrong)
        snprintf(dials, PH_LINE + 1u, "read back: %u of %u off, first %u,%u want %u got %u", s8.live.wrong, s8.live.n,
                 s8.live.fx, s8.live.fy, s8.live.want, s8.live.got);
    else
        snprintf(dials, PH_LINE + 1u, "read back: 0 of %u off the table, mean %+.2f codes", s8.live.n,
                 (double)((float)s8.live.bias / (float)s8.live.n));
}

/* ---- the check's target: the mode 2 sheet over its ground, or the per-vertex quads ---- */

static void ck_quad_(unsigned i, float x0, float y0, float x1, float y1, float z0, float z1, uint32_t argb, uint32_t o0, uint32_t o1, unsigned pass) {
    sh4der_sqsend_rec_t *v = &ck_v[4u * i];
    unsigned c;

    for (c = 0; c < 4u; c++) {
        const int right = c == 1u || c == 2u, low = c >= 2u;

        v[c].flags = PH_CMD_VERTEX;
        v[c].x = right ? x1 : x0;
        v[c].y = low ? y1 : y0;
        v[c].z = low ? z1 : z0;
        v[c].u = v[c].v = 0.5f;
        v[c].argb = argb;
        v[c].oargb = low ? o1 : o0;
    }
    ck_poly[i].off = (uint16_t)(4u * i); ck_poly[i].n = 4u; ck_poly[i].pass = (uint8_t)pass;
}

/* the check's picture for case ck (PHF_CK_N for the live sample: the scene's table), into the target */
static int ck_pass(unsigned ck) {
    const float half = (float)(PHF_TW / 2u), row = (float)(PHF_TH / PHF_STRIPS);
    unsigned b, h, n = 0u;

    if (ck == PHF_CK_VERTEX) {
        ck_quad_(0u, 0.0f, 0.0f, half, (float)PHF_TH, 1.0f, 1.0f, 0xff000000u, 0u, 0xff000000u, 0u);
        ck_quad_(1u, half, 0.0f, (float)PHF_TW, (float)PHF_TH, 1.0f, 1.0f, 0xff000000u | PHF_CK_BLUE, 0u, 0xff000000u, 0u);
        n = 2u;
    } else {
        for (h = 0; h < 2u; h++)
            for (b = 0; b < PHF_STRIPS; b++, n++)
                ck_quad_(n, half * (float)h, row * (float)b, half * (float)(h + 1u), row * (float)(b + 1u), phf_ck_z[b], phf_ck_z[b + 1u],
                         0xffffffffu, 0u, 0u, h);
    }
    if (ph_scene_begin_rtt(target, PHF_TW, PHF_TH, PHF_TW) < 0) { s8.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_rect(&hdr_world[0], 0.0f, 0.0f, half, (float)PHF_TH, 2.0f * PH_BG_Z, 0xff000000u);
    ph_rect(&hdr_world[0], half, 0.0f, (float)PHF_TW, (float)PHF_TH, 2.0f * PH_BG_Z, 0xff000000u | PHF_CK_BG);
    if (ck == PHF_CK_VERTEX) ph_send(&hdr_dart, ck_poly, n, ck_v, 0u);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (ck != PHF_CK_VERTEX) {
        ph_send(&hdr_sheet[1], ck_poly, n, ck_v, 0u);
        ph_send(&hdr_shaft[1], ck_poly, n, ck_v, 1u);
    }
    pvr_list_finish();
    ph_scene_finish();
    ph_wait_idle();
    return 1;
}

/* the target downloaded (ck_pass waited for its render), into a buffer filled with S8_MARK first */
static int read_target(void) {
    uint64_t a;
    unsigned i;

    pvr_wait_render_done();                 /* returns at once when no render is busy */
    for (i = 0; i < PHF_TW * PHF_TH; i++) rb[i] = S8_MARK;
    a = timer_us_gettime64();
    if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s8.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    return 1;
}

/* every pixel's green against the expected range, PHF_CK_CODES either side; the expected value is the same along a
   row in each half, so it is worked out once per row and half */
static void measure(unsigned ck, const float *tbl, float far, uint32_t fog, s8_read_t *r) {
    unsigned x, y, h;

    memset(r, 0, sizeof *r);
    for (y = 0; y < PHF_TH; y++)
        for (h = 0; h < 2u; h++) {
            unsigned lo, hi, mid;

            if (ck == PHF_CK_VERTEX) phf_ck_vertex(h * (PHF_TW / 2u), y, &lo, &hi, &mid);
            else phf_ck_sheet(tbl, far, fog, h * (PHF_TW / 2u), y, &lo, &hi, &mid);
            for (x = h * (PHF_TW / 2u); x < (h + 1u) * (PHF_TW / 2u); x++) {
                const uint16_t px = rb[y * PHF_TW + x];
                const unsigned g = (px >> 5) & 63u;
                const unsigned d = g + PHF_CK_CODES < lo ? lo - g : g > hi + PHF_CK_CODES ? g - hi : 0u;

                r->mark += px == S8_MARK;
                r->slope += lo != hi;
                r->bias += (int)g - (int)mid;
                if (d) {
                    if (d > r->worst) r->worst = d;
                    if (r->wrong++ == 0u) { r->fx = x; r->fy = y; r->want = mid; r->got = g; }
                }
                r->n++;
            }
        }
}

/* ---- the screen ---- */

/* the table's graph as runs of a strip, every triangle checked */
static void graph_draw(void) {
    uint8_t keep[2u * SH4DER_FOGCURVE_TABLE];
    const unsigned ntri = 2u * (SH4DER_FOGCURVE_TABLE - 1u);
    unsigned t = 0u, first, len;

    phf_graph_build(S8_GRAPH_X, S8_GRAPH_Y, 0xff000000u | PHF_C_HAZE);
    (void)sh4der_strip_rows_keep(&phf_graph[0].x, &phf_graph[1].x, 16u, SH4DER_FOGCURVE_TABLE, SH4DER_GUARD_MIN_AREA2_PX, keep);
    ph_rect(&ph_hdr_blend, S8_GRAPH_X - 4.0f, S8_GRAPH_Y - 4.0f, S8_GRAPH_X + PHF_GRAPH_W + 4.0f, S8_GRAPH_Y + PHF_GRAPH_H + 4.0f, 7.0f, 0xd0140c24u);
    pvr_prim(&ph_hdr_blend, sizeof ph_hdr_blend);
    while ((len = sh4der_strip_run(keep, ntri, &t, &first)) != 0u) {
        const unsigned n = len + 2u;

        memcpy(run_v, &phf_graph[first], n * sizeof run_v[0]);
        run_v[n - 1u].flags = PVR_CMD_VERTEX_EOL;
        pvr_prim(run_v, n * sizeof run_v[0]);
    }
}

/* a read-back of the scene's own table every S8_READ_EVERY frames, with dithering off for that render only */
static void live_sample(void) {
    s8.frames++;
    if (!ph_tech || (s8.frames - 1u) % S8_READ_EVERY != 0u) return;
    ph_wait_idle();
    vid_set_dithering(false);
    phf_ck_edges(s8.far);
    if (ck_pass(PHF_CK_N) && read_target()) measure(PHF_CK_N, s8.tbl, s8.far, PHF_C_HAZE, &s8.live);
    vid_set_dithering(true);
}

/* out of line, as the other scenes' frames: the check calls it with constant times */
static __attribute__((noinline)) void s8_frame(float t, float dt, int mode) {
    const int fog = s8.show != PHF_SHOW_NOFOG, m2 = s8.show != PHF_SHOW_FLAT;
    int load;

    if (mode != PH_MODE_CHECK) {
        s8.s += s8.speed * dt;
        if (s8.s >= (float)PHF_PERIOD * PHF_SEG_M) s8.s -= (float)PHF_PERIOD * PHF_SEG_M;
        if (s8.kind == SH4DER_FOGCURVE_RINGS) {
            s8.shift += s8.speed * dt * S8_RING_RATE;
            if (s8.shift >= SH4DER_FOGCURVE_RING) s8.shift -= SH4DER_FOGCURVE_RING;
        }
    }
    load = table_make(0);                   /* a new table made on the SH-4 first, loaded into the chip after the build */
    phf_set_table(s8.tbl, s8.far, PHF_C_HAZE, fog);

    phf_build(s8.s, t, mode == PH_MODE_CHECK ? 0.0f : dt);
    shz_xmtrx_load_4x4(&phf_f.mtx);
    ksma_pvr_project(phf_v.scr, phf_v.src, phf_nv_world);
    phf_after_project();

    if (load) table_load();
    if (mode != PH_MODE_CHECK) live_sample();

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_world[0], phf_poly, phf_npoly, phf_v.scr, PHF_P_SKY);
    ph_send(&hdr_world[fog], phf_poly, phf_npoly, phf_v.scr, PHF_P_FLOOR);
    ph_send(&hdr_world[fog], phf_poly, phf_npoly, phf_v.scr, PHF_P_WALL);
    ph_send(&hdr_dart, phf_poly, phf_npoly, phf_v.scr, PHF_P_DART);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    ph_send(&hdr_sheet[m2], phf_poly, phf_npoly, phf_v.scr, PHF_P_SHEET);
    ph_send(&hdr_shaft[m2], phf_poly, phf_npoly, phf_v.scr, PHF_P_SHAFT);
    ph_send(&hdr_shaft[0], phf_poly, phf_npoly, phf_v.scr, PHF_P_LIT);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare) graph_draw();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

static s8_read_t ck[PHF_CK_N];
static unsigned ck_dma_fail, ck_rtt_fail;

static void s8_check(void) {
    sh4der_fogcurve_t c;
    float tbl[SH4DER_FOGCURVE_TABLE], far = s8.far;
    unsigned i;

    memcpy(tbl, s8.tbl, sizeof tbl);
    s8.dma_fail = s8.rtt_fail = 0u;
    for (i = 0; i < PHF_CK_N; i++) {
        const unsigned dma0 = s8.dma_fail, rtt0 = s8.rtt_fail;

        ph_frame_wait();
        s8_frame(3.0f, 0.0f, PH_MODE_CHECK);
        ph_wait_idle();
        if (i != PHF_CK_VERTEX) {
            phf_ck_curve(i, &c, &far);
            sh4der_fogcurve_table(&c, far, tbl);
            sh4der_fogcurve_load(tbl, far, 0xffffffu);
            phf_ck_edges(far);
        }
        vid_set_dithering(false);
        memset(&ck[i], 0, sizeof ck[i]);
        if (ck_pass(i) && read_target()) measure(i, tbl, far, 0xffffffu, &ck[i]);
        vid_set_dithering(true);
        ph_ui.check_pass[i] = ck[i].n > 0u && ck[i].wrong == 0u && ck[i].mark == 0u && s8.dma_fail == dma0 && s8.rtt_fail == rtt0;
        s8.l_kind = SH4DER_FOGCURVE_KINDS;  /* the scene's table goes back in before the next screen */
    }
    ck_dma_fail = s8.dma_fail;
    ck_rtt_fail = s8.rtt_fail;
    ph_ui.check_n = PHF_CK_N;
    ph_ui.check_done = 1u;
    (void)table_make(1);
    table_load();
}

static void s8_report(void) {
    unsigned i;

    ph_say("FOG SHAFT: fog table and vertex fog against the expected result");
    ph_say("Table cases: a sheet in fog mode 2 whose 1/w runs over nearly");
    ph_say("eight halvings of the distance, 8 rows per strip, drawn into a");
    ph_say("%u x %u target, blended over black on the left and added over", PHF_TW, PHF_TH);
    ph_say("blue on the right, read back by DMA. Each pixel's green against");
    ph_say("the table as the chip reads it (the entry pair round the pixel's");
    ph_say("1/w, interpolated), a quarter of an entry either side allowed.");
    ph_say("Layers: four steps, far depth 128 m. Far 64: the smooth curve,");
    ph_say("far depth 64 m. Vertex fog: a quad whose offset alpha runs from");
    ph_say("0 to 255 top to bottom, toward white over black and over blue.");
    ph_say("Over %u green codes (of 63) outside that is wrong. Mean: the", PHF_CK_CODES);
    ph_say("average signed difference from the middle value, in codes.");
    ph_say(" ");
    for (i = 0; i < PHF_CK_N; i++) {
        const s8_read_t *q = &ck[i];
        const double mean = q->n ? (double)q->bias / (double)q->n : 0.0;

        if (q->wrong) {
            ph_say("%-10s n %u  wrong %u  worst %u codes  FAIL", case_name[i], q->n, q->wrong, q->worst);
            ph_say("  first wrong pixel %u,%u: want %u, got %u", q->fx, q->fy, q->want, q->got);
        } else
            ph_say("%-10s n %u  wrong 0  on a slope %u  mean %+.2f  %s", case_name[i], q->n, q->slope, mean,
                   ph_ui.check_pass[i] ? "PASS" : "FAIL");
        if (q->mark) ph_say("  %u pixels never written by the download", q->mark);
    }
    ph_say("downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_fog = {
    "8 FOG SHAFT", "sunbeams and haze from the fog table, a flash from vertex fog",
    "A flash  X curve  Y fog  <> far depth  ^v speed",
    cue, sizeof cue / sizeof cue[0],
    s8_init, s8_fini, s8_enter, s8_leave, s8_cue_to, s8_key, s8_hud, s8_frame, s8_check, s8_report,
};
