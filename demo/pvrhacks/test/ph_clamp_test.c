/* SH4DER-PVR demo: the PVR hacks disc's colour clamp scene, host check

   demo/pvrhacks/test/ph_clamp_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_clamp.h on SH4ZAM's software back end:
     - over the drive's loop, nothing is refused for want of room, no corner is left behind the near plane, there are
       always lights to glow, every glow's triangles pass the console's area guard, and the cars move smoothly;
     - the drive repeats: the frame a loop later is the same frame;
     - every clamp preset has its floor under its ceiling, and the presets' blend ends on them;
     - the negative beat flashes once every second beat and never more than three times a second;
     - the check's model picks, for every pixel, the part whose rectangle holds its sample, at either pixel sample, and
       no sample lies on an edge; the clamp band is the clamp, the shade band never goes under the clamp's floor, the
       screen case is never darker than either colour, the subtract case is max(d - s, 0).
     - the row form the console compares with (phc_ck_row, worked out again only when phc_ck_rowkey changes) gives
       every pixel the model gives.
   -ppm <dir> writes the street at a few moments with each look (<dir>/phc_<t>_<clamp>_<glow>_<layer>.ppm) and each check
   case's target (<dir>/phc_ck<case>.ppm): the host preview, drawn by a small rasteriser here.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_clamp_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ksma_pvr.h>
#include "../ph_clamp.h"
#include "sh4der_guard.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void project(void) {
    shz_xmtrx_load_4x4(&phc_f.mtx);
    ksma_pvr_project(phc_v.scr, phc_v.src, phc_nv_world);
    phc_after_project();
}

/* 1 when every triangle of glow g has the screen area the console's guard asks for */
static int glow_ok_(unsigned g) {
    const sh4der_sqsend_rec_t *r = &phc_glow[g * PHC_GLOW_RECS];
    unsigned i, run = 0u;

    for (i = 0; i < PHC_GLOW_RECS; i++) {
        if (run >= 2u) {
            const float a[3] = { r[i - 2u].x, r[i - 2u].y, 1.0f }, b[3] = { r[i - 1u].x, r[i - 1u].y, 1.0f }, c[3] = { r[i].x, r[i].y, 1.0f };

            if (!sh4der_tri_area_ok(a, b, c, 0.5f, SH4DER_GUARD_MIN_AREA2_PX)) return 0;
        }
        run = r[i].flags == 0xf0000000u ? 0u : run + 1u;
    }
    return 1;
}

static void loop(void) {
    unsigned f, i, full = 0u, skipped = 0u, behind = 0u, dark = 0u, most_p = 0u, most_v = 0u, most_g = 0u, jumps = 0u, thin = 0u;
    float last[PHC_CARS][2];
    unsigned was_on[PHC_CARS] = { 0 };

    for (f = 0; f < (unsigned)(PHC_LOOP_S * 60.0f); f++) {
        phc_build((float)f * (1.0f / 60.0f));
        full += phc_full;
        skipped += phc_glow_skipped;
        for (i = 0; i < phc_nv_world; i++) {
            const float p[3] = { phc_v.src[i].x, phc_v.src[i].y, phc_v.src[i].z };

            behind += phc_ahead_(p) < PHC_NEAR_M - 1e-3f;
        }
        dark += phc_nglow < 8u;
        for (i = 0; i < phc_nglow; i++) thin += !glow_ok_(i);
        if (phc_npoly > most_p) most_p = phc_npoly;
        if (phc_nv > most_v) most_v = phc_nv;
        if (phc_nglow > most_g) most_g = phc_nglow;
        for (i = 0; i < PHC_CARS; i++) {
            if (phc_car_on[i] && was_on[i]) {
                const float dz = fabsf(phc_car[i][1] - last[i][1]);

                jumps += dz > (fabsf(phc_cars[i].v) + phc_cars[i].sway * (2.0f * PH_PI / PHC_SWAY_S)) / 60.0f + 1e-3f;
            }
            was_on[i] = phc_car_on[i];
            last[i][0] = phc_car[i][0]; last[i][1] = phc_car[i][1];
        }
    }
    printf("ph_clamp: over the loop at 60 frames per second: at most %u polygons, %u records, %u glows; %u refused for room, "
           "%u glows past the limit, %u glows with a triangle the guard drops, %u corners behind the near plane, %u frames "
           "with under 8 glows, %u car jumps\n", most_p, most_v, most_g, full, skipped, thin, behind, dark, jumps);
    CHECK(full == 0u && skipped == 0u && thin == 0u && behind == 0u && dark == 0u && jumps == 0u);
}

