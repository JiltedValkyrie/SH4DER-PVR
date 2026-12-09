/* The Paper Dancers: every word on screen

   demo/thepaperdancers/pd_hud.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   What this module does (pd.h, "pd_hud.c"): the words and the flat shapes round them, drawn last in the translucent
   list, in the level's colours. It reads pd_game and pd_view (pd_play.h) and writes nothing they hold.

   THE LETTERS. At load, every character of KallistiOS's BIOS font (12 x 24 pixels) is drawn once into one 256 x 256
   ARGB4444 texture, one 16 x 32 cell per character, white ink with a one-pixel dark outline round it (128 KB of video
   memory). A string is one point-sampled quad per letter, coloured by its vertices: the ink takes the colour, the
   outline stays dark, and the vertex alpha fades the whole letter. Letters are drawn at whole multiples of their size
   (1 to 5), so they stay sharp. Big words get a second copy a few pixels down and right in a loud colour, like a
   misprinted second ink. The same texture holds the small bold letters of the disc's menus (ph_credit.h's font, 5
   texels tall with a one-texel outline) in the cells the BIOS font leaves empty; the plane choice and the pause menu
   are written in them (text_s).

   WHAT IS ON SCREEN
     title card     with the title picture (pd_view.art, pd_main.c): PRESS START pulsing slowly, the save's line and
                    once after boot the reason when there is no music, in the picture's dark band. Without it: a dark
                    card over the whole screen, slightly clear, so the live planes over the ice glimmer through it, in a
                    thin cream frame, "The Paper Dancers" with a short rule in the four planes' paints under it, and the
                    same lines. It comes up from black and goes down to black with the scene (pd_view.card, pd_view.fade).
     plane choice   CHOOSE YOUR PLANE over the live formation: one card per plane in its paint, left to right as
                    they fly, each pad's cursor (P1 .. P4) on a card and READY once it has taken it, a row of the
                    four pads below (PRESS START for a pad that has not joined), the buttons, and MAIN MENU when the
                    disc's menu started the game; in the small bold letters
     play           the squadron's score (top left), its lives as paper planes (top right), the guardian's health bar
                    (top middle), one chip per seat along the bottom in the seat's paint, ordered as the planes fly
                    (left outer, left inner, right inner, right outer): the pad's number, its points, its hits left,
                    and whether it is down or has rapid fire; an empty seat's chip says PRESS START
     banners        the level's name as it starts, GUARDIAN, a player joining or leaving
     attract mode   the play screen and PRESS START
     pause          PAUSED and its menu, RESUME, EXIT TO TITLE and EXIT TO MENU (when the disc's menu started the
                    game), in the small bold letters
     level clear, game over, the results page, the initials, the high-score table
   The black fade of a level change lies under all of it; the credit line "SH4DER-PVR by Jilted Valkyrie (2026)"
   (demo/pvrhacks/ph_credit.h) lies over the fade, at the bottom middle of every screen. Nothing pulses faster than once
   per second: there is no flash.

   Holding the L trigger on any pad shows one small line of what the last frame cost (pd_stats).

   Depth: the translucent list is sorted by depth, so every layer here has its own z, all above the world (whose 1 / w
   is under 2): the title card 17 and its frame 18, the fade 19, the credit line 20, panels 30, shapes 31, the second
   ink 32, letters 33. The card lies under the fade, so the black takes the card down with the scene; its words lie
   over the fade and fade by pd_view.card instead. The credit line lies over the card and the fade. */

#include <kos.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#include "pd.h"
#include "pd_play.h"
#include "ph_credit.h"
#include "sh4der_guard.h"

#define ATLAS_W     256u
#define ATLAS_H     256u
#define CELL_W      16u
#define CELL_H      32u
#define INK_X       2u                      /* where a glyph's 12 x 24 box sits in its cell */
#define INK_Y       4u
#define ADV         12.0f                   /* one letter's width, pixels at size 1 */
#define LINE_H      24.0f
#define SMALL_CELL  8u                      /* the small bold letters: one 8 x 8 cell each, 32 a row, in rows 0 .. 63 */
#define SMALL_N     (sizeof ph_credit_font / sizeof ph_credit_font[0])
_Static_assert(SMALL_N <= 32u * 8u, "the small letters fit the cells of characters 0 .. 31");
#define TEXT_MAX    64u

#define Z_CARD      17.0f
#define Z_CARD_LINE 18.0f
#define Z_FADE      19.0f
#define Z_PANEL     30.0f
#define Z_SHAPE     31.0f
#define Z_SHADOW    32.0f
#define Z_TEXT      33.0f

#define CREAM       0xf6efdcu               /* the paper */
#define INK         0x140c24u               /* near black violet: the panels */
#define PULSE_HZ    0.8f                    /* PRESS START's slow pulse */
#define CARD_ALPHA  0.80f                   /* the title card: slightly clear, so the scene behind glimmers through */
#define CARD_PULSE_HZ 0.5f                  /* PRESS START on the card: one slow swell every two seconds */

static uint16_t atlas_px[ATLAS_W * ATLAS_H] __attribute__((aligned(32)));
static pvr_ptr_t atlas_tex;
static pvr_poly_hdr_t hdr_text, hdr_flat;
static int hud_ok;
static pvr_vertex_t vbuf[4u * TEXT_MAX] __attribute__((aligned(32)));


/* ---- small helpers ------------------------------------------------------------------------------------------------ */

