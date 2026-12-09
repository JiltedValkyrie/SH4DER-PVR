/* SH4DER-PVR demo: the pixel font of the PVR hacks disc: the credit line and the scene names

   demo/pvrhacks/ph_credit.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   A small, chunky pixel font of its own (4 x 5 pixels per letter), one cream colour with a dark outline. It draws two
   things, both in this font:

   - the credit line, "SH4DER-PVR by Jilted Valkyrie (2026)", centred at the bottom of every screen, inside the safe area
     (y 446 to 460, under the key bar). Drawn at 2 screen pixels a texel;
   - the scene's name, at the top left of a scene while its technical breakdowns are off (ph_title_*). Drawn at 3 screen
     pixels a texel.

   The credit line is drawn into a 256 x 8 ARGB4444 texture once, at load (4 KB of video memory); each frame it is one
   point-sampled quad in the translucent list, so there is no text work per frame. The result pages, drawn by the SH-4
   into the frame buffer, get the same letters through ph_credit_blit.

   The scene names are drawn into one 128 x 128 ARGB4444 texture at load, one 8-row cell a name (up to 16 names), so each
   frame a name is one point-sampled quad.

   Use: ph_credit_init() after pvr_init (0: no video memory, nothing is drawn); ph_credit_draw() inside an open
   translucent list, after everything else; ph_credit_free() before pvr_shutdown; ph_credit_blit(fb, 640) on a
   640 x 480 RGB565 frame buffer. ph_title_init(names, n) after pvr_init (0: no video memory or a letter has no glyph);
   ph_title_draw(i, x, y) inside an open translucent list; ph_title_free() before pvr_shutdown.
   ph_credit_text and ph_title_raster are the plain part, which a host test runs. */

#ifndef PH_CREDIT_H
#define PH_CREDIT_H

#include <stdint.h>
#include <string.h>

#define PH_CREDIT_TEXT    "SH4DER-PVR by Jilted Valkyrie (2026)"
#define PH_CREDIT_TW      256u                  /* the texture's width and height */
#define PH_CREDIT_TH      8u
#define PH_CREDIT_SCALE   2u                    /* screen pixels per texel */
#define PH_CREDIT_Y       446u                  /* the line's top on screen; its bottom is 14 pixels lower */
#define PH_CREDIT_Z       20.0f                 /* in front of every overlay */
#define PH_CREDIT_INK     0xffecu               /* ARGB4444: cream */
#define PH_CREDIT_EDGE    0xf102u               /* ARGB4444: the outline, near black purple */
#define PH_CREDIT_INK565  0xf739u               /* the same two in RGB565, for the frame buffer */
#define PH_CREDIT_EDGE565 0x1064u

#define PH_TITLE_TW     128u                    /* the title picture: 128 x 128 texels (the PVR takes powers of two only) */
#define PH_TITLE_CELL   8u                      /* texel rows a name takes: one cell */
#define PH_TITLE_MAX    16u                     /* cells in the picture */
#define PH_TITLE_TH     (PH_TITLE_CELL * PH_TITLE_MAX)
#define PH_TITLE_SCALE  3u                      /* screen pixels per texel */
#define PH_TITLE_Z      19.0f

/* the font: each letter 5 rows of 1 to 5 columns, '#' ink; a letter is as wide as its ink, then one column of space.
   Capitals, lower case, figures and the signs . , ; : ' ` " ! ? / + - ( ); no two letters share a picture. */
