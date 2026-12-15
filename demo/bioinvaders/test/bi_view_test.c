/* Bio Invaders: host test of the frame's vertex records (demo/bioinvaders/bi_view.h)

   demo/bioinvaders/test/bi_view_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

   What it checks:
     1 places   the crosshair is the middle of the screen and of a hidden picture; one micrometre is BI_K screen pixels;
                up on the field is up on the screen; the view stops where the field ends
     2 tissue   wherever the view looks, every pixel of the tissue's hidden picture below the vessel's wall lies inside
                some cell's cone, so the picture has no hole
     3 frames   an infection nobody fights, on every kind and difficulty, with the microscope sweeping the field: in
                every frame each set of records is whole strips of three or four, every number is finite, no set
                passes its room, and nothing but germ blobs in a crowd is ever left out
                the blob pictures are shown over every tile a blob's quad touches; the alarm's rings and the glow
                through the wall are drawn when they should be
     4 haze     the fog table clears the depth in focus and hazes the other: the tissue a little in shallow focus,
                the cells on top in deep focus
     5 text     a line's width is what bi_text_w says, and a run of lit pixels is one quad

   Build (from the repository's root; SH4ZAM's software back end does the maths):
     make build/demo_test/bi_view_test
*/

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../bi_view.h"

static unsigned checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; if (fails < 40u) printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static bi_view_t view;
static bi_sim_t sim;

static void t_places(void) {
    float x = 1000.0f, y = 1000.0f;

    bi_init(&sim, 3u, BI_NORMAL, BI_CLUMP);
    bi_view_build(&view, &sim, 10.0f, -20.0f, 0.0f, 0.0f);
    CHECK(view.cx == 10.0f && view.cy == -20.0f);
    CHECK(bi_sx(&view, 10.0f) == BI_SCR_CX && bi_sy(&view, -20.0f) == BI_SCR_CY);
    CHECK(bi_tx(&view, 10.0f) == 128.0f && bi_ty(&view, -20.0f) == 128.0f);
    CHECK(bi_sx(&view, 11.0f) - bi_sx(&view, 10.0f) == BI_K && bi_sy(&view, -19.0f) < bi_sy(&view, -20.0f));
    CHECK(bi_sx(&view, 10.0f + 0.5f * BI_WIN / BI_K) == BI_SCR_CX + 0.5f * BI_WIN && bi_tx(&view, 10.0f + 0.5f * BI_WIN / BI_K) == (float)BI_TW);
    bi_view_clamp(&x, &y);
    CHECK(x == BI_X1 - 30.0f && y == BI_Y1 - 25.0f);
    x = y = -1000.0f;
    bi_view_clamp(&x, &y);
    CHECK(x == BI_X0 + 30.0f && y == BI_Y0 + 30.0f);
}

/* strips of three or four to the set's end, finite numbers */
static void strips(const bi_rec_t *rec, unsigned n, unsigned max) {
    unsigned i = 0, k;

    CHECK(n <= max);
    while (i < n) {
        const unsigned len = bi_strip_len(rec, i, n);

        CHECK(len == 3u || len == 4u);
        if (len != 3u && len != 4u) return;
        for (k = i; k < i + len; k++) {
            CHECK(rec[k].x == rec[k].x && rec[k].y == rec[k].y && rec[k].z > 0.0f);
            CHECK(rec[k].x > -4000.0f && rec[k].x < 4000.0f && rec[k].y > -4000.0f && rec[k].y < 4000.0f);
            CHECK(rec[k].flags == (k + 1u == i + len ? 0xf0000000u : 0xe0000000u));
        }
        i += len;
    }
}

