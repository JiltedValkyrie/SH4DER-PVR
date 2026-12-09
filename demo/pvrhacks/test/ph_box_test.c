/* SH4DER-PVR demo: the PVR hacks disc's shadow puppet scene, host check

   demo/pvrhacks/test/ph_box_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_box.h on SH4ZAM's software back end:
     - over a minute of the glide, in every mode, nothing is refused for want of room, every volume lies wholly in front
       of the near plane, every puppet is on the screen between the panel and the caption, above every block, and its
       shadow on the floor is on the screen too; a block past the last cell made still lies flat, so none appears at
       full height;
     - every piece of every puppet stays convex as it swings;
     - the check: the floor's 1/w at every pixel lies on the plane through the target's corners (the rectangle the PVR
       draws), the chip's count of the boxes' triangles in front of the floor agrees with the world test at every pixel
       not left out, few pixels are left out, and in the exclusion case the manual's words and its formula disagree
       on many pixels (so the read-back can tell them apart);
     - the read-back's classes: white lit, the cheap shadow's grey dark, black neither.
   -ppm <dir> writes the screen at a few moments in each mode (<dir>/phb_<t>_<mode>_<reading>.ppm, the volumes
   applied under that reading) and the check's expected targets (<dir>/phb_ck<case>_<reading>.ppm): the host preview.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_box_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "sh4der_xray.h"
#include "../ph_box.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static int on_screen_(const float w[3], float y0, float y1, float s[2]) {
    float v[3], p[3];

    sh4der_modbox_to_view(&phb_view, w, v);
    if (v[2] <= phb_view.near) return 0;
    sh4der_modbox_to_screen(&phb_view, v, p);
    s[0] = p[0]; s[1] = p[1];
    return p[0] > 0.0f && p[0] < 640.0f && p[1] > y0 && p[1] < y1;
}

static void glide(void) {
    unsigned mode, f, k, full = 0u, refused = 0u, off = 0u, shadow_off = 0u, low = 0u, frames = 0u, polys = 0u, vols = 0u, pop = 0u;
    float ymin = 1e9f, ymax = -1e9f;

    for (mode = 0; mode < PHB_MODES; mode++) {
        const phb_dial_t d = { mode, 1, PHB_SCALE_K, PHB_PUPPETS };

        for (f = 0; f < 60u * 30u; f++) {
            const float t = (float)f * (1.0f / 30.0f);

            phb_build(t, &d);
            frames++;
            /* a block past the last cell made lies flat, so blocks rise into view and never appear at full height */
            pop += phb_rise(phb_zc - PHB_BLOCK_GEN) != 0.0f || 1.8f * phb_rise(phb_zc - PHB_BLOCK_FAR) >= 0.02f;
            full += phb_full;
            refused += phb_refused;
            polys += phb_npoly;
            vols += phb_nvol;
            for (k = 0; k < PHB_PUPPETS; k++) {
                const float *c = phb_card[k];
                const float l = sh4der_div_(c[1], -phb_light[1]);
                const float fl[3] = { c[0] + l * phb_light[0], 0.0f, c[2] + l * phb_light[2] };
                float s[2] = { 0.0f, 0.0f };
                unsigned i;

                off += !on_screen_(c, 96.0f, 368.0f, s);
                if (s[1] < ymin) ymin = s[1];
                if (s[1] > ymax) ymax = s[1];
                shadow_off += !on_screen_(fl, 0.0f, 480.0f, s);
                for (i = 0; i < phb_puppet[k].n; i++) {
                    float roll, c2[3], w[6][3];
                    unsigned j, n;

                    phb_puppet_at(k, t, c2, &roll);
                    n = phb_piece_world(&phb_puppet[k].piece[i], c2, roll, phb_puppet[k].size, t, w);
                    for (j = 0; j < n; j++) low += w[j][1] < 1.9f;   /* the tallest block is 1.8 m */
                }
            }
        }
    }
    printf("ph_box: %u frames, %.0f polygons and %.1f volumes per frame, %u frames short of room, %u volumes left out, "
           "%u puppet frames off the screen (screen y %.0f .. %.0f), %u shadow centres off it, %u card corners low\n",
           frames, (double)polys / frames, (double)vols / frames, full, refused, off, (double)ymin, (double)ymax, shadow_off, low);
    CHECK(full == 0u && refused == 0u && off == 0u && shadow_off == 0u && low == 0u && pop == 0u);
}

