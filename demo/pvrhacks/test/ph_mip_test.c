/* SH4DER-PVR demo: the PVR hacks disc's dusk convoy scene, host check

   demo/pvrhacks/test/ph_mip_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_mip.h on SH4ZAM's software back end:
     - every level of the three ground pictures is written, the horizon's small levels are the sky's haze, and the
       rainbow's eighteen colours are apart in RGB565, so a read-back pixel names its level;
     - over the loop, nothing is refused for want of room, the craft never touch each other, leave the road or lean into
       the ground, every craft keeps both beams, and every ground polygon on screen gives the same K (one mapping for
       the whole ground);
     - the check's floors: the levels never fall going up the target, the first case shows every level, too few pixels
       are too close to call to matter, the turned case at bias 0.50 puts every band farther up than the first; and the
       expected levels do not move when the planes are worked out in doubles instead of floats, outside the pixels
       too close to call;
     - the check's beam: the table's lit part is in view, and the expected texel does not change when the places are
       worked out in doubles, outside the pixels within a quarter texel of a step in the table.
   -ppm <dir> writes the screen at a few moments, each look and shape (<dir>/phm_<t>_<look>_<shape>.ppm), and each check
   case's target as it should read back (<dir>/phm_ck<case>.ppm): the host preview.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_mip_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ksma_pvr.h>
#include "sh4der_xray.h"
#include "../ph_mip.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void project(void) {
    shz_xmtrx_load_4x4(&phm_f.mtx);
    ksma_pvr_project(phm_v.scr, phm_v.src, phm_nv_world);
    ksma_pvr_project(phm_b.scr, phm_b.src, phm_nbeam * 4u);
    phm_after_project();
}

static void pictures(void) {
    unsigned p, i, l, j, zero = 0u, apart = 0u, haze = 0u, green = 0u;
    uint16_t c[2u * PHM_LEVELS];

    for (p = 0; p < 3u; p++) {
        const uint16_t *t = p == 2u ? phm_rain : phm_pic[p];

        for (i = 3u; i < PHM_WORDS; i++) zero += t[i] == 0u;
    }
    for (l = 0; l < PHM_LEVELS; l++) {
        c[2u * l] = sh4der_mipmask_565(phm_rainbow[l]);
        c[2u * l + 1u] = sh4der_mipmask_565(ph_shade(phm_rainbow[l], 0.45f) & 0xffffffu);
        apart += phm_level_of(c[2u * l]) != l || phm_level_of(c[2u * l + 1u]) != l;
    }
    for (i = 0; i < 2u * PHM_LEVELS; i++)
        for (j = i + 1u; j < 2u * PHM_LEVELS; j++) apart += c[i] == c[j];
    for (l = 6u; l < PHM_LEVELS; l++) {
        const unsigned s = PHM_TEX >> l;

        for (i = 0; i < s * s; i++) haze += phm_pic[0][sh4der_mipmask_offset(PHM_TEX, l) / 2u + i] != sh4der_mipmask_565(PHM_C_HAZE);
    }
    for (i = 0; i < PHM_TEX * PHM_TEX; i++) {
        const uint16_t t = phm_pic[0][sh4der_mipmask_offset(PHM_TEX, 0u) / 2u + i];

        green += ((t >> 5) & 63u) > 2u * (t >> 11);
    }
    printf("ph_mip: unwritten words %u, rainbow colours not apart %u, haze levels off %u, level 0 green %.0f %%\n", zero, apart, haze,
           100.0 * green / (PHM_TEX * PHM_TEX));
    CHECK(zero == 0u && apart == 0u && haze == 0u && green > PHM_TEX * PHM_TEX * 9u / 10u);
    CHECK(phm_level_of(0x0000u) == PHM_LEVELS && phm_level_of(PHM_CK_MARK) == PHM_LEVELS);
    CHECK(2u * PHM_WORDS == sh4der_mipmask_bytes(PHM_TEX));
    for (l = 0, j = 0u; l < SH4DER_MIPMASK_SHAPES; l++)
        for (i = 0; i < PHM_CT * PHM_CT; i++) j += phm_table[l][i] == PHM_CK_MARK;
    CHECK(j == 0u);                         /* the marker is no table grey either */
}

