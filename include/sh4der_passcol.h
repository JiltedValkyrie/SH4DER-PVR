/*
   ██████╗  █████╗ ███████╗███████╗ ██████╗ ██████╗ ██╗
   ██╔══██╗██╔══██╗██╔════╝██╔════╝██╔════╝██╔═══██╗██║
   ██████╔╝███████║███████╗███████╗██║     ██║   ██║██║
   ██╔═══╝ ██╔══██║╚════██║╚════██║██║     ██║   ██║██║
   ██║     ██║  ██║███████║███████║╚██████╗╚██████╔╝███████╗
   ╚═╝     ╚═╝  ╚═╝╚══════╝╚══════╝ ╚═════╝ ╚═════╝ ╚══════╝

   SH4DER-PVR: pass colours (a debugging view: every tagged draw shown in its own flat colour, so a wrong order, a gap
   or a pass that never drew shows at a glance, and a pixel read back gives the draw's number exactly)

   sh4der_passcol.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: tags 1, 2, 3 .. for a frame's passes in the order they are drawn, the ID view switched by one button,
               dithering off and the cleared colour black while the view is on (sh4der_passcol_screen)
   Do:         keep tags small (the first seven are red, green, yellow, blue, magenta, cyan and grey); tag every draw a
               frame sends, so nothing shows its own colours; read the frame back only after its render is done
   Do not:     read IDs back with dithering on, from a 1555 or 4444 picture, or through fog, a modifier volume or a
               blend that mixes; ship a build for players with the view reachable (SH4DER_PASSCOL_ENABLE 0 removes it)
   See:        wiki/effects/passcol.md (settings, human guide), README.md "The passcol helper"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_passcol.h
    \brief   Pass colours: each draw a game tags with a small number is sent, while the view is on, in a flat colour made
             from that number, and a pixel of the finished picture gives the number back.

    How it works. The frame is packed into 16-bit RGB565 words: 5 bits of red, 6 of green, 5 of blue. With dithering
    off each 8-bit channel is cut to its top bits, so a colour whose top bits spell a 16-bit word reads back as exactly
    that word. A tag (the ID) is a number from 1 to SH4DER_PASSCOL_ID_MAX; its bits are dealt out to the word's channels
    from the top bit down (ID bit 0 to red's top bit, bit 1 to green's, bit 2 to blue's, bit 3 to red's second, and so
    on), so small IDs differ in the bright bits and are easy to tell apart on screen. The colour's lower bits sit in the
    middle of each step, so a drift inside the chip of one level in green, or up to three in red and blue, still reads
    back as the same word.

    How many IDs. One 565 word holds 65,536 values. Word 0 (black) is "nothing drawn", the cleared colour; word 65,535
    (white) is kept for text and markers drawn over the view. That leaves 65,534 IDs, 1 to SH4DER_PASSCOL_ID_MAX. A tag
    of 0 means "not tagged": the draw is sent as it is. A tag over the limit is refused and drawn white, so it can never
    read back as another draw's ID.

    The views (a number the game keeps and changes at run time):
      SH4DER_PASSCOL_OFF     every draw as it is; each call returns its input and costs one compare.
      SH4DER_PASSCOL_IDS     every tagged draw in its ID colour; the frontmost draw wins each pixel.
      SH4DER_PASSCOL_LAYERS  every tagged draw adds one step of grey: a pixel's brightness counts the translucent
                             layers over it (the opaque list counts one, because the PVR shades only its frontmost pixel).

    Use.
      1. At load: keep each draw's polygon context (pvr_poly_cxt_t) as well as its compiled header.
      2. When the view changes, between frames: sh4der_passcol_screen(view, the game's own dithering and cleared
         colour).
      3. Each frame, for each draw: sh4der_passcol_header(view, &cxt, &own, &scratch, &form) gives the header to send
         (the game's own when the view is off); then sh4der_passcol_vertex or sh4der_passcol_recs puts the tag's colour
         in the vertices with that form. Records the game keeps from frame to frame must be copied first: the call
         writes their colour words.
      4. To read the view: after the render, sh4der_passcol_id_of on a pixel of the frame buffer or a render target
         (sh4der_passcol_id_of_rgb for a 24 or 32-bit picture), sh4der_passcol_census for a legend of what is on
         screen, sh4der_passcol_layers_of in the layer view.

    Textured draws. A texture's colour would change the ID, so the header drops the texture (form SH4DER_PASSCOL_FLAT)
    and the polygon shows its whole outline in the ID colour. A punch-through polygon gets its shape from its texture's
    alpha, so it keeps the texture (form SH4DER_PASSCOL_SHAPE): the vertex colour becomes black, which the texture
    multiplies to nothing, and the ID goes in the offset colour, which is added after the texture. A punch-through
    draw with 16-bit texture coordinates keeps its colour words one place earlier than the record type, so it is drawn
    FLAT instead.

    Draws the view leaves as they are: colours sent as floats or intensities, and a modifier volume in its
    two-parameter mode. They keep their own colours, which read back as IDs that do not exist.

    No allocation, no globals. The plain part has no maths: it builds and runs on a host.

    Maturity: wiki/features.md
    The effect: a debugging view, not an effect: the frame as flat blocks of colour, one per pass or object.
    Typical use: finding which pass drew a pixel, a pass that never drew, a wrong draw order, a gap between pieces, too
             many translucent layers.
    Use it for: a view a game switches on with a button, and checks that read the frame back and compare IDs.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_PASSCOL_H
#define SH4DER_PASSCOL_H

#include <stdint.h>
#include "sh4der_sqsend.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#include <dc/video.h>
#endif

#ifndef SH4DER_PASSCOL_ENABLE
#define SH4DER_PASSCOL_ENABLE      1       /**< \brief 0 compiles the view out: every call returns its input, no compare. */
#endif
#ifndef SH4DER_PASSCOL_LAYER_STEP
#define SH4DER_PASSCOL_LAYER_STEP  16u     /**< \brief Red and blue added per layer in the layer view: 8, 16 or 32. */
#endif
#define SH4DER_PASSCOL_ID_MAX      65534u  /**< \brief The largest ID: a 565 word less black and white. */
#define SH4DER_PASSCOL_NOTHING     0x0000u /**< \brief The word of a pixel nothing drew on (the cleared colour, black). */
#define SH4DER_PASSCOL_MARKER      0xffffu /**< \brief The word kept for text and markers over the view (white). */
#define SH4DER_PASSCOL_LEGEND_MAX  16u     /**< \brief Rows a census can hold. */
#define SH4DER_PASSCOL_TEXT        20u     /**< \brief Bytes of a legend row's text, the end included. */