static uint32_t argb(uint32_t rgb, float a) {
    return ((uint32_t)(sh4der_sat_(a) * 255.0f + 0.5f) << 24) | (rgb & 0xffffffu);
}

static uint32_t pal(unsigned role) { return pd_worlds[pd_game.level < PD_LEVELS ? pd_game.level : 0u]->pal[role]; }

static float ssin(float a) { float s, c; sh4der_sincos_(a, &s, &c); return s; }

static float smooth(float u) { u = sh4der_sat_(u); return u * u * (3.0f - 2.0f * u); }

/* the slow pulse of a prompt: 0.45 .. 1, under one beat per second */
static float pulse(float t) { return 0.725f + 0.275f * ssin(6.2831853f * PULSE_HZ * t); }

/* a banner's alpha: in over 0.3 s, out over its last 0.5 s */
static float banner_alpha(float t, float len) { return sh4der_sat_(t * (1.0f / 0.3f)) * sh4der_sat_((len - t) * 2.0f); }

/* ---- the letters ------------------------------------------------------------------------------------------------- */

/* every character 32 .. 127 into its cell, then the outline round the ink */
static void atlas_build(void) {
    unsigned c, x, y;

    memset(atlas_px, 0, sizeof atlas_px);
    for (c = 33u; c < 127u; c++) {
        const unsigned cx = (c % 16u) * CELL_W + INK_X, cy = (c / 16u) * CELL_H + INK_Y;

        (void)bfont_draw_ex(&atlas_px[cy * ATLAS_W + cx], ATLAS_W, 0xffffu, 0u, 16u, false, c, false, false);
    }
    for (c = 0; c < SMALL_N; c++) {         /* the small bold letters, ink from texel (1, 1) of their cell */
        const unsigned gx = (c % 32u) * SMALL_CELL + 1u, gy = (c / 32u) * SMALL_CELL + 1u;
        const unsigned w = (unsigned)strlen(ph_credit_font[c].row[0]);

        for (y = 0; y < 5u; y++)
            for (x = 0; x < w; x++)
                if (ph_credit_font[c].row[y][x] == '#') atlas_px[(gy + y) * ATLAS_W + gx + x] = 0xffffu;
    }
    for (y = 0; y < ATLAS_H; y++)           /* ink is any pixel with alpha; the outline is a dark pixel next to ink */
        for (x = 0; x < ATLAS_W; x++) {
            int dy, dx, near = 0;

            if (atlas_px[y * ATLAS_W + x] == 0xffffu) continue;
            for (dy = -1; dy <= 1 && !near; dy++)
                for (dx = -1; dx <= 1; dx++) {
                    const int yy = (int)y + dy, xx = (int)x + dx;

                    if (yy < 0 || xx < 0 || yy >= (int)ATLAS_H || xx >= (int)ATLAS_W) continue;
                    if ((unsigned)xx / CELL_W != x / CELL_W || (unsigned)yy / CELL_H != y / CELL_H) continue;
                    if (atlas_px[yy * (int)ATLAS_W + xx] == 0xffffu) { near = 1; break; }
                }
            atlas_px[y * ATLAS_W + x] = near ? 0xf101u : 0u;
        }
}

static float text_w(const char *s, unsigned sc) { return (float)strlen(s) * ADV * (float)sc; }

/* a string with its first letter's box at (x, y), each letter sc times its size */
static void text(float x, float y, unsigned sc, uint32_t col, float z, const char *s) {
    const float k = (float)sc;
    unsigned n = 0u, i;

    if (!hud_ok || (col >> 24) == 0u) return;
    x = sh4der_floor_(x + 0.5f);            /* whole pixels: the point-sampled letters stay even */
    y = sh4der_floor_(y + 0.5f);
    for (i = 0; s[i] && i < TEXT_MAX; i++) {
        const unsigned c = (unsigned char)s[i] < 128u ? (unsigned char)s[i] : (unsigned)'?';
        const float x0 = x + (float)i * ADV * k - k, y0 = y - k;
        const float u0 = (float)((c % 16u) * CELL_W + INK_X - 1u) * (1.0f / ATLAS_W);
        const float v0 = (float)((c / 16u) * CELL_H + INK_Y - 1u) * (1.0f / ATLAS_H);
        const float u1 = u0 + 14.0f * (1.0f / ATLAS_W), v1 = v0 + 26.0f * (1.0f / ATLAS_H);
        unsigned q;

        if (c <= 32u) continue;
        for (q = 0; q < 4u; q++) {
            pvr_vertex_t *v = &vbuf[4u * n + q];

            v->flags = q == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v->x = x0 + ((q & 1u) ? 14.0f * k : 0.0f);
            v->y = y0 + ((q & 2u) ? 26.0f * k : 0.0f);
            v->z = z;
            v->u = (q & 1u) ? u1 : u0;
            v->v = (q & 2u) ? v1 : v0;
            v->argb = col;
            v->oargb = 0u;
        }
        n++;
    }
    if (!n) return;
    pvr_prim(&hdr_text, sizeof hdr_text);
    pvr_prim(vbuf, 4u * n * sizeof vbuf[0]);
}

/* the small bold letters: a string's width in pixels, sc screen pixels per texel */
static float text_s_w(const char *s, unsigned sc) {
    unsigned w = 1u;

    for (; *s; s++) {
        const int g = ph_font_find(*s) >= 0 ? ph_font_find(*s) : ph_font_find('?');

        w += (unsigned)strlen(ph_credit_font[g].row[0]) + 1u;
    }
    return (float)w * (float)sc;
}

