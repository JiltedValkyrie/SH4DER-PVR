/*
   ███████╗ ██████╗  ██████╗  ██████╗██╗   ██╗██████╗ ██╗   ██╗███████╗
   ██╔════╝██╔═══██╗██╔════╝ ██╔════╝██║   ██║██╔══██╗██║   ██║██╔════╝
   █████╗  ██║   ██║██║  ███╗██║     ██║   ██║██████╔╝██║   ██║█████╗
   ██╔══╝  ██║   ██║██║   ██║██║     ██║   ██║██╔══██╗╚██╗ ██╔╝██╔══╝
   ██║     ╚██████╔╝╚██████╔╝╚██████╗╚██████╔╝██║  ██║ ╚████╔╝ ███████╗
   ╚═╝      ╚═════╝  ╚═════╝  ╚═════╝ ╚═════╝ ╚═╝  ╚═╝  ╚═══╝  ╚══════╝

   SH4DER-PVR: fog curves (the PVR's fog table as a free curve of each pixel's distance, fog mode 2 to turn that
   curve into a see-through surface's alpha, and per-vertex fog as a second blend toward one colour, for a hit flash)

   sh4der_fogcurve.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light. The curve is a function of distance only.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: the smooth curve (sh4der_fogcurve_init, SH4DER_FOGCURVE_SMOOTH): clear up to 2 m, at its peak of 0.85
               from 48 m, the far depth 128 m; haze sheets in fog mode 2 blended, light shafts in fog mode 2 added
               (sh4der_fogcurve_sheet_hdr); a hit flash of 0.12 s through per-vertex fog toward white
   Do:         load the table and the fog colours only while no render runs (wait for the PVR to be idle first); keep
               one table per render for every effect in it; give a flashing model a texture (a white one will do) so
               its vertices carry the offset colour; keep any one model's flashes under three per second
               (sh4der_fogcurve_flash_ok)
   Do not:     expect the vertex alpha of a mode 2 polygon to count (the table replaces it); give a model table fog
               and vertex fog at once (a polygon has one fog mode)
   See:        wiki/effects/fogcurve.md (settings, human guide), README.md "The fogcurve effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_fogcurve.h
    \brief   Fog curves: the PVR's fog table filled with any curve of distance; fog mode 2, which makes that curve a
             see-through polygon's alpha (haze sheets, light shafts that fade as the camera nears them); and
             per-vertex fog, a second blend toward one colour set in each vertex (a hit flash).

    The fog table. For each pixel the PVR takes the pixel's own 1/w (one over its distance from the eye), scales it by
    the far depth register and clamps it to 1 .. 255.99. The table has 128 entries; each entry stands for a scaled 1/w
    of 2^(k / 16) x (1 + (k % 16) / 16), so entry 0 is at the far depth itself, entry 16 at half of it, and there are
    16 entries for each halving of the distance. Each table word holds two bytes, the entry's value and the next one's,
    and the chip interpolates between them. The 129 values are any curve you like: a smooth rise, steps, or rings.

    Three ways to use the result.
      - Table fog (a polygon header's fog type PVR_FOG_TABLE): each pixel's colour is blended toward the table fog
        colour by the table's value. Ordinary distance haze.
      - Fog mode 2 (PVR_FOG_TABLE2): the pixel's colour becomes the fog colour and its alpha the table's value. A
        translucent sheet or box drawn this way fades by its own distance through the curve: haze sheets over a floor,
        and a light shaft that is clear right in front of the eye, so the camera flies through it with no glare.
      - Per-vertex fog (PVR_FOG_VERTEX): the amount is the offset colour's alpha, set in each vertex and interpolated,
        and the colour is the vertex fog colour register. The base colour and alpha are left alone: a free "toward one
        colour" for each vertex, such as a white hit flash. The offset colour is only carried by textured vertices, so
        a flashing model needs a texture; a small white one with MODULATE gives the vertex colour unchanged.

    Use.
      1. At load: one header for each way you use (sh4der_fogcurve_sheet_hdr for mode 2 sheets and shafts; your own
         headers with cxt.gen.fog_type = PVR_FOG_TABLE for the world; sh4der_fogcurve_flash_cxt on a textured context
         for a model that flashes). A curve: sh4der_fogcurve_init, then change its fields if you want.
      2. Whenever the curve, the far depth or a fog colour changes, with the PVR idle: sh4der_fogcurve_table, then
         sh4der_fogcurve_load (table, far depth, table fog colour); sh4der_fogcurve_vertex_rgb for the flash colour.
      3. Each frame: the world with table fog in the opaque list; the sheets and shafts under the mode 2 headers in
         the translucent list; each flashing model's vertices with sh4der_fogcurve_oargb(amount) as their offset
         colour, the amount from sh4der_fogcurve_flash.

    The model. sh4der_fogcurve_at is what the chip's table gives a pixel of a given 1/w: the entry pair round it, each
    entry as the byte KallistiOS writes, interpolated. It is sh4der_fogcurve_entry (the place in the table, in
    entries) and sh4der_fogcurve_at_entry (the value at a place), so a check can allow a share of an entry either
    side. sh4der_fogcurve_far_held is the far depth as the register holds it (7 bits of mantissa after the leading
    one). sh4der_fogcurve_mode2 and sh4der_fogcurve_vertex_mix are the blends (8-bit factors, 255 counted as 256), and
    sh4der_fogcurve_565 the frame's pack with dithering off: enough to work out a read-back's expected result pixel by
    pixel on the SH-4.

    No allocation, no globals.

    Maturity: wiki/features.md
    The effect: haze that thickens with distance through any curve, see-through sheets and shafts that fade by their
                own distance, and a flash toward one colour set per vertex.
    Typical use: a canyon or a hall full of haze, light shafts through a window, mist in layers, a warp tunnel of
                 rings, a model flashing white when hit or tinted by its height.
    Use it for: a per-pixel curve of distance for no SH-4 work, and a per-vertex fade toward a second colour.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_FOGCURVE_H
#define SH4DER_FOGCURVE_H

#include <stdint.h>
#include "sh4der_core.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

#define SH4DER_FOGCURVE_TABLE       129u    /**< \brief Values of KallistiOS's custom fog table (128 entries and the last one's pair). */
#define SH4DER_FOGCURVE_FAR         128.0f  /**< \brief The far depth in metres: entry 0, and everything beyond it. */
#define SH4DER_FOGCURVE_NEAR        2.0f    /**< \brief Metres: the curve is 0 up to here. */
#define SH4DER_FOGCURVE_THICK       48.0f   /**< \brief Metres: the curve is at its peak from here on. */
#define SH4DER_FOGCURVE_PEAK        0.85f   /**< \brief The curve's top, 0 .. 1. */
#define SH4DER_FOGCURVE_STEPS       4u      /**< \brief Steps of the layered curve, above 0. */
#define SH4DER_FOGCURVE_RING        8.0f    /**< \brief Table entries per ring of the ring curve (16 entries are one halving of the distance). */
#define SH4DER_FOGCURVE_RING_LOW    0.2f    /**< \brief The ring curve between its rings, as a share of the smooth curve. */
#define SH4DER_FOGCURVE_FLASH_S     0.12f   /**< \brief A hit flash's length in seconds. */
#define SH4DER_FOGCURVE_FLASH_HOLD  0.4f    /**< \brief The share of a flash held at full before it fades. */
#define SH4DER_FOGCURVE_FLASH_GAP   0.34f   /**< \brief Seconds between the starts of two flashes of one model: under three per second. */

