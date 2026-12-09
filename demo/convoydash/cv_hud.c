/* Convoy Dash: the title picture and logo, every word and number, the credit line

   demo/convoydash/cv_hud.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   WHAT IS ON THE SCREEN
     the title     the title picture with the logo on it over the top three quarters of the screen, played as a worn
                   video tape shows it (include/sh4der_vhs.h, the tape wobble); in the dark band under it the
                   high-score table, PRESS START (or START RACE and MAIN MENU), and a line when the scores cannot be
                   saved. The words stay still over the picture.
     the demo      the logo small, PRESS START
     a run         the score top left; a strip top middle with one part per planet, filled as far as the craft has
                   come; the lap from the second on; the speed bottom right; for two seconds after a checkpoint the
                   seconds it added; the seconds left as a number only under CV_HUD_LAST_S (the sun is the clock);
                   the pause menu; with Y held, the frame's and the PVR's times
     time up       TIME UP and the score
     initials      NEW HIGH SCORE, the three letters with a bar under the one being changed, the score; then SAVING
   and the credit line at the bottom centre of every screen.

   The letters are the pixel font of demo/pvrhacks/ph_credit.h, drawn into one small texture at load; each letter on
   screen is one point-sampled quad. The title picture and the logo are made from demo/convoydash/art/ by build.py
   (cv_art.h, in the build's folder). Nothing here pulses or flashes. */

#include <kos.h>
#include <stdio.h>
#include <string.h>
#include "cv.h"
#include "ph_credit.h"
#include "cv_art.h"
#include "sh4der_guard.h"
#include "sh4der_vhs.h"

#define CV_GLYPHS       " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-:.!/"
#define CV_ATLAS_W      128u
#define CV_ATLAS_H      32u
#define CV_CELL         8u
#define CV_HUD_LAST_S   10.0f               /* the seconds left show as a number under this */
#define CV_HUD_BANNER_S 2.0f                /* a checkpoint's seconds stay up this long */
#define CV_Z_FILL       24.0f
#define CV_Z_LOGO       26.0f
#define CV_Z_PANEL      30.0f
#define CV_Z_TEXT       33.0f
#define CV_INK          0xffffu             /* ARGB4444: white, tinted by the vertex colour */
#define CV_EDGE         0xf102u             /* ARGB4444: the outline, near black purple */
#define CV_C_TEXT       0xfffff0d8u
#define CV_C_GOLD       0xffffd23fu
#define CV_C_DIM        0xff9a8fb0u

static uint16_t atlas[CV_ATLAS_W * CV_ATLAS_H];
static uint8_t glyph_w[64];
static pvr_ptr_t tex_atlas, tex_logo;
static pvr_poly_hdr_t hdr_text, hdr_rect, hdr_fill, hdr_logo;
static int have_credit, have_tape;
static sh4der_ca_gpu_t title_g;             /* the title picture's frame texture */
static sh4der_vhs_t tape;
static sh4der_vhs_frame_t tape_f;
static sh4der_vhs_hdr_t tape_hdr;

static int glyph_of(char c) {
    const char *at = c ? strchr(CV_GLYPHS, c) : NULL;

    return at ? (int)(at - CV_GLYPHS) : 0;
}

static void quad(const pvr_poly_hdr_t *hdr, float x0, float y0, float x1, float y1, float z, float u0, float v0, float u1, float v1, uint32_t argb) {
    pvr_vertex_t v[4];
    unsigned i;

    if (hdr) pvr_prim((void *)hdr, sizeof *hdr);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x1 : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = z;
        v[i].u = (i & 1u) ? u1 : u0;
        v[i].v = (i & 2u) ? v1 : v0;
        v[i].argb = argb;
        v[i].oargb = 0u;
    }
    pvr_prim(v, sizeof v);
}

static void rect(float x0, float y0, float x1, float y1, uint32_t argb) {
    quad(&hdr_rect, x0, y0, x1, y1, CV_Z_PANEL, 0.0f, 0.0f, 0.0f, 0.0f, argb);
}

static float text_w(const char *s, unsigned scale) {
    unsigned w = 1u;

    for (; *s; s++) w += glyph_w[glyph_of(*s)] + 1u;
    return (float)(w * scale);
}

