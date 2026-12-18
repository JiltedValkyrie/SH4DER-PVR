/* SH4DER-PVR: host test of the band layout (sh4der_band.h, the inline part)

   test/band_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.

   Checks, with worked answers: the tile rows and lines of each band, each list's code in
   TA_ALLOC_CTRL, where each part of a set lies (vertex buffer on 1 MB, every part on 128
   bytes, no part over the next), the TA's register values, the tile table's words against the
   layout KallistiOS writes for a whole screen (pvr_buffers.c: control word y << 8 | x << 2, a
   list's block for tile n at its first block plus n blocks, 0x80000000 for a list that is off,
   bit 31 on the last tile), and where each band's pixels go. */

#include <stdio.h>
#include "sh4der_band.h"

static int fails;

#define CHECK(c)                                                                                \
    do {                                                                                        \
        if (!(c)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                 \
            fails++;                                                                            \
        }                                                                                       \
    } while (0)

static sh4der_band_params_t three_bands(void) {
    sh4der_band_params_t p = {
        .screen_w = 640u,
        .screen_h = 480u,
        .bytes_per_px = 2u,
        .bands = 3u,
        .sets = 2u,
        .vertex_bytes = 2u * 1024u * 1024u,
        .opb_words = { 32u, 0u, 16u, 0u, 16u },
        .opb_overflow = 8u,
        .bg_argb = 0xff405066u,
        .vblanks_per_frame = 1u
    };

    return p;
}

static void test_rows(void) {
    sh4der_band_params_t p = three_bands();

    CHECK(sh4der_band_tiles_x(&p) == 20u);
    CHECK(sh4der_band_rows(&p) == 5u);
    CHECK(sh4der_band_top_line(&p, 2u) == 320u);
    CHECK(sh4der_band_lines(&p, 0u) == 160u);
    CHECK(sh4der_band_lines(&p, 2u) == 160u);
    p.bands = 4u;
    CHECK(sh4der_band_rows(&p) == 4u);
    CHECK(sh4der_band_lines(&p, 3u) == 96u);    /* 15 rows: 4 + 4 + 4 + 3 */
    p.bands = 8u;
    CHECK(sh4der_band_rows(&p) == 2u);
    CHECK(sh4der_band_lines(&p, 7u) == 32u);
    p.bands = 1u;
    CHECK(sh4der_band_rows(&p) == 15u);
    CHECK(sh4der_band_lines(&p, 0u) == 480u);
}

static void test_alloc(void) {
    sh4der_band_params_t p = three_bands();

    /* opaque 32 words (3), translucent 16 (2 << 8), punch-through 16 (2 << 16) */
    CHECK(sh4der_band_alloc_ctrl(&p) == 0x00020203u);
    CHECK(sh4der_band_lists_on(&p) == 0x15u);
    CHECK(sh4der_band_params_ok(&p));
    p.opb_words[1] = 12u;
    CHECK(sh4der_band_alloc_ctrl(&p) == 0xffffffffu);
    CHECK(!sh4der_band_params_ok(&p));
    p = three_bands();
    p.bands = 9u;
    CHECK(!sh4der_band_params_ok(&p));
    p = three_bands();
    p.vertex_bytes = 1000u;
    CHECK(!sh4der_band_params_ok(&p));
}