/** \brief The curve's shapes. */
enum {
    SH4DER_FOGCURVE_SMOOTH,             /**< \brief 0 up to near, a smooth rise to the peak at thick. */
    SH4DER_FOGCURVE_LAYERS,             /**< \brief The same rise in `steps` flat steps: haze in layers. */
    SH4DER_FOGCURVE_RINGS,              /**< \brief The smooth rise cut into rings, `ring` entries apart, moved by `shift`. */
    SH4DER_FOGCURVE_KINDS
};

/** \brief A curve of distance. Distances in metres. */
typedef struct {
    unsigned kind;                      /**< \brief SH4DER_FOGCURVE_SMOOTH, _LAYERS or _RINGS. */
    float near, thick;                  /**< \brief 0 at near and closer, the peak at thick and beyond. */
    float peak;                         /**< \brief The top, 0 .. 1. */
    unsigned steps;                     /**< \brief LAYERS: steps above 0. */
    float ring;                         /**< \brief RINGS: entries per ring. */
    float shift;                        /**< \brief RINGS: the rings' place in entries; growing moves them toward the eye. */
} sh4der_fogcurve_t;

/** \brief A curve of `kind` with the defaults (SH4DER_FOGCURVE_NEAR .. _THICK, _PEAK, _STEPS, _RING, no shift). */
static inline void sh4der_fogcurve_init(sh4der_fogcurve_t *c, unsigned kind) {
    c->kind = kind < SH4DER_FOGCURVE_KINDS ? kind : SH4DER_FOGCURVE_SMOOTH;
    c->near = SH4DER_FOGCURVE_NEAR;
    c->thick = SH4DER_FOGCURVE_THICK;
    c->peak = SH4DER_FOGCURVE_PEAK;
    c->steps = SH4DER_FOGCURVE_STEPS;
    c->ring = SH4DER_FOGCURVE_RING;
    c->shift = 0.0f;
}

