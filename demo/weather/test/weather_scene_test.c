/* SH4DER-PVR demo: the weather scene's host test

   demo/weather/test/weather_scene_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   On SH4ZAM's software back end: the street's quads, the moves clear of the house and the lamp and inside the rain's
   full weight, the walk through the doorway (dry in the room, full in the street, 0 at the box's edge), the gust table
   in range and closed at its wrap, the street's strips in front of the eye from the room and the
   street, and the whole cost run counted through the library's draws: what each setting sends a frame (a host count,
   DERIVED, not a console time). */

#include "weather_scene.h"
#include "../../../test/fx_harness.h"

static void street(void) {
    sh4der_fxworld_t w;
    sh4der_emit_rec_t r[5];
    static const sh4der_campath_pose_t pose[2] = { { 0.0f, 12.0f, 0.0f }, { 0.0f, -6.0f, SHZ_F_PI } };   /* the room looking out; the street looking in */
    unsigned n = wx_build(), i, k, strips[2] = { 0, 0 }, bad = 0;

    FXH_CHECK(n > 0u && n < WX_QUADS_MAX, "the street's quads: %u", n);
    for (k = 0; k < 2u; k++) {
        sh4der_fx_init(&w, 1);
        FXH_CHECK(sh4der_fxcam_pose(&w, &pose[k], WX_EYE_Y, WX_PITCH, WX_FOV_Y, WX_W, WX_H), "camera");
        for (i = 0; i < n; i++) {
            const unsigned m = sh4der_fxcam_quad(&w, (const float (*)[3])wx_quad[i].p, wx_uv0, wx_quad[i].argb, WX_NEAR, r);
            unsigned j;

            if (!m) continue;
            strips[k]++;
            for (j = 0; j < m; j++) if (!isfinite(r[j].x) || !isfinite(r[j].y) || !(r[j].z > 0.0f) || r[j].z > 1.0f / WX_NEAR + 1e-3f) bad++;
            if (r[m - 1u].flags != 0xF0000000u) bad++;
        }
    }
    printf("weather_scene_test: %u street quads; strips in front: %u from the room, %u from the street\n", n, strips[0], strips[1]);
    FXH_CHECK(strips[0] > 10u && strips[1] > 10u && bad == 0u, "every strip in front of the eye, ended (%u bad)", bad);
}

static void moves(void) {
    static const float lamp[1][3] = { { WX_LAMP_X, WX_LAMP_Z, 0.6f } };
    unsigned i;

    for (i = 0; i < WX_MOVES; i++) {
        const unsigned c = sh4der_campath_clear(&wx_move[i], -WX_RAIN_HX, WX_RAIN_HX,
                                                -WX_RAIN_HZ, WX_HOUSE_Z0 - 0.5f, lamp, 1u);

        FXH_CHECK(c == 0u, "move %u: %u frames out of the full rain, in the house or at the lamp", i, c);
    }
}

static void walk(void) {
    sh4der_fxworld_t w;
    const unsigned frames = sh4der_campath_frames(&wx_walk);
    float wt[WX_BINS] = { 0 }, last = -1.0f;
    unsigned n[WX_BINS] = { 0 }, f, b, wall = 0;

    wx_world(&w);
    for (f = 0; f < frames; f++) {
        sh4der_campath_pose_t p;

        if (!sh4der_campath_pose(&wx_walk, f, &p)) continue;
        if (sh4der_abs_(p.z - WX_HOUSE_Z0) < 0.3f && sh4der_abs_(p.x) > WX_DOOR_HW - 0.2f) wall++;
        b = wx_walk_bin(&p);
        wt[b] += sh4der_fx_weight_at(&w, p.x, p.z, 0, 0); n[b]++;
        last = sh4der_fx_weight_at(&w, p.x, p.z, 0, 0);
    }
    printf("weather_scene_test: walk, the rain's weight by bin:");
    for (b = 0; b < WX_BINS; b++) printf(" %.2f", n[b] ? (double)(wt[b] / (float)n[b]) : -1.0);
    printf("\n");
    FXH_CHECK(wall == 0u, "the walk goes through the doorway (%u frames at the wall)", wall);
    FXH_CHECK(n[0] && wt[0] / (float)n[0] < 0.01f, "dry in the room");
    FXH_CHECK(n[4] && wt[4] / (float)n[4] > 0.99f, "full in the street");
    FXH_CHECK(n[WX_BINS - 1u] && wt[WX_BINS - 1u] / (float)n[WX_BINS - 1u] < 0.6f, "falling in the feather");
    (void)last;
}