#if SH4DER_PASSCOL_LAYER_STEP != 8u && SH4DER_PASSCOL_LAYER_STEP != 16u && SH4DER_PASSCOL_LAYER_STEP != 32u
#error "SH4DER_PASSCOL_LAYER_STEP must be 8, 16 or 32"
#endif

/** \brief The layers the layer view can count before the grey saturates: 31, 15 or 7. */
#define SH4DER_PASSCOL_LAYERS_MAX  (31u / (SH4DER_PASSCOL_LAYER_STEP >> 3))
/** \brief One layer's colour: a grey of SH4DER_PASSCOL_LAYER_STEP in each channel. */
#define SH4DER_PASSCOL_LAYER_ARGB  (0xff000000u | (SH4DER_PASSCOL_LAYER_STEP << 16) | (SH4DER_PASSCOL_LAYER_STEP << 8) | SH4DER_PASSCOL_LAYER_STEP)

/** \brief The views. */
enum {
    SH4DER_PASSCOL_OFF,                 /**< \brief Every draw as it is. */
    SH4DER_PASSCOL_IDS,                 /**< \brief Every tagged draw in its ID colour. */
    SH4DER_PASSCOL_LAYERS,              /**< \brief Every tagged draw adds one step of grey. */
    SH4DER_PASSCOL_VIEWS
};

/** \brief How a draw's vertices carry the colour (sh4der_passcol_cxt's answer). 0 means the draw is left as it is. */
enum {
    SH4DER_PASSCOL_FLAT = 1,            /**< \brief No texture: the vertex colour is the view's colour, the offset colour 0. */
    SH4DER_PASSCOL_SHAPE                /**< \brief Texture kept for its alpha: the vertex colour black, the offset colour the view's. */
};

/** \brief One row of a legend: an ID on screen, its colour and how many pixels it holds. */
typedef struct {
    uint16_t id;
    uint16_t word;                      /**< \brief The 565 word the ID reads back as. */
    uint32_t argb;                      /**< \brief The colour to draw its swatch in. */
    uint32_t pixels;
} sh4der_passcol_row_t;