static const struct { char c; const char *row[5]; } ph_credit_font[] = {
    { 'A', { ".##.", "#..#", "####", "#..#", "#..#" } }, { 'B', { "###.", "#..#", "###.", "#..#", "###." } },
    { 'C', { ".###", "#...", "#...", "#...", ".###" } }, { 'D', { "###.", "#..#", "#..#", "#..#", "###." } },
    { 'E', { "####", "#...", "###.", "#...", "####" } }, { 'F', { "####", "#...", "###.", "#...", "#..." } },
    { 'G', { ".###", "#...", "#.##", "#..#", ".###" } }, { 'H', { "#..#", "#..#", "####", "#..#", "#..#" } },
    { 'I', { "###", ".#.", ".#.", ".#.", "###" } }, { 'J', { ".###", "...#", "...#", "#..#", ".##." } },
    { 'K', { "#..#", "#.#.", "##..", "#.#.", "#..#" } }, { 'L', { "#...", "#...", "#...", "#...", "####" } },
    { 'M', { "#...#", "##.##", "#.#.#", "#...#", "#...#" } }, { 'N', { "#..#", "##.#", "#.##", "#..#", "#..#" } },
    { 'O', { ".##.", "#..#", "#..#", "#..#", ".##." } }, { 'P', { "###.", "#..#", "###.", "#...", "#..." } },
    { 'Q', { ".##.", "#..#", "#..#", "#.##", ".###" } }, { 'R', { "###.", "#..#", "###.", "#.#.", "#..#" } },
    { 'S', { ".###", "#...", ".##.", "...#", "###." } }, { 'T', { "####", ".##.", ".##.", ".##.", ".##." } },
    { 'U', { "#..#", "#..#", "#..#", "#..#", ".##." } }, { 'V', { "#..#", "#..#", "#..#", ".##.", ".##." } },
    { 'W', { "#...#", "#...#", "#.#.#", "##.##", "#...#" } }, { 'X', { "#...#", ".#.#.", "..#..", ".#.#.", "#...#" } },
    { 'Y', { "#..#", "#..#", ".##.", ".##.", ".##." } }, { 'Z', { "####", "..#.", ".#..", "#...", "####" } },
    { '0', { ".##.", "#.##", "##.#", "#..#", ".##." } }, { '1', { ".#.", "##.", ".#.", ".#.", "###" } },
    { '2', { "###.", "...#", ".##.", "#...", "####" } }, { '3', { "###.", "...#", ".##.", "...#", "###." } },
    { '4', { "#..#", "#..#", "####", "...#", "...#" } }, { '5', { "####", "#...", "###.", "...#", "###." } },
    { '6', { ".##.", "#...", "###.", "#..#", ".##." } }, { '7', { "####", "...#", "..#.", ".#..", ".#.." } },
    { '8', { ".##.", "#..#", ".##.", "#..#", ".##." } }, { '9', { ".##.", "#..#", ".###", "...#", ".##." } },
    { 'a', { "....", ".###", "#..#", "#..#", ".###" } }, { 'b', { "#...", "#...", "###.", "#..#", "###." } },
    { 'c', { "...", ".##", "#..", "#..", ".##" } }, { 'd', { "...#", "...#", ".###", "#..#", ".###" } },
    { 'e', { "....", ".##.", "####", "#...", ".###" } }, { 'f', { "..#", ".#.", "###", ".#.", ".#." } },
    { 'g', { ".###", "#..#", ".###", "...#", "###." } }, { 'h', { "#...", "#...", "###.", "#..#", "#..#" } },
    { 'i', { "#", ".", "#", "#", "#" } }, { 'j', { "..#", "...", "..#", "..#", "##." } },
    { 'k', { "#...", "#..#", "###.", "#.#.", "#..#" } }, { 'l', { "#.", "#.", "#.", "#.", ".#" } },
    { 'm', { ".....", "##.#.", "#.#.#", "#.#.#", "#.#.#" } }, { 'n', { "...", "##.", "#.#", "#.#", "#.#" } },
    { 'o', { "...", ".#.", "#.#", "#.#", ".#." } }, { 'p', { "...", "##.", "#.#", "##.", "#.." } },
    { 'q', { "...", ".##", "#.#", ".##", "..#" } }, { 'r', { "...", "#.#", "##.", "#..", "#.." } },
    { 's', { "...", ".##", "#..", "..#", "##." } }, { 't', { ".#.", "###", ".#.", ".#.", "..#" } },
    { 'u', { "...", "#.#", "#.#", "#.#", ".##" } }, { 'v', { "...", "#.#", "#.#", "#.#", ".#." } },
    { 'w', { ".....", "#...#", "#.#.#", "#.#.#", ".#.#." } }, { 'x', { "...", "#.#", ".#.", ".#.", "#.#" } },
    { 'y', { "....", "#..#", ".###", "...#", ".##." } }, { 'z', { "....", "####", "..#.", ".#..", "####" } },
    { ' ', { "..", "..", "..", "..", ".." } }, { '-', { "...", "...", "###", "...", "..." } },
    { '(', { ".#", "#.", "#.", "#.", ".#" } }, { ')', { "#.", ".#", ".#", ".#", "#." } },
    { '.', { ".", ".", ".", ".", "#" } }, { ',', { "..", "..", "..", ".#", "#." } },
    { ';', { "..", ".#", "..", ".#", "#." } }, { ':', { ".", "#", ".", "#", "." } },
    { '\'', { "#", "#", ".", ".", "." } }, { '"', { "#.#", "#.#", "...", "...", "..." } },
    { '!', { "#", "#", "#", ".", "#" } }, { '?', { "###.", "...#", ".##.", "....", ".#.." } },
    { '/', { "...#", "..#.", "..#.", ".#..", "#..." } }, { '+', { "...", ".#.", "###", ".#.", "..." } },
    { '`', { "#.", ".#", "..", "..", ".." } },
};

