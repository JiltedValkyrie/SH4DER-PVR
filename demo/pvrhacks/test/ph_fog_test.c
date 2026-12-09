/* SH4DER-PVR demo: the PVR hacks disc's fog shaft scene, host check

   demo/pvrhacks/test/ph_fog_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_fog.h on SH4ZAM's software back end:
     - over a minute of flight, nothing is refused for want of room, at least four shafts and all five darts are drawn
       in every frame, no dart leaves the canyon or touches the floor, every dart flashes in a shaft again and again,
       and no dart's flashes begin closer together than SH4DER_FOGCURVE_FLASH_GAP;
     - a shaft's box holds its own middle line and nothing a metre to either side of it;
     - the canyon repeats seamlessly after PHF_PERIOD slabs;
     - the check's sheet: its 1/w grows down the target, row by row, over nearly eight halvings of the distance; the
       layered case shows every step of its curve in both halves, and every pixel's allowed range holds its middle
       value; the per-vertex case runs from black to white;
     - the table's graph keeps every triangle.
   -ppm <dir> writes the screen at a few moments, each curve and fog setting (<dir>/phf_<t>_<curve>_<show>.ppm), drawn
   on the host the way the chip draws it (table fog and mode 2 per pixel from the table), and each check case's expected
   target (<dir>/phf_ck<case>.ppm): the host preview.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_fog_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ksma_pvr.h>
#include "sh4der_guard.h"
#include "../ph_fog.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void load(unsigned kind, float shift, float far, int world) {
    sh4der_fogcurve_t c;
    float tbl[SH4DER_FOGCURVE_TABLE];

    sh4der_fogcurve_init(&c, kind);
    c.shift = shift;
    far = sh4der_fogcurve_far_held(far);
    sh4der_fogcurve_table(&c, far, tbl);
    phf_set_table(tbl, far, PHF_C_HAZE, world);
}

static void project(void) {
    shz_xmtrx_load_4x4(&phf_f.mtx);
    ksma_pvr_project(phf_v.scr, phf_v.src, phf_nv_world);
    phf_after_project();
}

static void flight(void) {
    const float dt = 1.0f / 30.0f;
    float last[PHF_DARTS], gap = 1e9f;
    unsigned f, i, j, full = 0u, few_shafts = 0u, few_darts = 0u, out = 0u, starts[PHF_DARTS] = { 0 }, least = 1000u, polys = 0u;

    load(SH4DER_FOGCURVE_SMOOTH, 0.0f, SH4DER_FOGCURVE_FAR, 1);
    phf_init();
    for (j = 0; j < PHF_DARTS; j++) last[j] = -1e9f;
    for (f = 0; f < 60u * 30u; f++) {
        const float t = (float)f * dt;
        unsigned shafts = 0u, darts = 0u;

        phf_build(PHF_SPEED * t, t, dt);
        full += phf_full;
        polys += phf_npoly;
        for (i = 0; i < phf_npoly; i++) {
            shafts += phf_poly[i].pass == PHF_P_LIT;
            darts += phf_poly[i].pass == PHF_P_DART;
        }
        few_shafts += shafts < 4u;
        few_darts += darts != 3u * PHF_DARTS;
        for (j = 0; j < PHF_DARTS; j++) {
            const float *p = phf_d.p[j];

            out += sh4der_abs_(p[0]) + PHF_DART_SPAN > PHF_W - 0.4f || p[1] - 0.5f < 0.2f || p[1] + PHF_DART_SPAN > PHF_H - PHF_NOTCH;
            if (phf_d.since[j] == 0.0f) {
                if (t - last[j] < gap) gap = t - last[j];
                last[j] = t;
                starts[j]++;
            }
        }
    }
    for (j = 0; j < PHF_DARTS; j++) if (starts[j] < least) least = starts[j];
    printf("ph_fog: a minute of flight: %.0f polygons per frame, %u refused, %u frames with under four shafts, %u with a dart "
           "missing, %u dart frames out of the canyon; flashes per dart at least %u, nearest two %.2f s apart\n",
           (double)polys / 1800.0, full, few_shafts, few_darts, out, least, (double)gap);
    CHECK(full == 0u && few_shafts == 0u && few_darts == 0u && out == 0u);
    CHECK(least >= 6u && gap >= SH4DER_FOGCURVE_FLASH_GAP - 1e-4f);
}

static void shafts(void) {
    unsigned i, bad = 0u, n = 0u;
    float y;

    phf_build(37.0f, 3.0f, 0.0f);
    for (i = 0; i < phf_nshaft; i++) {
        const phf_shaft_t *sh = &phf_shaft[i];
        const float mid[3] = { 0.5f * (sh->x0 + sh->x1), sh->h, 0.5f * (sh->z0 + sh->z1) };

        for (y = 0.2f; y < sh->h - 0.1f; y += 0.5f) {
            float p[3], q[3];

            phf_along_(mid, y, p);
            bad += !phf_in_shaft_(sh, p);
            q[0] = p[0] - (0.5f * (sh->x1 - sh->x0) + 1.0f); q[1] = p[1]; q[2] = p[2];
            bad += phf_in_shaft_(sh, q);
            q[0] = p[0] + (0.5f * (sh->x1 - sh->x0) + 1.0f);
            bad += phf_in_shaft_(sh, q);
            q[0] = p[0]; q[2] = p[2] + (0.5f * (sh->z1 - sh->z0) + 1.0f);
            bad += phf_in_shaft_(sh, q);
            n++;
        }
    }
    printf("ph_fog: %u shafts, %u points along their middles, %u wrong inside or outside\n", phf_nshaft, n, bad);
    CHECK(phf_nshaft >= 4u && bad == 0u);
}

static sh4der_sqsend_rec_t keep_v[PHF_V_MAX];

static void repeat(void) {
    const unsigned nv0 = (phf_build(10.0f, 3.0f, 0.0f), phf_nv);
    unsigned i, bad = 0u;

    memcpy(keep_v, phf_v.src, sizeof keep_v);
    phf_build(10.0f + (float)PHF_PERIOD * PHF_SEG_M, 3.0f, 0.0f);
    for (i = 0; i < phf_nv && i < nv0; i++)
        bad += sh4der_abs_(keep_v[i].x - phf_v.src[i].x) > 0.01f || sh4der_abs_(keep_v[i].z - phf_v.src[i].z) > 0.01f || keep_v[i].argb != phf_v.src[i].argb;
    CHECK(phf_nv == nv0 && bad == 0u);
}

static void check_model(void) {
    sh4der_fogcurve_t c;
    float tbl[SH4DER_FOGCURVE_TABLE], far;
    unsigned y, x, bad = 0u, lo, hi, mid, last = 0u, levels_l = 0u, levels_r = 0u, prev_l = 1000u, prev_r = 1000u;

    phf_ck_curve(PHF_CK_LAYERS, &c, &far);
    sh4der_fogcurve_table(&c, far, tbl);
    phf_ck_edges(far);
    CHECK(sh4der_abs_(phf_ck_z[0] * far - 1.0f) < 1e-4f && phf_ck_z[PHF_STRIPS] * far > 200.0f && phf_ck_z[PHF_STRIPS] * far < 255.0f);
    for (y = 1; y < PHF_TH; y++) bad += !(phf_ck_invw(y) > phf_ck_invw(y - 1u));
    CHECK(bad == 0u);
    for (y = 0; y < PHF_TH; y++) {           /* a new level each time a step comes, in both halves */
        phf_ck_sheet(tbl, far, 0xffffffu, 10u, y, &lo, &hi, &mid);
        bad += lo > mid || hi < mid;
        levels_l += lo == hi && mid != prev_l;
        if (lo == hi) prev_l = mid;
        phf_ck_sheet(tbl, far, 0xffffffu, 100u, y, &lo, &hi, &mid);
        bad += lo > mid || hi < mid;
        levels_r += lo == hi && mid != prev_r;
        if (lo == hi) prev_r = mid;
    }
    printf("ph_fog: the layered case's sheet shows %u levels on the left, %u on the right\n", levels_l, levels_r);
    CHECK(levels_l == SH4DER_FOGCURVE_STEPS + 1u && levels_r == SH4DER_FOGCURVE_STEPS + 1u && bad == 0u);
    for (bad = 0u, y = 0; y < PHF_TH; y++) {
        phf_ck_vertex(5u, y, &lo, &hi, &mid);
        bad += mid < last || lo > mid || hi < mid;
        last = mid;
    }
    phf_ck_vertex(5u, 0u, &lo, &hi, &mid);
    CHECK(bad == 0u && mid == 0u);
    phf_ck_vertex(5u, PHF_TH - 1u, &lo, &hi, &mid);
    CHECK(mid == 63u);
    phf_ck_vertex(PHF_TW - 1u, 0u, &lo, &hi, &mid);
    CHECK(mid == phf_green_(PHF_CK_BLUE));
    (void)x;
}

