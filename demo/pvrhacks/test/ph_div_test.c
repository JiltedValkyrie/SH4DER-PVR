/* SH4DER-PVR demo: the PVR hacks disc's neon grid scene, host check

   demo/pvrhacks/test/ph_div_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_div.h on SH4ZAM's software back end:
     - the divides' triangles: each on its own pixel of the target's used rows, with its area, holding its pixel's
       centre;
     - over the script, at zoom 1, through the dolly's swing and at its narrowest: nothing is refused for want of room;
       no line left out (a corner outside the divider's range) shows on the screen; the craft is in front of the eye;
     - a target holding exactly what the expected result says (the texel an exact interpolation picks) decodes to within
       half a step of the SH-4's own divide: one texture, and two with each coarse row; with every U off by a quarter of
       a coarse step, or half a fine one, still within the check's 1 pixel and 0.2 pixel;
     - every corner's p and q give back its screen place.
   -ppm <dir> writes the screen at a few moments (<dir>/phd_<t>_<fine><row>_<k>_<frames late>.ppm) and the expected target, three
   times its size (<dir>/phd_target.ppm): the host preview.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_div_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ksma_pvr.h>
#include "sh4der_guard.h"
#include "../ph_div.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint16_t rb[PHD_TW * PHD_TH];

static int inside_(const sh4der_sqsend_rec_t *a, const sh4der_sqsend_rec_t *b, const sh4der_sqsend_rec_t *c, float x, float y) {
    const float e0 = (b->x - a->x) * (y - a->y) - (b->y - a->y) * (x - a->x);
    const float e1 = (c->x - b->x) * (y - b->y) - (c->y - b->y) * (x - b->x);
    const float e2 = (a->x - c->x) * (y - c->y) - (a->y - c->y) * (x - c->x);

    return (e0 > 0.0f && e1 > 0.0f && e2 > 0.0f) || (e0 < 0.0f && e1 < 0.0f && e2 < 0.0f);
}

static void layout(void) {
    static uint8_t used[PHD_TW * PHD_TH];
    unsigned pass, a, v, bad = 0u, twice = 0u;

    memset(used, 0, sizeof used);
    for (pass = 0; pass < 2u; pass++)
        for (a = 0; a < 2u; a++)
            for (v = 0; v < PHD_NV; v++) {
                const sh4der_sqsend_rec_t *r = phd_tri[pass][a][v];
                const unsigned px = phd_px(pass, a, v), x = px % PHD_TW, y = px / PHD_TW;

                bad += px >= PHD_TW * 16u || !inside_(&r[0], &r[1], &r[2], (float)x + 0.5f, (float)y + 0.5f);
                bad += !sh4der_tri_area_px_ok(r[0].x, r[0].y, r[1].x, r[1].y, r[2].x, r[2].y, SH4DER_GUARD_MIN_AREA2_PX);
                bad += r[2].u != (pass ? (float)SH4DER_QUADDIV_FINE : 1.0f) || r[2].flags != 0xf0000000u;
                if (px < PHD_TW * PHD_TH) twice += used[px]++ != 0u;
            }
    printf("ph_div: %u divides' triangles, %u off their pixel or with no area, %u pixels used twice\n", 4u * PHD_NV, bad, twice);
    CHECK(bad == 0u && twice == 0u);
}

/* how much of a line left out would show: its points on the screen, in front of the eye */
static unsigned shows_(unsigned a, unsigned b) {
    unsigned s, n = 0u;

    for (s = 0; s <= 64u; s++) {
        const float k = (float)s * (1.0f / 64.0f);
        const float x = phd_vx[a] + k * (phd_vx[b] - phd_vx[a]), y = phd_vy[a] + k * (phd_vy[b] - phd_vy[a]);
        const float z = phd_vz[a] + k * (phd_vz[b] - phd_vz[a]);

        if (z > 0.05f) {
            const float sx = 320.0f + phd_f.cam.focal * x / z, sy = 240.0f - phd_f.cam.focal * y / z;

            n += sx >= 0.0f && sx < 640.0f && sy >= 0.0f && sy < 480.0f;
        }
    }
    return n;
}

