/* The Paper Dancers: host test of the fog shaft level's layout (pd_world_fog.h)

   demo/thepaperdancers/test/pd_world_fog_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Checks the plain part of the level on the host, with SH4ZAM's software back end: the slab numbers and the camera's
   first slab, the notch rhythm, the rims and the walls, where each shaft lands on the floor, which sides of a shaft
   face the eye, the colour helpers, and the fog curve the level loads.

   Build and run from the repository root, with the same flags build.py uses for the library's host tests. Link the
   software back end's sources in third_party/sh4zam/source/sw (shz_complex_sw.c, shz_matrix_sw.c, shz_xmtrx_sw.c, and
   the rest of that folder). Prints one line and exits 0 when every check passes. */

#include <stdio.h>
#include "pd_world_fog.h"
#include "sh4der_fogcurve.h"

static int checks, fails;

#define CHECK(cond, what) do { checks++; if (!(cond)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

static float fabs_(float x) { return x < 0.0f ? -x : x; }

/* the eight corners of the box, their middle, and a face's middle */
static void box_mid(const float top[4][3], const float bot[4][3], float mid[3]) {
    unsigned i, j;

    for (j = 0; j < 3u; j++) {
        mid[j] = 0.0f;
        for (i = 0; i < 4u; i++) mid[j] += top[i][j] + bot[i][j];
        mid[j] *= 0.125f;
    }
}

static void face_mid(const float top[4][3], const float bot[4][3], unsigned c, float out[3]) {
    const unsigned c1 = (c + 1u) & 3u;
    unsigned j;

    for (j = 0; j < 3u; j++) out[j] = 0.25f * (top[c][j] + top[c1][j] + bot[c1][j] + bot[c][j]);
}

static void test_slabs(void) {
    float cam_z = -101.5f;
    int first, kc, k;

    CHECK(fog_slab_near(0) == 0.0f, "slab 0 starts at the origin");
    CHECK(fog_slab_near(3) == -12.0f, "slab 3 starts 12 m ahead");
    CHECK(fog_slab_near(-2) == 8.0f, "slab -2 starts 8 m behind");
    for (k = -20; k < 20; k++)
        CHECK(fabs_(fog_slab_near(k + 1) - (fog_slab_near(k) - FOG_SEG)) < 1.0e-4f, "each slab is FOG_SEG long");

    first = fog_first_slab(cam_z);
    kc = (int)(-cam_z / FOG_SEG);
    CHECK(first <= kc && first >= kc - 2, "the first drawn slab is at most two before the camera's own slab");
    CHECK(fog_slab_near(first) >= cam_z, "the first drawn slab starts at or behind the camera");
    CHECK(fog_first_slab(-100.0f) == 24, "a camera at 100 m gives slab 24 (one slab behind the 25th)");
}

static void test_notches(void) {
    int start[4] = { -20, -5, 0, 7 }, i, k, n;

    for (k = -13; k <= 13; k++) {
        const int want = ((k % FOG_SHAFT_EVERY) + FOG_SHAFT_EVERY) % FOG_SHAFT_EVERY == 0;

        CHECK(fog_has_notch(k) == want, "a notch every FOG_SHAFT_EVERY slabs, negative numbers too");
    }
    for (i = 0; i < 4; i++) {
        n = 0;
        for (k = start[i]; k < start[i] + (int)FOG_SEGS; k++) n += fog_has_notch(k);
        CHECK(n == (int)FOG_SEGS / FOG_SHAFT_EVERY, "a run of FOG_SEGS slabs holds FOG_SEGS / FOG_SHAFT_EVERY notches");
    }
}

static void test_rims_and_walls(void) {
    int k;

    for (k = -30; k <= 30; k++) {
        const float right = fog_rim(k, 1), left = fog_rim(k, -1);
        const float lo = FOG_H, hi = FOG_H + FOG_H_VAR;

        CHECK(right >= lo && right < hi, "the right rim stands between FOG_H and FOG_H + FOG_H_VAR");
        if (fog_has_notch(k)) CHECK(left >= lo - FOG_NOTCH && left < hi - FOG_NOTCH, "a notched left rim is lowered by FOG_NOTCH");
        else CHECK(left >= lo && left < hi, "a plain left rim stands between FOG_H and FOG_H + FOG_H_VAR");
        CHECK(fabs_(fog_wall_x(k, -1) + FOG_W) <= 0.36f, "the left wall's inner face is near -FOG_W");
        CHECK(fabs_(fog_wall_x(k, 1) - FOG_W) <= 0.36f, "the right wall's inner face is near +FOG_W");
        CHECK(fog_tone(k, 1) >= 0.92f && fog_tone(k, 1) < 1.06f, "a wall's tone stays within 0.92 .. 1.06");
    }
}

