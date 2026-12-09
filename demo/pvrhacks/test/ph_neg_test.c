/* SH4DER-PVR demo: the PVR hacks disc's film negatives scene, host check

   demo/pvrhacks/test/ph_neg_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_neg.h on SH4ZAM's software back end:
     - over the loop, nothing is refused for want of room, every boat is drawn and none touches the pier;
     - the sea's cut pieces cover all of the sea when the edge is off the right of the screen and none of it when it is
       off the left; between, every corner is on the inside of the edge and every four-cornered piece is flat;
     - the check's model picks, for every pixel, the cell whose rectangle holds its sample, at either pixel sample, and
       no sample lies on an edge;
     - the model's cases come out as the research page says: the full layer is 255 - d per channel, the fade's middle
       band is grey, the split's right half keeps green and blue.
   -ppm <dir> writes the screen at a few moments with the layer (<dir>/phn_<t>_<look>_<shape>.ppm) and each check
   case's target (<dir>/phn_ck<case>.ppm): the host preview.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_neg_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ksma_pvr.h>
#include "sh4der_xray.h"
#include "../ph_neg.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void project(void) {
    shz_xmtrx_load_4x4(&phn_f.mtx);
    ksma_pvr_project(phn_v.scr, phn_v.src, phn_nv_world);
    phn_after_project();
}

static void loop(void) {
    unsigned f, i, full = 0u, few = 0u, polys = 0u, touch = 0u;
    float gap = 1e9f;

    for (f = 0; f < (unsigned)(PHN_LOOP_S * 30.0f); f++) {
        unsigned boats = 0u;

        phn_build((float)f * (1.0f / 30.0f));
        full += phn_full;
        for (i = 0; i < phn_npoly; i++) boats += phn_poly[i].pass == PHN_P_BOAT;
        if (boats < 5u * 3u) few++;
        polys += phn_npoly;
        for (i = 0; i < PHN_BOATS; i++) {          /* the pier's footprint, posts included: x -4.75 .. -2.45, z to 6 */
            const float g = PHN_PIER_Z0 - 0.15f - phn_boat[i][3];

            if (g < gap) gap = g;
            touch += phn_boat[i][3] > PHN_PIER_Z0 - 0.15f && phn_boat[i][1] > -4.75f && phn_boat[i][0] < -2.45f;
        }
    }
    printf("ph_neg: over the loop, %.0f polygons per frame, %u frames with fewer than three boats in front of the eye, "
           "%u boat frames touching the pier, nearest boat %.1f m beyond its end\n", (double)polys / (PHN_LOOP_S * 30.0), few, touch, (double)gap);
    CHECK(full == 0u && few == 0u && touch == 0u && gap > 1.0f);
}

static float area_(const sh4der_sqsend_rec_t *v, unsigned n) {
    float a = 0.0f;
    unsigned k;

    for (k = 0; k < n; k++) a += v[k].x * v[(k + 1u) % n].y - v[(k + 1u) % n].x * v[k].y;
    return 0.5f * (a < 0.0f ? -a : a);
}

/* the sea-only layer's pieces: all of the sea, none of it, and half way */
static void cut(void) {
    float sea = 0.0f, all, mid;
    unsigned i, k, none, out = 0u, bent = 0u;
    float most = 0.0f;

    phn_build(7.0f);
    project();
    for (i = 0; i < phn_npoly; i++)
        if (phn_poly[i].pass == PHN_P_SEA) {
            const sh4der_sqsend_rec_t *q = &phn_v.scr[phn_poly[i].off];
            const sh4der_sqsend_rec_t t0[3] = { q[0], q[1], q[3] }, t1[3] = { q[1], q[2], q[3] };

            sea += area_(t0, 3u) + area_(t1, 3u);
        }
    phn_cut_sea(1e9f, 0xffffffffu);
    for (all = 0.0f, i = 0; i < phn_ncut; i++) all += area_(&phn_cut[phn_cut_poly[i].off], phn_cut_poly[i].n);
    phn_cut_sea(-1e9f, 0xffffffffu);
    none = phn_ncut;
    phn_cut_sea(phn_cut_edge(0.5f), 0xffffffffu);
    for (mid = 0.0f, i = 0; i < phn_ncut; i++) {
        const sh4der_sqsend_rec_t *v = &phn_cut[phn_cut_poly[i].off];

        mid += area_(v, phn_cut_poly[i].n);
        for (k = 0; k < phn_cut_poly[i].n; k++) out += v[k].x + PHN_CUT_SLANT * (v[k].y - 240.0f) > phn_cut_edge(0.5f) + 1e-3f;
        if (phn_cut_poly[i].n == 4u) {            /* the fourth corner on the plane of the first three */
            const float ax = v[1].x - v[0].x, ay = v[1].y - v[0].y, az = v[1].z - v[0].z;
            const float bx = v[2].x - v[0].x, by = v[2].y - v[0].y, bz = v[2].z - v[0].z;
            const float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
            const float dd = nx * (v[3].x - v[0].x) + ny * (v[3].y - v[0].y) + nz * (v[3].z - v[0].z);

            const float off = nz != 0.0f ? (dd / nz < 0.0f ? -dd / nz : dd / nz) / v[0].z : 0.0f;

            if (off > most) most = off;
            bent += off > 0.1f * PHN_CUT_LIFT;
        }
    }
    printf("ph_neg: sea cut: %.0f of %.0f square pixels with the edge off the right, %u pieces with it off the left, "
           "%.0f half way, %u corners outside, %u pieces off their plane by over a tenth of the lift (most %.1e of the depth)\n",
           (double)all, (double)sea, none, (double)mid, out, bent, (double)most);
    CHECK(sea > 0.0f && all > 0.999f * sea && all < 1.001f * sea && none == 0u && mid > 0.0f && mid < all && out == 0u && bent == 0u && phn_full == 0u);
}

