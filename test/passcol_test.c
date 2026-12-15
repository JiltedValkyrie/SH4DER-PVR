/* SH4DER-PVR: host test of include/sh4der_passcol.h (pass colours)

   test/passcol_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   Checks that every ID from 0 to 65,535 survives the frame's RGB565 pack with dithering off and reads back as itself,
   with room for a drift inside the chip (one level in green, three in red and blue); that the first seven IDs are the colours the header
   promises; that the view switched off changes no colour word; that the limit holds (a tag of 0 is left as it is, a
   tag over SH4DER_PASSCOL_ID_MAX is drawn white and never reads back as a real ID); the textured form (black base, ID in
   the offset colour); the layer view's count through the additive blend; and the census and its legend text.
   Built with -DSH4DER_PASSCOL_ENABLE=0 it checks that every call returns its input.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              test/passcol_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <string.h>
#include "sh4der_passcol.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t rnd_ = 0x2545f491u;
static uint32_t rnd(void) { rnd_ ^= rnd_ << 13; rnd_ ^= rnd_ >> 17; rnd_ ^= rnd_ << 5; return rnd_; }

/* A channel moved by d levels, held to 0 .. 255. */
static uint32_t nudge(uint32_t rgb, unsigned sh, int d) {
    int c = (int)((rgb >> sh) & 255u) + d;

    c = c < 0 ? 0 : c > 255 ? 255 : c;
    return (rgb & ~(255u << sh)) | ((uint32_t)c << sh);
}

#if SH4DER_PASSCOL_ENABLE
/* One additive layer over the picture's colour, as the blend ONE and ONE adds 8-bit channels and holds them at 255. */
static uint32_t add_layer(uint32_t under, uint32_t layer) {
    uint32_t out = 0u;
    unsigned sh;

    for (sh = 0; sh < 24u; sh += 8u) {
        const unsigned s = ((under >> sh) & 255u) + ((layer >> sh) & 255u);

        out |= (s > 255u ? 255u : s) << sh;
    }
    return out;
}
#endif

static void round_trip(void) {
    static uint8_t seen[65536];
    unsigned id, bad_word = 0u, bad_pack = 0u, bad_drift = 0u, dup = 0u;

    memset(seen, 0, sizeof seen);
    for (id = 0; id <= 0xffffu; id++) {
        const uint16_t w = sh4der_passcol_word(id);
        const uint32_t c = sh4der_passcol_colour(id);
        int d;

        dup += seen[w]++ != 0u;
        bad_word += sh4der_passcol_id_of(w) != id;
        bad_pack += (c >> 24) != 255u || sh4der_passcol_565(c) != w || sh4der_passcol_id_of_rgb(c) != id;
        for (d = -3; d <= 3; d++) {     /* red and blue keep a 5-bit step of 8, green a 6-bit step of 4 */
            bad_drift += sh4der_passcol_id_of_rgb(nudge(c, 16u, d)) != id;
            bad_drift += sh4der_passcol_id_of_rgb(nudge(c, 0u, d)) != id;
            if (d >= -1 && d <= 1) bad_drift += sh4der_passcol_id_of_rgb(nudge(c, 8u, d)) != id;
        }
    }
    CHECK(bad_word == 0u && bad_pack == 0u && bad_drift == 0u && dup == 0u);
    CHECK(sh4der_passcol_word(0u) == SH4DER_PASSCOL_NOTHING && sh4der_passcol_word(0xffffu) == SH4DER_PASSCOL_MARKER);
    CHECK(sh4der_passcol_id_of(SH4DER_PASSCOL_NOTHING) == 0u && sh4der_passcol_id_of(SH4DER_PASSCOL_MARKER) == 0xffffu);
    /* the cleared colour black and white text read as nothing and the marker */
    CHECK(sh4der_passcol_id_of_rgb(0x000000u) == 0u && sh4der_passcol_id_of_rgb(0xffffffu) == SH4DER_PASSCOL_MARKER);
    CHECK(sh4der_passcol_word(0x10000u) == SH4DER_PASSCOL_MARKER && sh4der_passcol_colour(0x10000u) == 0u);
    CHECK(sh4der_passcol_565(0xffffffu) == 0xffffu && sh4der_passcol_565(0x070307u) == 0x0000u && sh4der_passcol_565(0x0804f8u) == 0x083fu);
}