static void t_tissue(void) {
    static const float at[][2] = { { 0.0f, 0.0f }, { BI_X0, BI_Y0 }, { BI_X1, BI_Y1 }, { -77.3f, 31.9f }, { 123.4f, -66.6f }, { 5.5f, 40.0f } };
    unsigned a, i;
    int px, py;

    bi_init(&sim, 5u, BI_NORMAL, BI_HIDE);
    for (a = 0; a < sizeof at / sizeof at[0]; a++) {
        unsigned holes = 0;

        bi_view_build(&view, &sim, at[a][0], at[a][1], 0.0f, 0.0f);
        strips(view.cone, view.ncone, BI_CONES_MAX * BI_CONE_SIDES * 3u);
        for (py = 2; py < (int)BI_TW; py += 6)
            for (px = 2; px < (int)BI_TW; px += 6) {
                const float wx = view.cx + ((float)px - 128.0f) / BI_TK, wy = view.cy - ((float)py - 128.0f) / BI_TK;
                int in = 0;

                if (wy > BI_WALL_Y - 12.0f || wy < BI_Y0 || wx < BI_X0 || wx > BI_X1) continue;   /* the vessel, or off the field */
                for (i = 0; i < view.ncone && !in; i += BI_CONE_SIDES * 3u)                       /* a cone's first record is its point */
                    in = sh4der_len2_(view.cone[i].x - (float)px, view.cone[i].y - (float)py) < (0.95f * BI_CONE_R) * (0.95f * BI_CONE_R);
                holes += !in;
            }
        CHECK(holes == 0u);
        CHECK(view.dropped == 0u);
    }
}

/* every tile a body (0) or nucleus (1) blob's quad touches lies under one of the show quads */
static void covered(int nuc) {
    const bi_rec_t *blob = nuc ? view.nuc : view.body, *show = nuc ? view.show_nuc : view.show_body;
    const unsigned nblob = nuc ? view.nnuc : view.nbody, nshow = nuc ? view.nshow_nuc : view.nshow_body;
    const float tile = (float)BI_TW / (float)BI_TILES, step = BI_WIN / (float)BI_TILES, left = BI_SCR_CX - 0.5f * BI_WIN;
    uint8_t on[BI_TILES][BI_TILES];
    unsigned i;
    int x, y;

    memset(on, 0, sizeof on);
    for (i = 0; i + 3u < nshow; i += 4u)
        for (y = 0; y < (int)BI_TILES; y++)
            for (x = 0; x < (int)BI_TILES; x++) {
                const float cx = left + step * ((float)x + 0.5f), cy = step * ((float)y + 0.5f);

                if (cx > show[i].x && cx < show[i + 3u].x && cy > show[i].y && cy < show[i + 3u].y) {
                    on[y][x] = 1u;
                    CHECK(sh4der_abs_(show[i].u * (float)BI_TW - (show[i].x - left) * ((float)BI_TW / BI_WIN)) < 0.01f);
                }
            }
    for (i = 0; i + 3u < nblob; i += 4u) {
        float x0 = blob[i].x, x1 = blob[i].x, y0 = blob[i].y, y1 = blob[i].y;
        unsigned c;

        for (c = 1; c < 4u; c++) {
            x0 = shz_fminf(x0, blob[i + c].x); x1 = shz_fmaxf(x1, blob[i + c].x);
            y0 = shz_fminf(y0, blob[i + c].y); y1 = shz_fmaxf(y1, blob[i + c].y);
        }
        for (y = (int)(y0 / tile) - 1; y <= (int)(y1 / tile) + 1; y++)
            for (x = (int)(x0 / tile) - 1; x <= (int)(x1 / tile) + 1; x++) {
                const float tx0 = tile * (float)x, ty0 = tile * (float)y;

                if (x < 0 || y < 0 || x >= (int)BI_TILES || y >= (int)BI_TILES) continue;
                if (x1 <= tx0 || x0 >= tx0 + tile || y1 <= ty0 || y0 >= ty0 + tile) continue;
                CHECK(on[y][x]);
            }
    }
    if (!nuc) CHECK(view.nshow_rim == view.nshow_body);
}