static void test_shafts(void) {
    fog_shaft_t s;
    float top[4][3], bot[4][3];
    int k, c, n = 0;

    for (k = -12; k <= 12; k++) {
        if (!fog_has_notch(k)) {
            CHECK(fog_shaft(k, &s) == 0, "a slab with no notch has no shaft");
            continue;
        }
        CHECK(fog_shaft(k, &s) == 1, "a notched slab has a shaft");
        n++;
        CHECK(s.xl < s.xr, "a shaft's box is wider than nothing across the canyon");
        CHECK(s.zf < s.zn, "a shaft's box runs from its far edge to its near edge");
        CHECK(s.h == fog_rim(k, -1), "a shaft starts at its notch's rim");
        fog_shaft_corners(&s, top, bot);
        for (c = 0; c < 4; c++) {
            CHECK(top[c][1] == s.h + FOG_SHAFT_UP, "a shaft's top corners stand FOG_SHAFT_UP above the rim");
            CHECK(bot[c][1] == 0.0f, "a shaft's bottom corners lie on the floor");
            CHECK(bot[c][0] > -FOG_W && bot[c][0] < FOG_W, "a shaft lands inside the canyon");
        }
    }
    CHECK(n == 5, "the twenty-five slabs tested hold five shafts");
}

static void test_faces(void) {
    fog_shaft_t s;
    float top[4][3], bot[4][3], mid[3], fm[3], eye[3];
    int k, c;

    for (k = -12; k <= 12; k++) {
        if (!fog_shaft(k, &s)) continue;
        fog_shaft_corners(&s, top, bot);
        box_mid(top, bot, mid);
        for (c = 0; c < 4; c++) {
            unsigned j;

            face_mid(top, bot, (unsigned)c, fm);
            for (j = 0; j < 3u; j++) eye[j] = fm[j] + 2.0f * (fm[j] - mid[j]);
            CHECK(fog_face_visible(top, bot, (unsigned)c, eye) == 1, "a side is seen from its outer side");
            for (j = 0; j < 3u; j++) eye[j] = fm[j] - 2.0f * (fm[j] - mid[j]);
            CHECK(fog_face_visible(top, bot, (unsigned)c, eye) == 0, "a side is not seen from its inner side");
        }
        {
            const float outside[3] = { 0.0f, 6.0f, -20.0f };
            int seen = 0;

            for (c = 0; c < 4; c++) seen += fog_face_visible(top, bot, (unsigned)c, outside);
            CHECK(seen >= 1, "a shaft seen from outside shows at least one side");
        }
    }
}

static void test_colours(void) {
    CHECK(fog_tone_rgb(0x808080u, 1.0f) == 0x808080u, "tone 1 keeps a colour");
    CHECK(fog_tone_rgb(0xff0000u, 0.5f) == 0x800000u, "tone 0.5 halves a channel, rounded");
    CHECK(fog_tone_rgb(0x102030u, 0.0f) == 0u, "tone 0 gives black");
    CHECK(fog_tone_rgb(0xffffffu, 1.2f) == 0xffffffu, "a channel past 255 is held at 255");
    CHECK(fog_mix(0x000000u, 0xffffffu, 0.0f) == 0x000000u, "mix at 0 is the first colour");
    CHECK(fog_mix(0x000000u, 0xffffffu, 1.0f) == 0xffffffu, "mix at 1 is the second colour");
    CHECK(fog_mix(0x000000u, 0xffffffu, 0.5f) == 0x808080u, "mix at one half is the middle grey");
}

static void test_curve(void) {
    sh4der_fogcurve_t c;
    float far, tbl[SH4DER_FOGCURVE_TABLE], prev = 2.0f;
    unsigned k;

    sh4der_fogcurve_init(&c, SH4DER_FOGCURVE_SMOOTH);
    far = sh4der_fogcurve_far_held(SH4DER_FOGCURVE_FAR);
    sh4der_fogcurve_table(&c, far, tbl);
    CHECK(sh4der_fogcurve_at_depth(tbl, far, 1.0f) < 0.01f, "the haze is clear 1 m out");
    CHECK(fabs_(sh4der_fogcurve_at_depth(tbl, far, 60.0f) - SH4DER_FOGCURVE_PEAK) < 0.01f, "the haze is at its top 60 m out");
    for (k = 0; k < SH4DER_FOGCURVE_TABLE; k++) {
        CHECK(tbl[k] >= 0.0f && tbl[k] <= 1.0f, "every table value is 0 .. 1");
        CHECK(tbl[k] <= prev + 1.0e-6f, "the table falls as the entry's distance falls");
        prev = tbl[k];
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    test_slabs();
    test_notches();
    test_rims_and_walls();
    test_shafts();
    test_faces();
    test_colours();
    test_curve();
    printf("pd_world_fog_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