static void pieces(void) {
    unsigned k, i, j, f, bad = 0u;

    for (f = 0; f < 200u; f++)
        for (k = 0; k < PHB_PUPPETS; k++)
            for (i = 0; i < phb_puppet[k].n; i++) {
                const phb_piece_t *p = &phb_puppet[k].piece[i];
                const float c[3] = { 0.0f, 4.0f, 0.0f };
                float w[6][3], a[3], b[3], sgn = 0.0f;

                (void)phb_piece_world(p, c, 0.3f, 1.0f, 0.05f * (float)f, w);
                phb_card_axes_(a, b);
                for (j = 0; j < p->n; j++) {           /* the turn at every corner, in the card's plane: one sign */
                    const float *p0 = w[j], *p1 = w[(j + 1u) % p->n], *p2 = w[(j + 2u) % p->n];
                    const float e1[2] = { sh4der_dot3_(a, p1) - sh4der_dot3_(a, p0), sh4der_dot3_(b, p1) - sh4der_dot3_(b, p0) };
                    const float e2[2] = { sh4der_dot3_(a, p2) - sh4der_dot3_(a, p1), sh4der_dot3_(b, p2) - sh4der_dot3_(b, p1) };
                    const float x = e1[0] * e2[1] - e1[1] * e2[0];

                    if (j == 0u) sgn = x;
                    bad += x * sgn <= 0.0f;
                }
            }
    printf("ph_box: corners of the puppets' pieces that turn the wrong way: %u\n", bad);
    CHECK(bad == 0u);
}

static void check_model(void) {
    unsigned x, y, edge = 0u, parity_bad = 0u, plane_bad = 0u, split = 0u, dark[PHB_CK_N][SH4DER_MODBOX_READINGS];
    unsigned c, r;
    float worst = 0.0f;

    CHECK(phb_ck_init());
    memset(dark, 0, sizeof dark);
    for (y = 0; y < PHB_TW; y++)
        for (x = 0; x < PHB_TW; x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            const float *z = phb_ck_corner_iz;
            /* the plane through corners (0,0), (256,0), (0,256): the rectangle's first triangle */
            const float lin = z[0] + (z[1] - z[0]) * px * (1.0f / 256.0f) + (z[3] - z[0]) * py * (1.0f / 256.0f);
            const uint8_t b = phb_ck_bits[y * PHB_TW + x];
            float q[3], iz, e;
            unsigned bx;

            phb_ck_floor_(px, py, q, &iz);
            e = fabsf(lin - iz) / iz;
            if (e > worst) worst = e;
            plane_bad += e > 1e-4f || !(iz > 0.0f);
            if (b & PHB_EDGE) { edge++; continue; }
            for (bx = 0; bx < 2u; bx++) {
                int in, cov;

                sh4der_modbox_sample(&phb_ck_box[bx], (const float (*)[3])phb_ck_scr[bx], px, py, iz, &in, &cov);
                parity_bad += in != ((b & (bx ? PHB_IN_B : PHB_IN_A)) != 0);
            }
            for (c = 0; c < PHB_CK_N; c++)
                for (r = 0; r < SH4DER_MODBOX_READINGS; r++) dark[c][r] += phb_ck_expect(c, r, x, y) == 1;
            split += phb_ck_expect(PHB_CK_EXCLUDE, SH4DER_MODBOX_WORDS, x, y) != phb_ck_expect(PHB_CK_EXCLUDE, SH4DER_MODBOX_FORMULA, x, y);
        }
    printf("ph_box: check: floor 1/w off the corners' plane by %.1e at most, %u pixels off; %u of %u left out at edges; "
           "parity against the world test %u wrong\n", (double)worst, plane_bad, edge, PHB_TW * PHB_TW, parity_bad);
    printf("ph_box: check: dark pixels expected  alone %u  both %u  exclude: words %u formula %u ignored %u union %u; "
           "words and formula disagree on %u\n", dark[PHB_CK_ALONE][0], dark[PHB_CK_BOTH][0], dark[PHB_CK_EXCLUDE][SH4DER_MODBOX_WORDS],
           dark[PHB_CK_EXCLUDE][SH4DER_MODBOX_FORMULA], dark[PHB_CK_EXCLUDE][SH4DER_MODBOX_IGNORED], dark[PHB_CK_EXCLUDE][SH4DER_MODBOX_UNION], split);
    CHECK(plane_bad == 0u && parity_bad == 0u && edge < PHB_TW * PHB_TW / 10u && split > 2000u);
    for (r = 1; r < SH4DER_MODBOX_READINGS; r++) CHECK(dark[PHB_CK_ALONE][r] == dark[PHB_CK_ALONE][0] && dark[PHB_CK_BOTH][r] == dark[PHB_CK_BOTH][0]);
    CHECK(dark[PHB_CK_ALONE][0] > 3000u && dark[PHB_CK_BOTH][0] > dark[PHB_CK_ALONE][0]);
    /* every pair of readings tells apart in the exclusion case */
    for (c = 0; c < SH4DER_MODBOX_READINGS; c++)
        for (r = c + 1u; r < SH4DER_MODBOX_READINGS; r++) CHECK(dark[PHB_CK_EXCLUDE][c] != dark[PHB_CK_EXCLUDE][r]);
    {                                         /* the look-up gives what the per-pixel model gives */
        uint8_t mask[PHB_CK_N][16];
        unsigned bad = 0u;

        for (c = 0; c < PHB_CK_N; c++) phb_ck_masks(c, mask[c]);
        for (y = 0; y < PHB_TW; y++)
            for (x = 0; x < PHB_TW; x++)
                for (c = 0; c < PHB_CK_N; c++)
                    for (r = 0; r < SH4DER_MODBOX_READINGS; r++) {
                        const int e = phb_ck_expect(c, r, x, y);

                        if (e >= 0) bad += e != ((mask[c][phb_ck_bits[y * PHB_TW + x] & 15u] >> r) & 1);
                    }
        CHECK(bad == 0u);
    }
    CHECK(phb_ck_class(0xffffu) == 0&& phb_ck_class(0x7befu) == 1 && phb_ck_class(0x0000u) == -1 && phb_ck_class(0x8410u) == 1);
}