/* a string in the small bold letters with its top left at (x, y), 7 x sc pixels tall with its outline */
static void text_s(float x, float y, unsigned sc, uint32_t col, float z, const char *s) {
    const float k = (float)sc;
    unsigned n = 0u, i, at = 0u;

    if (!hud_ok || (col >> 24) == 0u) return;
    x = sh4der_floor_(x + 0.5f);
    y = sh4der_floor_(y + 0.5f);
    for (i = 0; s[i] && n < TEXT_MAX; i++) {
        const int g = ph_font_find(s[i]) >= 0 ? ph_font_find(s[i]) : ph_font_find('?');
        const unsigned w = (unsigned)strlen(ph_credit_font[g].row[0]);
        const float u0 = (float)(((unsigned)g % 32u) * SMALL_CELL) * (1.0f / ATLAS_W);
        const float v0 = (float)(((unsigned)g / 32u) * SMALL_CELL) * (1.0f / ATLAS_H);
        const float u1 = u0 + (float)(w + 2u) * (1.0f / ATLAS_W), v1 = v0 + 7.0f * (1.0f / ATLAS_H);
        const float x0 = x + (float)at * k;
        unsigned q;

        at += w + 1u;
        if (s[i] == ' ') continue;
        for (q = 0; q < 4u; q++) {
            pvr_vertex_t *v = &vbuf[4u * n + q];

            v->flags = q == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v->x = x0 + ((q & 1u) ? (float)(w + 2u) * k : 0.0f);
            v->y = y + ((q & 2u) ? 7.0f * k : 0.0f);
            v->z = z;
            v->u = (q & 1u) ? u1 : u0;
            v->v = (q & 2u) ? v1 : v0;
            v->argb = col;
            v->oargb = 0u;
        }
        n++;
    }
    if (!n) return;
    pvr_prim(&hdr_text, sizeof hdr_text);
    pvr_prim(vbuf, 4u * n * sizeof vbuf[0]);
}

/* the same, centred on cx */
static void text_s_c(float cx, float y, unsigned sc, uint32_t col, const char *s) {
    text_s(cx - 0.5f * text_s_w(s, sc), y, sc, col, Z_TEXT, s);
}

/* a string centred on cx */
static void text_c(float cx, float y, unsigned sc, uint32_t col, const char *s) {
    text(cx - 0.5f * text_w(s, sc), y, sc, col, Z_TEXT, s);
}

/* a big centred word with its misprinted second ink */
static void text_big(float cx, float y, unsigned sc, uint32_t col, uint32_t ink2, float a, const char *s) {
    const float x = cx - 0.5f * text_w(s, sc), off = (float)(sc > 2u ? sc : 2u);

    text(x + off, y + off, sc, argb(ink2, a), Z_SHADOW, s);
    text(x, y, sc, argb(col, a), Z_TEXT, s);
}

/* ---- the flat shapes ---------------------------------------------------------------------------------------------- */

static void rect(float x0, float y0, float x1, float y1, float z, uint32_t col) {
    pvr_vertex_t *v = vbuf;
    unsigned q;

    if (!(x1 > x0) || !(y1 > y0) || (col >> 24) == 0u) return;
    pvr_prim(&hdr_flat, sizeof hdr_flat);
    for (q = 0; q < 4u; q++) {
        v[q].flags = q == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[q].x = (q & 1u) ? x1 : x0;
        v[q].y = (q & 2u) ? y1 : y0;
        v[q].z = z;
        v[q].u = v[q].v = 0.0f;
        v[q].argb = col;
        v[q].oargb = 0u;
    }
    pvr_prim(v, 4u * sizeof v[0]);
}

static void tri(float ax, float ay, float bx, float by, float cx, float cy, uint32_t col) {
    pvr_vertex_t *v = vbuf;
    const float px[3] = { ax, bx, cx }, py[3] = { ay, by, cy };
    unsigned q;

    if (!sh4der_tri_area_px_ok(ax, ay, bx, by, cx, cy, SH4DER_GUARD_MIN_AREA2_PX)) return;
    pvr_prim(&hdr_flat, sizeof hdr_flat);
    for (q = 0; q < 3u; q++) {
        v[q].flags = q == 2u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[q].x = px[q];
        v[q].y = py[q];
        v[q].z = Z_SHAPE;
        v[q].u = v[q].v = 0.0f;
        v[q].argb = col;
        v[q].oargb = 0u;
    }
    pvr_prim(v, 3u * sizeof v[0]);
}

/* a paper plane seen from above, nose up, `s` pixels from nose to tail: two wings in two shades of the paper's fold */
static void plane_icon(float x, float y, float s, uint32_t rgb, float a) {
    const uint32_t dark = ((rgb >> 1) & 0x7f7f7fu);

    tri(x, y - 0.5f * s, x - 0.45f * s, y + 0.5f * s, x, y + 0.25f * s, argb(rgb, a));
    tri(x, y - 0.5f * s, x, y + 0.25f * s, x + 0.45f * s, y + 0.5f * s, argb(dark, a));
}

/* a band across the screen under a message */
static void band(float y0, float y1, float a) { rect(0.0f, y0, 640.0f, y1, Z_PANEL, argb(INK, 0.62f * a)); }

/* ---- the screens -------------------------------------------------------------------------------------------------- */