/* the glyph of c, or -1 when the font has none */
static inline int ph_font_find(char c) {
    const unsigned nfont = sizeof ph_credit_font / sizeof ph_credit_font[0];
    unsigned i;

    for (i = 0; i < nfont && ph_credit_font[i].c != c; i++) {}
    return i < nfont ? (int)i : -1;
}

/* the width in texels that ph_font_text gives the first n letters of s (n of 0: all of it), or 0 when a letter has no
   glyph */
static inline unsigned ph_font_width(const char *s, size_t n) {
    unsigned x = 1u;
    size_t k;

    if (!n) n = strlen(s);
    for (k = 0; k < n && s[k]; k++) {
        const int g = ph_font_find(s[k]);

        if (g < 0) return 0u;
        x += (unsigned)strlen(ph_credit_font[g].row[0]) + 1u;
    }
    return x;
}

/* the letters of s into an ARGB4444 picture tw texels wide and th texels high (th at least 7): row 1 .. 5 the letters
   in `ink`, from column 1, one texel of `edge` round the ink, 0 elsewhere. Returns the width used in texels (the last
   letter's space is the right outline's column), or 0 when a letter has no glyph or the text does not fit. */
static inline unsigned ph_font_text(uint16_t *px, unsigned tw, unsigned th, const char *s, uint16_t ink, uint16_t edge) {
    unsigned x = 1u, r, k, w = 0u;
    int i;

    memset(px, 0, tw * th * sizeof px[0]);
    for (; *s; s++) {
        i = ph_font_find(*s);
        if (i < 0) return 0u;
        w = (unsigned)strlen(ph_credit_font[i].row[0]);
        if (x + w + 1u >= tw) return 0u;
        for (r = 0; r < 5u; r++)
            for (k = 0; k < w; k++)
                if (ph_credit_font[i].row[r][k] == '#') px[(r + 1u) * tw + x + k] = ink;
        x += w + 1u;
    }
    for (r = 0; r < th; r++)                        /* the outline: every empty texel next to ink */
        for (k = 0; k < x + 1u; k++) {
            int dy, dx, near = 0;

            if (px[r * tw + k] == ink) continue;
            for (dy = -1; dy <= 1; dy++)
                for (dx = -1; dx <= 1; dx++) {
                    const int yy = (int)r + dy, xx = (int)k + dx;

                    if (yy >= 0 && yy < (int)th && xx >= 0 && xx < (int)tw && px[yy * (int)tw + xx] == ink) near = 1;
                }
            if (near) px[r * tw + k] = edge;
        }
    return x;
}