/* the same moment a loop later: the same polygons in the same places */
static void repeats(void) {
    static sh4der_sqsend_rec_t a[PHC_V_MAX];
    unsigned na, np, ng, i, bad = 0u;
    float most = 0.0f;

    phc_build(3.25f);
    na = phc_nv; np = phc_npoly; ng = phc_nglow;
    memcpy(a, phc_v.src, na * sizeof a[0]);
    phc_build(3.25f + PHC_LOOP_S);
    CHECK(na == phc_nv && np == phc_npoly && ng == phc_nglow);
    for (i = 0; i < na && i < phc_nv; i++) {
        const float d = fabsf(a[i].x - phc_v.src[i].x) + fabsf(a[i].y - phc_v.src[i].y) + fabsf(a[i].z - phc_v.src[i].z);

        if (d > most) most = d;
        bad += d > 2e-3f || a[i].argb != phc_v.src[i].argb;
    }
    printf("ph_clamp: a loop later: %u of %u records differ, most %.1e m\n", bad, na, (double)most);
    CHECK(bad == 0u);
}

static void presets(void) {
    unsigned p, sh, bad = 0u;

    for (p = 0; p < PHC_CLAMPS; p++) {
        uint32_t lo, hi;

        for (sh = 0; sh < 32u; sh += 8u) bad += ((phc_preset[p].floor >> sh) & 255u) > ((phc_preset[p].ceil >> sh) & 255u);
        phc_clamp_mix(p, (p + 1u) % PHC_CLAMPS, 0.0f, &lo, &hi);
        bad += lo != phc_preset[p].floor || hi != phc_preset[p].ceil;
        phc_clamp_mix((p + 1u) % PHC_CLAMPS, p, 1.0f, &lo, &hi);
        bad += lo != phc_preset[p].floor || hi != phc_preset[p].ceil;
    }
    CHECK(bad == 0u);
}

static void beat(void) {
    unsigned f, flashes = 0u, worst = 0u, gap_max = 0u, since = 0u;
    unsigned in_sec[11] = { 0 };

    for (f = 0; f < 600u; f++) {
        const float t = (float)f * (1.0f / 60.0f);
        const int on = phc_beat_flash(t), was = f ? phc_beat_flash((float)(f - 1u) * (1.0f / 60.0f)) : 0;

        if (on && !was) { flashes++; in_sec[f / 60u]++; if (since > gap_max) gap_max = since; since = 0u; }
        since++;
    }
    for (f = 0; f < 10u; f++) if (in_sec[f] > worst) worst = in_sec[f];
    printf("ph_clamp: negative beat: %u flashes in 10 s, at most %u in a second, longest gap %u frames\n", flashes, worst, gap_max);
    CHECK(flashes >= 6u && worst <= 3u && gap_max <= 91u);
}