/** \brief The scaled 1/w that entry k (0 .. 128) stands for: 2^(k / 16) x (1 + (k % 16) / 16), 1 at entry 0. */
static inline float sh4der_fogcurve_scale(unsigned k) {
    return (float)(1u << (k >> 4)) * (float)(16u + (k & 15u)) * (1.0f / 16.0f);
}

/** \brief The distance in metres that entry k stands for, with the far depth `far`: far at entry 0, half of it at 16. */
static inline float sh4der_fogcurve_depth(unsigned k, float far) {
    return sh4der_div_(far, sh4der_fogcurve_scale(k));
}

/** \brief The far depth as the PVR's register holds it: KallistiOS writes it as a 16-bit float with 7 bits of
    mantissa after the leading one, the rest cut off. 128, 96 and 100 are held exactly; 129.5 is held as 129. */
static inline float sh4der_fogcurve_far_held(float far) {
    union { float f; uint32_t u; } v;

    v.f = far;
    v.u &= 0xffff0000u;
    return v.f;
}

/** \brief The smooth or layered rise at a distance d in metres, 0 .. peak. */
static inline float sh4der_fogcurve_rise_(const sh4der_fogcurve_t *c, float d) {
    const float t = sh4der_clamp_(sh4der_div_(d - c->near, c->thick - c->near), 0.0f, 1.0f);

    if (c->kind == SH4DER_FOGCURVE_LAYERS) {
        const float n = (float)(c->steps ? c->steps : 1u), q = sh4der_floor_(t * (n + 1.0f));

        return c->peak * sh4der_div_(shz_fminf(q, n), n);
    }
    return c->peak * t * t * (3.0f - 2.0f * t);
}

/** \brief The value of entry k (0 .. 128) for a curve, with the far depth `far`, 0 .. 1. */
static inline float sh4der_fogcurve_value(const sh4der_fogcurve_t *c, unsigned k, float far) {
    const float v = sh4der_fogcurve_rise_(c, sh4der_fogcurve_depth(k, far));

    if (c->kind == SH4DER_FOGCURVE_RINGS) {
        const float g = sh4der_frac_(sh4der_div_((float)k - c->shift, c->ring > 1.0f ? c->ring : 1.0f));
        const float w = 1.0f - sh4der_abs_(2.0f * g - 1.0f);           /* 0 at a ring's edge, 1 in its middle */
        float on = sh4der_clamp_(3.0f * w - 1.0f, 0.0f, 1.0f);

        on = on * on * (3.0f - 2.0f * on);
        return v * (SH4DER_FOGCURVE_RING_LOW + (1.0f - SH4DER_FOGCURVE_RING_LOW) * on);
    }
    return v;
}

/** \brief The 129 values of a curve for pvr_fog_table_custom, with the far depth `far` (use the held one). */
static inline void sh4der_fogcurve_table(const sh4der_fogcurve_t *c, float far, float tbl[SH4DER_FOGCURVE_TABLE]) {
    unsigned k;

    for (k = 0; k < SH4DER_FOGCURVE_TABLE; k++) tbl[k] = sh4der_fogcurve_value(c, k, far);
}

