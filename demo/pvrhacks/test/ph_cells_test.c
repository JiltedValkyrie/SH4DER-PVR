/* SH4DER-PVR demo: the PVR hacks disc's fourth scene, host check

   demo/pvrhacks/test/ph_cells_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_cells.h on SH4ZAM's software back end:
     - the cones, filled through the opaque list's depth test in plain code (sh4der_xray_tri, depth GREATER with the
       write on), give every pixel of the 256 x 256 picture the same point as sh4der_cells_nearest, away from the
       borders, for every side count and cell style, the wrap included;
     - every pixel is reached by a cone at every moment of the loop;
     - each fog table is 0 at the points and 1 at the cones' rims, and the soft seams cover a plausible share;
     - nothing is refused for want of room.
   -ppm <dir> writes the picture and the screen at a few moments (<dir>/phv_tex_<t>.ppm, <dir>/phv_<t>.ppm): the host
   preview, the floor ray-cast onto the picture.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_cells_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ksma_pvr.h>
#include "sh4der_xray.h"
#include "../ph_cells.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define SAMPLE 0.5f                         /* the pixel sample, as KallistiOS sets the chip */

static uint16_t ids[640u * 480u];
static float    zs[640u * 480u];
static uint16_t tex[PHV_TW * PHV_TW];
static float    tbl[SH4DER_CELLS_TABLE];

/* the cones through the depth-test model: each pixel's point id + 1 (0: none) */
static void raster(void) {
    sh4der_xray_buf_t b;
    unsigned i;

    sh4der_xray_buf_init(&b, ids, zs, PHV_TW, PHV_TW, 1.0f, SAMPLE);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (i = 0; i + 2u < phv_ncone; i += 3u) {
        const float a[3] = { phv_cone[i].x, phv_cone[i].y, phv_cone[i].z };
        const float p[3] = { phv_cone[i + 1u].x, phv_cone[i + 1u].y, phv_cone[i + 1u].z };
        const float c[3] = { phv_cone[i + 2u].x, phv_cone[i + 2u].y, phv_cone[i + 2u].z };
        const uint16_t id = (uint16_t)(((phv_cone[i].argb >> 16) & 255u) / 8u + 1u);   /* the ids colours */

        (void)sh4der_xray_tri(&b, a, p, c, SH4DER_XRAY_CMP_GREATER, 1, id);
    }
}

static void cones(void) {
    static const unsigned sides[] = { 16u, 3u, 4u, 6u, 32u };
    unsigned s, style, step, x, y;

    for (s = 0; s < sizeof sides / sizeof sides[0]; s++)
        for (style = 0; style < PHV_STYLE_N; style++) {
            if (s && style) continue;           /* every side count evenly, every style at 16 sides */
            const phv_dial_t d = { sides[s], style, 0, 1 };
            unsigned wrong = 0, border = 0, none = 0, total = 0;

            for (step = 0; step < 2u; step++) {
                phv_build(1.3f + 11.7f * (float)step, &d);
                raster();
                for (y = 0; y < PHV_TW; y++)
                    for (x = 0; x < PHV_TW; x++) {
                        unsigned id;
                        float z1, z2;
                        const float slope = (phv_tip - SH4DER_CELLS_RIM_W) * (1.0f / SH4DER_CELLS_RADIUS);

                        total++;
                        if (!sh4der_cells_nearest(phv_seed, PHV_N, (float)PHV_TW, SH4DER_CELLS_RADIUS, d.sides, PHV_TURN, phv_tip,
                                                  (float)x + SAMPLE, (float)y + SAMPLE, &id, &z1, &z2)) { none++; continue; }
                        if (z2 >= 0.0f && z1 - z2 < 3.0f * slope) { border++; continue; }
                        if (ids[y * PHV_TW + x] != id + 1u) wrong++;
                    }
            }
            printf("ph_cells: %2u sides, style %u: %u pixels, %u wrong, %u on a border, %u reached by nothing\n", sides[s], style, total, wrong, border, none);
            CHECK(wrong == 0u);
            CHECK(none == 0u);
        }
}

static void coverage(void) {
    const phv_dial_t d = { SH4DER_CELLS_SIDES, PHV_STYLE_EVEN, 0, 0 };
    unsigned step, x, y, none = 0, full = 0, seam = 0, n = 0;

    phv_table(PHV_TABLE_SOFT, tbl);
    for (step = 0; step < 64u; step++) {
        phv_build((float)step * (PHV_LOOP_S / 64.0f), &d);
        full += phv_full;
        for (y = 0; y < PHV_TW; y += 4u)
            for (x = 0; x < PHV_TW; x += 4u) {
                unsigned id;
                float z1, z2;

                n++;
                if (!sh4der_cells_nearest(phv_seed, PHV_N, (float)PHV_TW, SH4DER_CELLS_RADIUS, d.sides, PHV_TURN, phv_tip,
                                          (float)x + SAMPLE, (float)y + SAMPLE, &id, &z1, &z2)) { none++; continue; }
                if (sh4der_cells_fog_at(tbl, SH4DER_CELLS_FAR, z1) > 0.5f) seam++;
            }
    }
    printf("ph_cells: over the loop, %u samples, %u reached by nothing, %.1f %% in the seams\n", n, none, 100.0 * (double)seam / (double)n);
    CHECK(none == 0u && full == 0u);
    CHECK(seam * 100u > n * 2u && seam * 100u < n * 30u);
    CHECK(phv_npoly > 100u);
}

static void tables(void) {
    unsigned w;

    for (w = 0; w < PHV_TABLE_N; w++) {
        const float at_tip = (phv_table(w, tbl), sh4der_cells_fog_at(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W));
        const float at_rim = sh4der_cells_fog_at(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_RIM_W);

        printf("ph_cells: table %u: fog %.3f at a point, %.3f at a rim\n", w, (double)at_tip, (double)at_rim);
        CHECK(at_tip < 0.01f && at_rim > 0.99f);
    }
}

