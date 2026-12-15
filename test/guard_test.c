/* SH4DER-PVR

   test/guard_test.c
   Copyright (c) 2026 Jilted Valkyrie

   Host check of the real hardware guards: a triangle with no screen area is
   dropped (three points on a line, two the same, all three the same, three
   points on one ray from the eye), a tiny but real one and a normal one are
   kept, a point at or behind the near plane is not judged, a non-finite point
   is dropped, the threshold is the caller's; the same in screen pixels; a
   strip between two rows that meet on the screen is cut into runs round its
   slivers, every kept triangle sent once; a polygon header of zeros is
   refused and a compiled one (command word 0x80000000 and 0xA0000000 types)
   is accepted.
*/

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../include/sh4der_guard.h"

#define NEAR 0.0625f

static int fail(const char *msg) {
    fprintf(stderr, "FAIL %s\n", msg);
    return 1;
}

static int ok3(const float a[3], const float b[3], const float c[3]) {
    return sh4der_tri_area_ok(a, b, c, NEAR, SH4DER_GUARD_MIN_AREA2);
}

/* A normal triangle: 1 unit apart at depth 10, a fifth of a screen across. */
static int normal_kept(void) {
    const float a[3] = { 0.0f, 0.0f, 10.0f }, b[3] = { 1.0f, 0.0f, 10.0f }, c[3] = { 0.0f, 1.0f, 10.0f };

    if (!ok3(a, b, c)) return fail("normal triangle dropped");
    if (!ok3(a, c, b)) return fail("normal triangle dropped with the other winding");
    return 0;
}

/* No area: a line, a repeated point, one point three times, a triangle seen edge on along its own plane through the eye. */
static int degenerate_dropped(void) {
    const float a[3] = { 0.0f, 0.0f, 10.0f }, b[3] = { 1.0f, 0.5f, 10.0f }, line[3] = { 2.0f, 1.0f, 10.0f };
    const float far_a[3] = { 1.0f, 2.0f, 4.0f }, far_b[3] = { 2.0f, 4.0f, 8.0f }, far_c[3] = { 3.0f, 6.0f, 12.0f };   /* one ray from the eye: all three project to the same point */

    if (ok3(a, b, line)) return fail("three points on a line kept");
    if (ok3(a, a, b)) return fail("two equal points kept");
    if (ok3(a, a, a)) return fail("one point three times kept");
    if (ok3(far_a, far_b, far_c)) return fail("three points on one ray from the eye kept");
    return 0;
}

/* A thin sliver with real area is kept; one far below the threshold is dropped; the threshold is the caller's. */
static int thin_and_threshold(void) {
    const float a[3] = { 0.0f, 0.0f, 10.0f }, b[3] = { 10.0f, 0.0f, 10.0f }, thin[3] = { 5.0f, 0.001f, 10.0f };   /* twice the area in screen units: 1 * 0.0001 = 1e-4 */
    const float tiny[3] = { 5.0f, 1.0e-6f, 10.0f };                                                               /* 1 * 1e-7 = 1e-7: right at the default, below 2e-7 */

    if (!ok3(a, b, thin)) return fail("thin sliver with area dropped");
    if (sh4der_tri_area_ok(a, b, tiny, NEAR, 2.0e-7f)) return fail("a sliver under the caller's threshold kept");
    if (!sh4der_tri_area_ok(a, b, tiny, NEAR, 1.0e-9f)) return fail("a sliver over the caller's threshold dropped");
    if (!sh4der_tri_area_ok(a, b, a, NEAR, 0.0f)) return fail("min_area2 0 dropped a triangle: nothing is under 0, so it turns the area test off");
    return 0;
}

/* A point at or behind the near plane is not judged: the clipper cuts it. */
static int near_plane_not_judged(void) {
    const float a[3] = { 0.0f, 0.0f, 10.0f }, same[3] = { 0.0f, 0.0f, 10.0f }, at[3] = { 0.0f, 0.0f, NEAR }, behind[3] = { 0.0f, 0.0f, -1.0f };

    if (ok3(a, same, same) != 0) return fail("a degenerate triangle in front was kept");
    if (!ok3(a, same, behind)) return fail("a triangle with a point behind the eye was judged");
    /* exactly at the near plane is in front (z >= near): judged, and degenerate here */
    if (ok3(at, at, at)) return fail("three points at the near plane kept");
    if (!sh4der_tri_area_ok(a, same, same, 0.0f, SH4DER_GUARD_MIN_AREA2)) return fail("a near plane of 0 was judged");
    if (!sh4der_tri_area_ok(a, same, same, -1.0f, SH4DER_GUARD_MIN_AREA2)) return fail("a negative near plane was judged");
    return 0;
}

