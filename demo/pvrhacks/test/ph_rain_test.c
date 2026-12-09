/* SH4DER-PVR demo: the PVR hacks disc's sixth scene, host check

   demo/pvrhacks/test/ph_rain_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_rain.h on SH4ZAM's software back end:
     - over the loop, nothing is refused for want of room, no live drop is ever left out for want of a slot, and every
       drop's disc lands on the screen;
     - Q moves less than half a wave per frame at every speed the dials give, so the waves never seem to run backward;
     - the cells the band has left are not sent, and the cells sent fit their arrays;
     - the check's model row runs the full range for each case.
   -ppm <dir> writes the screen at a few moments (<dir>/phr_<t>_<pattern>.ppm): the host preview, the ice ray-cast and
   the ripples added on it.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_rain_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ksma_pvr.h>
#include "sh4der_xray.h"
#include "../ph_rain.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static const phr_dial_t plain = { 3.0f, SH4DER_RIPPLE_CONTRAST, SH4DER_RIPPLE_CIRCLES, 1, 0 };

static void project(void) {
    shz_xmtrx_load_4x4(&phr_f.mtx);
    ksma_pvr_project(phr_v.scr, phr_v.src, phr_nv_world);
    ksma_pvr_project(phr_g.scr, phr_g.src, phr_ndisc * SH4DER_RIPPLE_VERTS);
    phr_after_project();
}

static void loop(void) {
    unsigned f, i, full = 0u, most = 0u, off = 0u, sent = 0u, cells = 0u, discs = 0u, frames = 0u;

    for (f = 0; f < (unsigned)(PHR_LOOP_S * 30.0f); f++) {
        const float t = (float)f * (1.0f / 30.0f);
        unsigned alive = 0u;
        int k;

        phr_build(t, &plain);
        project();
        full += phr_full;
        for (k = (int)sh4der_floor_(t / PHR_PERIOD); k >= 0 && t - (float)k * PHR_PERIOD < PHR_LIFE; k--) alive++;
        if (phr_ndisc > most) most = phr_ndisc;
        CHECK(phr_ndisc == alive);
        for (i = 0; i < phr_ndisc; i++) {
            const sh4der_sqsend_rec_t *c = &phr_g.scr[i * SH4DER_RIPPLE_VERTS];

            if (c->x < 0.0f || c->x >= 640.0f || c->y < 0.0f || c->y >= 480.0f) off++;
        }
        sent += phr_nrpoly;
        cells += phr_ndisc * SH4DER_RIPPLE_CELLS;
        discs += phr_ndisc;
        frames++;
    }
    printf("ph_rain: over the loop, at most %u drops alive, %u of %u discs off the screen, %.0f %% of the cells sent, %.0f a frame\n",
           most, off, discs, 100.0 * (double)sent / (double)cells, (double)sent / (double)frames);
    CHECK(full == 0u && most < PHR_DROPS && off == 0u);
    CHECK(sent < cells);
}

static void speeds(void) {
    float s;

    for (s = -4.0f; s <= 8.0f; s += 1.0f) {
        unsigned a = sh4der_ripple_q(1.0f, s), b = sh4der_ripple_q(1.0f + 1.0f / 60.0f, s);
        const unsigned d = (b - a) & 255u, step = d > 128u ? 256u - d : d;

        CHECK(step < 64u);
    }
}

static void model(void) {
    static const phr_dial_t ck[3] = {
        { 3.0f, 0.5f, SH4DER_RIPPLE_CIRCLES, 1, 0 }, { 3.0f, 0.5f, SH4DER_RIPPLE_TWO, 1, 0 }, { 3.0f, 1.0f, SH4DER_RIPPLE_SPIRAL, 1, 0 },
    };
    unsigned c, x, y;

    for (c = 0; c < 3u; c++) {
        unsigned lo = 63u, hi = 0u, sq_differs = 0u;

        for (y = 0; y < PHR_CK_ROWS; y++)
            for (x = 0; x < PHR_TW; x++) {
                const unsigned g = (phr_model_pixel(&ck[c], x, y, 0) >> 5) & 63u, g2 = (phr_model_pixel(&ck[c], x, y, 1) >> 5) & 63u;

                if (g < lo) lo = g;
                if (g > hi) hi = g;
                sq_differs += g > g2 + 2u;
            }
        printf("ph_rain: check case %u, the model row from %u to %u of 63; %u pixels where the squared level is over 2 codes lower\n",
               c, lo, hi, sq_differs);
        CHECK(lo <= 1u && hi >= 62u && sq_differs > 500u);
    }
}

/* ---- the preview ---- */

static uint16_t ids[640u * 480u];
static float    zs[640u * 480u];
static uint32_t rgb[640u * 480u], pal[PHR_POLY_MAX + 1u];
static uint8_t  floorish[PHR_POLY_MAX + 1u];