static void draw_score_and_lives(float a) {
    char s[32];
    int i, n;

    rect(16.0f, 14.0f, 216.0f, 96.0f, Z_PANEL, argb(INK, 0.62f * a));
    text(26.0f, 18.0f, 1u, argb(pal(PD_PAL_ACCENT), a), Z_TEXT, "SCORE");
    snprintf(s, sizeof s, "%07lu", (unsigned long)(pd_game.score % 10000000u));
    text(26.0f, 44.0f, 2u, argb(CREAM, a), Z_TEXT, s);

    n = pd_game.lives < 0 ? 0 : pd_game.lives;
    rect(424.0f, 14.0f, 624.0f, 74.0f, Z_PANEL, argb(INK, 0.62f * a));
    text(614.0f - text_w("LIVES", 1u), 18.0f, 1u, argb(pal(PD_PAL_ACCENT), a), Z_TEXT, "LIVES");
    if (n <= 7) {
        for (i = 0; i < n; i++) plane_icon(602.0f - 24.0f * (float)i, 56.0f, 20.0f, CREAM, a);
    } else {
        plane_icon(602.0f, 56.0f, 20.0f, CREAM, a);
        snprintf(s, sizeof s, "%d X", n);
        text(586.0f - text_w(s, 1u), 44.0f, 1u, argb(CREAM, a), Z_TEXT, s);
    }
}

static void draw_guardian_bar(float a) {
    const float in = smooth(pd_view.guard_in), y = -40.0f + 60.0f * in, w = 180.0f, x0 = 320.0f - 0.5f * w;
    const float hp = sh4der_sat_(pd_game.guard_hp);

    if (pd_game.guard_hp < 0.0f) return;
    text_c(320.0f, y, 1u, argb(pal(PD_PAL_ENEMY), a), "GUARDIAN");
    rect(x0 - 4.0f, y + 28.0f, x0 + w + 4.0f, y + 44.0f, Z_PANEL, argb(INK, 0.7f * a));
    rect(x0, y + 32.0f, x0 + w * hp, y + 40.0f, Z_SHAPE, argb(pal(PD_PAL_ENEMY), a));
}

static void draw_seats(float a) {
    const int open_seats = !pd_game.attract && (pd_game.state == PD_ST_PLAY || pd_game.state == PD_ST_PAUSE ||
                                                pd_game.state == PD_ST_GUARD_DOWN || pd_game.state == PD_ST_CLEAR);
    unsigned k;

    for (k = 0; k < PD_PLAYERS; k++) {
        const unsigned s = pd_seat_left_to_right[k];
        const pd_plane_t *p = &pd_game.plane[s];
        const float x = 20.0f + 152.0f * (float)k, y = 370.0f;
        const uint32_t paint = pd_seat_paint[s];
        char num[4], line[16];
        int h;

        if (p->pad < 0 && (open_seats || p->empty)) {   /* an empty seat: a pad may take it */
            rect(x, y, x + 144.0f, y + 66.0f, Z_PANEL, argb(INK, 0.45f * a));
            rect(x, y, x + 144.0f, y + 4.0f, Z_SHAPE, argb(paint, 0.6f * a));
            text(x + 6.0f, y + 22.0f, 1u, argb(paint, a * pulse(pd_game.run_t + 0.3f * (float)k)), Z_TEXT, "PRESS START");
            continue;
        }
        rect(x, y, x + 144.0f, y + 66.0f, Z_PANEL, argb(INK, 0.72f * a));
        rect(x, y, x + 36.0f, y + 66.0f, Z_SHAPE, argb(paint, a));
        num[0] = (char)('1' + (p->pad >= 0 ? (unsigned)p->pad % PD_PLAYERS : s));
        num[1] = 0;
        text(x + 6.0f, y + 9.0f, 2u, argb(INK, a), Z_TEXT, num);
        snprintf(line, sizeof line, "%06lu", (unsigned long)(p->points % 1000000u));
        text(x + 44.0f, y + 6.0f, 1u, argb(CREAM, a), Z_TEXT, line);
        if (!p->up) {
            if (p->down_s > 0.0f) snprintf(line, sizeof line, "BACK %d", (int)(p->down_s + 0.99f));
            else snprintf(line, sizeof line, "%s", (p->pad >= 0 && pd_game.lives <= 0) ? "DOWN" : "BACK");
            text(x + 44.0f, y + 34.0f, 1u, argb(paint, a), Z_TEXT, line);
            continue;
        }
        for (h = 0; h < 3; h++)             /* the hits it can still take */
            rect(x + 44.0f + 22.0f * (float)h, y + 38.0f, x + 62.0f + 22.0f * (float)h, y + 56.0f, Z_SHAPE,
                 h < p->hp ? argb(paint, a) : argb(CREAM, 0.2f * a));
        if (pd_view.rapid_s[s] > 0.0f) text(x + 110.0f, y + 36.0f, 1u, argb(0xffd23bu, a), Z_TEXT, "2X");
    }
}