/* every pixel's cell, from the rectangles themselves */
static void cells(void) {
    unsigned s, x, y, bad = 0u, on_edge = 0u;

    for (s = 0; s < 2u; s++) {
        const float sample = s ? 0.5f : 0.0f;

        for (y = 0; y < PHN_TW; y++)
            for (x = 0; x < PHN_TW; x++) {
                const float px = (float)x + sample, py = (float)y + sample;
                unsigned i, j, hits = 0u, at = 0u;

                for (j = 0; j < PHN_CK_ROWS; j++)
                    for (i = 0; i < PHN_CK_COLS; i++) {
                        float x0, y0, x1, y1;

                        phn_cell_rect(i, j, &x0, &y0, &x1, &y1);
                        if (px == x0 || px == x1 || py == y0 || py == y1) on_edge += px > 0.0f && py > 0.0f && px < 256.0f && py < 256.0f;
                        if (px >= x0 && px < x1 && py >= y0 && py < y1) { hits++; at = j * PHN_CK_COLS + i; }
                    }
                if (hits != 1u) { bad++; continue; }
                if (phn_ck_model(PHN_CK_FULL, x, y, sample) != sh4der_negative_565(sh4der_negative_rgb(0xffffffu, phn_cell[at], 0))) bad++;
            }
    }
    printf("ph_neg: the model's cells against the rectangles: %u wrong, %u samples on an edge\n", bad, on_edge);
    CHECK(bad == 0u && on_edge == 0u);
}

static void cases(void) {
    unsigned i, bad = 0u;

    for (i = 0; i < PHN_CK_COLS * PHN_CK_ROWS; i++) {
        const uint32_t d = phn_cell[i];
        const unsigned x = (i % PHN_CK_COLS) * 32u + 16u, y = (i / PHN_CK_COLS) * 64u + 30u;
        const uint32_t inv = ((255u - ((d >> 16) & 255u)) << 16) | ((255u - ((d >> 8) & 255u)) << 8) | (255u - (d & 255u));
        const uint16_t right = phn_ck_model(PHN_CK_SPLIT, x, y, 0.5f);

        bad += phn_ck_model(PHN_CK_FULL, x, y, 0.5f) != sh4der_negative_565(inv);
        if (x >= 128u + 16u) bad += (right & 0x07ffu) != (sh4der_negative_565(d) & 0x07ffu);   /* green and blue kept */
    }
    for (i = 0; i < PHN_TW; i += 7u) {                     /* the fade's middle band: grey, 127 or 128 */
        const uint16_t m = phn_ck_model(PHN_CK_FADE, i, 120u, 0.5f);

        const unsigned r = m >> 11, g = (m >> 5) & 63u, b = m & 31u;

        bad += (r != 15u && r != 16u) || (g != 31u && g != 32u) || (b != 15u && b != 16u);
    }
    CHECK(bad == 0u);
}

/* ---- the preview ---- */

static uint16_t ids[640u * 480u];
static float    zs[640u * 480u];
static uint32_t rgb[640u * 480u], pal[PHN_POLY_MAX + 1u];
static uint8_t  sea[PHN_POLY_MAX + 1u];