/** \brief A table value as the byte KallistiOS writes for it: 255 times the value held in 0 .. 1, cut down. */
static inline unsigned sh4der_fogcurve_byte(float v) {
    return (unsigned)(sh4der_clamp_(v, 0.0f, 1.0f) * 255.0f);
}

/** \brief The place in the table, in entries, that a pixel of 1/w `invw` reads with the far depth `far`: the scaled
    1/w held in 1 .. 255.99, then 16 entries for each halving. 0 at the far depth and beyond, just under 128 at the
    near end; the whole part is the entry, the rest the share of the way to the next one. */
static inline float sh4der_fogcurve_entry(float far, float invw) {
    float x = invw * far, s = 16.0f;
    unsigned e = 0u;

    if (!(x > 1.0f)) x = 1.0f;
    if (x > 255.99f) x = 255.99f;
    while (e < 7u && x >= (float)(2u << e)) { e++; s *= 0.5f; }
    return (float)(e * 16u) + x * s - 16.0f;
}

/** \brief What the table gives at the place `pos` in entries (sh4der_fogcurve_entry), 0 .. 1: the two entries round
    it as the bytes KallistiOS writes, interpolated. */
static inline float sh4der_fogcurve_at_entry(const float tbl[SH4DER_FOGCURVE_TABLE], float pos) {
    unsigned k, a, b;
    float f;

    if (!(pos > 0.0f)) pos = 0.0f;
    if (pos > 127.999f) pos = 127.999f;
    k = (unsigned)pos;
    f = pos - (float)k;
    a = sh4der_fogcurve_byte(tbl[k]);
    b = sh4der_fogcurve_byte(tbl[k + 1u]);
    return ((float)a + ((float)b - (float)a) * f) * (1.0f / 255.0f);
}

/** \brief What the table gives a pixel of 1/w `invw` with the far depth `far`, 0 .. 1: the scaled 1/w held in
    1 .. 255.99, the entry pair round it as bytes, interpolated. */
static inline float sh4der_fogcurve_at(const float tbl[SH4DER_FOGCURVE_TABLE], float far, float invw) {
    return sh4der_fogcurve_at_entry(tbl, sh4der_fogcurve_entry(far, invw));
}

/** \brief The same at a distance d in metres (d > 0). */
static inline float sh4der_fogcurve_at_depth(const float tbl[SH4DER_FOGCURVE_TABLE], float far, float d) {
    return sh4der_fogcurve_at(tbl, far, sh4der_recip_pos_(d));
}

/** \brief An 8-bit blend factor as the console takes it: 255 counts as 256. */
static inline unsigned sh4der_fogcurve_k_(unsigned a) { return a + (a == 255u); }

/** \brief A mode 2 pixel over a colour already on screen: the fog colour `fog` at alpha `a` (0 .. 255), blended
    (source alpha and one minus it) or added (source alpha and one) over `under`. 0xRRGGBB in and out. */
static inline uint32_t sh4der_fogcurve_mode2(uint32_t fog, uint32_t under, unsigned a, int add) {
    const unsigned k = sh4der_fogcurve_k_(a > 255u ? 255u : a);
    uint32_t out = 0u;
    unsigned sh;

    for (sh = 0; sh < 24u; sh += 8u) {
        const unsigned c = (fog >> sh) & 255u, d = (under >> sh) & 255u;
        const unsigned s = ((c * k) >> 8) + (add ? d : ((d * (256u - k)) >> 8));

        out |= (s > 255u ? 255u : s) << sh;
    }
    return out;
}

/** \brief A colour `base` fogged toward `fog` by the amount `a` (0 .. 255): per-vertex fog, and table fog too. */
static inline uint32_t sh4der_fogcurve_vertex_mix(uint32_t base, uint32_t fog, unsigned a) {
    const unsigned k = sh4der_fogcurve_k_(a > 255u ? 255u : a);
    uint32_t out = 0u;
    unsigned sh;

    for (sh = 0; sh < 24u; sh += 8u)
        out |= ((((base >> sh) & 255u) * (256u - k) + ((fog >> sh) & 255u) * k) >> 8) << sh;
    return out;
}