/* text with its top left corner at (x, y), `scale` screen pixels per texel */
static void text(float x, float y, unsigned scale, const char *s, uint32_t argb) {
    if (!tex_atlas || !*s) return;
    pvr_prim(&hdr_text, sizeof hdr_text);
    for (; *s; s++) {
        const int g = glyph_of(*s);
        const unsigned w = glyph_w[g] + 2u, cx = ((unsigned)g % 16u) * CV_CELL, cy = ((unsigned)g / 16u) * CV_CELL;

        if (*s != ' ')
            quad(NULL, x, y, x + (float)(w * scale), y + (float)(7u * scale), CV_Z_TEXT,
                 (float)cx / (float)CV_ATLAS_W, (float)cy / (float)CV_ATLAS_H, (float)(cx + w) / (float)CV_ATLAS_W, (float)(cy + 7u) / (float)CV_ATLAS_H, argb);
        x += (float)((glyph_w[g] + 1u) * scale);
    }
}

static void text_mid(float y, unsigned scale, const char *s, uint32_t argb) { text(320.0f - 0.5f * text_w(s, scale), y, scale, s, argb); }
static void text_right(float x, float y, unsigned scale, const char *s, uint32_t argb) { text(x - text_w(s, scale), y, scale, s, argb); }

/* the logo with its top left corner at (x, y), w pixels wide */
static void logo(float x, float y, float w) {
    const float h = w * (float)CV_ART_LOGO_ROWS / (float)CV_ART_LOGO_W;

    if (!tex_logo) { text(x, y, 5u, CV_NAME, CV_C_GOLD); return; }
    quad(&hdr_logo, x, y, x + w, y + h, CV_Z_LOGO, 0.0f, 0.0f, 1.0f, (float)CV_ART_LOGO_ROWS / (float)CV_ART_LOGO_H, 0xffffffffu);
}

static void table(float x, float y, unsigned scale, const sh4der_hiscore_t *t) {
    unsigned i;

    for (i = 0; i < t->count && i < CV_ROWS; i++) {
        char s[24];

        snprintf(s, sizeof s, "%u  %c%c%c", i + 1u, t->row[i].initials[0], t->row[i].initials[1], t->row[i].initials[2]);
        text(x, y + (float)(i * 8u * scale), scale, s, i ? CV_C_TEXT : CV_C_GOLD);
        snprintf(s, sizeof s, "%lu", (unsigned long)t->row[i].score);
        text_right(x + (float)(70u * scale), y + (float)(i * 8u * scale), scale, s, i ? CV_C_TEXT : CV_C_GOLD);
    }
}

static void save_line(float x, float y, const sh4der_hiscore_t *t) {
    if (t->status == SH4DER_HISCORE_NO_CARD) text(x, y, 2u, "NO CARD: NOT SAVED", CV_C_DIM);
    else if (t->status == SH4DER_HISCORE_FULL) text(x, y, 2u, "CARD FULL: NOT SAVED", CV_C_DIM);
    else if (t->status == SH4DER_HISCORE_FAILED) text(x, y, 2u, "SAVE FAILED", CV_C_DIM);
}

void cv_hud_frame(const cv_game_t *g, float t) {
    if (have_tape && g->state == CV_ST_TITLE) (void)sh4der_vhs_frame(&tape, t, &tape_f);
}

void cv_hud_draw_op(const cv_game_t *g) {
    if (g->state != CV_ST_TITLE) return;
    if (have_tape) (void)sh4der_vhs_draw_op(&title_g, 0u, &tape, &tape_f);   /* the picture's green ... */
    else quad(&hdr_fill, 0.0f, 0.0f, 640.0f, 480.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xff000000u | CV_ART_BAND);
}