/* A point that is not a number or not finite never reaches the list. */
static int not_finite_dropped(void) {
    const float a[3] = { 0.0f, 0.0f, 10.0f }, b[3] = { 1.0f, 0.0f, 10.0f }, c[3] = { 0.0f, 1.0f, 10.0f };
    float bad[3] = { 0.0f, 1.0f, 10.0f };

    bad[0] = NAN;
    if (ok3(a, b, bad)) return fail("a NaN x kept");
    bad[0] = 0.0f;
    bad[1] = INFINITY;
    if (ok3(a, b, bad)) return fail("an infinite y kept");
    bad[1] = 1.0f;
    bad[2] = NAN;
    if (ok3(a, b, bad)) return fail("a NaN depth kept");
    if (!ok3(a, b, c)) return fail("the control triangle dropped");
    return 0;
}

/* The screen-pixel test: a normal triangle is kept, a sliver 20 pixels long and 0.01 pixel high is dropped, a non-finite point is dropped,
   the threshold is the caller's. */
static int pixel_area(void) {
    if (!sh4der_tri_area_px_ok(0.0f, 0.0f, 10.0f, 0.0f, 0.0f, 10.0f, SH4DER_GUARD_MIN_AREA2_PX)) return fail("a 50 square pixel triangle dropped");
    if (!sh4der_tri_area_px_ok(0.0f, 0.0f, 0.0f, 10.0f, 10.0f, 0.0f, SH4DER_GUARD_MIN_AREA2_PX)) return fail("the other winding dropped");
    if (sh4der_tri_area_px_ok(100.0f, 240.0f, 120.0f, 240.01f, 110.0f, 240.0f, SH4DER_GUARD_MIN_AREA2_PX)) return fail("a sliver 0.01 pixel high kept");
    if (!sh4der_tri_area_px_ok(100.0f, 240.0f, 120.0f, 240.01f, 110.0f, 240.0f, 0.01f)) return fail("the caller's smaller threshold ignored");
    if (sh4der_tri_area_px_ok(0.0f, 0.0f, NAN, 0.0f, 0.0f, 10.0f, SH4DER_GUARD_MIN_AREA2_PX)) return fail("a NaN pixel kept");
    if (sh4der_tri_area_px_ok(0.0f, 0.0f, 10.0f, INFINITY, 0.0f, 10.0f, SH4DER_GUARD_MIN_AREA2_PX)) return fail("an infinite pixel kept");
    return 0;
}

/* Two rows of 32-byte vertices (x, y the 2nd and 3rd words): row 1 meets row 0 on the screen at columns 2 and 3, so triangles 3 to 6
   (the ones whose three points lie on that line, or two of them on one point) are slivers. The keep marks equal the triangle test on the strip's own
   points, and the runs send every kept triangle once and no dropped one. */