static unsigned dropped_(void) {
    unsigned i, j, n = 0u;

    for (j = 0; j < PHD_N; j++)
        for (i = 0; i < PHD_N; i++) {
            const unsigned v = j * PHD_N + i;
            const int lit = (phd_now.argb[v] >> 24) > 4u;

            if (i + 1u < PHD_N && !(phd_in[v] && phd_in[v + 1u]) && (lit || (phd_now.argb[v + 1u] >> 24) > 4u)) n += shows_(v, v + 1u) > 0u;
            if (j + 1u < PHD_N && !(phd_in[v] && phd_in[v + PHD_N]) && (lit || (phd_now.argb[v + PHD_N] >> 24) > 4u)) n += shows_(v, v + PHD_N) > 0u;
        }
    return n;
}

static void script(void) {
    unsigned f, full = 0u, drop = 0u, drop_frames = 0u, behind = 0u, few = 0u, nmin = PHD_NV, pass, short_lines = 0u;
    double polys = 0.0;

    for (pass = 0; pass < 3u; pass++)
        for (f = 0; f < 43u * 30u; f++) {
            const float t = (float)f * (1.0f / 30.0f), k = pass == 0u ? 1.0f : pass == 1u ? phd_zoom_at(t) : PHD_ZOOM_MAX;
            unsigned v, n = 0u, d;

            phd_build(t, k);
            for (v = 0; v < PHD_NV; v++) n += phd_in[v];
            for (v = 0; v < PHD_N; v++) {           /* a line along the floor on the screen reaches its bottom edge */
                float ex, ey;

                if (!phd_in[v] || !phd_in[v + PHD_N] || phd_sx[v] < 0.0f || phd_sx[v] >= 640.0f) continue;
                short_lines += phd_sy[v] < 480.0f && !phd_reach_(phd_sx[v], phd_sy[v], phd_sx[v + PHD_N], phd_sy[v + PHD_N], &ex, &ey);
            }
            phd_lines(&phd_now, 1);
            shz_xmtrx_load_4x4(&phd_f.mtx);
            ksma_pvr_project(phd_w.scr, phd_w.src, phd_nw);
            phd_craft_edges();
            full += phd_full;
            polys += phd_np;
            d = dropped_();
            drop += d;
            drop_frames += d > 0u;
            if (n < nmin) nmin = n;
            few += n < 100u;
            for (v = 0; v < phd_nw; v++) {
                const float dv[3] = { phd_w.src[v].x - phd_f.eye[0], phd_w.src[v].y - phd_f.eye[1], phd_w.src[v].z - phd_f.eye[2] };

                behind += sh4der_dot3_(dv, phd_f.cam.f) < 1.0f;
            }
        }
    printf("ph_div: over the script three times (zoom 1, swinging, %.1f): %.0f screen polygons per frame, %u refused, "
           "%u lines left out that would show (%u frames), %u lines along the floor short of the bottom edge, "
           "fewest corners drawn %u, craft corners near the eye %u\n",
           (double)PHD_ZOOM_MAX, polys / (3.0 * 43.0 * 30.0), full, drop, drop_frames, short_lines, nmin, behind);
    CHECK(full == 0u && drop == 0u && behind == 0u && few == 0u && short_lines == 0u);
}

