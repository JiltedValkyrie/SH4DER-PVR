/* SH4DER-PVR demo: the PVR hacks disc's fifth scene, host check

   demo/pvrhacks/test/ph_lava_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_lava.h on SH4ZAM's software back end:
     - over the loop, the lava covers a plausible share of the pool, the crust more than the lava, and neither ever
       reaches the targets' edges (no straight cut where the pool's square ends);
     - the blobs join and part: the number of separate pools changes over the loop;
     - the pixels where the chip's rounding decides are few;
     - every curve and the thresholds the scene uses give lava;
     - nothing is refused for want of room.
   -ppm <dir> writes the lava's target and the screen at a few moments (<dir>/phl_tex_<t>.ppm, <dir>/phl_<t>.ppm): the
   host preview, the crater's floor ray-cast onto the targets.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_lava_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ksma_pvr.h>
#include "sh4der_xray.h"
#include "../ph_lava.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define SAMPLE 0.5f                         /* the pixel sample, as KallistiOS sets the chip */
#define GRID   64u                          /* the pools are counted on every fourth pixel */

static const phl_dial_t plain = { SH4DER_BLOBS_THRESHOLD, 180u, SH4DER_BLOBS_SMOOTH, 1, 0 };

static uint8_t  bit[GRID * GRID];
static uint16_t stack[GRID * GRID];

/* separate pools on the grid (4-connected) */
static unsigned pools(void) {
    unsigned i, n = 0, sp;

    for (i = 0; i < GRID * GRID; i++) {
        if (bit[i] != 1u) continue;
        n++;
        sp = 0; stack[sp++] = (uint16_t)i; bit[i] = 2u;
        while (sp) {
            const unsigned p = stack[--sp], x = p % GRID, y = p / GRID;
            const unsigned nb[4] = { x ? p - 1u : p, x + 1u < GRID ? p + 1u : p, y ? p - GRID : p, y + 1u < GRID ? p + GRID : p };
            unsigned k;

            for (k = 0; k < 4u; k++) if (bit[nb[k]] == 1u) { bit[nb[k]] = 2u; stack[sp++] = (uint16_t)nb[k]; }
        }
    }
    return n;
}

static void loop(void) {
    unsigned step, x, y, n = 0, lava = 0, crust = 0, edge = 0, unsure_n = 0, full = 0, lo = 999u, hi = 0u;

    for (step = 0; step < 80u; step++) {
        unsigned p;

        phl_build((float)step * (PHL_LOOP_S / 80.0f), &plain);
        full += phl_full;
        for (y = 0; y < PHL_TW; y += 4u)
            for (x = 0; x < PHL_TW; x += 4u) {
                int u1, u2;
                const int core = phl_model_bit(plain.threshold, x, y, SAMPLE, &u1, NULL);
                const int rim = phl_model_bit(phl_rim_threshold(plain.threshold), x, y, SAMPLE, &u2, NULL);

                n++;
                lava += core;
                crust += rim;
                unsure_n += u1;
                if ((core || rim) && (x < 4u || y < 4u || x >= PHL_TW - 4u || y >= PHL_TW - 4u)) edge++;
                bit[(y / 4u) * GRID + x / 4u] = (uint8_t)core;
            }
        p = pools();
        if (p < lo) lo = p;
        if (p > hi) hi = p;
    }
    printf("ph_lava: over the loop, %u samples: lava %.1f %%, crust %.1f %%, %u at the edges, %.2f %% unsure; %u to %u separate pools\n",
           n, 100.0 * (double)lava / (double)n, 100.0 * (double)crust / (double)n, edge, 100.0 * (double)unsure_n / (double)n, lo, hi);
    CHECK(full == 0u && phl_npoly > 100u);
    CHECK(lava * 100u > n * 4u && lava * 100u < n * 40u);
    CHECK(crust > lava + lava / 4u);
    CHECK(edge == 0u);
    CHECK(unsure_n * 100u < n * 3u);
    CHECK(lo + 3u <= hi);                   /* pools join and part */
}

static void dials(void) {
    static const unsigned thr[] = { 64u, 128u, 192u };
    unsigned c, k, x, y;

    for (c = 0; c < SH4DER_BLOBS_CURVES; c++)
        for (k = 0; k < sizeof thr / sizeof thr[0]; k++) {
            const phl_dial_t d = { thr[k], 220u, c, 1, 0 };
            unsigned on = 0;

            phl_build(7.0f, &d);
            for (y = 0; y < PHL_TW; y += 2u)
                for (x = 0; x < PHL_TW; x += 2u) {
                    int u;

                    on += phl_model_bit(d.threshold, x, y, SAMPLE, &u, NULL);
                }
            printf("ph_lava: curve %u, threshold %3u: %5u of %u samples lava\n", c, thr[k], on, (PHL_TW / 2u) * (PHL_TW / 2u));
            CHECK(on > 100u);
        }
}

/* ---- the preview ---- */

static uint16_t ids[640u * 480u];
static float    zs[640u * 480u];
static uint32_t rgb[640u * 480u], tex[2][PHL_TW * PHL_TW], pal[PHL_POLY_MAX + 1u];
static uint8_t  floorish[PHL_POLY_MAX + 1u];