/* every pixel's part, from the rectangles themselves, and what each case's model must hold */
static void cells(void) {
    unsigned s, x, y, bad = 0u, on_edge = 0u, prop = 0u;

    for (s = 0; s < 2u; s++) {
        const float sample = s ? 0.5f : 0.0f;

        for (y = 0; y < PHC_TW; y++)
            for (x = 0; x < PHC_TW; x++) {
                const float px = (float)x + sample, py = (float)y + sample;
                static const unsigned cols[PHC_CK_N] = { PHC_RAMP_N, PHC_SCR_N, PHC_SUB_COLS }, rows[PHC_CK_N] = { 3u, PHC_SCR_N, PHC_SUB_ROWS };
                unsigned c, i, j;

                for (c = 0; c < PHC_CK_N; c++) {
                    unsigned hits = 0u, hi = 0u, hj = 0u;

                    for (j = 0; j < rows[c]; j++)
                        for (i = 0; i < cols[c]; i++) {
                            const float x0 = phc_edge(i, cols[c]), x1 = phc_edge(i + 1u, cols[c]);
                            const float y0 = c == PHC_CK_CLAMP ? phc_band_y[j] : phc_edge(j, rows[c]);
                            const float y1 = c == PHC_CK_CLAMP ? phc_band_y[j + 1u] : phc_edge(j + 1u, rows[c]);

                            if (px == x0 || px == x1 || py == y0 || py == y1) on_edge += px > 0.0f && py > 0.0f && px < 256.0f && py < 256.0f;
                            if (px >= x0 && px < x1 && py >= y0 && py < y1) { hits++; hi = i; hj = j; }
                        }
                    if (hits != 1u) { bad++; continue; }
                    bad += phc_part(px, cols[c]) != hi || (c != PHC_CK_CLAMP && phc_part(py, rows[c]) != hj);
                    if (c == PHC_CK_CLAMP) {
                        const unsigned g = phc_ramp(hi);
                        const uint32_t m = phc_ck_rgb(c, x, y, sample), want = hj == 0u ? g * 0x010101u
                            : hj == 1u ? sh4der_clampblend_clamp(0xff000000u | g * 0x010101u, PHC_CK_FLOOR, PHC_CK_CEIL) & 0xffffffu : m;
                        unsigned sh;

                        prop += m != want;
                        if (hj == 2u)       /* the shade never takes a channel under the floor's share of it */
                            for (sh = 0; sh < 24u; sh += 8u) prop += ((m >> sh) & 255u) > (g > ((PHC_CK_FLOOR >> sh) & 255u) ? g : 255u);
                    } else if (c == PHC_CK_SCREEN) {
                        const uint32_t m = phc_ck_rgb(c, x, y, sample), d = phc_scr_under(hi), o = phc_scr_over(hj);
                        unsigned sh;

                        for (sh = 0; sh < 24u; sh += 8u) prop += ((m >> sh) & 255u) < ((d >> sh) & 255u) || ((m >> sh) & 255u) < ((o >> sh) & 255u);
                    } else {
                        const uint32_t m = phc_ck_rgb(c, x, y, sample), d = phc_sub_cell[hj * PHC_SUB_COLS + hi];
                        unsigned sh;

                        for (sh = 0; sh < 24u; sh += 8u) {
                            const unsigned dc = (d >> sh) & 255u, sc = (PHC_CK_SUB >> sh) & 255u;

                            prop += ((m >> sh) & 255u) != (dc > sc ? dc - sc : 0u);
                        }
                    }
                }
            }
    }
    printf("ph_clamp: the model's parts against the rectangles: %u wrong, %u samples on an edge, %u off what the case must give\n", bad, on_edge, prop);
    CHECK(bad == 0u && on_edge == 0u && prop == 0u);
    CHECK(phc_ramp(0u) == 0u && phc_ramp(PHC_RAMP_N - 1u) == 255u);
}

/* the row form the console compares with: every pixel the same as the model's own, and rows that share a key expect
   the same colours, so a row is worked out again only when its key changes */
static void rows(void) {
    static uint16_t row[PHC_TW], last[PHC_TW];
    unsigned s, c, x, y, bad = 0u, keybad = 0u, made = 0u;

    for (s = 0; s < 2u; s++) {
        const float sample = s ? 0.5f : 0.25f;

        for (c = 0; c < PHC_CK_N; c++) {
            unsigned key = ~0u;

            for (y = 0; y < PHC_TW; y++) {
                const unsigned k = phc_ck_rowkey(c, y, sample);

                phc_ck_row(c, y, sample, row);
                for (x = 0; x < PHC_TW; x++) bad += row[x] != phc_ck_model(c, x, y, sample);
                if (k == key) keybad += memcmp(row, last, sizeof row) != 0;
                else made++;
                key = k;
                memcpy(last, row, sizeof row);
            }
        }
    }
    printf("ph_clamp: the row form: %u pixels off the model, %u rows that share a key but differ, %u rows worked out for "
           "six reads\n", bad, keybad, made);
    CHECK(bad == 0u && keybad == 0u && made <= 2u * (3u + PHC_SCR_N + PHC_SUB_ROWS));
}

/* ---- the preview: a small rasteriser, the clamp and the blends worked out on the host ---- */

#define W 640
#define H 480

static float    zb[W * H];
static uint32_t fb[W * H];

typedef struct { float x, y, z; uint32_t c; } pv_t;

static uint32_t lerp3_(uint32_t a, uint32_t b, uint32_t c, float wa, float wb, float wc) {
    uint32_t out = 0u;
    unsigned sh;

    for (sh = 0; sh < 32u; sh += 8u) {
        const float v = wa * (float)((a >> sh) & 255u) + wb * (float)((b >> sh) & 255u) + wc * (float)((c >> sh) & 255u);

        out |= (uint32_t)(v < 0.0f ? 0.0f : v > 255.0f ? 255.0f : v + 0.5f) << sh;
    }
    return out;
}

/* one triangle: opaque (depth greater, written, the clamp at `lo` .. `hi`) or blended (depth greater or equal, factors
   fs and fd, the clamp when `clamp`) */