/* the credit line's colours: cream ink, a near black purple outline */
static inline unsigned ph_credit_text(uint16_t *px, unsigned tw, unsigned th, const char *s) {
    return ph_font_text(px, tw, th, s, PH_CREDIT_INK, PH_CREDIT_EDGE);
}

/* the credit line into an ARGB4444 picture of PH_CREDIT_TW x PH_CREDIT_TH; the width used in texels, or 0 when the
   line does not fit */
static inline unsigned ph_credit_raster(uint16_t *px) {
    return ph_credit_text(px, PH_CREDIT_TW, PH_CREDIT_TH, PH_CREDIT_TEXT);
}

/* the scene names into one picture PH_TITLE_TW x PH_TITLE_TH: name i in cell i (texel rows i * PH_TITLE_CELL on), and its
   width in texels into w[i]. Returns 1 when every name is there; 0 when there are more than PH_TITLE_MAX names, or a name
   does not fit its cell or has a letter with no glyph. */
static inline unsigned ph_title_raster(uint16_t *px, const char *const *names, unsigned n, unsigned *w) {
    unsigned i;

    if (n > PH_TITLE_MAX) return 0u;
    memset(px, 0, PH_TITLE_TW * PH_TITLE_TH * sizeof px[0]);
    for (i = 0; i < n; i++) {
        w[i] = ph_credit_text(px + i * PH_TITLE_CELL * PH_TITLE_TW, PH_TITLE_TW, PH_TITLE_CELL, names[i]);
        if (!w[i]) return 0u;
    }
    return 1u;
}

#ifdef _arch_dreamcast
#include <kos.h>

static struct { pvr_ptr_t tex; pvr_poly_hdr_t hdr; unsigned w; uint16_t px[PH_CREDIT_TW * PH_CREDIT_TH]; } ph_credit;
static struct { pvr_ptr_t tex; pvr_poly_hdr_t hdr; unsigned n, w[PH_TITLE_MAX]; uint16_t px[PH_TITLE_TW * PH_TITLE_TH]; } ph_title;

static inline int ph_credit_init(void) {
    pvr_poly_cxt_t cxt;

    ph_credit.w = ph_credit_raster(ph_credit.px);
    ph_credit.tex = ph_credit.w ? pvr_mem_malloc(sizeof ph_credit.px) : NULL;
    if (!ph_credit.tex) { ph_credit.w = 0u; return 0; }
    pvr_txr_load(ph_credit.px, ph_credit.tex, sizeof ph_credit.px);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, PH_CREDIT_TW, PH_CREDIT_TH,
                     ph_credit.tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.txr.env = PVR_TXRENV_REPLACE;
    pvr_poly_compile(&ph_credit.hdr, &cxt);
    return 1;
}

static inline void ph_credit_free(void) {
    if (ph_credit.tex) pvr_mem_free(ph_credit.tex);
    ph_credit.tex = NULL;
    ph_credit.w = 0u;
}

/* one quad, centred, inside an open translucent list */
static inline void ph_credit_draw(void) {
    const float w = (float)(ph_credit.w * PH_CREDIT_SCALE), x0 = 320.0f - 0.5f * w, y0 = (float)PH_CREDIT_Y;
    const float y1 = y0 + (float)((PH_CREDIT_TH - 1u) * PH_CREDIT_SCALE), u1 = (float)ph_credit.w / (float)PH_CREDIT_TW;
    const float v1 = (float)(PH_CREDIT_TH - 1u) / (float)PH_CREDIT_TH;
    pvr_vertex_t v[4];
    unsigned i;

    if (!ph_credit.w) return;
    pvr_prim(&ph_credit.hdr, sizeof ph_credit.hdr);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x0 + w : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = PH_CREDIT_Z;
        v[i].u = (i & 1u) ? u1 : 0.0f;
        v[i].v = (i & 2u) ? v1 : 0.0f;
        v[i].argb = 0xffffffffu;
        v[i].oargb = 0u;
    }
    pvr_prim(v, sizeof v);
}

