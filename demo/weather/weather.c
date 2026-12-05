/*
 * SH4DER-PVR demo: the weather cost run, the Dreamcast program.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A night street with one lamp, a house whose doorway opens on a dry room, two placed puddles and the hashed ones, in
 * rain (weather_scene.h). The weather is the library's: the effect world (sh4der_fxbase.h) with the gusts from the
 * scene's table, the rain (sh4der_emit.h, RAIN), the splashes (sh4der_splash.h) and the puddles (sh4der_puddle.h).
 * It runs by itself:
 *   1. The cost sweep (sh4der_costsweep.h): OFF (no weather, the reference), then the weight 0.25, 0.5 and 1 in TRI and
 *      in QUAD, each over three camera moves (sh4der_campath.h: a line, a turn on the spot, a circle), each move twice:
 *      pass T reads the frame time, pass P waits for every render and reads the PVR's time.
 *   2. The walk at weight 1, TRI: from the dry room out through the doorway, across the street and into the rain's
 *      feather, and back; out reads the frame time, back the PVR's.
 *   3. Two result pages. A and B turn them; Start on the last runs it all again; A held 2 s on the last, or A+B+X+Y
 *      anywhere, goes back to the suite's menu.
 *
 * One frame: the pose, the wind from the table and the world's step; the opaque list (the street, cut at the near plane
 * and sent with pvr_prim, the same in every setting); the translucent list (the puddles, the rain, the splashes); the
 * scene ended through sh4der_pvrx_scene_finish; in pass P, sh4der_pvrx_wait_idle and the render's time.
 */

#include <kos.h>
#include <string.h>

#include "weather_scene.h"
#include "sh4der_pvrx.h"
#include "sh4der_page.h"
#include "sh4der_suite.h"

static sh4der_fxworld_t   world;
static sh4der_emit_t      rain;
static sh4der_splash_t    splash;
static sh4der_puddle_t    puddle;
static sh4der_costsweep_t run;
static wx_bin_t           bins[WX_BINS];
static pvr_poly_hdr_t     op_hdr;
static sh4der_emit_rec_t  strip[5] __attribute__((aligned(32)));
static unsigned           frame_no;
static uint64_t           last_start;
static sh4der_pvrx_ta_t   ta_last;

/* the render just finished: wait for it and read its time, microseconds */
static uint32_t render_wait(void) {
    pvr_stats_t st;

    sh4der_pvrx_wait_idle();
    if (pvr_get_stats(&st) < 0) return 0u;
    return (uint32_t)(st.rnd_last_time / 1000u);
}

static void quit_keys(void) {
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    suite_exit(SUITE_KEYS);             /* the menu (shuts the PVR down itself); comes back only on a disc with no menu */
}

/* 1 when the run is to stop: A+B+X+Y goes to the menu, Start (with no menu) ends the run */
static int pad_stop(void) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;

    if (!st) return 0;
    if ((st->buttons & SUITE_KEYS_ALL) == SUITE_KEYS_ALL && suite_present()) quit_keys();
    return (st->buttons & CONT_START) && !suite_present() && frame_no > 60u;
}

static int setup(void) {
    pvr_poly_cxt_t cxt;

    pvr_init_defaults();
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    pvr_set_bg_color(0.02f, 0.03f, 0.06f);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&op_hdr, &cxt);

    wx_build();
    wx_world(&world);
    sh4der_emit_init(&rain, WX_SEED);
    sh4der_emit_preset(&rain, SH4DER_EMIT_RAIN);
    sh4der_splash_init(&splash, WX_SEED);
    sh4der_puddle_init(&puddle, WX_SEED);
    wx_puddles(&puddle);
    if (!sh4der_emit_setup(&rain) || !sh4der_splash_setup(&splash) || !sh4der_puddle_setup(&puddle, &splash)) return 0;
    for (unsigned i = 0; i < 300u; i++) sh4der_puddle_step(&puddle, &world, 1.0f, SH4DER_FX_DT_MAX);   /* the puddles full before the run */
    memset(bins, 0, sizeof bins);
    frame_no = 0u;
    last_start = 0u;
    sh4der_pvrx_ta_errors(&ta_last);
    return 1;
}

/* one frame at a pose, weight and mode; returns the rain's particles. *verts gets the weather's vertices, *ta the TA's
   error events since the last frame, *frame_us the time since the last frame's start */
static unsigned frame(const sh4der_campath_pose_t *pose, float weight, int mode, uint32_t *verts, uint32_t *ta, uint32_t *frame_us) {
    sh4der_pvrx_ta_t now, d;
    unsigned drops, i;
    const uint64_t start = timer_us_gettime64();

    *frame_us = last_start ? (uint32_t)(start - last_start) : 0u;
    last_start = start;
    sh4der_fxcam_pose(&world, pose, WX_EYE_Y, WX_PITCH, WX_FOV_Y, WX_W, WX_H);
    wx_wind(&world, frame_no++);
    sh4der_fx_step(&world, WX_DT);
    sh4der_puddle_step(&puddle, &world, 1.0f, WX_DT);

    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&op_hdr, sizeof op_hdr);
    for (i = 0; i < wx_nquad; i++) {
        const unsigned n = sh4der_fxcam_quad(&world, (const float (*)[3])wx_quad[i].p, wx_uv0, wx_quad[i].argb, WX_NEAR, strip);

        if (n) pvr_prim(strip, n * sizeof strip[0]);
    }
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    sh4der_puddle_draw(&puddle, &rain, &world, weight);
    drops = sh4der_emit_draw(&rain, &world, mode, weight);
    sh4der_splash_draw(&splash, &rain, &world, weight);
    pvr_list_finish();
    sh4der_pvrx_scene_finish();

    *verts = rain.verts + splash.verts + puddle.verts;
    sh4der_pvrx_ta_errors(&now);
    sh4der_pvrx_ta_since(&now, &ta_last, &d);
    ta_last = now;
    for (*ta = 0u, i = 0; i < SH4DER_PVRX_TA_EVENTS; i++) *ta += d.n[i];
    return drops;
}