static void graph(void) {
    uint8_t keep[2u * SH4DER_FOGCURVE_TABLE];
    unsigned kept;

    load(SH4DER_FOGCURVE_RINGS, 3.0f, SH4DER_FOGCURVE_FAR, 1);
    phf_graph_build(500.0f, 60.0f, 0xffffb27au);
    kept = sh4der_strip_rows_keep(&phf_graph[0].x, &phf_graph[1].x, 16u, SH4DER_FOGCURVE_TABLE, SH4DER_GUARD_MIN_AREA2_PX, keep);
    CHECK(kept == 2u * (SH4DER_FOGCURVE_TABLE - 1u));
}

/* ---- the preview: the chip's drawing on the host, roughly ---- */

static float    zb[640u * 480u];
static uint32_t px[640u * 480u];

enum { R_OPAQUE, R_FOG, R_DART, R_SHEET, R_SHAFT, R_FLAT_BLEND, R_FLAT_ADD, R_LIT };

/* one triangle of screen records: every pixel whose middle is inside, its 1/w and its colour from the corners */
static void tri(const sh4der_sqsend_rec_t *a, const sh4der_sqsend_rec_t *b, const sh4der_sqsend_rec_t *c, int mode) {
    const float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    int x0, x1, y0, y1, x, y;

    if (area * area < 1e-6f) return;
    x0 = (int)sh4der_floor_(shz_fminf(a->x, shz_fminf(b->x, c->x))); x1 = (int)sh4der_floor_(shz_fmaxf(a->x, shz_fmaxf(b->x, c->x))) + 1;
    y0 = (int)sh4der_floor_(shz_fminf(a->y, shz_fminf(b->y, c->y))); y1 = (int)sh4der_floor_(shz_fmaxf(a->y, shz_fmaxf(b->y, c->y))) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > 640) x1 = 640;
    if (y1 > 480) y1 = 480;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) {
            const float sx = (float)x + 0.5f, sy = (float)y + 0.5f;
            const float wa = ((b->x - sx) * (c->y - sy) - (b->y - sy) * (c->x - sx)) / area;
            const float wb = ((c->x - sx) * (a->y - sy) - (c->y - sy) * (a->x - sx)) / area;
            const float wc = 1.0f - wa - wb;
            const unsigned i = (unsigned)y * 640u + (unsigned)x;
            float z;

            if (wa < 0.0f || wb < 0.0f || wc < 0.0f) continue;
            z = wa * a->z + wb * b->z + wc * c->z;
            if (z < zb[i]) continue;
            if (mode <= R_DART) zb[i] = z;
            switch (mode) {
            case R_OPAQUE: px[i] = a->argb & 0xffffffu; break;
            case R_FOG:
                px[i] = sh4der_fogcurve_vertex_mix(a->argb & 0xffffffu, PHF_C_HAZE, (unsigned)(sh4der_fogcurve_at(phf_t.tbl, phf_t.far, z) * 255.0f + 0.5f));
                break;
            case R_DART: {
                uint32_t rgb = 0u;
                unsigned sh;
                const float f = wa * (float)(a->oargb >> 24) + wb * (float)(b->oargb >> 24) + wc * (float)(c->oargb >> 24);

                for (sh = 0; sh < 24u; sh += 8u)
                    rgb |= (uint32_t)(wa * (float)((a->argb >> sh) & 255u) + wb * (float)((b->argb >> sh) & 255u) + wc * (float)((c->argb >> sh) & 255u) + 0.5f) << sh;
                px[i] = sh4der_fogcurve_vertex_mix(rgb, PHF_C_FLASH, (unsigned)(f + 0.5f));
                break;
            }
            case R_SHEET: case R_SHAFT:
                px[i] = sh4der_fogcurve_mode2(PHF_C_HAZE, px[i], (unsigned)(sh4der_fogcurve_at(phf_t.tbl, phf_t.far, z) * 255.0f + 0.5f), mode == R_SHAFT);
                break;
            case R_FLAT_BLEND: case R_FLAT_ADD:
                px[i] = sh4der_fogcurve_mode2(a->argb & 0xffffffu, px[i], a->argb >> 24, mode == R_FLAT_ADD);
                break;
            default:
                px[i] = sh4der_fogcurve_mode2(a->argb & 0xffffffu, px[i], a->argb >> 24, 1);
            }
        }
}