/* the scene names onto the video memory, as ph_title_raster puts them; 0 when one does not fit or there is no video
   memory (no name is drawn) */
static inline int ph_title_init(const char *const *names, unsigned n) {
    pvr_poly_cxt_t cxt;

    ph_title.n = 0u;
    if (!ph_title_raster(ph_title.px, names, n, ph_title.w)) return 0;
    ph_title.tex = pvr_mem_malloc(sizeof ph_title.px);
    if (!ph_title.tex) return 0;
    pvr_txr_load(ph_title.px, ph_title.tex, sizeof ph_title.px);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, PH_TITLE_TW, PH_TITLE_TH,
                     ph_title.tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.txr.env = PVR_TXRENV_REPLACE;
    pvr_poly_compile(&ph_title.hdr, &cxt);
    ph_title.n = n;
    return 1;
}

static inline void ph_title_free(void) {
    if (ph_title.tex) pvr_mem_free(ph_title.tex);
    ph_title.tex = NULL;
    ph_title.n = 0u;
}

/* name i with its top-left corner at (x, y) on screen, one quad inside an open translucent list; nothing when there is
   no picture or no such name */
static inline void ph_title_draw(unsigned i, float x, float y) {
    pvr_vertex_t v[4];
    unsigned k, top;
    float w, h, u1, v0, v1;

    if (!ph_title.tex || i >= ph_title.n) return;
    top = i * PH_TITLE_CELL;
    w = (float)(ph_title.w[i] * PH_TITLE_SCALE);
    h = (float)((PH_TITLE_CELL - 1u) * PH_TITLE_SCALE);
    u1 = (float)ph_title.w[i] / (float)PH_TITLE_TW;
    v0 = (float)top / (float)PH_TITLE_TH;
    v1 = (float)(top + PH_TITLE_CELL - 1u) / (float)PH_TITLE_TH;
    pvr_prim(&ph_title.hdr, sizeof ph_title.hdr);
    for (k = 0; k < 4u; k++) {
        v[k].flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[k].x = (k & 1u) ? x + w : x;
        v[k].y = (k & 2u) ? y + h : y;
        v[k].z = PH_TITLE_Z;
        v[k].u = (k & 1u) ? u1 : 0.0f;
        v[k].v = (k & 2u) ? v1 : v0;
        v[k].argb = 0xffffffffu;
        v[k].oargb = 0u;
    }
    pvr_prim(v, sizeof v);
}
#endif

/* the same line drawn by the SH-4 into an RGB565 frame buffer of 640 x 480 with `stride` pixels per row */
static inline void ph_credit_blit(uint16_t *fb, unsigned stride) {
    static uint16_t px[PH_CREDIT_TW * PH_CREDIT_TH];
    const unsigned w = ph_credit_raster(px), x0 = 320u - w * PH_CREDIT_SCALE / 2u;
    unsigned r, k, a, b;

    if (!w) return;
    for (r = 0; r + 1u < PH_CREDIT_TH; r++)
        for (k = 0; k < w; k++) {
            const uint16_t c = px[r * PH_CREDIT_TW + k];

            if (!c) continue;
            for (a = 0; a < PH_CREDIT_SCALE; a++)
                for (b = 0; b < PH_CREDIT_SCALE; b++)
                    fb[(PH_CREDIT_Y + r * PH_CREDIT_SCALE + a) * stride + x0 + k * PH_CREDIT_SCALE + b] = c == PH_CREDIT_INK ? PH_CREDIT_INK565 : PH_CREDIT_EDGE565;
        }
}

#endif /* PH_CREDIT_H */