/** \brief The frame's pack of an 8-bit colour into RGB565 with dithering off: each channel cut down. */
static inline uint16_t sh4der_fogcurve_565(uint32_t rgb) {
    return (uint16_t)((((rgb >> 16) & 255u) >> 3) << 11 | (((rgb >> 8) & 255u) >> 2) << 5 | ((rgb & 255u) >> 3));
}

/** \brief A hit flash's amount `age` seconds after it began, for a flash `len` seconds long: 0 before it and after it,
    1 for the first SH4DER_FOGCURVE_FLASH_HOLD of it, then a straight fall to 0. A vertex given a little more delay
    than its neighbours flashes a little later: the flash runs across the model. */
static inline float sh4der_fogcurve_flash(float age, float len) {
    const float hold = SH4DER_FOGCURVE_FLASH_HOLD * len;

    if (!(age >= 0.0f) || !(age < len) || !(len > 0.0f)) return 0.0f;
    if (age < hold) return 1.0f;
    return 1.0f - sh4der_div_(age - hold, len - hold);
}

/** \brief 1 when a model whose last flash began `since` seconds ago may flash again (SH4DER_FOGCURVE_FLASH_GAP). */
static inline int sh4der_fogcurve_flash_ok(float since) { return since >= SH4DER_FOGCURVE_FLASH_GAP; }

/** \brief A vertex's offset colour for per-vertex fog: the amount 0 .. 1 in its alpha, no colour added. */
static inline uint32_t sh4der_fogcurve_oargb(float amount) {
    return (uint32_t)(sh4der_clamp_(amount, 0.0f, 1.0f) * 255.0f + 0.5f) << 24;
}

#ifdef _arch_dreamcast
/** \brief Loads a table (sh4der_fogcurve_table), the far depth and the table fog colour (0xRRGGBB) into the PVR. Call
    it only while no render runs: the fog registers must not change while the chip draws. KallistiOS scales a custom
    table by the fog colour's alpha, so the alpha is set to 1 first; the colour is then written as exact bytes. */
static inline void sh4der_fogcurve_load(const float tbl[SH4DER_FOGCURVE_TABLE], float far, uint32_t rgb) {
    float copy[SH4DER_FOGCURVE_TABLE];
    unsigned k;

    for (k = 0; k < SH4DER_FOGCURVE_TABLE; k++) copy[k] = tbl[k];
    pvr_fog_table_color(1.0f, 1.0f, 1.0f, 1.0f);
    PVR_SET(PVR_FOG_TABLE_COLOR, 0xff000000u | (rgb & 0xffffffu));
    pvr_fog_far_depth(far);
    pvr_fog_table_custom(copy);
}

/** \brief The per-vertex fog colour (0xRRGGBB): what a flash turns toward. Only while no render runs. */
static inline void sh4der_fogcurve_vertex_rgb(uint32_t rgb) {
    PVR_SET(PVR_FOG_VERTEX_COLOR, rgb & 0xffffffu);
}

/** \brief A mode 2 header for the translucent list: no texture, the colour the table fog colour and the alpha the
    table's value at each pixel's own depth; blended (source alpha, one minus it) for a haze sheet, or added (`add`:
    source alpha, one) for a light shaft; depth compare `depthcmp`, no depth write, no culling. */
static inline void sh4der_fogcurve_sheet_hdr(pvr_poly_hdr_t *hd, int add, int depthcmp) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.fog_type = PVR_FOG_TABLE2;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = add ? PVR_BLEND_ONE : PVR_BLEND_INVSRCALPHA;
    cxt.depth.comparison = depthcmp;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(hd, &cxt);
}

/** \brief Turns a textured context into one with per-vertex fog: the offset colour on, its alpha the fog's amount.
    Compile it after this; give every vertex an offset colour (sh4der_fogcurve_oargb). */
static inline void sh4der_fogcurve_flash_cxt(pvr_poly_cxt_t *cxt) {
    cxt->gen.fog_type = PVR_FOG_VERTEX;
    cxt->gen.specular = 1;
}
#endif

#endif /* SH4DER_FOGCURVE_H */