static void write_ppm(const char *path, const uint32_t *px, unsigned w, unsigned h) {
    FILE *f = fopen(path, "rb");
    unsigned p;

    if (f) { fclose(f); fprintf(stderr, "ph_rain: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_rain: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (p = 0; p < w * h; p++) {
        const unsigned char c[3] = { (unsigned char)(px[p] >> 16), (unsigned char)(px[p] >> 8), (unsigned char)px[p] };

        fwrite(c, 1, 3, f);
    }
    fclose(f);
    printf("ph_rain: wrote %s\n", path);
}

static uint32_t from565(uint16_t c) {
    return ((uint32_t)((c >> 11) << 3) << 16) | ((uint32_t)(((c >> 5) & 63u) << 2) << 8) | (uint32_t)((c & 31u) << 3);
}

static uint32_t add(uint32_t a, uint32_t col, float k) {
    unsigned s, out = 0u;

    for (s = 0; s < 24u; s += 8u) {
        const float v = (float)((a >> s) & 255u) + (float)((col >> s) & 255u) * k;

        out |= (unsigned)sh4der_clamp_(v, 0.0f, 255.0f) << s;
    }
    return out;
}

static void ppm(const char *dir, float t, const phr_dial_t *d) {
    sh4der_xray_buf_t b;
    char path[512];
    unsigned i, x, y;
    uint16_t id = 1u;

    phr_build(t, d);
    project();
    sh4der_xray_buf_init(&b, ids, zs, 640u, 480u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (i = 0; i < phr_npoly; i++) {
        const sh4der_sqsend_rec_t *v = &phr_v.scr[phr_poly[i].off];
        unsigned k;

        if (phr_poly[i].pass == PHR_P_STREAK) continue;
        pal[id] = v[0].argb;
        floorish[id] = phr_poly[i].pass == PHR_P_FLOOR;
        for (k = 1; k + 1u < phr_poly[i].n; k++) {
            const float a[3] = { v[0].x, v[0].y, v[0].z }, p[3] = { v[k].x, v[k].y, v[k].z }, c[3] = { v[k + 1u].x, v[k + 1u].y, v[k + 1u].z };

            (void)sh4der_xray_tri(&b, a, p, c, SH4DER_XRAY_CMP_GEQUAL, 1, id);
        }
        id++;
    }
    for (y = 0; y < 480u; y++)               /* each floor pixel's ray onto y = 0: the ice, its haze, then each ripple added */
        for (x = 0; x < 640u; x++) {
            const float sx = ((float)x + 0.5f - 320.0f) / PH_FOCAL, sy = (240.0f - (float)y - 0.5f) / PH_FOCAL;
            const uint16_t w = ids[y * 640u + x];
            float dir[3], k, wx, wz, fade;
            unsigned c, tx, ty;
            uint32_t col;

            rgb[y * 640u + x] = w ? pal[w] & 0xffffffu : PHR_C_SKY3;
            if (!w || !floorish[w]) continue;
            for (c = 0; c < 3u; c++) dir[c] = phr_f.cam.f[c] + sx * phr_f.cam.r[c] + sy * phr_f.cam.u[c];
            if (!(dir[1] < -1e-4f)) continue;
            k = -phr_f.eye[1] / dir[1];
            wx = phr_f.eye[0] + k * dir[0];
            wz = phr_f.eye[2] + k * dir[2];
            tx = (unsigned)(int)sh4der_floor_((wx + PHR_FLOOR_X) * ((float)PHR_IT / PHR_TILE_M)) % PHR_IT;
            ty = (unsigned)(int)sh4der_floor_((PHR_FLOOR_Z0 - wz) * ((float)PHR_IT / PHR_TILE_M)) % PHR_IT;
            fade = phr_fade_(wz);
            col = ph_mix(from565(phr_ice[sh4der_normalmap_twiddle(tx, ty)]), PHR_C_SKY3, fade);
            for (i = 0; i < phr_ndisc; i++) {
                const float dx = (wx - phr_drop[i].x) / phr_drop[i].r, dz = (wz - phr_drop[i].z) / phr_drop[i].r;
                const float rr = sh4der_sqrt_(dx * dx + dz * dz), life = phr_drop[i].age / PHR_LIFE;
                float a, f;
                unsigned u, v;

                if (rr >= 1.0f) continue;
                f = 1.0f - life;
                a = (d->band ? sh4der_ripple_envelope(rr, life, SH4DER_RIPPLE_WIDTH) : 1.0f) * f * (2.0f - f) * (1.0f - phr_fade_(phr_drop[i].z));
                if (rr > 5.0f / 6.0f) a *= (1.0f - rr) * 6.0f;
                u = (unsigned)((0.5f + 0.5f * dx) * (float)PHR_TW) % PHR_TW;
                v = (unsigned)((0.5f - 0.5f * dz) * (float)PHR_TW) % PHR_TW;
                col = add(col, PHR_C_RIPPLE, a * sh4der_ripple_level(phr_tex[phr_tex_of(d)][sh4der_normalmap_twiddle(u, v)], phr_drop[i].word));
            }
            rgb[y * 640u + x] = col;
        }
    snprintf(path, sizeof path, "%s/phr_%04.1f_%u_%u.ppm", dir, (double)t, d->pattern, (unsigned)d->band);
    write_ppm(path, rgb, 640u, 480u);
}

int main(int argc, char **argv) {
    if (!phr_init()) { fprintf(stderr, "FAIL: set up\n"); return 1; }
    loop();
    speeds();
    model();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        const phr_dial_t whole = { 3.0f, 0.5f, SH4DER_RIPPLE_CIRCLES, 0, 0 }, spiral = { 3.0f, 0.5f, SH4DER_RIPPLE_SPIRAL, 0, 0 };
        const phr_dial_t two = { 3.0f, 0.5f, SH4DER_RIPPLE_TWO, 0, 0 };

        ppm(argv[2], 2.0f, &plain);
        ppm(argv[2], 12.0f, &whole);
        ppm(argv[2], 26.0f, &spiral);
        ppm(argv[2], 30.0f, &two);
    }
    if (fails) { fprintf(stderr, "ph_rain_test: %d failed\n", fails); return 1; }
    printf("ph_rain_test: ok\n");
    return 0;
}
