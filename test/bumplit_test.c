/* SH4DER-PVR: bumplit test

   test/bumplit_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_bumplit.h: the angles of the axes and of a vector that is not unit length; the direction
   byte wraps at a full turn either way; the texels of a cube's six faces (a bottom held at elevation 0); the light word's
   four bytes against values worked by hand; the flat word; the unit's level equals (1 - h) + h N.L for normals above the
   horizon and lights all round, within a code; the lift adds to every level; a zero vector gives 0 and 0.
*/

#include <stdio.h>
#include <string.h>
#include "../include/sh4der_bumplit.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, e) (sh4der_abs_((a) - (b)) <= (e))

static void angles(void) {
    static const float x[3] = { 1, 0, 0 }, y[3] = { 0, 1, 0 }, z[3] = { 0, 0, 1 }, nx[3] = { -2, 0, 0 }, o[3] = { 0, 0, 0 };
    const float slant[3] = { 3.0f, 3.0f, 0.0f };
    float e, d;

    sh4der_bumplit_angles(x, &e, &d);     CHECK(NEAR(e, 0.0f, 1e-4f) && NEAR(d, 0.0f, 1e-4f));
    sh4der_bumplit_angles(z, &e, &d);     CHECK(NEAR(e, 0.0f, 1e-4f) && NEAR(d, 0.5f * SH4DER_BUMPLIT_PI_, 1e-3f));
    sh4der_bumplit_angles(nx, &e, &d);    CHECK(NEAR(e, 0.0f, 1e-4f) && NEAR(sh4der_abs_(d), SH4DER_BUMPLIT_PI_, 1e-3f));
    sh4der_bumplit_angles(y, &e, &d);     CHECK(NEAR(e, 0.5f * SH4DER_BUMPLIT_PI_, 1e-3f) && d == 0.0f);
    sh4der_bumplit_angles(slant, &e, &d); CHECK(NEAR(e, 0.25f * SH4DER_BUMPLIT_PI_, 1e-3f) && NEAR(d, 0.0f, 1e-4f));
    sh4der_bumplit_angles(o, &e, &d);     CHECK(e == 0.0f && d == 0.0f);

    CHECK(sh4der_bumplit_dir_byte(0.0f) == 0u);
    CHECK(sh4der_bumplit_dir_byte(0.5f * SH4DER_BUMPLIT_PI_) == 64u);
    CHECK(sh4der_bumplit_dir_byte(-0.5f * SH4DER_BUMPLIT_PI_) == 192u);
    CHECK(sh4der_bumplit_dir_byte(2.0f * SH4DER_BUMPLIT_PI_) == 0u);
    CHECK(sh4der_bumplit_dir_byte(-2.0f * SH4DER_BUMPLIT_PI_ + 0.5f * SH4DER_BUMPLIT_PI_) == 64u);
    CHECK(sh4der_bumplit_dir_byte(4.5f * SH4DER_BUMPLIT_PI_) == 64u);
}

static void texels(void) {
    static const float n[6][3] = { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { -1, 0, 0 }, { 0, 0, -1 }, { 0, -1, 0 } };
    static const uint16_t want[6] = { 0xff00u, 0x0000u, 0x0040u, 0x0080u, 0x00c0u, 0x0000u };
    unsigned i;

    for (i = 0; i < 6u; i++) CHECK(sh4der_bumplit_texel(n[i]) == want[i]);
}