static void first_colours(void) {
    /* red, green, yellow, blue, magenta, cyan, grey: each channel half bright, the middle of its step below */
    static const uint32_t want[8] = { 0xff040204u, 0xff840204u, 0xff048204u, 0xff848204u,
                                      0xff040284u, 0xff840284u, 0xff048284u, 0xff848284u };
    unsigned id;

    for (id = 0; id < 8u; id++) CHECK(sh4der_passcol_colour(id) == want[id]);
    CHECK(sh4der_passcol_colour(0xffffu) == 0xfffcfefcu);
    CHECK(sh4der_passcol_colour(8u) == 0xff440204u);          /* the next bit down in red */
}

static void limit(void) {
    const uint32_t white = sh4der_passcol_colour(SH4DER_PASSCOL_MARKER);
    unsigned t, bad = 0u;

    CHECK(SH4DER_PASSCOL_ID_MAX == 65534u);
    CHECK(!sh4der_passcol_tag_ok(0u) && sh4der_passcol_tag_ok(1u) && sh4der_passcol_tag_ok(SH4DER_PASSCOL_ID_MAX));
    CHECK(!sh4der_passcol_tag_ok(SH4DER_PASSCOL_ID_MAX + 1u) && !sh4der_passcol_tag_ok(70000u));
#if SH4DER_PASSCOL_ENABLE
    CHECK(sh4der_passcol_argb(SH4DER_PASSCOL_IDS, 0u, 0x80123456u) == 0x80123456u);   /* not tagged: as it is */
    CHECK(sh4der_passcol_argb(SH4DER_PASSCOL_IDS, 65535u, 0x80123456u) == white);
    CHECK(sh4der_passcol_argb(SH4DER_PASSCOL_IDS, 70000u, 0x80123456u) == white);
    CHECK(sh4der_passcol_argb(SH4DER_PASSCOL_IDS, 1u, 0u) == 0xff840204u);
    /* a refused tag reads back as the marker, never as a real ID */
    CHECK(sh4der_passcol_id_of_rgb(sh4der_passcol_argb(SH4DER_PASSCOL_IDS, 70000u, 0u)) == SH4DER_PASSCOL_MARKER);
    for (t = 1; t <= SH4DER_PASSCOL_ID_MAX; t++) bad += sh4der_passcol_argb(SH4DER_PASSCOL_IDS, t, 0u) == white;
    CHECK(bad == 0u);
#else
    (void)white; (void)t; (void)bad;
#endif
}