/* the sweep, then the walk; 0 when it was stopped early */
static int run_all(void) {
    sh4der_costsweep_view_t v;
    const unsigned walk_frames = sh4der_campath_frames(&wx_walk), half = (sh4der_campath_body(&wx_walk) - 1u) / 2u;
    unsigned f;

    (void)sh4der_costsweep_init(&run, wx_set, WX_SETS, WX_REF, wx_move, WX_MOVES);   /* refused: done at once, the pages say so */
    while (sh4der_costsweep_step(&run, &v)) {
        sh4der_costsweep_frame_t fr;

        if (pad_stop()) return 0;
        memset(&fr, 0, sizeof fr);
        (void)frame(&v.pose, wx_set[v.set].value, (wx_set[v.set].flags & WX_MODE_QUAD) ? SH4DER_EMIT_QUAD : SH4DER_EMIT_TRI,
                    &fr.verts, &fr.ta_events, &fr.frame_us);
        if (v.wait) fr.pvr_b_us = render_wait();
        sh4der_costsweep_record(&run, &fr);
    }
    last_start = 0u;
    for (f = 0; f < walk_frames; f++) {
        sh4der_campath_pose_t p;
        uint32_t verts, ta, us;
        const int counted = sh4der_campath_pose(&wx_walk, f, &p);
        const int back = counted && f - wx_walk.lead > half;
        unsigned drops;
        wx_bin_t *b = &bins[wx_walk_bin(&p)];

        if (pad_stop()) return 0;
        drops = frame(&p, wx_set[WX_WALK_SET].value, SH4DER_EMIT_TRI, &verts, &ta, &us);
        if (back) {
            b->pvr_us += render_wait();
            b->n_back++;
            last_start = 0u;                /* the next frame's time would hold this wait */
        } else if (counted && us) {
            b->frame_us += us;
            b->weight += sh4der_fx_eye_weight(&world);
            b->drops += (float)drops;
            b->n_out++;
        }
    }
    return 1;
}

static void walk_lines(void) {
    char r[4][80];
    int n[4];
    unsigned b;

    pg_say("WALK T100: room, door, street, feather; 8 bins of %.1f m", (double)(wx_walk.len / (float)WX_BINS));
    n[0] = snprintf(r[0], sizeof r[0], "wt   ");
    n[1] = snprintf(r[1], sizeof r[1], "drop ");
    n[2] = snprintf(r[2], sizeof r[2], "frm  ");
    n[3] = snprintf(r[3], sizeof r[3], "pvr  ");
    for (b = 0; b < WX_BINS; b++) {
        const wx_bin_t *x = &bins[b];
        const float no = x->n_out ? sh4der_recip_pos_((float)x->n_out) : 0.0f, nb = x->n_back ? sh4der_recip_pos_((float)x->n_back) : 0.0f;

        n[0] += snprintf(r[0] + n[0], sizeof r[0] - (size_t)n[0], "%6.2f", (double)(x->weight * no));
        n[1] += snprintf(r[1] + n[1], sizeof r[1] - (size_t)n[1], "%6.0f", (double)(x->drops * no));
        n[2] += snprintf(r[2] + n[2], sizeof r[2] - (size_t)n[2], "%6.1f", (double)((float)x->frame_us * no * 1.0e-3f));
        n[3] += snprintf(r[3] + n[3], sizeof r[3] - (size_t)n[3], "%6.1f", (double)((float)x->pvr_us * nb * 1.0e-3f));
    }
    for (b = 0; b < 4u; b++) pg_say("%s", r[b]);
}

/* the pages; 1 when Start on the last page asks for the run again */
static int pages(int stopped) {
    unsigned page = 0u, prev = ~0u;
    const char *keys = suite_keys_text("A B turn, Start on last: rerun");

    sh4der_pvrx_wait_idle();
    sh4der_emit_free(&rain);
    sh4der_splash_free(&splash);
    sh4der_puddle_free(&puddle);
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
    pg_nlines = 0u; pg_nplots = 0u;
    if (stopped) pg_say("stopped early by Start: the figures are part of a run");
    sh4der_costsweep_report(&run, WX_TITLE, wx_lines, WX_LINES, SH4DER_COSTSWEEP_LO_US, SH4DER_COSTSWEEP_HI_US, pg_say, pg_break);
    walk_lines();
    pg_draw(page, "WEATHER", keys);
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        const unsigned now = st ? st->buttons : 0u, n = pg_pages();

        if ((now & CONT_START) && !(prev & CONT_START) && page % n == n - 1u) return 1;
        prev = now;
        if (suite_page(now, &page, n)) pg_draw(page, "WEATHER", keys);
        thd_sleep(20);
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    suite_init();                       /* on the suite disc: the menu's binary into RAM, before anything else */
    for (;;) {
        int done;

        if (!setup()) {
            printf("weather: no video memory for the textures\n");
            sh4der_pvrx_ta_errors_hook(0);
            sh4der_pvrx_wait_hook(0);
            pvr_shutdown();
            return 1;
        }
        done = run_all();
        if (!pages(!done)) break;
    }
    return 0;
}