static void t_frames(void) {
    unsigned d, t, most_body = 0, most_tr = 0, most_op = 0, most_cone = 0, most_drop = 0, frames = 0;
    unsigned tiles = 0, rings = 0, ghosts = 0, squeeze_seen = 0;
    bi_input_t in;
    int n;

    memset(&in, 0, sizeof in);
    for (d = 0; d < BI_DIFFS; d++)
        for (t = 0; t < BI_TYPES; t++) {
            bi_init(&sim, 40u + t, d, t);
            sim.energy = 60;                                     /* a gate and an eater placed, so every shape is drawn */
            in.x = sim.crack[0].x; in.y = BI_WALL_Y; in.gate = 1u;
            bi_step(&sim, &in);
            in.gate = 0u; in.y = sim.crack[0].y + 10.0f; in.eater = 1u;
            bi_step(&sim, &in);
            in.eater = 0u;
            for (n = 0; n < 30 * 600 && sim.state == BI_PLAY; n++) {
                const float tm = (float)n * BI_DT;
                unsigned in_view = 0;
                int i;

                in.x = 150.0f * shz_sinf(0.31f * tm);
                in.y = -20.0f + 80.0f * shz_sinf(0.47f * tm + 1.0f);
                in.focus = (n / 150) & 1 ? 1.0f : 0.0f;
                in.alarm = (n % 90) == 0;
                bi_step(&sim, &in);
                if (n % 5) continue;
                bi_view_build(&view, &sim, in.x, in.y, in.focus, tm);
                frames++;
                strips(view.cone, view.ncone, BI_CONES_MAX * BI_CONE_SIDES * 3u);
                strips(view.body, view.nbody, BI_BODY_MAX * 4u);
                strips(view.nuc, view.nnuc, BI_NUC_MAX * 4u);
                strips(view.op, view.nop, BI_OP_MAX);
                strips(view.tr, view.ntr, BI_TR_MAX);
                strips(view.show_rim, view.nshow_rim, BI_SHOW_MAX);
                strips(view.show_body, view.nshow_body, BI_SHOW_MAX);
                strips(view.show_nuc, view.nshow_nuc, BI_SHOW_MAX);
                strips(view.ghost, view.nghost, BI_GHOST_MAX);
                strips(view.eye, view.neye, BI_EYE_MAX);
                strips(view.ring, view.nring, BI_RING_MAX);
                strips(view.haze, view.nhaze, BI_HAZE_MAX);
                covered(0);
                covered(1);
                for (i = 0; i < (int)view.nshow_body; i += 4)
                    tiles += (unsigned)((view.show_body[i + 3].x - view.show_body[i].x) * ((float)BI_TILES / BI_WIN) + 0.5f);
                if (sim.alarm_t > 0.0f && sim.alarm_t < 0.45f) CHECK(view.nring > 0u);
                if (sim.alarm_t <= 0.0f) CHECK(view.nring == 0u);
                rings += view.nring > 0u;
                ghosts += view.nghost > 0u;
                for (i = 0; i < BI_WHITES_MAX; i++)
                    if (sim.white[i].state == BI_W_SQUEEZE && sh4der_abs_(sim.white[i].x - view.cx) < 70.0f) {
                        squeeze_seen++;
                        CHECK(view.nghost > 0u);
                        break;
                    }
                for (i = 0; i < BI_GERMS_MAX; i++)
                    in_view += sim.germ[i].state != BI_G_NONE && sh4der_abs_(sim.germ[i].x - view.cx) < 70.0f && sh4der_abs_(sim.germ[i].y - view.cy) < 70.0f;
                if (in_view <= 40u) CHECK(view.dropped == 0u);   /* only a crowd of germs is ever cut short */
                if (view.nbody > most_body) most_body = view.nbody;
                if (view.ntr > most_tr) most_tr = view.ntr;
                if (view.nop > most_op) most_op = view.nop;
                if (view.ncone > most_cone) most_cone = view.ncone;
                if (view.dropped > most_drop) most_drop = view.dropped;
            }
        }
    printf("%u frames: at most %u cones, %u body blobs, %u opaque records, %u translucent records; %u shapes left out of the fullest frame\n",
           frames, most_cone / (BI_CONE_SIDES * 3u), most_body / 4u, most_op, most_tr, most_drop);
    printf("the body pictures shown over %.1f of %u tiles a frame on average; rings in %u frames; a glow through the wall in %u (%u with a cell squeezing through in view)\n",
           (double)tiles / (double)frames, BI_TILES * BI_TILES, rings, ghosts, squeeze_seen);
    CHECK(frames > 1000u && most_cone > 0u && most_body > 0u);
    CHECK(rings > 0u && ghosts > 0u && squeeze_seen > 0u && tiles < frames * BI_TILES * BI_TILES);
}