/* the target as the expected result says it, at time t, for a coarse row, with U off by `off` steps */
static void expect_target(unsigned row, float off_c, float off_f) {
    unsigned v, a, pass;

    memset(rb, 0, sizeof rb);
    phd_set_row(row);
    CHECK(phd_tri[0][0][0][0].v == sh4der_quaddiv_v(row) && phd_tri[1][1][PHD_NV - 1u][2].v == sh4der_quaddiv_v(0u));
    for (v = 0; v < PHD_NV; v++)
        for (a = 0; a < 2u; a++)
            for (pass = 0; pass < 2u; pass++) {
                const float p = phd_pq[v][2u * a], q = phd_pq[v][2u * a + 1u];
                const float t = sh4der_quaddiv_u(p, q, 1.0f, 0.5f) + (pass ? off_f / 8192.0f : off_c / 1024.0f);

                rb[phd_px(pass, a, v)] = sh4der_quaddiv_code(t, pass ? SH4DER_QUADDIV_FINE : 1u, pass ? 0u : row);
            }
}

static float recip_x, recip_y;

static void worst_(unsigned fine, float *wx, float *wy) {
    static phd_grid_t g;
    float ex, ey;
    unsigned v;

    phd_decode(rb, fine, &g);
    phd_err(&g, &ex, &ey);                   /* against the SH-4's answer by reciprocal: the scene's own HUD figure */
    recip_x = fmaxf(recip_x, ex); recip_y = fmaxf(recip_y, ey);
    *wx = *wy = 0.0f;
    for (v = 0; v < PHD_NV; v++) {
        float x, y;

        if (!g.ok[v]) continue;
        phd_true(v, &x, &y);
        *wx = fmaxf(*wx, fabsf(g.x[v] - x));
        *wy = fmaxf(*wy, fabsf(g.y[v] - y));
    }
}

static void decode(void) {
    static const float ts[4] = { 0.0f, 3.0f, 11.0f, 27.5f }, ks[4] = { 1.0f, 1.0f, 1.6f, 1.8f };
    float w1x = 0.0f, w1y = 0.0f, w2x = 0.0f, w2y = 0.0f, o1x = 0.0f, o1y = 0.0f, o2x = 0.0f, o2y = 0.0f, wx, wy, pq = 0.0f;
    unsigned c, row, v;

    for (c = 0; c < 4u; c++) {
        phd_build(ts[c], ks[c]);
        for (v = 0; v < PHD_NV; v++) {
            float x, y;

            if (!phd_in[v]) continue;
            phd_true(v, &x, &y);
            pq = fmaxf(pq, fabsf(sh4der_quaddiv_answer(&phd_rx, phd_pq[v][1] / (phd_pq[v][0] + phd_pq[v][1])) - x));
            pq = fmaxf(pq, fabsf(sh4der_quaddiv_answer(&phd_ry, phd_pq[v][3] / (phd_pq[v][2] + phd_pq[v][3])) - y));
        }
        expect_target(0u, 0.0f, 0.0f);
        worst_(0u, &wx, &wy);
        w1x = fmaxf(w1x, wx); w1y = fmaxf(w1y, wy);
        for (row = 0; row < SH4DER_QUADDIV_ROWS; row++) {
            expect_target(row, 0.0f, 0.0f);
            worst_(1u, &wx, &wy);
            w2x = fmaxf(w2x, wx); w2y = fmaxf(w2y, wy);
        }
        expect_target(0u, 0.25f, -0.5f);
        worst_(0u, &wx, &wy);
        o1x = fmaxf(o1x, wx); o1y = fmaxf(o1y, wy);
        worst_(1u, &wx, &wy);
        o2x = fmaxf(o2x, wx); o2y = fmaxf(o2y, wy);
        expect_target(0u, -0.25f, 0.5f);
        worst_(0u, &wx, &wy);
        o1x = fmaxf(o1x, wx); o1y = fmaxf(o1y, wy);
        worst_(1u, &wx, &wy);
        o2x = fmaxf(o2x, wx); o2y = fmaxf(o2y, wy);
    }
    printf("ph_div: p and q give back the place to %.4f px; the expected target decodes to x %.3f y %.3f px (one texture), "
           "x %.3f y %.3f (two, every row); with U a little off, x %.3f y %.3f and x %.3f y %.3f\n",
           (double)pq, (double)w1x, (double)w1y, (double)w2x, (double)w2y, (double)o1x, (double)o1y, (double)o2x, (double)o2y);
    printf("ph_div: against the SH-4's answer by reciprocal (what the scene's top line shows), at most x %.3f y %.3f px\n",
           (double)recip_x, (double)recip_y);
    CHECK(pq < 0.01f);
    CHECK(w1x <= 0.5f * 1280.0f / 1024.0f + 0.01f && w1y <= 0.5f * 768.0f / 1024.0f + 0.01f);
    CHECK(w2x <= 0.5f * 1280.0f / 8192.0f + 0.01f && w2y <= 0.5f * 768.0f / 8192.0f + 0.01f);
    CHECK(o1x <= PHD_TOL1 && o1y <= PHD_TOL1 && o2x <= PHD_TOL2 && o2y <= PHD_TOL2);
}