static void gusts(void) {
    unsigned i, bad = 0;
    float g;

    for (i = 0; i <= 2000u; i++) {
        g = wx_gust_at((float)i * 0.0137f);
        if (!(g >= 0.0f && g <= 1.0f)) bad++;
    }
    FXH_CHECK(bad == 0u, "the gusts in 0..1");
    FXH_CHECK(sh4der_abs_(wx_gust_at(0.0f) - wx_gust_at(WX_GUST_PERIOD - 1e-4f)) < 1e-3f, "the table closes at its wrap");
    FXH_CHECK(sh4der_abs_(wx_gust_at(6.0f) - 0.9f) < 1e-5f && sh4der_abs_(wx_gust_at(5.0f) - 0.525f) < 1e-4f, "a row and a point between rows");
}

/* the whole run through the library's draws into a counter: the vertices a counted frame, each setting and move */
static void run(void) {
    static sh4der_fxworld_t w;
    static sh4der_emit_t e;
    static sh4der_splash_t s;
    static sh4der_puddle_t p;
    static sh4der_costsweep_t cs;
    sh4der_costsweep_view_t v;
    fxh_count_t c;
    unsigned i, k, f = 0, off_sent = 0;
    float sum[WX_SETS][WX_MOVES] = { { 0 } };
    unsigned cnt[WX_SETS][WX_MOVES] = { { 0 } }, worst = 0;

    wx_world(&w);
    sh4der_emit_init(&e, WX_SEED);
    sh4der_emit_preset(&e, SH4DER_EMIT_RAIN);
    fxh_fake_headers(&e);
    sh4der_splash_init(&s, WX_SEED);
    for (i = 0; i < (unsigned)SH4DER_SPLASH_HDRS; i++) { s.hdr[i][0] = 0x80000000u | (0x10u + i); for (k = 1; k < 8u; k++) s.hdr[i][k] = 0u; }
    sh4der_puddle_init(&p, WX_SEED);
    p.hdr[0] = 0x80000020u; for (k = 1; k < 8u; k++) p.hdr[k] = 0u;
    wx_puddles(&p);
    fxh_count_reset(&c);
    sh4der_emit_sink(&e, fxh_count_send, &c);
    sh4der_splash_sink(&s, fxh_count_send, &c);
    sh4der_puddle_sink(&p, fxh_count_send, &c);
    for (i = 0; i < 300u; i++) sh4der_puddle_step(&p, &w, 1.0f, SH4DER_FX_DT_MAX);
    FXH_CHECK(p.wet == 1.0f, "the puddles start full");
    FXH_CHECK(sh4der_costsweep_init(&cs, wx_set, WX_SETS, WX_REF, wx_move, WX_MOVES), "the run's tables");
    printf("weather_scene_test: the run is %u frames\n", sh4der_costsweep_total(&cs));
    while (sh4der_costsweep_step(&cs, &v)) {
        sh4der_costsweep_frame_t fr;
        const float wgt = wx_set[v.set].value;
        const int mode = (wx_set[v.set].flags & WX_MODE_QUAD) ? SH4DER_EMIT_QUAD : SH4DER_EMIT_TRI;
        uint32_t verts;

        sh4der_fxcam_pose(&w, &v.pose, WX_EYE_Y, WX_PITCH, WX_FOV_Y, WX_W, WX_H);
        wx_wind(&w, f++);
        sh4der_fx_step(&w, WX_DT);
        sh4der_puddle_step(&p, &w, 1.0f, WX_DT);
        fxh_count_reset(&c);
        sh4der_puddle_draw(&p, &e, &w, wgt);
        sh4der_emit_draw(&e, &w, mode, wgt);
        sh4der_splash_draw(&s, &e, &w, wgt);
        verts = e.verts + s.verts + p.verts;
        if (c.verts != verts || c.bad || c.short_strips) worst++;
        if (v.set == WX_REF) off_sent += c.bytes;
        if (v.counted && v.wait) { sum[v.set][v.move] += (float)verts; cnt[v.set][v.move]++; }
        memset(&fr, 0, sizeof fr);
        fr.verts = verts;
        sh4der_costsweep_record(&cs, &fr);
    }
    FXH_CHECK(cs.done && off_sent == 0u && worst == 0u, "the run ends; OFF sends nothing; every send counted and well formed (%u not)", worst);
    printf("weather_scene_test: vertices a counted frame (host count, DERIVED), line / spin / circle:\n");
    for (i = 0; i < WX_SETS; i++)
        printf("  %-4s %6.0f %6.0f %6.0f\n", wx_set[i].name, cnt[i][0] ? (double)(sum[i][0] / (float)cnt[i][0]) : 0.0,
               cnt[i][1] ? (double)(sum[i][1] / (float)cnt[i][1]) : 0.0, cnt[i][2] ? (double)(sum[i][2] / (float)cnt[i][2]) : 0.0);
    FXH_CHECK(sum[3][0] > sum[1][0] && sum[6][0] > sum[4][0], "more weight, more vertices");
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    street();
    moves();
    walk();
    gusts();
    run();
    if (fxh_fails) { printf("weather_scene_test: %d FAILED\n", fxh_fails); return 1; }
    printf("weather_scene_test: ok\n");
    return 0;
}