static void tri_(const pv_t *a, const pv_t *b, const pv_t *c, int opaque, unsigned fs, unsigned fd, int clamp, uint32_t lo, uint32_t hi) {
    const float area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
    int x0 = (int)floorf(fminf(a->x, fminf(b->x, c->x))), x1 = (int)ceilf(fmaxf(a->x, fmaxf(b->x, c->x)));
    int y0 = (int)floorf(fminf(a->y, fminf(b->y, c->y))), y1 = (int)ceilf(fmaxf(a->y, fmaxf(b->y, c->y)));
    int x, y;

    if (fabsf(area) < 1e-6f) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W - 1) x1 = W - 1;
    if (y1 > H - 1) y1 = H - 1;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            const float wa = ((b->x - px) * (c->y - py) - (c->x - px) * (b->y - py)) / area;
            const float wb = ((c->x - px) * (a->y - py) - (a->x - px) * (c->y - py)) / area;
            const float wc = 1.0f - wa - wb;
            float z;
            uint32_t col;

            if (wa < 0.0f || wb < 0.0f || wc < 0.0f) continue;
            z = wa * a->z + wb * b->z + wc * c->z;
            col = lerp3_(a->c, b->c, c->c, wa, wb, wc);
            if (clamp) col = sh4der_clampblend_clamp(col, lo, hi);
            if (opaque) {
                if (z <= zb[y * W + x]) continue;
                zb[y * W + x] = z;
                fb[y * W + x] = 0xff000000u | (col & 0xffffffu);
            } else {
                if (z < zb[y * W + x]) continue;
                fb[y * W + x] = sh4der_clampblend_pixel(col, fb[y * W + x], fs, fd);
            }
        }
}

static void pass_(unsigned pass, int opaque, unsigned fs, unsigned fd, int clamp, uint32_t lo, uint32_t hi) {
    unsigned i, k;

    for (i = 0; i < phc_npoly; i++) {
        const sh4der_sqsend_rec_t *v = &phc_v.scr[phc_poly[i].off];

        if (phc_poly[i].pass != pass) continue;
        for (k = 1; k + 1u < phc_poly[i].n; k++) {
            const pv_t a = { v[0].x, v[0].y, v[0].z, v[0].argb }, b = { v[k].x, v[k].y, v[k].z, v[k].argb };
            const pv_t c = { v[k + 1u].x, v[k + 1u].y, v[k + 1u].z, v[k + 1u].argb };

            tri_(&a, &b, &c, opaque, fs, fd, clamp, lo, hi);
        }
    }
}

/* records as strips, each ended by its EOL flag */
static void strips_(const sh4der_sqsend_rec_t *r, unsigned n, unsigned fs, unsigned fd) {
    unsigned i, run = 0u;

    for (i = 0; i < n; i++) {
        if (run >= 2u) {
            const pv_t a = { r[i - 2u].x, r[i - 2u].y, r[i - 2u].z, r[i - 2u].argb }, b = { r[i - 1u].x, r[i - 1u].y, r[i - 1u].z, r[i - 1u].argb };
            const pv_t c = { r[i].x, r[i].y, r[i].z, r[i].argb };

            tri_(&a, &b, &c, 0, fs, fd, 0, 0u, 0u);
        }
        run = r[i].flags == 0xf0000000u ? 0u : run + 1u;
    }
}