/* ---- the preview: the polygons filled at each pixel's centre, the opaque ones in order, then the light ---- */

static float img[480][640][3];
static uint8_t craft[480][640];

static void fill_(const sh4der_sqsend_rec_t *v, unsigned n, int mode, int mask_craft) {
    unsigned k;

    for (k = 1; k + 1u < n; k++) {
        const sh4der_sqsend_rec_t *a = &v[0], *b = &v[k], *c = &v[k + 1u];
        const float det = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
        int x0 = (int)floorf(fminf(a->x, fminf(b->x, c->x))), x1 = (int)ceilf(fmaxf(a->x, fmaxf(b->x, c->x)));
        int y0 = (int)floorf(fminf(a->y, fminf(b->y, c->y))), y1 = (int)ceilf(fmaxf(a->y, fmaxf(b->y, c->y)));
        int x, y;

        if (fabsf(det) < 1e-6f) continue;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > 640) x1 = 640;
        if (y1 > 480) y1 = 480;
        for (y = y0; y < y1; y++)
            for (x = x0; x < x1; x++) {
                const float px = (float)x + 0.5f, py = (float)y + 0.5f;
                const float s = ((px - a->x) * (c->y - a->y) - (py - a->y) * (c->x - a->x)) / det;
                const float t = ((b->x - a->x) * (py - a->y) - (b->y - a->y) * (px - a->x)) / det;
                float w[3], col[4];
                unsigned ch;

                if (s < 0.0f || t < 0.0f || s + t > 1.0f) continue;
                if (mask_craft && craft[y][x]) continue;
                w[0] = 1.0f - s - t; w[1] = s; w[2] = t;
                for (ch = 0; ch < 4u; ch++) {
                    const unsigned sh = ch == 3u ? 24u : 16u - 8u * ch;

                    col[ch] = (w[0] * (float)((a->argb >> sh) & 255u) + w[1] * (float)((b->argb >> sh) & 255u) + w[2] * (float)((c->argb >> sh) & 255u)) / 255.0f;
                }
                for (ch = 0; ch < 3u; ch++) {
                    float *o = &img[y][x][ch];

                    if (mode == 0) *o = col[ch];
                    else if (mode == 1) *o = fminf(1.0f, *o + col[ch] * col[3]);
                    else *o = *o * (1.0f - col[3]) + col[ch] * col[3];
                }
                if (mode == 3) craft[y][x] = 1u;
            }
    }
}

static void pass_(const ph_poly_t *poly, unsigned np, const sh4der_sqsend_rec_t *v, unsigned pass, int mode, int mask) {
    unsigned i;

    for (i = 0; i < np; i++) if (poly[i].pass == pass) fill_(&v[poly[i].off], poly[i].n, mode, mask);
}