static void write_ppm(const char *path, const uint32_t *px, unsigned w, unsigned h) {
    FILE *f = fopen(path, "rb");
    unsigned p;

    if (f) { fclose(f); fprintf(stderr, "ph_lava: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_lava: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (p = 0; p < w * h; p++) {
        const unsigned char c[3] = { (unsigned char)(px[p] >> 16), (unsigned char)(px[p] >> 8), (unsigned char)px[p] };

        fwrite(c, 1, 3, f);
    }
    fclose(f);
    printf("ph_lava: wrote %s\n", path);
}

/* each target as the screen shows it: bit 1 the lava's colour sum (or the crust), bit 0 nothing (bit 24 clear) */
static void targets(const phl_dial_t *d) {
    unsigned x, y;

    for (y = 0; y < PHL_TW; y++)
        for (x = 0; x < PHL_TW; x++) {
            float c[3];
            int u;
            const int core = phl_model_bit(d->threshold, x, y, SAMPLE, &u, c);
            const int rim = phl_model_bit(phl_rim_threshold(d->threshold), x, y, SAMPLE, &u, NULL);

            tex[1][y * PHL_TW + x] = core ? 0x1000000u | ((uint32_t)c[0] & 0xf8u) << 16 | ((uint32_t)c[1] & 0xf8u) << 8 | ((uint32_t)c[2] & 0xf8u) : 0u;
            tex[0][y * PHL_TW + x] = rim && d->rim ? 0x1000000u | PHL_C_CRACK : 0u;
        }
}

static void ppm(const char *dir, float t, const phl_dial_t *d) {
    sh4der_xray_buf_t b;
    char path[512];
    unsigned i, x, y;
    uint16_t id = 1u;

    phl_build(t, d);
    targets(d);
    for (i = 0; i < PHL_TW * PHL_TW; i++) rgb[i] = tex[1][i] ? tex[1][i] & 0xffffffu : tex[0][i] ? PHL_C_CRACK : 0x101010u;
    snprintf(path, sizeof path, "%s/phl_tex_%04.1f_%u_%u.ppm", dir, (double)t, d->threshold, d->curve);
    write_ppm(path, rgb, PHL_TW, PHL_TW);

    shz_xmtrx_load_4x4(&phl_f.mtx);
    ksma_pvr_project(phl_v.scr, phl_v.src, phl_nv_world);
    phl_after_project();
    sh4der_xray_buf_init(&b, ids, zs, 640u, 480u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (i = 0; i < phl_npoly; i++) {
        const sh4der_sqsend_rec_t *v = &phl_v.scr[phl_poly[i].off];
        unsigned k;

        pal[id] = v[0].argb;
        floorish[id] = phl_poly[i].pass == PHL_P_FLOOR;
        for (k = 1; k + 1u < phl_poly[i].n; k++) {
            const float a[3] = { v[0].x, v[0].y, v[0].z }, p[3] = { v[k].x, v[k].y, v[k].z }, c[3] = { v[k + 1u].x, v[k + 1u].y, v[k + 1u].z };

            (void)sh4der_xray_tri(&b, a, p, c, SH4DER_XRAY_CMP_GEQUAL, 1, id);
        }
        id++;
    }
    for (y = 0; y < 480u; y++)                /* the pool: each floor pixel's ray onto y = 0, then the targets there */
        for (x = 0; x < 640u; x++) {
            const float sx = ((float)x + 0.5f - 320.0f) / PH_FOCAL, sy = (240.0f - (float)y - 0.5f) / PH_FOCAL;
            const uint16_t w = ids[y * 640u + x];
            float dir[3], k, wx, wz;
            unsigned c, tx, ty;

            rgb[y * 640u + x] = w ? pal[w] & 0xffffffu : PHL_C_SKY3;
            if (!w || !floorish[w]) continue;
            for (c = 0; c < 3u; c++) dir[c] = phl_f.cam.f[c] + sx * phl_f.cam.r[c] + sy * phl_f.cam.u[c];
            if (!(dir[1] < -1e-4f)) continue;
            k = -phl_f.eye[1] / dir[1];
            wx = phl_f.eye[0] + k * dir[0];
            wz = phl_f.eye[2] + k * dir[2];
            if (wx <= -0.5f * PHL_POOL_M || wx >= 0.5f * PHL_POOL_M || wz <= -0.5f * PHL_POOL_M || wz >= 0.5f * PHL_POOL_M) continue;
            tx = (unsigned)((wx / PHL_POOL_M + 0.5f) * (float)PHL_TW) % PHL_TW;
            ty = (unsigned)((wz / PHL_POOL_M + 0.5f) * (float)PHL_TW) % PHL_TW;
            if (tex[1][ty * PHL_TW + tx]) rgb[y * 640u + x] = tex[1][ty * PHL_TW + tx] & 0xffffffu;
            else if (tex[0][ty * PHL_TW + tx]) rgb[y * 640u + x] = PHL_C_CRACK;
        }
    snprintf(path, sizeof path, "%s/phl_%04.1f_%u_%u.ppm", dir, (double)t, d->threshold, d->curve);
    write_ppm(path, rgb, 640u, 480u);
}

int main(int argc, char **argv) {
    if (!phl_init()) { fprintf(stderr, "FAIL: set up\n"); return 1; }
    loop();
    dials();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        const phl_dial_t fat = { 64u, 180u, SH4DER_BLOBS_SMOOTH, 1, 0 }, steps = { 128u, 230u, SH4DER_BLOBS_STEPS, 1, 0 };

        ppm(argv[2], 0.0f, &plain);
        ppm(argv[2], 13.0f, &fat);
        ppm(argv[2], 27.0f, &steps);
    }
    if (fails) { fprintf(stderr, "ph_lava_test: %d failed\n", fails); return 1; }
    printf("ph_lava_test: ok\n");
    return 0;
}