static void loop(void) {
    const phm_dial_t d = { PHM_LOOK_HORIZON, PHM_FILTER_BILINEAR, SH4DER_MIPMASK_BIAS_ONE, SH4DER_MIPMASK_SLAT, 1 };
    unsigned f, i, c, full = 0u, beams_short = 0u, kbad = 0u, polys = 0u;
    float gap = 1e9f, side = 0.0f, low = 1e9f;

    for (f = 0; f < (unsigned)(PHM_LOOP_S * 30.0f); f++) {
        float k0 = 0.0f;

        phm_build((float)f * (1.0f / 30.0f), &d);
        project();
        full += phm_full;
        polys += phm_npoly;
        beams_short += phm_nbeam != PHM_CRAFT * PHM_LAMPS;
        for (c = 0; c < PHM_CRAFT; c++) {
            const float ax = sh4der_abs_(phm_craft[c][0]) + 0.9f;

            if (ax > side) side = ax;
            for (i = c + 1u; i < PHM_CRAFT; i++) {
                const float dx = phm_craft[c][0] - phm_craft[i][0], dz = phm_craft[c][2] - phm_craft[i][2];
                const float g = sqrtf(dx * dx + dz * dz);

                if (g < gap) gap = g;
            }
        }
        for (i = 0; i < phm_npoly; i++) {
            const sh4der_sqsend_rec_t *v = &phm_v.scr[phm_poly[i].off];
            float k;

            if (phm_poly[i].pass == PHM_P_CRAFT || phm_poly[i].pass == PHM_P_GLOW) {   /* a leaning hull stays off the ground */
                for (c = 0; c < phm_poly[i].n; c++) if (phm_v.src[phm_poly[i].off + c].y < low) low = phm_v.src[phm_poly[i].off + c].y;
            }
            if (phm_poly[i].pass != PHM_P_FLOOR) continue;
            k = sh4der_mipmask_k(&v[0], &v[1], &v[2], PHM_TEX, SH4DER_MIPMASK_BIAS_ONE);
            if (k0 == 0.0f) k0 = k;
            kbad += k < 0.98f * k0 || k > 1.02f * k0;
        }
    }
    printf("ph_mip: over the loop, %.0f polygons per frame, %u frames short of a beam, craft at least %.1f m apart, "
           "at most %.1f m from the middle, %u ground polygons whose K differs by over 2 %%, lowest craft corner %.2f m\n",
           (double)polys / (PHM_LOOP_S * 30.0), beams_short, (double)gap, (double)side, kbad, (double)low);
    CHECK(full == 0u && beams_short == 0u && gap > 3.0f && side < PHM_POST_X - 1.0f && kbad == 0u && low > 0.05f);
}

/* the plane of a value across a screen triangle, in doubles: f = A x + B y + C */
static void plane_d(const sh4der_sqsend_rec_t *a, const sh4der_sqsend_rec_t *b, const sh4der_sqsend_rec_t *c,
                    double fa, double fb, double fc, double out[3]) {
    const double x1 = b->x - a->x, y1 = b->y - a->y, x2 = c->x - a->x, y2 = c->y - a->y, det = x1 * y2 - x2 * y1;
    const double d1 = fb - fa, d2 = fc - fa;

    out[0] = (d1 * y2 - d2 * y1) / det;
    out[1] = (x1 * d2 - x2 * d1) / det;
    out[2] = fa - out[0] * a->x - out[1] * a->y;
}

static double len_d(double a, double b) {
    a = fabs(a); b = fabs(b);
    return a > b ? a + b * (27146.0 / 65536.0) : b + a * (27146.0 / 65536.0);
}