typedef struct { uint32_t flags; float x, y, z, u, v; uint32_t argb, oargb; } vtx32_t;
static int strip_rows(void) {
    enum { COLS = 6, NTRI = 2 * (COLS - 1) };
    vtx32_t r0[COLS], r1[COLS];
    const vtx32_t *pt[2 * COLS];
    uint8_t keep[NTRI], sent[NTRI];
    unsigned c, t, first, n, kept, runs = 0;

    for (c = 0; c < COLS; c++) {
        memset(&r0[c], 0, sizeof(r0[c]));
        memset(&r1[c], 0, sizeof(r1[c]));
        r0[c].x = r1[c].x = 40.0f * (float)c;
        r0[c].y = 300.0f;
        r1[c].y = (c == 2u || c == 3u) ? 300.0f : 280.0f;
        pt[2 * c] = &r0[c];
        pt[2 * c + 1] = &r1[c];
    }
    kept = sh4der_strip_rows_keep(&r0[0].x, &r1[0].x, sizeof(vtx32_t) / sizeof(float), COLS, SH4DER_GUARD_MIN_AREA2_PX, keep);
    for (t = 0, n = 0; t < NTRI; t++) {
        const int want = sh4der_tri_area_px_ok(pt[t]->x, pt[t]->y, pt[t + 1]->x, pt[t + 1]->y, pt[t + 2]->x, pt[t + 2]->y, SH4DER_GUARD_MIN_AREA2_PX);

        if (keep[t] != want) return fail("a keep mark differs from the triangle test on the strip's points");
        n += (unsigned)want;
    }
    if (kept != n || kept != NTRI - 4u || keep[3] || keep[4] || keep[5] || keep[6] || !keep[2] || !keep[7]) return fail("the slivers where the rows meet were not the ones dropped");
    if (sh4der_strip_rows_keep(&r0[0].x, &r1[0].x, 8, 1, SH4DER_GUARD_MIN_AREA2_PX, keep) != 0) return fail("one column made triangles");
    kept = sh4der_strip_rows_keep(&r0[0].x, &r1[0].x, sizeof(vtx32_t) / sizeof(float), COLS, SH4DER_GUARD_MIN_AREA2_PX, keep);
    memset(sent, 0, sizeof(sent));
    for (t = 0; (n = sh4der_strip_run(keep, NTRI, &t, &first)) != 0; runs++) {
        unsigned k;

        for (k = first; k < first + n; k++) {
            if (!keep[k] || sent[k]) return fail("a run sent a dropped triangle or one twice");
            sent[k] = 1;
        }
    }
    for (t = 0; t < NTRI; t++) if (sent[t] != keep[t]) return fail("a kept triangle was not sent");
    if (runs != 2u) return fail("the strip was not cut in two round its slivers");
    {
        static const uint8_t pattern[9] = { 1, 1, 0, 0, 1, 0, 1, 1, 1 }, none[3] = { 0, 0, 0 };

        t = 0;
        if (sh4der_strip_run(pattern, 9, &t, &first) != 2u || first != 0u || t != 2u) return fail("first run");
        if (sh4der_strip_run(pattern, 9, &t, &first) != 1u || first != 4u || t != 5u) return fail("second run");
        if (sh4der_strip_run(pattern, 9, &t, &first) != 3u || first != 6u || t != 9u) return fail("last run");
        if (sh4der_strip_run(pattern, 9, &t, &first) != 0u) return fail("a run after the end");
        t = 0;
        if (sh4der_strip_run(none, 3, &t, &first) != 0u) return fail("a run from a strip with nothing kept");
        t = 0;
        if (sh4der_strip_run(none, 0, &t, &first) != 0u) return fail("a run from no triangles");
    }
    return 0;
}

/* The header test: zeros are refused, a polygon header and a sprite header are accepted, an end of list and a vertex command are not headers. */
static int header_words(void) {
    uint32_t h[8];

    memset(h, 0, sizeof(h));
    if (sh4der_poly_hdr_ok(h)) return fail("a zeroed header accepted");
    h[0] = 0x80000000u;   /* polygon / modifier volume header, parameter type 4 */
    if (!sh4der_poly_hdr_ok(h)) return fail("a polygon header refused");
    h[0] = 0x80840012u;   /* with flag bits set, as a compiled header has */
    if (!sh4der_poly_hdr_ok(h)) return fail("a compiled polygon header with flags refused");
    h[0] = 0xa0000000u;   /* sprite header, type 5 */
    if (!sh4der_poly_hdr_ok(h)) return fail("a sprite header refused");
    h[0] = 0xe0000000u;   /* a vertex, type 7, is not a header */
    if (sh4der_poly_hdr_ok(h)) return fail("a vertex command accepted as a header");
    h[0] = 0x00ffffffu;   /* end of list with junk in the low bits */
    if (sh4der_poly_hdr_ok(h)) return fail("an end of list command with junk accepted as a header");
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    int bad = 0;

    bad |= normal_kept();
    bad |= degenerate_dropped();
    bad |= thin_and_threshold();
    bad |= near_plane_not_judged();
    bad |= not_finite_dropped();
    bad |= pixel_area();
    bad |= strip_rows();
    bad |= header_words();
    if (bad) return 1;
    printf("guard_test: ok\n");
    return 0;
}