static void draw_pass(unsigned pass, int mode) {
    unsigned i, k;

    for (i = 0; i < phf_npoly; i++) {
        const sh4der_sqsend_rec_t *v = &phf_v.scr[phf_poly[i].off];

        if (phf_poly[i].pass != pass) continue;
        for (k = 1; k + 1u < phf_poly[i].n; k++) tri(&v[0], &v[k], &v[k + 1u], mode);
    }
}

static void write_ppm(const char *path, const uint32_t *p, unsigned w, unsigned h) {
    FILE *f = fopen(path, "rb");
    unsigned i;

    if (f) { fclose(f); fprintf(stderr, "ph_fog: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_fog: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (i = 0; i < w * h; i++) {
        const unsigned char c[3] = { (unsigned char)(p[i] >> 16), (unsigned char)(p[i] >> 8), (unsigned char)p[i] };

        fwrite(c, 1, 3, f);
    }
    fclose(f);
    printf("ph_fog: wrote %s\n", path);
}

static const char *const kind_name[SH4DER_FOGCURVE_KINDS] = { "smooth", "layers", "rings" };
static const char *const show_name[PHF_SHOWS] = { "all", "flat", "nofog" };

/* the screen at time t, after flying from 0 to t (so the flashes are where they would be) */
static void ppm(const char *dir, float t, unsigned kind, unsigned show) {
    const float dt = 1.0f / 30.0f;
    char path[512];
    float u;
    unsigned i;

    load(kind, t * PHF_SPEED * 0.8f, SH4DER_FOGCURVE_FAR, show != PHF_SHOW_NOFOG);
    phf_init();
    for (u = 0.0f; u < t; u += dt) phf_build(PHF_SPEED * u, u, dt);
    phf_build(PHF_SPEED * t, t, 0.0f);
    project();
    for (i = 0; i < 640u * 480u; i++) { zb[i] = 0.0f; px[i] = PHF_C_HAZE; }
    draw_pass(PHF_P_SKY, R_OPAQUE);
    draw_pass(PHF_P_FLOOR, show == PHF_SHOW_NOFOG ? R_OPAQUE : R_FOG);
    draw_pass(PHF_P_WALL, show == PHF_SHOW_NOFOG ? R_OPAQUE : R_FOG);
    draw_pass(PHF_P_DART, R_DART);
    draw_pass(PHF_P_SHEET, show == PHF_SHOW_FLAT ? R_FLAT_BLEND : R_SHEET);
    draw_pass(PHF_P_SHAFT, show == PHF_SHOW_FLAT ? R_FLAT_ADD : R_SHAFT);
    draw_pass(PHF_P_LIT, R_LIT);
    snprintf(path, sizeof path, "%s/phf_%04.1f_%s_%s.ppm", dir, (double)t, kind_name[kind], show_name[show]);
    write_ppm(path, px, 640u, 480u);
}

static void ppm_check(const char *dir) {
    sh4der_fogcurve_t c;
    float tbl[SH4DER_FOGCURVE_TABLE], far;
    char path[512];
    unsigned ck, x, y, lo, hi, mid;

    for (ck = 0; ck < PHF_CK_N; ck++) {
        phf_ck_curve(ck, &c, &far);
        sh4der_fogcurve_table(&c, far, tbl);
        phf_ck_edges(far);
        for (y = 0; y < PHF_TH; y++)
            for (x = 0; x < PHF_TW; x++) {
                if (ck == PHF_CK_VERTEX) phf_ck_vertex(x, y, &lo, &hi, &mid);
                else phf_ck_sheet(tbl, far, 0xffffffu, x, y, &lo, &hi, &mid);
                px[y * PHF_TW + x] = (uint32_t)(mid << 2) << 8 | (lo != hi ? 0xc00000u : 0u);
            }
        snprintf(path, sizeof path, "%s/phf_ck%u.ppm", dir, ck);
        write_ppm(path, px, PHF_TW, PHF_TH);
    }
}

int main(int argc, char **argv) {
    phf_init();
    flight();
    shafts();
    repeat();
    check_model();
    graph();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        ppm(argv[2], 2.0f, SH4DER_FOGCURVE_SMOOTH, PHF_SHOW_ALL);
        ppm(argv[2], 9.0f, SH4DER_FOGCURVE_SMOOTH, PHF_SHOW_ALL);
        ppm(argv[2], 14.0f, SH4DER_FOGCURVE_LAYERS, PHF_SHOW_ALL);
        ppm(argv[2], 20.0f, SH4DER_FOGCURVE_RINGS, PHF_SHOW_ALL);
        ppm(argv[2], 24.0f, SH4DER_FOGCURVE_SMOOTH, PHF_SHOW_FLAT);
        ppm(argv[2], 24.0f, SH4DER_FOGCURVE_SMOOTH, PHF_SHOW_NOFOG);
        ppm_check(argv[2]);
    }
    if (fails) { fprintf(stderr, "ph_fog_test: %d failed\n", fails); return 1; }
    printf("ph_fog_test: ok\n");
    return 0;
}