/* the level by the chip's rule with the planes in doubles (the 8-bit cuts the same) */
static unsigned level_d(unsigned ck, const sh4der_sqsend_rec_t r[4], unsigned x, unsigned y) {
    const double px = x + 0.5, py = y + 0.5;
    const sh4der_sqsend_rec_t *a = &r[0], *b = &r[1], *c = &r[2];
    double q[3], u[3], v[3], k, qq, d;
    unsigned m;

    if (px / PHM_CK_W + py / PHM_CK_H > 1.0) { a = &r[1]; b = &r[2]; c = &r[3]; }
    plane_d(a, b, c, a->z, b->z, c->z, q);
    plane_d(a, b, c, (double)a->u * a->z, (double)b->u * b->z, (double)c->u * c->z, u);
    plane_d(a, b, c, (double)a->v * a->z, (double)b->v * b->z, (double)c->v * c->z, v);
    k = len_d(u[0] * q[2] - u[2] * q[0], v[0] * q[2] - v[2] * q[0]);
    if (len_d(u[1] * q[2] - u[2] * q[1], v[1] * q[2] - v[2] * q[1]) > k) k = len_d(u[1] * q[2] - u[2] * q[1], v[1] * q[2] - v[2] * q[1]);
    k = sh4der_mipmask_cut8((float)(k * PHM_TEX * phm_ck_bias(ck) * 0.25));
    qq = q[0] * px + q[1] * py + q[2];
    {
        const float w = sh4der_mipmask_cut8((float)(1.0 / qq));

        d = sh4der_mipmask_cut8((float)k * sh4der_mipmask_cut8(w * w));
    }
    return sh4der_mipmask_level((float)d, PHM_LEVELS, &m);
}

static void check_floors(void) {
    unsigned ck, x, y, band_top[PHM_CK_N][PHM_LEVELS];

    for (ck = 0; ck < PHM_CK_TURNED + 1u; ck++) {
        sh4der_sqsend_rec_t r[4];
        float k[2];
        unsigned n[PHM_LEVELS], close = 0u, fall = 0u, moved = 0u, levels = 0u, l;

        phm_ck_quad(ck, r);
        phm_ck_k(ck, r, k);
        memset(n, 0, sizeof n);
        for (l = 0; l < PHM_LEVELS; l++) band_top[ck][l] = PHM_CK_H;
        for (x = 0; x < PHM_CK_W; x += 5u) {
            unsigned prev = PHM_LEVELS;

            for (y = 0; y < PHM_CK_H; y++) {
                int cl;
                const unsigned lv = phm_ck_level(ck, k, x, y, &cl);

                if (prev < PHM_LEVELS && lv > prev) fall++;    /* going down the target the level may only fall */
                prev = lv;
                if (cl) { close++; continue; }
                n[lv]++;
                if (y < band_top[ck][lv]) band_top[ck][lv] = y;
                moved += level_d(ck, r, x, y) != lv;
            }
        }
        for (l = 0; l < PHM_LEVELS; l++) levels += n[l] > 0u;
        printf("ph_mip: check floor %u: levels shown %u, pixels per level %u %u %u %u %u %u %u %u %u, too close %u, "
               "rising %u, moved in doubles %u\n", ck, levels, n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], close, fall, moved);
        CHECK(fall == 0u && moved == 0u && close * 10u < (PHM_CK_W / 5u + 1u) * PHM_CK_H);
        if (ck == PHM_CK_FLOOR) CHECK(levels == PHM_LEVELS);
    }
    for (x = 1; x < PHM_LEVELS; x++)
        if (band_top[PHM_CK_FLOOR][x] < PHM_CK_H && band_top[PHM_CK_TURNED][x] < PHM_CK_H) CHECK(band_top[PHM_CK_TURNED][x] <= band_top[PHM_CK_FLOOR][x]);
}