static void run_hud(const cv_game_t *g) {
    const cv_run_t *r = &g->run;
    float part;
    const unsigned zone = cv_zone_of(r->s, &part);
    char s[32];
    unsigned i;

    snprintf(s, sizeof s, "%lu", (unsigned long)cv_score(r));
    text(28.0f, 26.0f, 3u, s, CV_C_TEXT);
    rect(218.0f, 28.0f, 422.0f, 40.0f, 0x80100818u);
    for (i = 0; i < CV_PLANETS; i++) {      /* one part per planet, filled as far as the craft has come */
        const float x0 = 220.0f + 40.0f * (float)i, fill = i < zone ? 1.0f : i == zone ? part : 0.0f;

        rect(x0 + 1.0f, 30.0f, x0 + 39.0f, 38.0f, 0x50000000u | cv_planet[i].near.c);
        if (fill > 0.0f) quad(&hdr_rect, x0 + 1.0f, 30.0f, x0 + 1.0f + 38.0f * fill, 38.0f, CV_Z_PANEL + 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xff000000u | cv_planet[i].near.c);
    }
    if (r->lap) { snprintf(s, sizeof s, "LAP %u", r->lap + 1u); text(432.0f, 27.0f, 2u, s, CV_C_TEXT); }
    snprintf(s, sizeof s, "%u", (unsigned)(r->v * 3.6f));
    text_right(612.0f, 388.0f, 4u, s, CV_C_TEXT);
    text_right(612.0f, 422.0f, 2u, "KM/H", CV_C_DIM);
    if (g->state == CV_ST_RUN) {
        if (g->banner_t < CV_HUD_BANNER_S) { snprintf(s, sizeof s, "+%u", (unsigned)r->ext); text_mid(150.0f, 6u, s, CV_C_GOLD); }
        else if (r->time_left < CV_HUD_LAST_S) { snprintf(s, sizeof s, "%u", (unsigned)(r->time_left + 0.99f)); text_mid(84.0f, 6u, s, CV_C_TEXT); }
        if (g->paused) {
            static const char *const line[3] = { "RESUME", "EXIT TO TITLE", "EXIT TO MENU" };
            const unsigned lines = g->from_menu ? 3u : 2u;
            unsigned i;

            rect(170.0f, 150.0f, 470.0f, 210.0f + 34.0f * (float)lines, 0xc0080410u);
            text_mid(162.0f, 5u, "PAUSED", CV_C_TEXT);
            for (i = 0; i < lines; i++) text_mid(214.0f + 34.0f * (float)i, 3u, line[i], (int)i == g->pause_pick ? CV_C_GOLD : CV_C_DIM);
        }
    } else {
        text_mid(170.0f, 7u, "TIME UP", CV_C_GOLD);
        snprintf(s, sizeof s, "%lu", (unsigned long)cv_score(r));
        text_mid(240.0f, 4u, s, CV_C_TEXT);
    }
    if (cv_pads.pad[g->driver].held & CONT_Y) {
        snprintf(s, sizeof s, "F %.1f  PVR %.1f  V %u  X %u", (double)cv_stats.frame_ms, (double)cv_stats.pvr_ms, cv_stats.verts, cv_stats.full);
        text_right(612.0f, 52.0f, 2u, s, CV_C_DIM);
    }
}