static void write_ppm(const char *path, unsigned w, unsigned h, const float *rgb) {
    FILE *f = fopen(path, "rb");
    unsigned p;

    if (f) { fclose(f); fprintf(stderr, "ph_div: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_div: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (p = 0; p < w * h * 3u; p++) fputc((int)(fminf(1.0f, fmaxf(0.0f, rgb[p])) * 255.0f + 0.5f), f);
    fclose(f);
    printf("ph_div: wrote %s\n", path);
}

static void ppm(const char *dir, float t, unsigned fine, unsigned row, float k, unsigned lag_frames) {
    static phd_grid_t late;
    char path[512];

    /* the grid drawn late: the corners worked out lag_frames earlier */
    if (lag_frames) {
        phd_build(t - (float)lag_frames * (1.0f / 30.0f), k);
        late = phd_now;
    }
    phd_build(t, k);
    expect_target(row, 0.0f, 0.0f);
    {
        static phd_grid_t g;

        phd_decode(rb, fine, &g);
        phd_lines(lag_frames ? &late : &g, 1);
    }
    shz_xmtrx_load_4x4(&phd_f.mtx);
    ksma_pvr_project(phd_w.scr, phd_w.src, phd_nw);
    phd_craft_edges();
    memset(img, 0, sizeof img);
    memset(craft, 0, sizeof craft);
    pass_(phd_poly, phd_np, phd_s, PHD_P_SKY, 0, 0);
    pass_(phd_poly, phd_np, phd_s, PHD_P_SUN, 0, 0);
    pass_(phd_poly, phd_np, phd_s, PHD_P_MTN, 0, 0);
    pass_(phd_poly, phd_np, phd_s, PHD_P_FLOOR, 0, 0);
    pass_(phd_wpoly, phd_nwp, phd_w.scr, PHD_W_CRAFT, 3, 0);
    pass_(phd_poly, phd_np, phd_s, PHD_P_STAR, 1, 1);
    pass_(phd_poly, phd_np, phd_s, PHD_P_HAZE, 1, 1);
    pass_(phd_poly, phd_np, phd_s, PHD_P_GLOW, 1, 1);
    pass_(phd_poly, phd_np, phd_s, PHD_P_CORE, 1, 1);
    pass_(phd_poly, phd_np, phd_s, PHD_P_WIRE, 2, 1);
    pass_(phd_wpoly, phd_nwp, phd_w.scr, PHD_W_FLAME, 1, 0);
    pass_(phd_poly, phd_np, phd_s, PHD_P_EDGE, 1, 0);
    snprintf(path, sizeof path, "%s/phd_%04.1f_%u%u_%.2f_%u.ppm", dir, (double)t, fine, row, (double)k, lag_frames);
    write_ppm(path, 640u, 480u, &img[0][0][0]);
}

static void ppm_target(const char *dir) {
    static float t[48][192][3];
    char path[512];
    unsigned x, y;

    phd_build(3.0f, 1.0f);
    expect_target(0u, 0.0f, 0.0f);
    for (y = 0; y < 48u; y++)
        for (x = 0; x < 192u; x++) {
            const uint16_t h = rb[(y / 3u) * PHD_TW + x / 3u];

            t[y][x][0] = (float)(h >> 11) / 31.0f;
            t[y][x][1] = (float)((h >> 5) & 63u) / 63.0f;
            t[y][x][2] = (float)(h & 31u) / 31.0f;
        }
    snprintf(path, sizeof path, "%s/phd_target.ppm", dir);
    write_ppm(path, 192u, 48u, &t[0][0][0]);
}

int main(int argc, char **argv) {
    if (!phd_init()) { fprintf(stderr, "FAIL: set up\n"); return 1; }
    layout();
    script();
    decode();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        ppm(argv[2], 3.0f, 0u, 0u, 1.0f, 0u);
        ppm(argv[2], 21.0f, 0u, 2u, 1.0f, 0u);
        ppm(argv[2], 26.0f, 0u, 0u, 1.0f, 8u);
        ppm(argv[2], 36.0f, 1u, 0u, 1.7f, 0u);
        ppm_target(argv[2]);
    }
    if (fails) { fprintf(stderr, "ph_div_test: %d failed\n", fails); return 1; }
    printf("ph_div_test: ok\n");
    return 0;
}