static void check_beam(void) {
    unsigned x, y, lit = 0u, edge = 0u, moved = 0u;

    for (y = 0; y < PHM_CK_H; y++)
        for (x = 0; x < PHM_CK_W; x++) {
            uint16_t alt[3];
            unsigned na;
            const uint16_t want = phm_ck_beam_pixel(x, y, alt, &na);
            const double q = PHM_CK_BQT + (PHM_CK_BQB - PHM_CK_BQT) * (y + 0.5) / PHM_CK_H;
            const double a = 1.0 / (1.0 / PHM_CK_BQT - 1.0 / PHM_CK_BQB);
            const double u = 0.5 + (x + 0.5 - 0.5 * PHM_CK_W) * (PHM_CK_BQT / PHM_CK_W) / q, v = a / q - a / PHM_CK_BQB;
            const unsigned i = (unsigned)(fmin(fmax(u, 0.0), 0.99999) * PHM_CT), j = (unsigned)(fmin(fmax(v, 0.0), 0.99999) * PHM_CT);
            const uint16_t dbl = phm_table[PHM_CK_SHAPE][sh4der_mipmask_twiddle(i, j)];
            unsigned k, ok = dbl == want;

            for (k = 0; k < na; k++) ok |= dbl == alt[k];
            lit += want != 0u;
            edge += na > 0u;
            moved += !ok;
        }
    printf("ph_mip: check beam: lit %u of %u, at a step of the table %u, moved in doubles %u\n", lit, PHM_CK_W * PHM_CK_H, edge, moved);
    CHECK(lit > PHM_CK_W * PHM_CK_H / 8u && moved == 0u && edge < PHM_CK_W * PHM_CK_H);
}

/* ---- the preview ---- */

static uint16_t ids[640u * 480u], mask[640u * 480u];
static float    zs[640u * 480u];
static uint32_t rgb[640u * 480u], pal[PHM_POLY_MAX + 1u];
static uint8_t  kind[PHM_POLY_MAX + 1u];
static uint16_t polyof[PHM_POLY_MAX + 1u];

