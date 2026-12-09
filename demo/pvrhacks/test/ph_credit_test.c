/* SH4DER-PVR demo: the credit line, host check

   demo/pvrhacks/test/ph_credit_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

   Runs demo/pvrhacks/ph_credit.h on the host: every letter of the line has a glyph and the line fits its texture; the
   outline closes round the ink; the frame buffer copy lands centred, inside the screen's safe area and under the key
   bar, and touches nothing else. -ppm <dir> writes the frame buffer copy (<dir>/ph_credit.ppm).

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror demo/pvrhacks/test/ph_credit_test.c -o ph_credit_test */

#include <stdio.h>
#include <string.h>
#include "../ph_credit.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint16_t px[PH_CREDIT_TW * PH_CREDIT_TH], fb[640u * 480u];

int main(int argc, char **argv) {
    const unsigned w = ph_credit_raster(px);
    unsigned i, x, y, ink = 0u, bare = 0u, x0 = 640u, x1 = 0u, y0 = 480u, y1 = 0u;

    CHECK(w > 0u && w < PH_CREDIT_TW);
    for (i = 0; i < PH_CREDIT_TW * PH_CREDIT_TH; i++) {
        const unsigned r = i / PH_CREDIT_TW, k = i % PH_CREDIT_TW;

        if (px[i] != PH_CREDIT_INK) continue;
        ink++;
        /* every ink pixel's eight neighbours are ink or outline */
        for (y = r - 1u; y <= r + 1u; y++)
            for (x = k - 1u; x <= k + 1u; x++) bare += px[y * PH_CREDIT_TW + x] == 0u;
    }
    CHECK(ink > 100u && bare == 0u);
    for (i = 0; i < PH_CREDIT_TW; i++) CHECK(px[(PH_CREDIT_TH - 1u) * PH_CREDIT_TW + i] == 0u);   /* the last row stays empty */

    memset(fb, 0, sizeof fb);
    ph_credit_blit(fb, 640u);
    for (y = 0; y < 480u; y++)
        for (x = 0; x < 640u; x++)
            if (fb[y * 640u + x]) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    printf("ph_credit: \"%s\", %u texels wide, %u ink; on screen x %u .. %u, y %u .. %u\n", PH_CREDIT_TEXT, w, ink, x0, x1, y0, y1);
    CHECK(y0 >= 440u && y1 < 462u);                 /* under the key bar, inside the safe area */
    CHECK(x0 >= 32u && x1 < 608u);
    CHECK(x0 + x1 >= 638u && x0 + x1 <= 642u);      /* centred */

    {   /* the scenes' names, as the disc draws them at the top left: every letter has a glyph, each name fits its cell */
        static const char *const names[13] = { "BONE FENCE", "PAPER SQUADRON", "TOY BLOCKS", "ICE FLOES", "LAVA POOL", "LIGHT RINGS",
                                               "FILM NEGATIVES", "FOG SHAFT", "NEON STREET", "DUSK CONVOY", "SHADOW PUPPETS",
                                               "NEON GRID", "BIO INVADER" };
        static uint16_t tp[PH_TITLE_TW * PH_TITLE_TH];
        unsigned tw[13], n;

        CHECK(ph_title_raster(tp, names, 13u, tw) == 1u);
        for (n = 0; n < 13u; n++) {
            CHECK(tw[n] > 0u && tw[n] < PH_TITLE_TW);
            for (i = 0; i < PH_TITLE_TW; i++) CHECK(tp[(n * PH_TITLE_CELL + PH_TITLE_CELL - 1u) * PH_TITLE_TW + i] == 0u);
        }
        CHECK(ph_title_raster(tp, names, PH_TITLE_MAX + 1u, tw) == 0u);   /* more names than cells: refused */
        CHECK(ph_credit_text(px, PH_CREDIT_TW, PH_CREDIT_TH, "LAVA @") == 0u);   /* a letter with no glyph is refused */
    }

    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        char path[512];
        FILE *f;

        snprintf(path, sizeof path, "%s/ph_credit.ppm", argv[2]);
        f = fopen(path, "rb");
        if (f) { fclose(f); fprintf(stderr, "ph_credit: %s is there already, not overwritten\n", path); }
        else if ((f = fopen(path, "wb")) != NULL) {
            fprintf(f, "P6\n640 480\n255\n");
            for (i = 0; i < 640u * 480u; i++) {
                const uint16_t c = fb[i] ? fb[i] : 0x52aau;     /* grey behind, to see the outline */
                const unsigned char rgb[3] = { (unsigned char)((c >> 11) << 3), (unsigned char)(((c >> 5) & 63u) << 2), (unsigned char)((c & 31u) << 3) };

                fwrite(rgb, 1, 3, f);
            }
            fclose(f);
            printf("ph_credit: wrote %s\n", path);
        }
    }
    if (fails) { fprintf(stderr, "ph_credit_test: %d failed\n", fails); return 1; }
    printf("ph_credit_test: ok\n");
    return 0;
}