static void draw_banner(void) {
    const float t = pd_view.banner_s, a = banner_alpha(t, 3.0f);
    char s[40];

    switch (pd_view.banner) {
    case PD_BAN_LEVEL: {
        const float slide = 120.0f * (1.0f - smooth(t * (1.0f / 0.6f)));
        const char *name = pd_worlds[pd_game.level]->name;

        band(140.0f, 262.0f, a);
        snprintf(s, sizeof s, "LEVEL %u", pd_game.level + 1u);
        text(320.0f - 0.5f * text_w(s, 1u) - slide, 150.0f, 1u, argb(pal(PD_PAL_ACCENT), a), Z_TEXT, s);
        text_big(320.0f + slide, 180.0f, 3u, CREAM, pal(PD_PAL_EDGE), a, name ? name : "");
        break;
    }
    case PD_BAN_GUARDIAN:
        band(150.0f, 236.0f, a);
        text_big(320.0f, 158.0f, 3u, pal(PD_PAL_ENEMY), INK, a * (0.75f + 0.25f * ssin(6.2831853f * 0.75f * t)), "GUARDIAN");
        break;
    case PD_BAN_JOIN:
    case PD_BAN_LEAVE:
        if (pd_view.banner_seat < 0) break;
        snprintf(s, sizeof s, pd_view.banner == PD_BAN_JOIN ? "PLAYER %d JOINS" : "PLAYER %d LEAVES", pd_view.banner_seat + 1);
        band(196.0f, 252.0f, a);
        text_big(320.0f, 202.0f, 2u, pd_seat_paint[pd_view.banner_seat], INK, a, s);
        break;
    default:
        break;
    }
}

static void draw_save_line(float y, float a) {
    const char *msg = NULL;

    switch (pd_game.scores.status) {
    case PD_SAVE_NO_VMU: msg = "NO VMU: SCORES NOT SAVED"; break;
    case PD_SAVE_FULL:   msg = "VMU FULL: SCORES NOT SAVED"; break;
    case PD_SAVE_FAILED: msg = "SAVE FAILED: SCORES NOT SAVED"; break;
    default: break;
    }
    if (msg) text_c(320.0f, y, 1u, argb(pal(PD_PAL_ACCENT), a), msg);
}

/* the title card: the card and its frame under the fade, the words over it at the card's own alpha */
static void draw_title(void) {
    const float a = pd_view.card, t = pd_game.state_t;
    const float swell = 0.675f - 0.325f * ssin(6.2831853f * CARD_PULSE_HZ * t + 1.5707963f);   /* 0.35 .. 1, from its low */
    const char *why = pd_view.title_n == 1u ? pd_music_off() : NULL;
    unsigned k;

    if (pd_view.art) {                      /* the picture holds the name: the lines go in its dark band */
        text_c(320.0f, 362.0f, 2u, argb(CREAM, a * swell), "PRESS START");
        draw_save_line(406.0f, a);
        if (why) text_s_c(320.0f, 428.0f, 2u, argb(CREAM, 0.5f * a), why);
        return;
    }
    rect(0.0f, 0.0f, 640.0f, 480.0f, Z_CARD, argb(INK, CARD_ALPHA));
    rect(24.0f, 24.0f, 616.0f, 26.0f, Z_CARD_LINE, argb(CREAM, 0.35f));      /* the frame: four hairlines */
    rect(24.0f, 432.0f, 616.0f, 434.0f, Z_CARD_LINE, argb(CREAM, 0.35f));
    rect(24.0f, 26.0f, 26.0f, 432.0f, Z_CARD_LINE, argb(CREAM, 0.35f));
    rect(614.0f, 26.0f, 616.0f, 432.0f, Z_CARD_LINE, argb(CREAM, 0.35f));

    text_big(320.0f, 72.0f, 4u, CREAM, pd_seat_paint[0], a, "The Paper");
    text_big(320.0f, 170.0f, 4u, CREAM, pd_seat_paint[1], a, "Dancers");
    for (k = 0; k < PD_PLAYERS; k++) {      /* the rule under the name, one short bar per plane, in the V's order */
        const float x = 320.0f - 98.0f + 50.0f * (float)k;

        rect(x, 282.0f, x + 46.0f, 286.0f, Z_SHAPE, argb(pd_seat_paint[pd_seat_left_to_right[k]], a));
    }
    text_c(320.0f, 312.0f, 2u, argb(CREAM, a * swell), "PRESS START");
    draw_save_line(374.0f, a);
    if (why) {                              /* one quiet line, cut to the card's width */
        char line[49];

        snprintf(line, sizeof line, "%s", why);
        text_c(320.0f, 402.0f, 1u, argb(CREAM, 0.4f * a), line);
    }
}