static void test_layout(void) {
    const sh4der_band_params_t p = three_bands();
    const uint32_t first = 0x100000u;
    const uint32_t opb_one = 4u * (32u + 16u + 16u) * 100u;   /* 25,600 */
    sh4der_band_set_t a;
    sh4der_band_set_t b;
    uint32_t base_b;

    CHECK(sh4der_band_opb_bytes(&p) == opb_one);
    CHECK(sh4der_band_table_bytes(&p) == 0x48u + 4u * 6u * 101u);
    sh4der_band_set_layout(&p, sh4der_band_set_base(&p, first, 0u), &a);
    base_b = sh4der_band_set_base(&p, first, 1u);
    CHECK(base_b == first + 0x400000u);
    sh4der_band_set_layout(&p, base_b, &b);
    CHECK(a.vertex == 0x100000u);
    CHECK(a.vertex % SH4DER_BAND_PARAM_ALIGN == 0u);
    CHECK(a.bg == 0x300000u - 64u);
    CHECK(a.vertex_end == a.bg - 64u);
    CHECK(a.opb == 0x300000u);
    CHECK(a.opb_bytes == opb_one);
    CHECK(a.opb_end == 0x300000u + 9u * opb_one);
    CHECK(a.list_opb[0] == 0x300000u);
    CHECK(a.list_opb[1] == SH4DER_BAND_EMPTY);
    CHECK(a.list_opb[2] == 0x300000u + 12800u);
    CHECK(a.list_opb[3] == SH4DER_BAND_EMPTY);
    CHECK(a.list_opb[4] == 0x300000u + 19200u);
    CHECK((a.tile_table - SH4DER_BAND_TM_HEADER) % SH4DER_BAND_ALIGN == 0u);
    CHECK(a.tile_table - SH4DER_BAND_TM_HEADER >= a.opb_end);
    CHECK(a.end >= a.tile_table + 4u * 6u * 101u);
    CHECK(a.end - a.vertex == sh4der_band_set_bytes(&p));
    CHECK(b.vertex == a.vertex + 0x400000u);
    CHECK(b.end - b.vertex == a.end - a.vertex);
    CHECK(a.ta[SH4DER_BAND_TA_OPB_START] == a.opb);
    CHECK(a.ta[SH4DER_BAND_TA_OPB_INIT] == a.opb + opb_one);
    CHECK(a.ta[SH4DER_BAND_TA_VTX_START] == a.vertex);
    CHECK(a.ta[SH4DER_BAND_TA_VTX_END] == a.vertex_end);
    CHECK(a.ta[SH4DER_BAND_TA_TILES] == 0x00040013u);
    CHECK(a.ta[SH4DER_BAND_TA_ALLOC] == 0x00020203u);
    CHECK(a.ta[SH4DER_BAND_TA_OPB_END] == a.opb_end);
    CHECK(a.ta[SH4DER_BAND_TA_OPB_END_FAR] > a.opb_end);
    CHECK(a.bg_cfg == (0x01000000u | ((0x200000u - 64u) << 1)));
    /* both sets of the pair in a 64-bit span starting at 2 first */
    CHECK(sh4der_band_span64(&p) == 2u * sh4der_band_set_bytes(&p));
}

static void test_three_sets(void) {
    sh4der_band_params_t p = three_bands();
    uint32_t step;

    p.sets = 3u;
    p.vertex_bytes = 512u * 1024u;
    step = sh4der_band_align(sh4der_band_set_bytes(&p), SH4DER_BAND_PARAM_ALIGN);
    CHECK(step == 0x100000u);
    CHECK(sh4der_band_set_base(&p, 0x100000u, 2u) == 0x200000u);
    CHECK(sh4der_band_span64(&p) == 2u * (step + sh4der_band_set_bytes(&p)));
    CHECK(sh4der_band_set_of(&p, 4u) == 1u);
}

/* The whole screen as one band gives KallistiOS's own tile table, row after row. */
static void test_table_matches_whole_screen(void) {
    sh4der_band_params_t p = three_bands();
    sh4der_band_set_t s;
    uint32_t x;
    uint32_t y;

    p.bands = 1u;
    sh4der_band_set_layout(&p, 0x100000u, &s);
    CHECK(sh4der_band_table_word(&p, &s, 0u, 0u) == 0x10000000u);
    CHECK(sh4der_band_table_word(&p, &s, 0u, 3u) == 0x80000000u);
    for (y = 0u; y < 15u; y++)
        for (x = 0u; x < 20u; x++) {
            const uint32_t tn = 20u * y + x;
            const uint32_t k = tn + 1u;
            const uint32_t last = tn == 299u ? 0x80000000u : 0u;

            CHECK(sh4der_band_table_word(&p, &s, k, 0u) == (last | (y << 8) | (x << 2)));
            CHECK(sh4der_band_table_word(&p, &s, k, 1u) == s.list_opb[0] + 128u * tn);
            CHECK(sh4der_band_table_word(&p, &s, k, 2u) == 0x80000000u);
            CHECK(sh4der_band_table_word(&p, &s, k, 3u) == s.list_opb[2] + 64u * tn);
            CHECK(sh4der_band_table_word(&p, &s, k, 4u) == 0x80000000u);
            CHECK(sh4der_band_table_word(&p, &s, k, 5u) == s.list_opb[4] + 64u * tn);
        }
}

static void test_render_addr(void) {
    const sh4der_band_params_t p = three_bands();

    CHECK(sh4der_band_render_addr(&p, 0x0e0000u, 0u) == 0x0e0000u);
    CHECK(sh4der_band_render_addr(&p, 0x0e0000u, 1u) == 0x0e0000u + 160u * 1280u);
    CHECK(sh4der_band_render_addr(&p, 0x4e0000u, 2u) == 0x4e0000u + 320u * 1280u);
    CHECK(sh4der_band_bank0_offset(0x1c0000u) == 0x0e0000u);
}

int main(void) {
    test_rows();
    test_alloc();
    test_layout();
    test_three_sets();
    test_table_matches_whole_screen();
    test_render_addr();
    if (fails) {
        printf("band_test: %d failed\n", fails);
        return 1;
    }
    printf("band_test: all passed\n");
    return 0;
}