static void words(void) {
    uint32_t w;

    /* h 0.5, light straight up: K1 128 (127.5 rounded up), K2 128, K3 0 */
    w = sh4der_bumplit_word(0.5f, 0.0f, 0.5f * SH4DER_BUMPLIT_PI_, 0.0f);
    CHECK((w >> 24) == 128u && ((w >> 16) & 255u) == 128u && ((w >> 8) & 255u) == 0u && (w & 255u) == 0u);
    /* h 1, light level from +z: K1 0, K2 0, K3 255, Q 64 */
    w = sh4der_bumplit_word(1.0f, 0.0f, 0.0f, 0.5f * SH4DER_BUMPLIT_PI_);
    CHECK((w >> 24) == 0u && ((w >> 16) & 255u) == 0u && ((w >> 8) & 255u) == 255u && (w & 255u) == 64u);
    /* the lift raises K1 only, and K1 stops at 255 */
    w = sh4der_bumplit_word(0.5f, 0.25f, 0.3f, 1.0f);
    CHECK((w >> 24) == 191u);
    CHECK((sh4der_bumplit_word(0.0f, 0.5f, 0.3f, 1.0f) >> 24) == 255u);
    /* h past 1 is held at 1; a light below the horizon keeps no K2 */
    CHECK(sh4der_bumplit_word(2.0f, 0.0f, 0.0f, 0.0f) == sh4der_bumplit_word(1.0f, 0.0f, 0.0f, 0.0f));
    CHECK(((sh4der_bumplit_word(0.5f, 0.0f, -0.4f, 0.0f) >> 16) & 255u) == 0u);

    CHECK(sh4der_bumplit_flat(0.0f) == 0u);
    CHECK(sh4der_bumplit_flat(1.0f) == 0xff000000u);
    CHECK(sh4der_bumplit_flat(2.0f) == 0xff000000u);
    CHECK(sh4der_bumplit_flat(0.5f) == 0x80000000u);
    CHECK(sh4der_bumplit_level(0x1234u, sh4der_bumplit_flat(0.25f)) == (float)64u / 255.0f);
}

/* the level against (1 - h) + h N.L, normals and lights all round the upper half */
static void levels(void) {
    static const float hs[3] = { 0.25f, 0.5f, 1.0f };
    float worst = 0.0f;
    unsigned a, b, c, d, i;

    for (i = 0; i < 3u; i++)
        for (a = 0; a <= 8u; a++)              /* the normal's elevation, 0 .. 90 degrees */
            for (b = 0; b < 16u; b++)          /* and its direction */
                for (c = 0; c <= 8u; c++)      /* the light's */
                    for (d = 0; d < 16u; d++) {
                        const float ne = (float)a * (0.5f * SH4DER_BUMPLIT_PI_ / 8.0f), nd = (float)b * (SH4DER_BUMPLIT_PI_ / 8.0f);
                        const float le = (float)c * (0.5f * SH4DER_BUMPLIT_PI_ / 8.0f), ld = (float)d * (SH4DER_BUMPLIT_PI_ / 8.0f) + 0.1f;
                        float sne, cne, snd, cnd, sle, cle, sld, cld, n[3], l[3], got, want;

                        sh4der_sincos_(ne, &sne, &cne); sh4der_sincos_(nd, &snd, &cnd);
                        sh4der_sincos_(le, &sle, &cle); sh4der_sincos_(ld, &sld, &cld);
                        n[0] = cne * cnd; n[1] = sne; n[2] = cne * snd;
                        l[0] = cle * cld; l[1] = sle; l[2] = cle * sld;
                        got = sh4der_bumplit_level(sh4der_bumplit_texel(n), sh4der_bumplit_word(hs[i], 0.0f, le, ld));
                        want = sh4der_bumplit_lambert(n, l, hs[i]);
                        if (sh4der_abs_(got - want) > worst) worst = sh4der_abs_(got - want);
                    }
    printf("bumplit: worst level against (1 - h) + h N.L: %.4f (%.2f codes of 255)\n", (double)worst, (double)(worst * 255.0f));
    CHECK(worst <= 2.5f / 255.0f);

    {   /* the lift adds to the level */
        static const float n[3] = { 1, 0, 0 };
        const uint16_t t = sh4der_bumplit_texel(n);
        const float plain = sh4der_bumplit_level(t, sh4der_bumplit_word(0.5f, 0.0f, 0.6f, 2.0f));
        const float lifted = sh4der_bumplit_level(t, sh4der_bumplit_word(0.5f, 0.1f, 0.6f, 2.0f));

        CHECK(NEAR(lifted - plain, 0.1f, 1.0f / 255.0f));
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    angles();
    texels();
    words();
    levels();
    if (fails) { fprintf(stderr, "bumplit_test: %d failed\n", fails); return 1; }
    printf("bumplit_test: ok\n");
    return 0;
}