static void t_haze(void) {
    float shallow_deep, shallow_top, deep_deep, deep_top;

    bi_init(&sim, 7u, BI_NORMAL, BI_HIDE);
    bi_view_build(&view, &sim, 0.0f, 0.0f, 0.0f, 0.0f);
    shallow_deep = sh4der_fogcurve_at(view.haze_tbl, BI_HAZE_FAR, BI_Z_DEEP);
    shallow_top = sh4der_fogcurve_at(view.haze_tbl, BI_HAZE_FAR, BI_Z_OVER);
    CHECK(sh4der_abs_(shallow_deep - BI_HAZE_DEEP) < 0.02f && shallow_top < 0.008f && view.nhaze == 4u && view.haze[0].z == BI_Z_DEEP);
    bi_view_build(&view, &sim, 0.0f, 0.0f, 1.0f, 0.0f);
    deep_deep = sh4der_fogcurve_at(view.haze_tbl, BI_HAZE_FAR, BI_Z_DEEP);
    deep_top = sh4der_fogcurve_at(view.haze_tbl, BI_HAZE_FAR, BI_Z_OVER);
    CHECK(deep_deep < 0.008f && sh4der_abs_(deep_top - BI_HAZE_TOP) < 0.02f && view.nhaze == 4u && view.haze[0].z == BI_Z_OVER);
    /* both sheets read the table inside its range, not held at an end; the far depth is held exactly */
    CHECK(sh4der_fogcurve_entry(BI_HAZE_FAR, BI_Z_DEEP) > 1.0f && sh4der_fogcurve_entry(BI_HAZE_FAR, BI_Z_OVER) < 127.0f);
    CHECK(sh4der_fogcurve_far_held(BI_HAZE_FAR) == BI_HAZE_FAR);
    printf("haze: shallow focus %.2f on the tissue and %.2f on top; deep focus %.2f and %.2f\n",
           (double)shallow_deep, (double)shallow_top, (double)deep_deep, (double)deep_top);
}

static void t_text(void) {
    unsigned n = 0, dropped = 0;
    bi_rec_t rec[64];
    const bi_out_t o = { rec, &n, 64u, &dropped };
    float w;

    w = bi_text(&o, 10.0f, 20.0f, 2.0f, "-", 1.0f, 0xffffffffu);        /* three lit pixels in one row: one quad */
    CHECK(n == 4u && w == bi_text_w("-", 2.0f) && w == 8.0f);
    CHECK(rec[0].x == 10.0f && rec[3].x == 16.0f && rec[0].y == 24.0f && rec[3].y == 26.0f);
    n = 0;
    w = bi_text(&o, 0.0f, 0.0f, 1.0f, "I I", 1.0f, 0xffffffffu);
    CHECK(w == bi_text_w("I I", 1.0f) && w == 14.0f && n == 2u * 5u * 4u && dropped == 0u);
    n = 0;
    bi_text(&o, 0.0f, 0.0f, 1.0f, "WWWWWWWW", 1.0f, 0xffffffffu);      /* more than the room: left out and counted, never past it */
    CHECK(n <= 64u && dropped > 0u);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    t_places();
    t_tissue();
    t_frames();
    t_haze();
    t_text();
    printf("bi_view_test: %u checks, %u failed\n", checks, fails);
    return fails ? 1 : 0;
}