static void switch_off(void) {
    sh4der_sqsend_rec_t a[64], b[64];
    unsigned i, k, view, form, bad = 0u;

    for (i = 0; i < 64u; i++) {
        a[i].flags = i == 63u ? 0xf0000000u : 0xe0000000u;
        a[i].x = (float)i; a[i].y = 2.0f * (float)i; a[i].z = 1.0f; a[i].u = 0.25f; a[i].v = 0.75f;
        a[i].argb = rnd(); a[i].oargb = rnd();
    }
    /* view off, or an unknown view: every colour word as it was, every tag */
    for (k = 0; k < 4096u; k++) {
        const uint32_t own = rnd();
        const unsigned tag = k < 2048u ? k : rnd();

        bad += sh4der_passcol_argb(SH4DER_PASSCOL_OFF, tag, own) != own;
        bad += sh4der_passcol_argb(SH4DER_PASSCOL_VIEWS, tag, own) != own;
        bad += sh4der_passcol_argb(99u, tag, own) != own;
    }
    CHECK(bad == 0u);
    for (form = 0; form <= SH4DER_PASSCOL_SHAPE; form++) {
        memcpy(b, a, sizeof a);
        sh4der_passcol_recs(SH4DER_PASSCOL_OFF, form, 7u, b, 64u);
        CHECK(memcmp(a, b, sizeof a) == 0);
        sh4der_passcol_recs(SH4DER_PASSCOL_VIEWS, form, 7u, b, 64u);
        CHECK(memcmp(a, b, sizeof a) == 0);
    }
    /* a view on but the draw left as it is: tag 0, or form 0 (a context the header refused) */
    for (view = SH4DER_PASSCOL_IDS; view <= SH4DER_PASSCOL_LAYERS; view++) {
        memcpy(b, a, sizeof a);
        sh4der_passcol_recs(view, SH4DER_PASSCOL_FLAT, 0u, b, 64u);
        sh4der_passcol_recs(view, 0u, 7u, b, 64u);
        CHECK(memcmp(a, b, sizeof a) == 0);
    }
#if !SH4DER_PASSCOL_ENABLE
    /* compiled out: every view leaves everything as it is */
    for (view = 0; view < SH4DER_PASSCOL_VIEWS; view++) {
        memcpy(b, a, sizeof a);
        sh4der_passcol_recs(view, SH4DER_PASSCOL_FLAT, 7u, b, 64u);
        sh4der_passcol_recs(view, SH4DER_PASSCOL_SHAPE, 7u, b, 64u);
        CHECK(memcmp(a, b, sizeof a) == 0);
        CHECK(sh4der_passcol_argb(view, 7u, 0x12345678u) == 0x12345678u);
    }
#endif
}

#if SH4DER_PASSCOL_ENABLE
static void forms(void) {
    sh4der_sqsend_rec_t r[4];
    unsigned i, t, bad = 0u;

    memset(r, 0, sizeof r);
    for (i = 0; i < 4u; i++) { r[i].argb = 0x80ff8040u; r[i].oargb = 0x00102030u; r[i].x = (float)i; }
    sh4der_passcol_recs(SH4DER_PASSCOL_IDS, SH4DER_PASSCOL_FLAT, 5u, r, 4u);
    for (i = 0; i < 4u; i++) CHECK(r[i].argb == sh4der_passcol_colour(5u) && r[i].oargb == 0u && r[i].x == (float)i);
    sh4der_passcol_recs(SH4DER_PASSCOL_IDS, SH4DER_PASSCOL_SHAPE, 300u, r, 4u);
    for (i = 0; i < 4u; i++) CHECK(r[i].argb == 0xff000000u && r[i].oargb == (sh4der_passcol_colour(300u) & 0xffffffu));
    /* the textured form as the chip makes it: texel x black (nothing) plus the offset colour, any texel */
    for (t = 1; t <= SH4DER_PASSCOL_ID_MAX; t += 37u) {
        uint32_t base = 0x80808080u, off = 0u, px;
        const uint32_t texel = rnd();
        unsigned sh;

        sh4der_passcol_vertex(SH4DER_PASSCOL_IDS, SH4DER_PASSCOL_SHAPE, t, &base, &off);
        px = 0u;
        for (sh = 0; sh < 24u; sh += 8u) {
            const unsigned m = (((texel >> sh) & 255u) * ((base >> sh) & 255u)) >> 8, s = m + ((off >> sh) & 255u);

            px |= (s > 255u ? 255u : s) << sh;
        }
        bad += sh4der_passcol_id_of_rgb(px) != t;
    }
    CHECK(bad == 0u);
}