/** \brief What a census found: up to SH4DER_PASSCOL_LEGEND_MAX IDs, most pixels first, and the pixels it could not list. */
typedef struct {
    sh4der_passcol_row_t row[SH4DER_PASSCOL_LEGEND_MAX];
    unsigned n;                         /**< \brief Rows filled. */
    uint32_t nothing;                   /**< \brief Pixels nothing drew on (black). */
    uint32_t marker;                    /**< \brief Pixels of text and markers (white). */
    uint32_t other;                     /**< \brief Pixels of IDs past the last row. */
} sh4der_passcol_census_t;

/** \brief 1 for a tag that has an ID colour (1 to SH4DER_PASSCOL_ID_MAX). */
static inline int sh4der_passcol_tag_ok(unsigned tag) {
    return tag >= 1u && tag <= SH4DER_PASSCOL_ID_MAX;
}

/* Where ID bit i lands in the 565 word: red, green and blue in turn, each from its top bit down. */
static inline unsigned sh4der_passcol_deal_(unsigned i) {
    static const uint8_t to[16] = { 15, 10, 4, 14, 9, 3, 13, 8, 2, 12, 7, 1, 11, 6, 0, 5 };

    return to[i & 15u];
}

/** \brief The 565 word an ID reads back as (0 .. 65,535 in, the same range out; an ID over 65,535 gives the marker). */
static inline uint16_t sh4der_passcol_word(unsigned id) {
    unsigned i, w = 0u;

    if (id > 0xffffu) return (uint16_t)SH4DER_PASSCOL_MARKER;
    for (i = 0; i < 16u; i++) w |= ((id >> i) & 1u) << sh4der_passcol_deal_(i);
    return (uint16_t)w;
}

/** \brief The ID a read-back 565 pixel stands for: SH4DER_PASSCOL_NOTHING for black, SH4DER_PASSCOL_MARKER for
    white, otherwise the tag of the draw that won the pixel. */
static inline unsigned sh4der_passcol_id_of(uint16_t px) {
    unsigned i, id = 0u;

    for (i = 0; i < 16u; i++) id |= (((unsigned)px >> sh4der_passcol_deal_(i)) & 1u) << i;
    return id;
}

/** \brief An 8-bit colour (0xRRGGBB) packed as the frame packs it with dithering off: each channel cut to its top bits. */
static inline uint16_t sh4der_passcol_565(uint32_t rgb) {
    return (uint16_t)((((rgb >> 16) & 255u) >> 3) << 11 | (((rgb >> 8) & 255u) >> 2) << 5 | ((rgb & 255u) >> 3));
}

/** \brief The ID of a pixel read from a 24 or 32-bit picture (0xRRGGBB, any top byte). */
static inline unsigned sh4der_passcol_id_of_rgb(uint32_t rgb) {
    return sh4der_passcol_id_of(sh4der_passcol_565(rgb));
}

/** \brief The opaque vertex colour (0xffRRGGBB) of an ID: its word's bits on top of each channel, the middle of the
    step below them. 0 (never a colour, its alpha is 0) for an ID over 65,535. */
static inline uint32_t sh4der_passcol_colour(unsigned id) {
    unsigned w;

    if (id > 0xffffu) return 0u;
    w = sh4der_passcol_word(id);
    return 0xff000000u | ((((w >> 11) & 31u) << 3 | 4u) << 16) | ((((w >> 5) & 63u) << 2 | 2u) << 8) | ((w & 31u) << 3 | 4u);
}

/** \brief A draw's vertex colour in a view: `own` when the view is off or unknown, or the tag is 0; the tag's ID colour
    in the ID view (white for a tag over the limit); one layer's grey in the layer view. */
static inline uint32_t sh4der_passcol_argb(unsigned view, unsigned tag, uint32_t own) {
#if SH4DER_PASSCOL_ENABLE
    if (view == SH4DER_PASSCOL_OFF || tag == 0u) return own;
    if (view == SH4DER_PASSCOL_IDS) return sh4der_passcol_colour(sh4der_passcol_tag_ok(tag) ? tag : SH4DER_PASSCOL_MARKER);
    if (view == SH4DER_PASSCOL_LAYERS) return SH4DER_PASSCOL_LAYER_ARGB;
#else
    (void)view; (void)tag;
#endif
    return own;
}

/** \brief Put the view's colour in one vertex's base (`argb`) and offset (`oargb`) colours for a header's `form`.
    Changes nothing when the view leaves the draw as it is, or the form is 0. */