/* ---- the preview ---- */

static uint16_t ids[640u * 480u];
static float    zs[640u * 480u];
static uint32_t rgb[640u * 480u], pal[PHB_POLY_MAX + 1u];
static uint8_t  rcv[PHB_POLY_MAX + 1u];

static void write_ppm(const char *path, const uint32_t *px, unsigned w, unsigned h) {
    FILE *f = fopen(path, "rb");
    unsigned p;

    if (f) { fclose(f); fprintf(stderr, "ph_box: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_box: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (p = 0; p < w * h; p++) {
        const unsigned char c[3] = { (unsigned char)(px[p] >> 16), (unsigned char)(px[p] >> 8), (unsigned char)px[p] };

        fwrite(c, 1, 3, f);
    }
    fclose(f);
    printf("ph_box: wrote %s\n", path);
}

static void ppm(const char *dir, float t, unsigned mode, unsigned reading, int glass) {
    static const char *const mode_name[PHB_MODES] = { "puppets", "cutout", "boxes" };
    static const char *const read_name[SH4DER_MODBOX_READINGS] = { "words", "formula", "ignored", "union" };
    const phb_dial_t d = { mode, glass, PHB_SCALE_K, PHB_PUPPETS };
    const float scale = phb_scale(&d);
    sh4der_xray_buf_t b;
    char path[512];
    unsigned i, x, y, k;
    uint16_t id = 1u;

    phb_build(t, &d);
    sh4der_xray_buf_init(&b, ids, zs, 640u, 480u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (i = 0; i < phb_npoly; i++) {
        const sh4der_sqsend_rec_t *v = &phb_v[phb_poly[i].off];

        pal[id] = v[0].argb & 0xffffffu;
        rcv[id] = phb_poly[i].pass == PHB_P_RCV;
        for (k = 1; k + 1u < phb_poly[i].n; k++) {
            const float a[3] = { v[0].x, v[0].y, v[0].z }, p[3] = { v[k].x, v[k].y, v[k].z }, c[3] = { v[k + 1u].x, v[k + 1u].y, v[k + 1u].z };

            (void)sh4der_xray_tri(&b, a, p, c, SH4DER_XRAY_CMP_GEQUAL, 1, id);
        }
        id++;
    }
    for (y = 0; y < 480u; y++)
        for (x = 0; x < 640u; x++) {
            const uint16_t w = ids[y * 640u + x];
            uint32_t c = w ? pal[w] : PHB_C_HAZE;

            if (w && rcv[w]) {
                int flag = 0, in, cov;

                for (i = 0; i < phb_nvol; i++) {
                    sh4der_modbox_sample(&phb_vol[i].m, (const float (*)[3])phb_vol[i].scr, (float)x + 0.5f, (float)y + 0.5f, zs[y * 640u + x], &in, &cov);
                    flag = sh4der_modbox_apply(flag, phb_vol[i].kind, reading, in, cov);
                }
                if (flag) c = ph_shade(c, scale) & 0xffffffu;
            }
            rgb[y * 640u + x] = c;
        }
    for (i = 0; i < phb_ngp; i++) {           /* the glass: each triangle's colour added at its alpha */
        const sh4der_sqsend_rec_t *v = &phb_gv[phb_gpoly[i].off];
        const float ta[3] = { v[0].x, v[0].y, v[0].z }, tb[3] = { v[1].x, v[1].y, v[1].z }, tc[3] = { v[2].x, v[2].y, v[2].z };
        const float al = (float)(v[0].argb >> 24) * (1.0f / 255.0f);
        int x0 = (int)fminf(fminf(ta[0], tb[0]), tc[0]), x1 = (int)fmaxf(fmaxf(ta[0], tb[0]), tc[0]) + 1;
        int y0 = (int)fminf(fminf(ta[1], tb[1]), tc[1]), y1 = (int)fmaxf(fmaxf(ta[1], tb[1]), tc[1]) + 1;
        int xi, yi;

        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > 640) x1 = 640;
        if (y1 > 480) y1 = 480;
        for (yi = y0; yi < y1; yi++)
            for (xi = x0; xi < x1; xi++) {
                float iz;

                if (sh4der_modbox_covers(ta, tb, tc, (float)xi + 0.5f, (float)yi + 0.5f, &iz)) {
                    uint32_t *o = &rgb[(unsigned)yi * 640u + (unsigned)xi], out = 0u;
                    unsigned sh;

                    for (sh = 0; sh < 24u; sh += 8u) {
                        const unsigned s = (unsigned)((float)((v[0].argb >> sh) & 255u) * al) + ((*o >> sh) & 255u);

                        out |= (s > 255u ? 255u : s) << sh;
                    }
                    *o = out;
                }
            }
    }
    snprintf(path, sizeof path, "%s/phb_%04.1f_%s_%s%s.ppm", dir, (double)t, mode_name[mode], read_name[reading], glass ? "_glass" : "");
    write_ppm(path, rgb, 640u, 480u);
}

static void ppm_check(const char *dir) {
    static const char *const read_name[SH4DER_MODBOX_READINGS] = { "words", "formula", "ignored", "union" };
    char path[512];
    unsigned c, r, x, y;

    for (c = 0; c < PHB_CK_N; c++)
        for (r = 0; r < SH4DER_MODBOX_READINGS; r++) {
            if (c != PHB_CK_EXCLUDE && r) continue;
            for (y = 0; y < PHB_TW; y++)
                for (x = 0; x < PHB_TW; x++) {
                    const int e = phb_ck_expect(c, r, x, y);

                    rgb[y * PHB_TW + x] = e < 0 ? 0xff3060u : e ? 0x7f7f7fu : 0xffffffu;
                }
            snprintf(path, sizeof path, "%s/phb_ck%u_%s.ppm", dir, c, read_name[r]);
            write_ppm(path, rgb, PHB_TW, PHB_TW);
        }
}

int main(int argc, char **argv) {
    ph_strip_init();
    glide();
    pieces();
    check_model();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        ppm(argv[2], 3.0f, PHB_MODE_PUPPETS, SH4DER_MODBOX_FORMULA, 0);
        ppm(argv[2], 7.0f, PHB_MODE_PUPPETS, SH4DER_MODBOX_FORMULA, 1);
        ppm(argv[2], 14.0f, PHB_MODE_PUPPETS, SH4DER_MODBOX_FORMULA, 0);
        ppm(argv[2], 21.0f, PHB_MODE_CUTOUT, SH4DER_MODBOX_WORDS, 0);
        ppm(argv[2], 21.0f, PHB_MODE_CUTOUT, SH4DER_MODBOX_FORMULA, 0);
        ppm(argv[2], 28.0f, PHB_MODE_BOXES, SH4DER_MODBOX_WORDS, 1);
        ppm(argv[2], 28.0f, PHB_MODE_BOXES, SH4DER_MODBOX_FORMULA, 1);
        ppm_check(argv[2]);
    }
    if (fails) { fprintf(stderr, "ph_box_test: %d failed\n", fails); return 1; }
    printf("ph_box_test: ok\n");
    return 0;
}
