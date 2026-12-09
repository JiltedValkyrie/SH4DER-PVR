/* SH4DER-PVR demo: the PVR hacks disc's menu, host check

   demo/pvrhacks/test/ph_menu_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

   Runs demo/pvrhacks/ph_menu.h on the host: every word of the menu has its glyphs and fits its picture, every entry's
   text fits the box's three lines, the buttons move the cursor, start what they should and ask for the right menu
   sound, every song of the Sound Test has its disc path, every view of the credits draws, the QR code has its three
   finder patterns, and on every screen the
   words stay on the screen, clear of each other and over the credit line. -ppm <dir> draws each screen into a picture
   (<dir>/ph_menu_<screen>.ppm, never over a file that is there): the same items the Dreamcast sends, with the same
   pictures of the words and the credit line. Built with -DPHU_MINIFONT='"<KallistiOS>/kernel/arch/dreamcast/util/minifont.h"'
   the title is drawn in the real minifont; without it, the title's two rows are plain bars of their size. The screens
   named art_* are the menu over the title picture; built with -DPHU_TITLE_ART='"<folder>/ph_title_art.c"' (the file
   demo/pvrhacks/tools/title_art.py writes) they are drawn over it, still, with no tape wobble, its middle 640 of 688
   pixels as the tape look draws it; without it, over grey.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror demo/pvrhacks/test/ph_menu_test.c -o ph_menu_test */

#include <stdio.h>
#include <string.h>
#include "../ph_menu.h"
#ifdef PHU_MINIFONT
#include PHU_MINIFONT
#endif
#ifdef PHU_TITLE_ART
#include PHU_TITLE_ART
#endif

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint16_t names_px[PHU_NAMES_TW * PHU_NAMES_TH], desc_px[PHU_DESC_TW * PHU_DESC_TH], cred_px[PHU_CRED_TW * PHU_CRED_TH];
static uint16_t mini_px[512u * 32u];       /* the title's two rows, ARGB4444 white */
static uint16_t credit_fb[640u * 480u];
static uint8_t  rgb[480u][640u][3];

/* the title's two rows of the minifont, as the Dreamcast writes them */
static void mini_raster(void) {
    static const char *const s[2] = { PHU_TITLE, PHU_SUB };
    unsigned r, i, y, x;

    memset(mini_px, 0, sizeof mini_px);
    for (r = 0; r < 2u; r++)
        for (i = 0; s[r][i]; i++)
            for (y = 0; y < 16u; y++)
                for (x = 0; x < 8u; x++) {
#ifdef PHU_MINIFONT
                    const int c = (unsigned char)s[r][i];
                    const int on = c >= 33 && c <= 126 && ((minifont_data[(c - 33) * 16 + (int)y] >> (7u - x)) & 1u);
#else
                    const int on = s[r][i] != ' ' && y >= 3u && y < 13u && x < 7u;
#endif
                    if (on) mini_px[(r * 16u + y) * 512u + i * 8u + x] = 0xffffu;
                }
}

static void blend(int x, int y, unsigned r, unsigned g, unsigned b, unsigned a) {
    uint8_t *p;

    if (x < 0 || y < 0 || x >= 640 || y >= 480) return;
    p = rgb[y][x];
    p[0] = (uint8_t)((r * a + p[0] * (255u - a)) / 255u);
    p[1] = (uint8_t)((g * a + p[1] * (255u - a)) / 255u);
    p[2] = (uint8_t)((b * a + p[2] * (255u - a)) / 255u);
}

static int inside(float px, float py, const float *x, const float *y, unsigned a, unsigned b, unsigned c) {
    const float d0 = (x[b] - x[a]) * (py - y[a]) - (y[b] - y[a]) * (px - x[a]);
    const float d1 = (x[c] - x[b]) * (py - y[b]) - (y[c] - y[b]) * (px - x[b]);
    const float d2 = (x[a] - x[c]) * (py - y[c]) - (y[a] - y[c]) * (px - x[c]);

    return (d0 >= 0 && d1 >= 0 && d2 >= 0) || (d0 <= 0 && d1 <= 0 && d2 <= 0);
}