static void write_ppm(const char *path, const uint32_t *px, unsigned w, unsigned h) {
    FILE *f = fopen(path, "rb");
    unsigned p;

    if (f) { fclose(f); fprintf(stderr, "ph_clamp: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_clamp: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (p = 0; p < w * h; p++) {
        const unsigned char c[3] = { (unsigned char)(px[p] >> 16), (unsigned char)(px[p] >> 8), (unsigned char)px[p] };

        fwrite(c, 1, 3, f);
    }
    fclose(f);
    printf("ph_clamp: wrote %s\n", path);
}

static void ppm(const char *dir, float t, const phc_dial_t *d) {
    const phc_preset_t *p = &phc_preset[d->clamp % PHC_CLAMPS];
    char path[512];
    unsigned i, fs = SH4DER_CLAMPBLEND_ONE, fd = SH4DER_CLAMPBLEND_INV_OTHER;

    phc_build(t);
    project();
    if (d->layer == PHC_LAYER_NEGATIVE) phc_glow_gain(phc_beat_gain(t));
    for (i = 0; i < W * H; i++) { zb[i] = PH_BG_Z; fb[i] = 0xff000000u; }
    pass_(PHC_P_SKY, 1, 0u, 0u, 1, p->floor, p->ceil);
    pass_(PHC_P_WORLD, 1, 0u, 0u, 1, p->floor, p->ceil);
    pass_(PHC_P_SHADE, 0, SH4DER_CLAMPBLEND_SRC_A, SH4DER_CLAMPBLEND_INV_SRC_A, 1, p->floor, p->ceil);
    pass_(PHC_P_POOL, 0, SH4DER_CLAMPBLEND_ONE, SH4DER_CLAMPBLEND_INV_OTHER, 0, 0u, 0u);
    if (d->glow == PHC_GLOW_ADD) { fs = SH4DER_CLAMPBLEND_ONE; fd = SH4DER_CLAMPBLEND_ONE; }
    if (d->glow == PHC_GLOW_ROULETTE) { fs = (d->pair >> 3) & 7u; fd = d->pair & 7u; }
    strips_(phc_glow, phc_nglow * PHC_GLOW_RECS, fs, fd);
    if (d->layer == PHC_LAYER_BRIGHT) {
        const unsigned s = (unsigned)(sh4der_sat_(d->level) * 255.0f + 0.5f);

        for (i = 0; i < W * H; i++) fb[i] = sh4der_clampblend_subtract(fb[i], s * 0x010101u);
    } else if (d->layer == PHC_LAYER_NEGATIVE)
        for (i = 0; i < W * H; i++) fb[i] = sh4der_clampblend_named(SH4DER_CLAMPBLEND_INVERT, 0xffffffffu, fb[i]);
    snprintf(path, sizeof path, "%s/phc_%04.1f_%u_%u_%u.ppm", dir, (double)t, d->clamp, d->glow, d->layer);
    write_ppm(path, fb, W, H);
}

static void ppm_check(const char *dir) {
    char path[512];
    unsigned c, x, y;

    for (c = 0; c < PHC_CK_N; c++) {
        for (y = 0; y < PHC_TW; y++)
            for (x = 0; x < PHC_TW; x++) {
                const uint16_t m = phc_ck_model(c, x, y, 0.5f);

                fb[y * PHC_TW + x] = ((uint32_t)(m >> 11) << 19) | ((uint32_t)((m >> 5) & 63u) << 10) | ((uint32_t)(m & 31u) << 3);
            }
        snprintf(path, sizeof path, "%s/phc_ck%u.ppm", dir, c);
        write_ppm(path, fb, PHC_TW, PHC_TW);
    }
}

int main(int argc, char **argv) {
    if (!phc_init()) { fprintf(stderr, "FAIL: set up\n"); return 1; }
    loop();
    repeats();
    presets();
    beat();
    cells();
    rows();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        const phc_dial_t looks[] = {
            { PHC_CLAMP_OFF, PHC_GLOW_ADD, 0u, PHC_LAYER_NONE, 0.0f },
            { PHC_CLAMP_OFF, PHC_GLOW_SCREEN, 0u, PHC_LAYER_NONE, 0.0f },
            { PHC_CLAMP_FILM, PHC_GLOW_SCREEN, 0u, PHC_LAYER_NONE, 0.0f },
            { PHC_CLAMP_INDIGO, PHC_GLOW_SCREEN, 0u, PHC_LAYER_NONE, 0.0f },
            { PHC_CLAMP_RED, PHC_GLOW_SCREEN, 0u, PHC_LAYER_NONE, 0.0f },
            { PHC_CLAMP_FADED, PHC_GLOW_SCREEN, 0u, PHC_LAYER_NONE, 0.0f },
            { PHC_CLAMP_FILM, PHC_GLOW_SCREEN, 0u, PHC_LAYER_BRIGHT, 0.45f },
            { PHC_CLAMP_FILM, PHC_GLOW_ROULETTE, 2u * 8u + 3u, PHC_LAYER_NONE, 0.0f },
            { PHC_CLAMP_FILM, PHC_GLOW_SCREEN, 0u, PHC_LAYER_NEGATIVE, 0.0f },
        };
        unsigned i;

        for (i = 0; i < sizeof looks / sizeof looks[0]; i++) ppm(argv[2], 2.0f + 2.5f * (float)i, &looks[i]);
        ppm_check(argv[2]);
    }
    if (fails) { fprintf(stderr, "ph_clamp_test: %d failed\n", fails); return 1; }
    printf("ph_clamp_test: ok\n");
    return 0;
}