static void write_ppm(const char *path, const uint32_t *px, unsigned w, unsigned h) {
    FILE *f = fopen(path, "rb");
    unsigned p;

    if (f) { fclose(f); fprintf(stderr, "ph_neg: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_neg: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (p = 0; p < w * h; p++) {
        const unsigned char c[3] = { (unsigned char)(px[p] >> 16), (unsigned char)(px[p] >> 8), (unsigned char)px[p] };

        fwrite(c, 1, 3, f);
    }
    fclose(f);
    printf("ph_neg: wrote %s\n", path);
}

static void ppm(const char *dir, float t, const phn_dial_t *d) {
    sh4der_xray_buf_t b;
    char path[512];
    unsigned i, x, y;
    uint16_t id = 1u;
    const float size = phn_size_at(t);

    phn_build(t);
    project();
    sh4der_xray_buf_init(&b, ids, zs, 640u, 480u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (i = 0; i < phn_npoly; i++) {
        const sh4der_sqsend_rec_t *v = &phn_v.scr[phn_poly[i].off];
        unsigned k;

        pal[id] = v[0].argb;   /* flat: the first corner's colour stands for the polygon */
        sea[id] = phn_poly[i].pass == PHN_P_SEA;
        for (k = 1; k + 1u < phn_poly[i].n; k++) {
            const float a[3] = { v[0].x, v[0].y, v[0].z }, p[3] = { v[k].x, v[k].y, v[k].z }, c[3] = { v[k + 1u].x, v[k + 1u].y, v[k + 1u].z };

            (void)sh4der_xray_tri(&b, a, p, c, SH4DER_XRAY_CMP_GEQUAL, 1, id);
        }
        id++;
    }
    for (y = 0; y < 480u; y++)
        for (x = 0; x < 640u; x++) {
            const uint16_t w = ids[y * 640u + x];
            const float dx = (float)x + 0.5f - phn_sun[0].x + 26.0f, dy = (float)y + 0.5f - phn_sun[0].y;
            uint32_t c = w ? pal[w] & 0xffffffu : PHN_C_HAZE;
            int in;

            if ((!w || pal[w] == (0xff000000u | PHN_C_SKY0) || pal[w] == (0xff000000u | PHN_C_SKY1) || pal[w] == (0xff000000u | PHN_C_SKY2)) && dx * dx + dy * dy < 26.0f * 26.0f) c = PHN_C_SUN;
            if (d->shape == PHN_SHAPE_IRIS) {
                const float ix = (float)x + 0.5f - 320.0f, iy = (float)y + 0.5f - 240.0f, r = phn_iris_r(size);

                in = ix * ix + iy * iy < r * r;
            } else if (d->shape == PHN_SHAPE_WIPE) in = (float)y + 0.5f >= 480.0f - phn_wipe_h(size);
            else if (d->shape == PHN_SHAPE_SEA) in = w && sea[w] && (float)x + 0.5f + PHN_CUT_SLANT * ((float)y + 0.5f - 240.0f) <= phn_cut_edge(size);
            else in = 1;
            if (in) c = sh4der_negative_rgb(sh4der_negative_argb(d->look, d->a, d->tint), c, sh4der_negative_mixes(d->look));
            rgb[y * 640u + x] = c;
        }
    snprintf(path, sizeof path, "%s/phn_%04.1f_%u_%u.ppm", dir, (double)t, d->look, d->shape);
    write_ppm(path, rgb, 640u, 480u);
}

static void ppm_check(const char *dir) {
    char path[512];
    unsigned c, x, y;

    for (c = 0; c < PHN_CK_N; c++) {
        for (y = 0; y < PHN_TW; y++)
            for (x = 0; x < PHN_TW; x++) {
                const uint16_t m = phn_ck_model(c, x, y, 0.5f);

                rgb[y * PHN_TW + x] = ((uint32_t)(m >> 11) << 19) | ((uint32_t)((m >> 5) & 63u) << 10) | ((uint32_t)(m & 31u) << 3);
            }
        snprintf(path, sizeof path, "%s/phn_ck%u.ppm", dir, c);
        write_ppm(path, rgb, PHN_TW, PHN_TW);
    }
}

int main(int argc, char **argv) {
    if (!phn_init()) { fprintf(stderr, "FAIL: set up\n"); return 1; }
    loop();
    cut();
    cells();
    cases();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        const phn_dial_t plain = { SH4DER_NEGATIVE_FULL, 1.0f, SH4DER_NEGATIVE_ORANGE, PHN_SHAPE_IRIS, 0.0f };
        const phn_dial_t mask = { SH4DER_NEGATIVE_MASK, 1.0f, SH4DER_NEGATIVE_ORANGE, PHN_SHAPE_FULL, 0.0f };
        const phn_dial_t seaonly = { SH4DER_NEGATIVE_FULL, 1.0f, SH4DER_NEGATIVE_ORANGE, PHN_SHAPE_SEA, 0.0f };
        const phn_dial_t red = { SH4DER_NEGATIVE_RED, 1.0f, SH4DER_NEGATIVE_ORANGE, PHN_SHAPE_WIPE, 0.0f };
        const phn_dial_t none = { SH4DER_NEGATIVE_FADE, 0.0f, SH4DER_NEGATIVE_ORANGE, PHN_SHAPE_FULL, 0.0f };

        ppm(argv[2], 2.0f, &none);
        ppm(argv[2], 2.0f, &plain);
        ppm(argv[2], 8.0f, &mask);
        ppm(argv[2], 14.0f, &seaonly);
        ppm(argv[2], 21.5f, &red);
        ppm_check(argv[2]);
    }
    if (fails) { fprintf(stderr, "ph_neg_test: %d failed\n", fails); return 1; }
    printf("ph_neg_test: ok\n");
    return 0;
}