static void write_ppm(const char *path, const uint32_t *px, unsigned w, unsigned h) {
    FILE *f = fopen(path, "rb");
    unsigned p;

    if (f) { fclose(f); fprintf(stderr, "ph_mip: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_mip: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (p = 0; p < w * h; p++) {
        const unsigned char c[3] = { (unsigned char)(px[p] >> 16), (unsigned char)(px[p] >> 8), (unsigned char)px[p] };

        fwrite(c, 1, 3, f);
    }
    fclose(f);
    printf("ph_mip: wrote %s\n", path);
}

static uint32_t from565(uint16_t m) {
    return ((uint32_t)(m >> 11) << 19) | ((uint32_t)((m >> 5) & 63u) << 10) | ((uint32_t)(m & 31u) << 3);
}

/* a value's plane over a polygon's first three corners, evaluated at a pixel, with perspective: (f q) / q */
static double persp(const sh4der_sqsend_rec_t *v, double fa, double fb, double fc, double px, double py) {
    double q[3], p[3];

    plane_d(&v[0], &v[1], &v[2], v[0].z, v[1].z, v[2].z, q);
    plane_d(&v[0], &v[1], &v[2], fa * v[0].z, fb * v[1].z, fc * v[2].z, p);
    return (p[0] * px + p[1] * py + p[2]) / (q[0] * px + q[1] * py + q[2]);
}

static void raster_poly(sh4der_xray_buf_t *b, const sh4der_sqsend_rec_t *v, unsigned n, int write, uint16_t id) {
    unsigned k;

    for (k = 1; k + 1u < n; k++) {
        const float a[3] = { v[0].x, v[0].y, v[0].z }, p[3] = { v[k].x, v[k].y, v[k].z }, c[3] = { v[k + 1u].x, v[k + 1u].y, v[k + 1u].z };

        (void)sh4der_xray_tri(b, a, p, c, SH4DER_XRAY_CMP_GEQUAL, write, id);
    }
}

static uint32_t add_rgb(uint32_t a, uint32_t b, float k) {
    unsigned sh;
    uint32_t out = 0u;

    for (sh = 0; sh < 24u; sh += 8u) {
        float c = (float)((a >> sh) & 255u) + k * (float)((b >> sh) & 255u);

        out |= (uint32_t)(c > 255.0f ? 255.0f : c) << sh;
    }
    return out;
}

static void ppm(const char *dir, float t, const phm_dial_t *d) {
    sh4der_xray_buf_t b, m;
    char path[512];
    const uint16_t *tex = phm_pic_of(d->look);
    unsigned i, x, y, bi;
    uint16_t id = 1u;

    phm_build(t, d);
    project();
    sh4der_xray_buf_init(&b, ids, zs, 640u, 480u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (i = 0; i < phm_npoly; i++) {
        if (phm_poly[i].pass == PHM_P_SHADOW) continue;
        pal[id] = phm_v.scr[phm_poly[i].off].argb;
        kind[id] = phm_poly[i].pass;
        polyof[id] = (uint16_t)i;
        raster_poly(&b, &phm_v.scr[phm_poly[i].off], phm_poly[i].n, 1, id);
        id++;
    }
    for (y = 0; y < 480u; y++)
        for (x = 0; x < 640u; x++) {
            const uint16_t w = ids[y * 640u + x];
            const double px = x + 0.5, py = y + 0.5;
            const float dx = (float)px - phm_sun[0].x + 44.0f, dy = (float)py - phm_sun[0].y;
            uint32_t c = w ? pal[w] & 0xffffffu : PHM_C_HAZE;

            if ((!w || kind[w] == PHM_P_SKY) && dx * dx + dy * dy < 44.0f * 44.0f) c = PHM_C_SUN;
            if (w && kind[w] == PHM_P_FLOOR) {
                const sh4der_sqsend_rec_t *v = &phm_v.scr[phm_poly[polyof[w]].off];
                const float k = sh4der_mipmask_k(&v[0], &v[1], &v[2], PHM_TEX, d->bias);
                const double u = persp(v, v[0].u, v[1].u, v[2].u, px, py), vv = persp(v, v[0].v, v[1].v, v[2].v, px, py);
                double q[3];
                unsigned mm, l;

                plane_d(&v[0], &v[1], &v[2], v[0].z, v[1].z, v[2].z, q);
                l = sh4der_mipmask_level(sh4der_mipmask_d(k, (float)(q[0] * px + q[1] * py + q[2])), PHM_LEVELS, &mm);
                {
                    const unsigned s = PHM_TEX >> l;
                    const unsigned tx = ((unsigned)(long)floor(u * PHM_TEX) >> l) & (s - 1u), ty = ((unsigned)(long)floor(vv * PHM_TEX) >> l) & (s - 1u);

                    c = from565(tex[sh4der_mipmask_index(PHM_TEX, l, tx, ty)]);
                }
            }
            rgb[y * 640u + x] = c;
        }
    /* the shadows, blended over what is in front of them */
    sh4der_xray_buf_init(&m, mask, zs, 640u, 480u, 1.0f, 0.5f);
    memset(mask, 0, sizeof mask);
    for (i = 0; i < phm_npoly; i++)
        if (phm_poly[i].pass == PHM_P_SHADOW) raster_poly(&m, &phm_v.scr[phm_poly[i].off], phm_poly[i].n, 0, 1u);
    for (i = 0; i < 640u * 480u; i++) if (mask[i]) rgb[i] = ph_shade(rgb[i], 1.0f - (float)(PHM_C_SHADOW >> 24) / 255.0f) & 0xffffffu;
    /* the beams, added */
    for (bi = 0; bi < phm_nbeam; bi++) {
        const sh4der_sqsend_rec_t *v = &phm_b.scr[phm_bpoly[bi].off];
        const sh4der_sqsend_rec_t q4[4] = { v[0], v[1], v[3], v[2] };

        memset(mask, 0, sizeof mask);
        raster_poly(&m, q4, 4u, 0, 1u);
        for (y = 0; y < 480u; y++)
            for (x = 0; x < 640u; x++) {
                const double px = x + 0.5, py = y + 0.5;
                double u, vv;
                unsigned tu, tv;

                if (!mask[y * 640u + x]) continue;
                u = persp(v, v[0].u, v[1].u, v[2].u, px, py);
                vv = persp(v, v[0].v, v[1].v, v[2].v, px, py);
                tu = (unsigned)(fmin(fmax(u, 0.0), 0.99999) * PHM_CT);
                tv = (unsigned)(fmin(fmax(vv, 0.0), 0.99999) * PHM_CT);
                rgb[y * 640u + x] = add_rgb(rgb[y * 640u + x], PHM_C_BEAM,
                                            (float)(from565(phm_table[d->shape][sh4der_mipmask_twiddle(tu, tv)]) & 255u) / 255.0f * (float)(v[0].argb >> 24) / 255.0f);
            }
    }
    snprintf(path, sizeof path, "%s/phm_%04.1f_%u_%u.ppm", dir, (double)t, d->look, d->shape);
    write_ppm(path, rgb, 640u, 480u);
}

static void ppm_check(const char *dir) {
    char path[512];
    unsigned c, x, y;

    for (c = 0; c < PHM_CK_N; c++) {
        sh4der_sqsend_rec_t r[4];
        float k[2] = { 0.0f, 0.0f };

        phm_ck_quad(c, r);
        if (c != PHM_CK_BEAM) phm_ck_k(c, r, k);
        for (y = 0; y < PHM_CK_H; y++)
            for (x = 0; x < PHM_CK_W; x++) {
                uint16_t alt[3];
                unsigned na;
                int cl;

                if (c == PHM_CK_BEAM) rgb[y * PHM_CK_W + x] = from565(phm_ck_beam_pixel(x, y, alt, &na));
                else {
                    const unsigned l = phm_ck_level(c, k, x, y, &cl);

                    rgb[y * PHM_CK_W + x] = cl ? 0x000000u : phm_rainbow[l];
                }
            }
        snprintf(path, sizeof path, "%s/phm_ck%u.ppm", dir, c);
        write_ppm(path, rgb, PHM_CK_W, PHM_CK_H);
    }
}

int main(int argc, char **argv) {
    if (!phm_init()) { fprintf(stderr, "FAIL: set up\n"); return 1; }
    pictures();
    loop();
    check_floors();
    check_beam();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        const phm_dial_t a = { PHM_LOOK_HORIZON, PHM_FILTER_BILINEAR, 4u, SH4DER_MIPMASK_SLAT, 1 };
        const phm_dial_t b = { PHM_LOOK_RAINBOW, PHM_FILTER_POINT, 4u, SH4DER_MIPMASK_SOFT, 1 };
        const phm_dial_t c = { PHM_LOOK_WHISPER, PHM_FILTER_BILINEAR, 4u, SH4DER_MIPMASK_RING, 1 };
        const phm_dial_t e = { PHM_LOOK_HORIZON, PHM_FILTER_BILINEAR, 4u, SH4DER_MIPMASK_RAY, 1 };

        ppm(argv[2], 3.0f, &a);
        ppm(argv[2], 12.0f, &b);
        ppm(argv[2], 21.0f, &c);
        ppm(argv[2], 30.0f, &e);
        ppm_check(argv[2]);
    }
    if (fails) { fprintf(stderr, "ph_mip_test: %d failed\n", fails); return 1; }
    printf("ph_mip_test: ok\n");
    return 0;
}