static inline void sh4der_passcol_vertex(unsigned view, unsigned form, unsigned tag, uint32_t *argb, uint32_t *oargb) {
#if SH4DER_PASSCOL_ENABLE
    uint32_t c;

    if (view == SH4DER_PASSCOL_OFF || tag == 0u || form == 0u) return;
    c = sh4der_passcol_argb(view, tag, 0u);
    if (c == 0u) return;
    if (form == SH4DER_PASSCOL_SHAPE) {
        *argb = 0xff000000u;            /* the texture times black: nothing */
        *oargb = c & 0x00ffffffu;       /* added after the texture */
    } else if (form == SH4DER_PASSCOL_FLAT) {
        *argb = c;
        *oargb = 0u;
    }
#else
    (void)view; (void)form; (void)tag; (void)argb; (void)oargb;
#endif
}

/** \brief sh4der_passcol_vertex over `n` records (KallistiOS's pvr_vertex_t has the same layout). The records' colour
    words are written: send a copy of records the game keeps from frame to frame. */
static inline void sh4der_passcol_recs(unsigned view, unsigned form, unsigned tag, sh4der_sqsend_rec_t *rec, unsigned n) {
#if SH4DER_PASSCOL_ENABLE
    unsigned i;

    if (view == SH4DER_PASSCOL_OFF || tag == 0u || form == 0u) return;
    for (i = 0; i < n; i++) sh4der_passcol_vertex(view, form, tag, &rec[i].argb, &rec[i].oargb);
#else
    (void)view; (void)form; (void)tag; (void)rec; (void)n;
#endif
}

/** \brief The layer view's count at a read-back pixel: 0 where nothing drew, up to SH4DER_PASSCOL_LAYERS_MAX (which
    means that many or more). */
static inline unsigned sh4der_passcol_layers_of(uint16_t px) {
    return ((unsigned)px & 31u) / (SH4DER_PASSCOL_LAYER_STEP >> 3);
}

/** \brief A legend of the IDs in a read-back 565 picture of `w` x `h` pixels, `stride` pixels from one row to the next:
    up to SH4DER_PASSCOL_LEGEND_MAX rows, most pixels first (the lower ID first on a tie). Returns the rows filled. */
static inline unsigned sh4der_passcol_census(const uint16_t *px, unsigned w, unsigned h, unsigned stride, sh4der_passcol_census_t *out) {
    unsigned x, y, k;

    out->n = 0u;
    out->nothing = out->marker = out->other = 0u;
    if (!px || stride < w) return 0u;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            const uint16_t p = px[y * stride + x];

            if (p == SH4DER_PASSCOL_NOTHING) { out->nothing++; continue; }
            if (p == SH4DER_PASSCOL_MARKER) { out->marker++; continue; }
            for (k = 0; k < out->n && out->row[k].word != p; k++) {}
            if (k < out->n) {
                out->row[k].pixels++;
            } else if (out->n < SH4DER_PASSCOL_LEGEND_MAX) {
                out->row[out->n].word = p;
                out->row[out->n].pixels = 1u;
                out->n++;
            } else {
                out->other++;
            }
        }
    for (k = 0; k < out->n; k++) {
        out->row[k].id = (uint16_t)sh4der_passcol_id_of(out->row[k].word);
        out->row[k].argb = sh4der_passcol_colour(out->row[k].id);
    }
    for (k = 1; k < out->n; k++) {      /* most pixels first, the lower ID first on a tie */
        const sh4der_passcol_row_t r = out->row[k];
        unsigned j = k;

        while (j > 0u && (out->row[j - 1u].pixels < r.pixels || (out->row[j - 1u].pixels == r.pixels && out->row[j - 1u].id > r.id))) {
            out->row[j] = out->row[j - 1u];
            j--;
        }
        out->row[j] = r;
    }
    return out->n;
}

/* Write `v` right-aligned in `width` places at `s`. */
static inline void sh4der_passcol_put_(char *s, unsigned width, uint32_t v) {
    unsigned i = width;

    do { s[--i] = (char)('0' + v % 10u); v /= 10u; } while (v && i);
    while (i) s[--i] = ' ';
}

/** \brief A legend row's text, "ID nnnnn  pppppp px" (19 characters and the end), for the program to draw beside a
    swatch of the row's colour. A count over 999,999 is shown as 999999. */
static inline void sh4der_passcol_row_text(const sh4der_passcol_row_t *r, char out[SH4DER_PASSCOL_TEXT]) {
    out[0] = 'I'; out[1] = 'D'; out[2] = ' ';
    sh4der_passcol_put_(out + 3, 5u, r->id);
    out[8] = ' '; out[9] = ' ';
    sh4der_passcol_put_(out + 10, 6u, r->pixels > 999999u ? 999999u : r->pixels);
    out[16] = ' '; out[17] = 'p'; out[18] = 'x'; out[19] = '\0';
}