void cv_hud_draw_tr(const cv_game_t *g) {
    char s[32];

    switch (g->state) {
    case CV_ST_TITLE:
        if (have_tape) (void)sh4der_vhs_draw_tr(&title_g, 0u, &tape, &tape_f, &tape_hdr);   /* ... its red and blue, the wear */
        else logo(18.0f, 22.0f, 372.0f);    /* the logo is in the picture; without the picture it is drawn alone */
        if (g->table.count) table(56.0f, 362.0f, 2u, &g->table);
        if (g->choice < 0) text(380.0f, 384.0f, 3u, "PRESS START", CV_C_GOLD);
        else {
            text(380.0f, 372.0f, 3u, "START RACE", g->choice == CV_PICK_RACE ? CV_C_GOLD : CV_C_DIM);
            text(380.0f, 402.0f, 3u, "MAIN MENU", g->choice == CV_PICK_MENU ? CV_C_GOLD : CV_C_DIM);
        }
        save_line(380.0f, 438.0f, &g->table);
        break;
    case CV_ST_DEMO:
        logo(18.0f, 18.0f, 220.0f);
        text_mid(404.0f, 3u, "PRESS START", CV_C_GOLD);
        break;
    case CV_ST_RUN:
    case CV_ST_OVER:
        run_hud(g);
        break;
    default:                                /* the initials, and the save */
        rect(0.0f, 0.0f, 640.0f, 480.0f, 0xa0080410u);
        if (g->state == CV_ST_SAVING) { text_mid(200.0f, 5u, "SAVING", CV_C_TEXT); break; }
        text_mid(96.0f, 4u, "NEW HIGH SCORE", CV_C_GOLD);
        {
            const float x0 = 320.0f - 84.0f;
            unsigned i;

            for (i = 0; i < 3u; i++) {
                const char c[2] = { g->initials[i], 0 };

                text(x0 + 56.0f * (float)i + 0.5f * (48.0f - text_w(c, 8u)), 170.0f, 8u, c, CV_C_TEXT);
                if (i == g->cursor) quad(&hdr_rect, x0 + 56.0f * (float)i, 232.0f, x0 + 56.0f * (float)i + 48.0f, 238.0f, CV_Z_TEXT, 0.0f, 0.0f, 0.0f, 0.0f, CV_C_GOLD);
            }
        }
        snprintf(s, sizeof s, "%lu", (unsigned long)g->final_score);
        text_mid(270.0f, 4u, s, CV_C_TEXT);
    }
    if (have_credit) ph_credit_draw();
}

void cv_hud_fini(void) {
    if (have_tape) sh4der_ca_shutdown(&title_g);
    have_tape = 0;
    if (tex_atlas) pvr_mem_free(tex_atlas);
    if (tex_logo) pvr_mem_free(tex_logo);
    tex_atlas = tex_logo = NULL;
    if (have_credit) ph_credit_free();
    have_credit = 0;
}

int cv_hud_init(void) {
    const char *set = CV_GLYPHS;
    pvr_poly_cxt_t cxt;
    unsigned i, x, y;

    memset(atlas, 0, sizeof atlas);
    for (i = 0; set[i] && i < 64u; i++) {   /* each letter into its own 8 x 8 cell, with its outline */
        const char one[2] = { set[i], 0 };
        uint16_t cell[CV_CELL * CV_CELL];
        const unsigned used = ph_font_text(cell, CV_CELL, CV_CELL, one, CV_INK, CV_EDGE);

        glyph_w[i] = (uint8_t)(used >= 2u ? used - 2u : 2u);
        if (!used) continue;
        for (y = 0; y < CV_CELL; y++)
            for (x = 0; x < CV_CELL; x++) atlas[((i / 16u) * CV_CELL + y) * CV_ATLAS_W + (i % 16u) * CV_CELL + x] = cell[y * CV_CELL + x];
    }
    have_credit = ph_credit_init();
    tex_atlas = pvr_mem_malloc(sizeof atlas);
    tex_logo = pvr_mem_malloc(sizeof cv_art_logo);
    if (!tex_atlas) { cv_hud_fini(); return 0; }
    pvr_txr_load(atlas, tex_atlas, sizeof atlas);
    if (tex_logo) pvr_txr_load(cv_art_logo, tex_logo, sizeof cv_art_logo);
    memset(&title_g, 0, sizeof title_g);    /* the title picture as a frame texture, for the tape wobble */
    have_tape = sh4der_ca_setup(&title_g, 0, 1);
    if (have_tape) {
        pvr_txr_load(cv_art_title, title_g.tex[0], sizeof cv_art_title);
        sh4der_vhs_init(&tape, 640.0f, 480.0f);
        sh4der_vhs_headers(&tape_hdr);
    } else {
        printf("convoydash: no video memory for the title picture (%u KB short)\n", title_g.short_kb);
    }

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, CV_ATLAS_W, CV_ATLAS_H, tex_atlas, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_text, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_rect, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_fill, &cxt);
    if (tex_logo) {
        pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, CV_ART_LOGO_W, CV_ART_LOGO_H, tex_logo, PVR_FILTER_BILINEAR);
        cxt.gen.culling = PVR_CULLING_NONE;
        cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
        pvr_poly_compile(&hdr_logo, &cxt);
    }
    return sh4der_poly_hdr_ok((const uint32_t *)&hdr_text) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_rect) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_fill);
}