/* the frame under the menu: the title picture, or grey */
static void back(int art) {
    int x, y;

    for (y = 0; y < 480; y++)
        for (x = 0; x < 640; x++) {
#ifdef PHU_TITLE_ART
            const uint16_t c = art ? ph_title_art[y * 640 + (x + 24) * 640 / 688] : 0u;   /* 24 pixels past each side: sh4der_vhs.h's overscan */
#else
            const uint16_t c = art ? 0x8410u : 0u;
#endif
            rgb[y][x][0] = (uint8_t)(((c >> 11) & 31u) * 255u / 31u);
            rgb[y][x][1] = (uint8_t)(((c >> 5) & 63u) * 255u / 63u);
            rgb[y][x][2] = (uint8_t)((c & 31u) * 255u / 31u);
        }
}

/* the items as the PVR draws them: flat colour blended by its alpha, a strip of two triangles, or texels modulated by
   the vertex colour and blended by their alpha, point sampled */
static void paint(const phu_item_t *it, unsigned n) {
    unsigned i;
    int x, y;

    for (i = 0; i < n; i++) {
        const phu_item_t *q = &it[i];
        const unsigned ca = q->argb >> 24, cr = (q->argb >> 16) & 255u, cg = (q->argb >> 8) & 255u, cb = q->argb & 255u;

        if (q->kind == PHU_RECT) {
            for (y = (int)q->y[0]; y < (int)q->y[1]; y++)
                for (x = (int)q->x[0]; x < (int)q->x[1]; x++) blend(x, y, cr, cg, cb, ca);
        } else if (q->kind == PHU_SLAB) {
            for (y = 0; y < 480; y++)
                for (x = 0; x < 640; x++)
                    if (inside((float)x + 0.5f, (float)y + 0.5f, q->x, q->y, 0, 1, 2) || inside((float)x + 0.5f, (float)y + 0.5f, q->x, q->y, 1, 3, 2))
                        blend(x, y, cr, cg, cb, ca);
        } else {
            const uint16_t *src = q->src == PHU_SRC_NAMES ? names_px : q->src == PHU_SRC_DESC ? desc_px :
                                  q->src == PHU_SRC_CRED ? cred_px : mini_px;
            const unsigned tw = q->src == PHU_SRC_NAMES ? PHU_NAMES_TW : q->src == PHU_SRC_DESC ? PHU_DESC_TW :
                                q->src == PHU_SRC_CRED ? PHU_CRED_TW : 512u;
            const int w = (int)((float)q->tw * q->scale), h = (int)((float)q->th * q->scale);

            for (y = 0; y < h; y++)
                for (x = 0; x < w; x++) {
                    const uint16_t t = src[(q->ty + (unsigned)((float)y / q->scale)) * tw + (unsigned)((float)x / q->scale)];
                    const unsigned a = (t >> 12) * 17u, r = ((t >> 8) & 15u) * 17u, g = ((t >> 4) & 15u) * 17u, b = (t & 15u) * 17u;

                    if (a) blend((int)q->x[0] + x, (int)q->y[0] + y, r * cr / 255u, g * cg / 255u, b * cb / 255u, a);
                }
        }
    }
    for (y = 0; y < 480; y++)                   /* the credit line, copied into the frame as the result pages get it */
        for (x = 0; x < 640; x++) {
            const uint16_t c = credit_fb[y * 640 + x];

            if (c) blend(x, y, ((c >> 11) & 31u) * 255u / 31u, ((c >> 5) & 63u) * 255u / 63u, (c & 31u) * 255u / 31u, 255u);
        }
}

static void write_ppm(const char *dir, const char *name) {
    char path[512];
    FILE *f;

    snprintf(path, sizeof path, "%s/ph_menu_%s.ppm", dir, name);
    f = fopen(path, "wbx");
    if (!f) { fprintf(stderr, "ph_menu: %s is there already, or cannot be written: not written\n", path); return; }
    fprintf(f, "P6\n640 480\n255\n");
    fwrite(rgb, 1, sizeof rgb, f);
    fclose(f);
    printf("ph_menu: wrote %s\n", path);
}

/* the words on a screen stay on it, clear of each other, and over the credit line */
static void check_layout(const phu_item_t *it, unsigned n, const char *what) {
    unsigned i, k, bad = 0u;

    for (i = 0; i < n; i++) {
        const phu_item_t *a = &it[i];
        const float ax1 = a->x[0] + a->tw * a->scale, ay1 = a->y[0] + a->th * a->scale;

        if (a->kind != PHU_TEXT) continue;
        if (a->x[0] < 16.0f || a->y[0] < 16.0f || ax1 > 624.0f || ay1 > (float)PH_CREDIT_Y) bad++;
        for (k = i + 1u; k < n; k++) {
            const phu_item_t *b = &it[k];

            if (b->kind != PHU_TEXT || (b->src == PHU_SRC_MINI && a->src == PHU_SRC_MINI)) continue;   /* the title's two inks overlap on purpose */
            if (a->x[0] < b->x[0] + b->tw * b->scale && b->x[0] < ax1 && a->y[0] < b->y[0] + b->th * b->scale && b->y[0] < ay1) bad++;
        }
    }
    if (bad) fprintf(stderr, "ph_menu: %s: %u words off the screen or over each other\n", what, bad);
    CHECK(bad == 0u);
}