static void draw_select(void) {
    const float a = 1.0f - pd_view.fade;
    unsigned k, port;
    char s[16];

    if (a <= 0.0f) return;
    text_s_c(320.0f, 40.0f, 4u, argb(CREAM, a), "CHOOSE YOUR PLANE");
    for (k = 0; k < PD_PLAYERS; k++) {      /* one card per plane, left to right as they fly */
        const unsigned seat = pd_seat_left_to_right[k];
        const uint32_t paint = pd_seat_paint[seat];
        const float x = 20.0f + 152.0f * (float)k, y = 100.0f;
        unsigned row = 0u;
        int lit = 0;

        for (port = 0; port < PD_PLAYERS; port++) lit |= pd_view.sel_on[port] && !pd_view.sel_menu[port] && pd_view.sel_at[port] == (int)k;
        rect(x, y, x + 144.0f, y + 200.0f, Z_PANEL, argb(INK, 0.72f * a));
        rect(x, y, x + 144.0f, y + (lit ? 10.0f : 4.0f), Z_SHAPE, argb(paint, a));
        plane_icon(x + 72.0f, y + 70.0f, 76.0f, paint, a * (lit ? 1.0f : 0.45f));
        for (port = 0; port < PD_PLAYERS; port++) {
            if (!pd_view.sel_on[port] || pd_view.sel_menu[port] || pd_view.sel_at[port] != (int)k) continue;
            if (pd_view.sel_locked[port]) snprintf(s, sizeof s, "P%u READY", port + 1u);
            else snprintf(s, sizeof s, "< P%u >", port + 1u);
            text_s(x + 72.0f - 0.5f * text_s_w(s, 2u), y + 128.0f + 18.0f * (float)row++, 2u,
                   argb(pd_view.sel_locked[port] ? paint : CREAM, a), Z_TEXT, s);
        }
    }
    for (port = 0; port < PD_PLAYERS; port++) {   /* the four pads, in port order */
        const float x = 20.0f + 152.0f * (float)port, y = 318.0f;

        rect(x, y, x + 144.0f, y + 34.0f, Z_PANEL, argb(INK, 0.6f * a));
        if (!pd_view.sel_on[port]) {
            text_s(x + 8.0f, y + 10.0f, 2u, argb(CREAM, a * pulse(pd_game.run_t + 0.3f * (float)port)), Z_TEXT, "PRESS START");
            continue;
        }
        snprintf(s, sizeof s, "P%u %s", port + 1u, pd_view.sel_locked[port] ? "READY" : "PICKING");
        text_s(x + 8.0f, y + 10.0f, 2u, argb(CREAM, a), Z_TEXT, s);
    }
    text_s_c(320.0f, 372.0f, 2u, argb(CREAM, 0.85f * a),
             pd_game.menu_ok ? "LEFT RIGHT: PICK   DOWN: MAIN MENU   A: TAKE IT   B: BACK" : "LEFT RIGHT: PICK   A: TAKE IT   B: BACK");
    if (pd_game.menu_ok) {                  /* MAIN MENU, under the cards: back to the disc's menu */
        int on = 0;

        for (port = 0; port < PD_PLAYERS; port++) on |= pd_view.sel_on[port] && pd_view.sel_menu[port];
        rect(220.0f, 396.0f, 420.0f, 426.0f, Z_PANEL, argb(INK, (on ? 0.85f : 0.6f) * a));
        if (on) rect(220.0f, 396.0f, 420.0f, 400.0f, Z_SHAPE, argb(pal(PD_PAL_ACCENT), a));
        text_s_c(320.0f, 404.0f, 3u, argb(CREAM, (on ? 1.0f : 0.6f) * a), "MAIN MENU");
    }
}

/* the pause menu: the pad that paused moves the bar with up and down and picks with A */
static void draw_pause(void) {
    static const char *const item[3] = { "RESUME", "EXIT TO TITLE", "EXIT TO MENU" };
    const unsigned n = pd_game.menu_ok ? 3u : 2u;
    unsigned i;

    band(136.0f, 330.0f, 1.0f);
    text_s_c(320.0f, 150.0f, 5u, argb(CREAM, 1.0f), "PAUSED");
    for (i = 0; i < n; i++) {
        const int on = pd_view.pause_at == (int)i;
        const float y = 204.0f + 32.0f * (float)i;

        if (on) rect(190.0f, y - 6.0f, 450.0f, y + 27.0f, Z_SHAPE, argb(pal(PD_PAL_ACCENT), 0.9f));
        text_s_c(320.0f, y, 3u, argb(on ? INK : CREAM, 1.0f), item[i]);
    }
    text_s_c(320.0f, 306.0f, 2u, argb(CREAM, 0.7f), "HOLD START 2 SECONDS: LEAVE THE GAME");
}

static void draw_clear(void) {
    const float t = pd_game.state_t, a = sh4der_sat_(t * 3.0f);
    char s[48];

    band(130.0f, 300.0f, a);
    text_big(320.0f, 142.0f, 3u, pal(PD_PAL_ACCENT), INK, a, "LEVEL CLEAR");
    if (t > 0.6f) {
        snprintf(s, sizeof s, "BONUS %d LIVES X 500 = %lu", pd_view.clear_lives, (unsigned long)pd_view.clear_bonus);
        text_c(320.0f, 216.0f, 1u, argb(CREAM, sh4der_sat_((t - 0.6f) * 3.0f)), s);
    }
    if (t > 1.2f) {
        snprintf(s, sizeof s, "SCORE %07lu", (unsigned long)(pd_game.score % 10000000u));
        text_big(320.0f, 248.0f, 2u, CREAM, pal(PD_PAL_EDGE), sh4der_sat_((t - 1.2f) * 3.0f), s);
    }
}

static void draw_over(void) {
    const float t = pd_game.state_t, a = sh4der_sat_(t * 2.0f);
    char s[40];
    const int left = (int)(pd_view.over_left_s + 0.99f);

    band(140.0f, 300.0f, a);
    text_big(320.0f, 152.0f, 4u, pal(PD_PAL_ENEMY), INK, a, "GAME OVER");
    snprintf(s, sizeof s, "PRESS START TO CONTINUE  %d", left < 0 ? 0 : left);
    text_c(320.0f, 250.0f, 1u, argb(CREAM, a * pulse(t)), s);
}