static void layers(void) {
    uint32_t px = 0u;
    unsigned n;

    CHECK(SH4DER_PASSCOL_LAYERS_MAX == 31u / (SH4DER_PASSCOL_LAYER_STEP >> 3));
    CHECK(sh4der_passcol_argb(SH4DER_PASSCOL_LAYERS, 42u, 0x12345678u) == SH4DER_PASSCOL_LAYER_ARGB);
    CHECK(sh4der_passcol_argb(SH4DER_PASSCOL_LAYERS, 70000u, 0x12345678u) == SH4DER_PASSCOL_LAYER_ARGB);
    CHECK(sh4der_passcol_layers_of(sh4der_passcol_565(0u)) == 0u);
    /* the opaque list's frontmost polygon is one layer; each translucent one adds another */
    for (n = 1; n <= 40u; n++) {
        const unsigned want = n < SH4DER_PASSCOL_LAYERS_MAX ? n : SH4DER_PASSCOL_LAYERS_MAX;
        uint16_t w;

        px = n == 1u ? (SH4DER_PASSCOL_LAYER_ARGB & 0xffffffu) : add_layer(px, SH4DER_PASSCOL_LAYER_ARGB);
        w = sh4der_passcol_565(px);

        CHECK(sh4der_passcol_layers_of(w) == want);
        /* the grey stays grey, past the count too: the three channels equal, green's 6-bit field twice blue's */
        CHECK(((px >> 16) & 255u) == (px & 255u) && ((px >> 8) & 255u) == (px & 255u));
        CHECK(((w >> 11) & 31u) == (w & 31u) && ((w >> 5) & 63u) >> 1 == (w & 31u));
    }
}

static void census(void) {
    enum { W = 40, H = 30, S = 48 };
    static uint16_t pic[H * S];
    sh4der_passcol_census_t c;
    char text[SH4DER_PASSCOL_TEXT];
    unsigned x, y, k;

    /* the left 10 columns nothing, a 4-pixel white marker, the rest striped among IDs 1, 2 and 900 by rows */
    for (y = 0; y < H; y++)
        for (x = 0; x < S; x++)
            pic[y * S + x] = x >= W ? 0x1234u                  /* past the width: never counted */
                           : x < 10u ? SH4DER_PASSCOL_NOTHING
                           : y < 2u && x < 12u ? SH4DER_PASSCOL_MARKER
                           : sh4der_passcol_word(y < 10u ? 2u : y < 25u ? 900u : 1u);
    CHECK(sh4der_passcol_census(pic, W, H, S, &c) == 3u);
    CHECK(c.nothing == 300u && c.marker == 4u && c.other == 0u);
    CHECK(c.row[0].id == 900u && c.row[0].pixels == 450u && c.row[0].argb == sh4der_passcol_colour(900u));
    CHECK(c.row[1].id == 2u && c.row[1].pixels == 296u && c.row[1].word == sh4der_passcol_word(2u));
    CHECK(c.row[2].id == 1u && c.row[2].pixels == 150u);
    sh4der_passcol_row_text(&c.row[0], text);
    CHECK(strcmp(text, "ID   900     450 px") == 0);
    {
        sh4der_passcol_row_t r = { 65534u, 0u, 0u, 5000000u };

        sh4der_passcol_row_text(&r, text);
        CHECK(strcmp(text, "ID 65534  999999 px") == 0);
    }
    /* more IDs than rows: the rest is counted, ties go to the lower ID */
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) pic[y * W + x] = sh4der_passcol_word(1u + (y * W + x) % 20u);
    CHECK(sh4der_passcol_census(pic, W, H, W, &c) == SH4DER_PASSCOL_LEGEND_MAX);
    for (k = 0; k < c.n; k++) CHECK(c.row[k].id == k + 1u && c.row[k].pixels == 60u);
    CHECK(c.other == 4u * 60u && c.nothing == 0u);
    CHECK(sh4der_passcol_census(pic, W, H, W - 1u, &c) == 0u && c.n == 0u);    /* a stride under the width */
}
#endif

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    round_trip();
    first_colours();
    limit();
    switch_off();
#if SH4DER_PASSCOL_ENABLE
    forms();
    layers();
    census();
#endif
    if (fails) { fprintf(stderr, "passcol_test: %d failed\n", fails); return 1; }
    printf("passcol_test: ok\n");
    return 0;
}