int main(int argc, char **argv) {
    const char *dir = argc > 2 && strcmp(argv[1], "-ppm") == 0 ? argv[2] : NULL;
    static phu_item_t it[PHU_ITEMS];
    phu_widths_t w;
    int ok[PHU_SCENES];
    unsigned i, n, left, scene, lines;
    phu_t m;

    memset(&w, 0, sizeof w);
    for (i = 0; i < PHU_SCENES; i++) ok[i] = 1;

    /* the words */
    CHECK(phu_names_raster(names_px, w.name) == 1);
    for (i = 0; i < PHU_CELLS; i++) CHECK(w.name[i] > 0u && w.name[i] < PHU_NAMES_TW);
    CHECK(PHU_CELLS * PHU_CELL <= PHU_NAMES_TH);
    for (i = 0; i < sizeof phu_line / sizeof phu_line[0]; i++) {
        const char *s = phu_line[i];
        size_t k;

        CHECK(strlen(s) <= PHU_LINE_MAX);
        for (k = 0; s[k]; k++) {
            const char c = (char)(s[k] >= 'a' && s[k] <= 'z' ? s[k] - 32 : s[k]);

            if (ph_font_find(c) < 0) { fprintf(stderr, "ph_menu: line %u: no glyph for '%c'\n", i, s[k]); fails++; }
        }
        left = 99u;
        lines = phu_desc_raster(desc_px, w.desc, s, &left);
        CHECK(lines >= 1u && lines <= PHU_LINE_ROWS && left == 0u);
        CHECK(w.desc[0] <= PHU_DESC_W && w.desc[1] <= PHU_DESC_W && w.desc[2] <= PHU_DESC_W);
    }
    lines = phu_desc_raster(desc_px, w.desc, "sound driver: /cd/MUSIC1.ADP {not found}", &left);
    CHECK(lines == 1u && left == 0u && w.desc[0] > 0u);   /* a sign the font has not shows as a question mark */
    w.title = (unsigned)strlen(PHU_TITLE);
    w.sub = (unsigned)strlen(PHU_SUB);
    mini_raster();
    memset(credit_fb, 0, sizeof credit_fb);
    ph_credit_blit(credit_fb, 640u);

    /* the first screen */
    memset(&m, 0, sizeof m);
    CHECK(phu_step(&m, PHU_K_DOWN, ok, 1, &scene) == PHU_NONE && m.top == PHU_TOP_GAME && m.sound == PHU_SND_TICK);
    CHECK(phu_step(&m, PHU_K_DOWN, ok, 1, &scene) == PHU_NONE && m.top == PHU_TOP_SOUND);
    CHECK(phu_step(&m, PHU_K_DOWN, ok, 1, &scene) == PHU_NONE && m.top == PHU_TOP_CREDITS);
    CHECK(phu_step(&m, PHU_K_DOWN, ok, 1, &scene) == PHU_NONE && m.top == PHU_TOP_DEMOS);   /* round to the top */
    CHECK(phu_step(&m, PHU_K_UP, ok, 1, &scene) == PHU_NONE && m.top == PHU_TOP_CREDITS);
    CHECK(phu_step(&m, PHU_K_UP, ok, 1, &scene) == PHU_NONE && m.top == PHU_TOP_SOUND);
    CHECK(phu_step(&m, PHU_K_UP, ok, 1, &scene) == PHU_NONE && m.top == PHU_TOP_GAME);
    CHECK(phu_step(&m, PHU_K_UP, ok, 1, &scene) == PHU_NONE && m.top == PHU_TOP_DEMOS);
    CHECK(phu_step(&m, PHU_K_DOWN, ok, 0, &scene) == PHU_NONE && m.top == PHU_TOP_SOUND);   /* no game: its choice is stepped over */
    CHECK(phu_step(&m, PHU_K_UP, ok, 0, &scene) == PHU_NONE && m.top == PHU_TOP_DEMOS);
    CHECK(phu_step(&m, PHU_K_B, ok, 1, &scene) == PHU_NONE && m.screen == PHU_TOP && m.sound == PHU_SND_NONE);
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_NONE && m.screen == PHU_DEMOS && m.demo == 0u && m.sound == PHU_SND_SELECT);
    /* the demos: down the left column, the tick box at its foot, then the right column */
    for (i = 1u; i < PHU_ROWS - 1u; i++) { (void)phu_step(&m, PHU_K_DOWN, ok, 1, &scene); CHECK(m.demo == i); }
    (void)phu_step(&m, PHU_K_DOWN, ok, 1, &scene);
    CHECK(m.demo == PHU_TICK);
    (void)phu_step(&m, PHU_K_DOWN, ok, 1, &scene);
    CHECK(m.demo == PHU_ROWS - 1u);
    (void)phu_step(&m, PHU_K_UP, ok, 1, &scene);
    CHECK(m.demo == PHU_TICK);
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_TOGGLE_TICK && m.sound == PHU_SND_TOGGLE);
    CHECK(phu_step(&m, PHU_K_START, ok, 1, &scene) == PHU_NONE && m.sound == PHU_SND_NONE);   /* Start does not tick */
    (void)phu_step(&m, PHU_K_RIGHT, ok, 1, &scene);
    CHECK(m.demo == PHU_SCENES);                                    /* the right column's last row */
    (void)phu_step(&m, PHU_K_DOWN, ok, 1, &scene);
    CHECK(m.demo == 0u);                                            /* round to PLAY ALL */
    CHECK(phu_step(&m, PHU_K_START, ok, 1, &scene) == PHU_PLAY_ALL && m.sound == PHU_SND_SELECT);
    (void)phu_step(&m, PHU_K_RIGHT, ok, 1, &scene);
    CHECK(m.demo == PHU_ROWS - 1u);
    (void)phu_step(&m, PHU_K_LEFT, ok, 1, &scene);
    CHECK(m.demo == 0u);
    m.demo = 5u;
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_SCENE && scene == 4u);
    ok[4] = 0;
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_NONE && m.sound == PHU_SND_NONE);   /* a scene that cannot run starts nothing */
    ok[4] = 1;
    CHECK(phu_step(&m, PHU_K_B, ok, 1, &scene) == PHU_NONE && m.screen == PHU_TOP && m.top == PHU_TOP_DEMOS && m.sound == PHU_SND_CANCEL);
    /* the game */
    (void)phu_step(&m, PHU_K_DOWN, ok, 1, &scene);
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_NONE && m.screen == PHU_GAME);
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_NONE && m.screen == PHU_GAME_INFO);
    CHECK(phu_step(&m, PHU_K_B, ok, 1, &scene) == PHU_NONE && m.screen == PHU_GAME);
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_NONE && m.screen == PHU_GAME_INFO);
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_NONE && m.screen == PHU_GAME_FEAT);
    CHECK(phu_step(&m, PHU_K_B, ok, 1, &scene) == PHU_NONE && m.screen == PHU_GAME_INFO);
    CHECK(phu_step(&m, PHU_K_START, ok, 1, &scene) == PHU_START_GAME);
    m.screen = PHU_GAME_FEAT;
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_START_GAME);
    m.screen = PHU_GAME;
    CHECK(phu_step(&m, PHU_K_B, ok, 1, &scene) == PHU_NONE && m.screen == PHU_TOP && m.top == PHU_TOP_GAME);
    /* the Sound Test */
    (void)phu_step(&m, PHU_K_DOWN, ok, 1, &scene);
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_NONE && m.screen == PHU_SOUND && m.song == 0u);
    CHECK(phu_step(&m, PHU_K_UP, ok, 1, &scene) == PHU_NONE && m.song == PHS_SONGS - 1u && m.sound == PHU_SND_TICK);   /* round to the last */
    CHECK(phu_step(&m, PHU_K_DOWN, ok, 1, &scene) == PHU_NONE && m.song == 0u);
    CHECK(phu_step(&m, PHU_K_DOWN, ok, 1, &scene) == PHU_NONE && m.song == 1u);
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_PLAY_SONG && scene == 1u && m.sound == PHU_SND_SELECT);
    CHECK(phu_step(&m, PHU_K_LEFT, ok, 1, &scene) == PHU_NONE && m.song == 1u && m.sound == PHU_SND_NONE);
    CHECK(phu_step(&m, PHU_K_B, ok, 1, &scene) == PHU_NONE && m.screen == PHU_TOP && m.top == PHU_TOP_SOUND && m.sound == PHU_SND_CANCEL);
    /* every song: a disc path, a name the font can draw, and its own disc name */
    for (i = 0; i < PHS_SONGS; i++) {
        char path[PHS_PATH_MAX];
        unsigned k;

        CHECK(phs_path(i, path) && !strncmp(path, "/cd/", 4u));
        CHECK(w.name[PHU_C_SONG0 + i] > 0u);
        for (k = 0; k < i; k++) CHECK(strcmp(phs_song[i].disc, phs_song[k].disc) != 0);
    }
    CHECK(PHS_MENU_SET <= PHS_SONGS);
    /* the credits: open at the top, scroll in steps to the end and no further, back */
    (void)phu_step(&m, PHU_K_DOWN, ok, 1, &scene);
    CHECK(m.top == PHU_TOP_CREDITS);
    m.scroll = 7u;
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_NONE && m.screen == PHU_CREDITS && m.scroll == 0u && m.sound == PHU_SND_SELECT);
    CHECK(phu_step(&m, PHU_K_UP, ok, 1, &scene) == PHU_NONE && m.scroll == 0u && m.sound == PHU_SND_NONE);   /* already at the top */
    CHECK(PH_CREDITS_N > PHU_CRED_ROWS);
    CHECK(phu_step(&m, PHU_K_DOWN, ok, 1, &scene) == PHU_NONE && m.scroll == PHU_CRED_STEP && m.sound == PHU_SND_TICK);
    for (i = 0; i < PH_CREDITS_N; i++) (void)phu_step(&m, PHU_K_DOWN, ok, 1, &scene);
    CHECK(m.scroll == PHU_CRED_LAST);
    CHECK(phu_step(&m, PHU_K_DOWN, ok, 1, &scene) == PHU_NONE && m.scroll == PHU_CRED_LAST && m.sound == PHU_SND_NONE);
    CHECK(phu_step(&m, PHU_K_A, ok, 1, &scene) == PHU_NONE && m.screen == PHU_CREDITS);   /* A starts nothing here */
    CHECK(phu_step(&m, PHU_K_UP, ok, 1, &scene) == PHU_NONE && m.scroll == PHU_CRED_LAST - PHU_CRED_STEP);
    CHECK(phu_step(&m, PHU_K_B, ok, 1, &scene) == PHU_NONE && m.screen == PHU_TOP && m.top == PHU_TOP_CREDITS && m.sound == PHU_SND_CANCEL);
    for (i = 0; i <= PHU_CRED_LAST; i++) {   /* every view of the credits draws, each line inside its picture */
        unsigned l;

        CHECK(phu_cred_raster(cred_px, w.cred, i) == 1);
        for (l = 0; l < PHU_CRED_ROWS; l++) CHECK(w.cred[l] < PHU_CRED_TW);
    }
    {   /* the QR code: a finder pattern in three corners, and none in the fourth */
        static const uint8_t finder[7] = { 0x7f, 0x41, 0x5d, 0x5d, 0x5d, 0x41, 0x7f };
        unsigned r, hit[4] = { 1, 1, 1, 1 };

        for (r = 0; r < 7u; r++) {
            const uint64_t lo = ph_qr_rows[r] & 0x7fu, hi = (ph_qr_rows[r] >> (PH_QR_SIZE - 7u)) & 0x7fu;
            const uint64_t blo = ph_qr_rows[PH_QR_SIZE - 7u + r] & 0x7fu, bhi = (ph_qr_rows[PH_QR_SIZE - 7u + r] >> (PH_QR_SIZE - 7u)) & 0x7fu;
            unsigned b, rev = 0u;

            for (b = 0; b < 7u; b++) rev |= ((finder[r] >> b) & 1u) << (6u - b);
            hit[0] &= lo == rev; hit[1] &= hi == rev; hit[2] &= blo == rev; hit[3] &= bhi == rev;
        }
        CHECK(PH_QR_SIZE == 29u && hit[0] && hit[1] && hit[2] && !hit[3]);
        CHECK(!strcmp(PH_QR_TEXT, "https://github.com/JiltedValkyrie/SH4DER-PVR"));
    }

    {   /* every screen, drawn */
        static const struct { const char *name; unsigned screen, top, demo; int ticked, game, note, art; } shot[] = {   /* demo: the Sound Test's cursor, or the credits' scroll, on their screens */
            { "top_demos", PHU_TOP, PHU_TOP_DEMOS, 0u, 0, 1, 0, 0 },
            { "top_game", PHU_TOP, PHU_TOP_GAME, 0u, 0, 1, 0, 0 },
            { "top_no_game", PHU_TOP, PHU_TOP_DEMOS, 0u, 0, 0, 0, 0 },
            { "top_note", PHU_TOP, PHU_TOP_DEMOS, 0u, 0, 1, 1, 0 },
            { "demos_play_all", PHU_DEMOS, 0u, 0u, 0, 1, 0, 0 },
            { "demos_lava", PHU_DEMOS, 0u, 5u, 0, 1, 0, 0 },
            { "demos_bio", PHU_DEMOS, 0u, 13u, 0, 1, 0, 0 },
            { "demos_tick_off", PHU_DEMOS, 0u, PHU_TICK, 0, 1, 0, 0 },
            { "demos_tick_on", PHU_DEMOS, 0u, PHU_TICK, 1, 1, 0, 0 },
            { "game", PHU_GAME, PHU_TOP_GAME, 0u, 0, 5, 0, 0 },
            { "art_top_demos", PHU_TOP, PHU_TOP_DEMOS, 0u, 0, 1, 0, 1 },
            { "art_top_game", PHU_TOP, PHU_TOP_GAME, 0u, 0, 1, 0, 1 },
            { "art_top_note", PHU_TOP, PHU_TOP_DEMOS, 0u, 0, 1, 1, 1 },
            { "art_demos_lava", PHU_DEMOS, 0u, 5u, 0, 1, 0, 1 },
            { "art_demos_tick_on", PHU_DEMOS, 0u, PHU_TICK, 1, 1, 0, 1 },
            { "art_game", PHU_GAME, PHU_TOP_GAME, 0u, 0, 5, 0, 1 },
            { "top_sound", PHU_TOP, PHU_TOP_SOUND, 0u, 0, 1, 0, 0 },
            { "sound", PHU_SOUND, PHU_TOP_SOUND, 4u, 0, 1, 0, 0 },
            { "art_top_sound", PHU_TOP, PHU_TOP_SOUND, 0u, 0, 1, 0, 1 },
            { "art_top_no_game", PHU_TOP, PHU_TOP_DEMOS, 0u, 0, 0, 0, 1 },
            { "art_sound", PHU_SOUND, PHU_TOP_SOUND, 11u, 0, 1, 0, 1 },
            { "top_credits", PHU_TOP, PHU_TOP_CREDITS, 0u, 0, 1, 0, 0 },
            { "credits", PHU_CREDITS, PHU_TOP_CREDITS, 0u, 0, 1, 0, 0 },
            { "art_top_credits", PHU_TOP, PHU_TOP_CREDITS, 0u, 0, 1, 0, 1 },
            { "art_credits", PHU_CREDITS, PHU_TOP_CREDITS, 0u, 0, 1, 0, 1 },
            { "art_credits_mid", PHU_CREDITS, PHU_TOP_CREDITS, 100u, 0, 1, 0, 1 },
            { "art_credits_end", PHU_CREDITS, PHU_TOP_CREDITS, PHU_CRED_LAST, 0, 1, 0, 1 },
        };
        unsigned s;

        for (s = 0; s < sizeof shot / sizeof shot[0]; s++) {
            const char *text;

            m.screen = shot[s].screen;
            m.top = shot[s].top;
            m.demo = shot[s].screen == PHU_SOUND || shot[s].screen == PHU_CREDITS ? 0u : shot[s].demo;
            m.song = shot[s].screen == PHU_SOUND ? shot[s].demo : 0u;
            m.scroll = shot[s].screen == PHU_CREDITS ? shot[s].demo : 0u;
            CHECK(phu_cred_raster(cred_px, w.cred, m.scroll) == 1);
            w.playing = shot[s].screen == PHU_SOUND ? 2 : -1;
            w.heard = 0.4f;
            w.note = shot[s].note;
            w.art = shot[s].art;
            text = w.note ? "Music is off: /cd/MUSIC1.ADP is not on the disc" : phu_box_text(&m);
            (void)phu_desc_raster(desc_px, w.desc, text, NULL);
            n = phu_layout(&m, &w, ok, shot[s].game, shot[s].ticked, 0.0f, it, sizeof it / sizeof it[0]);
            CHECK(n > 0u && n < sizeof it / sizeof it[0]);
            check_layout(it, n, shot[s].name);
            if (dir) {
                back(shot[s].art);
                paint(it, n);
                write_ppm(dir, shot[s].name);
            }
        }
    }

    printf("ph_menu: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