#ifdef _arch_dreamcast
/** \brief Turn a polygon context into the view's form, before pvr_poly_compile. Returns the form for the vertices
    (SH4DER_PASSCOL_FLAT or SH4DER_PASSCOL_SHAPE), or 0 and changes nothing when the view is off, or when the
    context's colour words cannot carry a packed colour (colours as floats or intensities, or a modifier volume in its
    two-parameter mode, whose vertices hold two colour sets). Fog and the offset colour go off, shading goes flat, a
    cheap-shadow modifier volume stops darkening the draw, depth and culling stay the game's. A punch-through context
    with a texture and 32-bit texture coordinates keeps the texture for its alpha (SHAPE); every other texture is
    dropped (FLAT: with 16-bit coordinates the colour words sit one place earlier, so SHAPE's words would land wrong).
    The blend is ONE and ZERO in the ID view, ONE and ONE on the translucent list in the layer view. */
static inline unsigned sh4der_passcol_cxt(pvr_poly_cxt_t *cxt, unsigned view) {
    unsigned form = SH4DER_PASSCOL_FLAT;

    if (!SH4DER_PASSCOL_ENABLE || !cxt || (view != SH4DER_PASSCOL_IDS && view != SH4DER_PASSCOL_LAYERS)) return 0u;
    if (cxt->fmt.color != PVR_CLRFMT_ARGBPACKED || (cxt->fmt.modifier && cxt->gen.modifier_mode)) return 0u;
    cxt->fmt.modifier = false;          /* a cheap shadow would darken the colour inside its volume */
    if (cxt->txr.enable && cxt->list_type == PVR_LIST_PT_POLY && !cxt->fmt.uv) {
        form = SH4DER_PASSCOL_SHAPE;
        cxt->txr.env = PVR_TXRENV_MODULATE;
        cxt->txr.alpha = false;         /* false keeps the texture's alpha */
        cxt->gen.specular = true;       /* the offset colour on */
    } else {
        cxt->txr.enable = false;        /* untextured, the chip reads the colour from the record's argb word */
        cxt->fmt.uv = false;
        cxt->gen.specular = false;
    }
    cxt->gen.fog_type = PVR_FOG_DISABLE;
    cxt->gen.fog_type2 = PVR_FOG_DISABLE;
    cxt->gen.shading = false;           /* flat */
    cxt->blend.src = PVR_BLEND_ONE;
    cxt->blend.dst = view == SH4DER_PASSCOL_LAYERS && cxt->list_type == PVR_LIST_TR_POLY ? PVR_BLEND_ONE : PVR_BLEND_ZERO;
    cxt->blend.src_enable = false;
    cxt->blend.dst_enable = false;
    return form;
}

/** \brief The header to send for one draw: `own` when the view is off or the context is refused (`*form` 0), else the
    context turned into the view's form and compiled into `scratch` (`*form` its form). Costs one compare when off. */
static inline const pvr_poly_hdr_t *sh4der_passcol_header(unsigned view, const pvr_poly_cxt_t *cxt, const pvr_poly_hdr_t *own,
                                                          pvr_poly_hdr_t *scratch, unsigned *form) {
    pvr_poly_cxt_t c;
    unsigned f;

    *form = 0u;
    if (!SH4DER_PASSCOL_ENABLE || view == SH4DER_PASSCOL_OFF || !cxt) return own;
    c = *cxt;
    f = sh4der_passcol_cxt(&c, view);
    if (!f) return own;
    pvr_poly_compile(scratch, &c);
    *form = f;
    return scratch;
}

/** \brief Set the screen for a view, between frames (no render running): on, dithering off and the cleared colour
    black; off, the game's own dithering (`dither` 1 or 0) and cleared colour (r, g, b, 0 .. 1) given back. With
    SH4DER_PASSCOL_ENABLE 0 it does nothing. */
static inline void sh4der_passcol_screen(unsigned view, int dither, float r, float g, float b) {
#if SH4DER_PASSCOL_ENABLE
    if (view != SH4DER_PASSCOL_OFF) {
        vid_set_dithering(false);
        pvr_set_bg_color(0.0f, 0.0f, 0.0f);
    } else {
        vid_set_dithering(dither != 0);
        pvr_set_bg_color(r, g, b);
    }
#else
    (void)view; (void)dither; (void)r; (void)g; (void)b;
#endif
}
#endif

#endif /* SH4DER_PASSCOL_H */