/* ---- the preview ---- */

static uint32_t rgb[640u * 480u], pal[PHV_POLY_MAX + 1u];

static void write_ppm(const char *path, const uint32_t *px, unsigned w, unsigned h) {
    FILE *f = fopen(path, "rb");
    unsigned p;

    if (f) { fclose(f); fprintf(stderr, "ph_cells: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_cells: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (p = 0; p < w * h; p++) {
        const unsigned char c[3] = { (unsigned char)(px[p] >> 16), (unsigned char)(px[p] >> 8), (unsigned char)px[p] };

        fwrite(c, 1, 3, f);
    }
    fclose(f);
    printf("ph_cells: wrote %s\n", path);
}

static inline uint32_t from565(uint16_t c) {
    const unsigned r = (c >> 11) & 31u, g = (c >> 5) & 63u, b = c & 31u;

    return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

static void ppm(const char *dir, float t, unsigned table) {
    const phv_dial_t d = { SH4DER_CELLS_SIDES, PHV_STYLE_EVEN, 0, 0 };
    sh4der_xray_buf_t b;
    char path[512];
    unsigned i, x, y;
    uint16_t id = 1u;

    phv_table(table, tbl);
    phv_build(t, &d);
    for (y = 0; y < PHV_TW; y++)
        for (x = 0; x < PHV_TW; x++) {
            int border, none;

            tex[y * PHV_TW + x] = phv_model_pixel(&d, tbl, 1, x, y, SAMPLE, 0.0f, &border, &none);
            rgb[y * PHV_TW + x] = from565(tex[y * PHV_TW + x]);
        }
    snprintf(path, sizeof path, "%s/phv_tex_%04.1f_%u.ppm", dir, (double)t, table);
    write_ppm(path, rgb, PHV_TW, PHV_TW);

    shz_xmtrx_load_4x4(&phv_f.mtx);
    ksma_pvr_project(phv_v.scr, phv_v.src, phv_nv_world);
    phv_after_project();
    sh4der_xray_buf_init(&b, ids, zs, 640u, 480u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (i = 0; i < phv_npoly; i++) {
        const sh4der_sqsend_rec_t *v = &phv_v.scr[phv_poly[i].off];
        unsigned k;

        if (phv_poly[i].pass == PHV_P_FLOOR) continue;
        pal[id] = v[0].argb;
        for (k = 1; k + 1u < phv_poly[i].n; k++) {
            const float a[3] = { v[0].x, v[0].y, v[0].z }, p[3] = { v[k].x, v[k].y, v[k].z }, c[3] = { v[k + 1u].x, v[k + 1u].y, v[k + 1u].z };

            (void)sh4der_xray_tri(&b, a, p, c, SH4DER_XRAY_CMP_GEQUAL, 1, id);
        }
        id++;
    }
    for (y = 0; y < 480u; y++)                /* the floor: each pixel's ray onto y = 0, then the picture there */
        for (x = 0; x < 640u; x++) {
            const float sx = ((float)x + 0.5f - 320.0f) / PH_FOCAL, sy = (240.0f - (float)y - 0.5f) / PH_FOCAL;
            float dir[3], k, wx, wz, u, v, fade;
            unsigned c, tx, ty;

            for (c = 0; c < 3u; c++) dir[c] = phv_f.cam.f[c] + sx * phv_f.cam.r[c] + sy * phv_f.cam.u[c];
            if (!(dir[1] < -1e-4f)) { rgb[y * 640u + x] = ids[y * 640u + x] ? pal[ids[y * 640u + x]] & 0xffffffu : PHV_C_SKY3; continue; }
            k = -phv_f.eye[1] / dir[1];
            wx = phv_f.eye[0] + k * dir[0];
            wz = phv_f.eye[2] + k * dir[2];
            if (wz < PHV_FLOOR_Z1 || wx < -PHV_FLOOR_X || wx > PHV_FLOOR_X) { rgb[y * 640u + x] = ids[y * 640u + x] ? pal[ids[y * 640u + x]] & 0xffffffu : PHV_C_SKY3; continue; }
            u = (wx + PHV_FLOOR_X) / PHV_TILE_M;
            v = (PHV_FLOOR_Z0 - wz) / PHV_TILE_M + (PHV_SPEED * t / PHV_TILE_M - sh4der_floor_(PHV_SPEED * t / PHV_TILE_M));
            tx = (unsigned)((u - sh4der_floor_(u)) * (float)PHV_TW) % PHV_TW;
            ty = (unsigned)((v - sh4der_floor_(v)) * (float)PHV_TW) % PHV_TW;
            ph_smooth_(phv_fade_(wz), &fade);
            rgb[y * 640u + x] = ph_mix(from565(tex[ty * PHV_TW + tx]), PHV_C_SKY3, fade);
        }
    snprintf(path, sizeof path, "%s/phv_%04.1f_%u.ppm", dir, (double)t, table);
    write_ppm(path, rgb, 640u, 480u);
}

int main(int argc, char **argv) {
    if (!phv_init()) { fprintf(stderr, "FAIL: set up\n"); return 1; }
    tables();
    coverage();
    cones();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        ppm(argv[2], 0.0f, PHV_TABLE_SOFT);
        ppm(argv[2], 9.0f, PHV_TABLE_THIN);
        ppm(argv[2], 17.0f, PHV_TABLE_BANDS);
    }
    if (fails) { fprintf(stderr, "ph_cells_test: %d failed\n", fails); return 1; }
    printf("ph_cells_test: ok\n");
    return 0;
}