static void draw_results(void) {
    const float t = pd_game.state_t, a = sh4der_sat_(t * 2.0f);
    const unsigned secs = (unsigned)pd_game.run_t;
    char s[48];
    unsigned k;

    rect(40.0f, 60.0f, 600.0f, 386.0f, Z_PANEL, argb(INK, 0.72f * a));
    text_big(320.0f, 72.0f, 2u, pal(PD_PAL_ACCENT), INK, a,
             pd_game.attract ? "THE PAPER DANCERS" : pd_view.won ? "THE RUN IS WON" : "THE SQUADRON IS DOWN");
    text(80.0f, 126.0f, 1u, argb(CREAM, 0.6f * a), Z_TEXT, "PLANE");
    text(300.0f, 126.0f, 1u, argb(CREAM, 0.6f * a), Z_TEXT, "HITS");
    text(440.0f, 126.0f, 1u, argb(CREAM, 0.6f * a), Z_TEXT, "POINTS");
    for (k = 0; k < PD_PLAYERS; k++) {
        const pd_plane_t *p = &pd_game.plane[k];
        const float y = 158.0f + 34.0f * (float)k, ra = a * sh4der_sat_((t - 0.3f - 0.2f * (float)k) * 3.0f);

        rect(64.0f, y - 2.0f, 74.0f, y + 26.0f, Z_SHAPE, argb(pd_seat_paint[k], ra));
        snprintf(s, sizeof s, p->pad >= 0 ? "PLAYER %u" : "AUTOPILOT %u", k + 1u);
        text(84.0f, y, 1u, argb(pd_seat_paint[k], ra), Z_TEXT, s);
        snprintf(s, sizeof s, "%4lu", (unsigned long)p->hits);
        text(300.0f, y, 1u, argb(CREAM, ra), Z_TEXT, s);
        snprintf(s, sizeof s, "%06lu", (unsigned long)(p->points % 1000000u));
        text(440.0f, y, 1u, argb(CREAM, ra), Z_TEXT, s);
    }
    if (t > 1.2f) {
        const float b = a * sh4der_sat_((t - 1.2f) * 3.0f);

        snprintf(s, sizeof s, "TIME %u:%02u   LEVELS %u", secs / 60u, secs % 60u, pd_view.levels_cleared);
        text_c(320.0f, 300.0f, 1u, argb(CREAM, b), s);
        snprintf(s, sizeof s, "SQUADRON %07lu", (unsigned long)(pd_game.score % 10000000u));
        text_big(320.0f, 332.0f, 2u, CREAM, pal(PD_PAL_EDGE), b, s);
    }
}

static void draw_initials(void) {
    const float t = pd_game.state_t, a = sh4der_sat_(t * 2.0f);
    const int seat = pd_view.entry_seat;
    const uint32_t paint = seat >= 0 ? pd_seat_paint[seat] : pal(PD_PAL_ACCENT);
    char s[48], ch[2] = { 0, 0 };
    unsigned i;
    int left = (int)(pd_view.entry_left_s + 0.99f);

    rect(40.0f, 60.0f, 600.0f, 386.0f, Z_PANEL, argb(INK, 0.72f * a));
    text_big(320.0f, 74.0f, 3u, pal(PD_PAL_ACCENT), INK, a, "NEW HIGH SCORE");
    if (seat >= 0) snprintf(s, sizeof s, "PLAYER %d: YOUR INITIALS", seat + 1);
    else snprintf(s, sizeof s, "YOUR INITIALS");
    text_c(320.0f, 140.0f, 1u, argb(paint, a), s);
    for (i = 0; i < 3u; i++) {
        const float cx = 320.0f + 96.0f * ((float)i - 1.0f), on = i == pd_game.entry_at;

        rect(cx - 38.0f, 176.0f, cx + 38.0f, 288.0f, Z_PANEL, on ? argb(paint, a) : argb(CREAM, 0.18f * a));
        ch[0] = pd_game.entry[i] >= 'A' && pd_game.entry[i] <= 'Z' ? pd_game.entry[i] : 'A';
        text(cx - 0.5f * ADV * 4.0f, 186.0f, 4u, argb(on ? INK : CREAM, a), Z_TEXT, ch);
        if (on) {
            tri(cx, 162.0f, cx - 10.0f, 172.0f, cx + 10.0f, 172.0f, argb(paint, a * pulse(t)));
            tri(cx - 10.0f, 292.0f, cx, 302.0f, cx + 10.0f, 292.0f, argb(paint, a * pulse(t)));
        }
    }
    text_c(320.0f, 318.0f, 1u, argb(CREAM, 0.8f * a), "UP DOWN: LETTER   RIGHT: NEXT   A: DONE");
    snprintf(s, sizeof s, "%d", left < 0 ? 0 : left);
    text_c(320.0f, 350.0f, 1u, argb(CREAM, 0.6f * a), s);
}

static void draw_table(void) {
    const float t = pd_game.state_t, a = sh4der_sat_(t * 2.0f);
    const pd_scores_t *tb = &pd_game.scores;
    char s[48];
    unsigned r, i;

    rect(40.0f, 60.0f, 600.0f, 386.0f, Z_PANEL, argb(INK, 0.72f * a));
    text_big(320.0f, 72.0f, 3u, pal(PD_PAL_ACCENT), INK, a, "BEST SQUADRONS");
    for (r = 0; r < PD_SCORES_ROWS; r++) {
        const float y = 140.0f + 40.0f * (float)r, ra = a * sh4der_sat_((t - 0.2f - 0.12f * (float)r) * 3.0f);
        const int mine = pd_game.entry_row == (int)r;

        if (mine) rect(60.0f, y - 6.0f, 580.0f, y + 30.0f, Z_PANEL, argb(pal(PD_PAL_EDGE), 0.35f * ra * pulse(t)));
        snprintf(s, sizeof s, "%u", r + 1u);
        text(76.0f, y, 1u, argb(pal(PD_PAL_ACCENT), ra), Z_TEXT, s);
        if (r < tb->count) {
            const pd_score_row_t *row = &tb->row[r];

            for (i = 0; i < 3u; i++) s[i] = row->initials[i] >= ' ' && row->initials[i] < 127 ? row->initials[i] : ' ';
            s[3] = '\0';
            text(116.0f, y, 1u, argb(CREAM, ra), Z_TEXT, s);
            snprintf(s, sizeof s, "%07lu", (unsigned long)(row->score % 10000000u));
            text(186.0f, y, 1u, argb(CREAM, ra), Z_TEXT, s);
            for (i = 0; i < row->players && i < PD_PLAYERS; i++)
                plane_icon(330.0f + 22.0f * (float)i, y + 12.0f, 18.0f, pd_seat_paint[i], ra);
            snprintf(s, sizeof s, "LEVELS %u", (unsigned)row->levels);
            text(446.0f, y, 1u, argb(CREAM, 0.7f * ra), Z_TEXT, s);
        } else {
            text(116.0f, y, 1u, argb(CREAM, 0.3f * ra), Z_TEXT, "---  0000000");
        }
    }
    if (pd_view.saving) text_c(320.0f, 352.0f, 1u, argb(CREAM, a), "SAVING");
    else draw_save_line(352.0f, a);
}

static void draw_stats(void) {
    char s[64];
    const unsigned f = (unsigned)(pd_stats.frame_ms * 10.0f + 0.5f), p = (unsigned)(pd_stats.pvr_ms * 10.0f + 0.5f);

    snprintf(s, sizeof s, "FRAME %u.%u MS  PVR %u.%u MS  STEPS %u  TA %u", f / 10u, f % 10u, p / 10u, p % 10u,
             pd_stats.steps, pd_stats.ta_events);
    rect(320.0f - 0.5f * text_w(s, 1u) - 6.0f, 80.0f, 320.0f + 0.5f * text_w(s, 1u) + 6.0f, 108.0f, Z_PANEL, argb(INK, 0.7f));
    text_c(320.0f, 82.0f, 1u, argb(CREAM, 1.0f), s);
    if (pd_stats.waits[0]) {                /* the wait guard's line under it */
        rect(320.0f - 0.5f * text_w(pd_stats.waits, 1u) - 6.0f, 112.0f, 320.0f + 0.5f * text_w(pd_stats.waits, 1u) + 6.0f, 140.0f,
             Z_PANEL, argb(INK, 0.7f));
        text_c(320.0f, 114.0f, 1u, argb(CREAM, 1.0f), pd_stats.waits);
    }
}

/* ---- the interface ------------------------------------------------------------------------------------------------- */

/* 1 when anything can be drawn: the letters, or at least the credit line (then only the line is drawn) */
int pd_hud_init(void) {
    pvr_poly_cxt_t cxt;
    const int credit = ph_credit_init();    /* no video memory for it: the screen goes without the line */

    hud_ok = 0;
    atlas_tex = pvr_mem_malloc(sizeof atlas_px);
    if (!atlas_tex) return credit;
    atlas_build();
    pvr_txr_load(atlas_px, atlas_tex, sizeof atlas_px);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, ATLAS_W, ATLAS_H, atlas_tex,
                     PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_text, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_flat, &cxt);

    if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_text) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_flat)) {
        pvr_mem_free(atlas_tex);
        atlas_tex = NULL;
        return credit;
    }
    hud_ok = 1;
    return 1;
}

void pd_hud_fini(void) {
    if (atlas_tex) pvr_mem_free(atlas_tex);
    atlas_tex = NULL;
    hud_ok = 0;
    ph_credit_free();
}

void pd_hud_draw_tr(void) {
    const int st = pd_game.state;
    const int flying = st == PD_ST_PLAY || st == PD_ST_ATTRACT || st == PD_ST_GUARD_DOWN || st == PD_ST_CLEAR ||
                       st == PD_ST_OVER || st == PD_ST_PAUSE;
    const float hud_a = 1.0f - 0.6f * pd_view.fade;
    unsigned p;
    int stats = 0;

    if (!hud_ok) { ph_credit_draw(); return; }
    if (pd_view.fade > 0.0f) rect(0.0f, 0.0f, 640.0f, 480.0f, Z_FADE, argb(0x000000u, pd_view.fade));

    switch (st) {
    case PD_ST_BOOT:
        break;
    case PD_ST_TITLE:
        draw_title();
        break;
    case PD_ST_RESULTS:
        draw_results();
        break;
    case PD_ST_INITIALS:
        draw_initials();
        break;
    case PD_ST_SCORES:
        draw_table();
        break;
    case PD_ST_SELECT:
        draw_select();
        break;
    default:
        break;
    }
    if (flying) {
        draw_score_and_lives(hud_a);
        draw_guardian_bar(hud_a);
        draw_seats(hud_a);
        if (st != PD_ST_PAUSE && st != PD_ST_CLEAR && st != PD_ST_OVER) draw_banner();
        if (st == PD_ST_PAUSE) draw_pause();
        if (st == PD_ST_CLEAR) draw_clear();
        if (st == PD_ST_OVER) draw_over();
    }
    if (pd_game.attract && (flying || st == PD_ST_RESULTS || st == PD_ST_SCORES))   /* over the play, or under the panel */
        text_c(320.0f, flying ? 300.0f : 396.0f, 2u, argb(CREAM, pulse(pd_game.run_t) * (1.0f - pd_view.fade)), "PRESS START");
    for (p = 0; p < PD_PLAYERS; p++) stats |= pd_pads.pad[p].lt > 0.5f;
    if (stats) draw_stats();
    ph_credit_draw();
}
