/*
   ██╗   ██╗██╗  ██╗███████╗
   ██║   ██║██║  ██║██╔════╝
   ██║   ██║███████║███████╗
   ╚██╗ ██╔╝██╔══██║╚════██║
    ╚████╔╝ ██║  ██║███████║
     ╚═══╝  ╚═╝  ╚═╝╚══════╝
*/

/** \file    sh4der_vhs.h
    \brief   A still picture played from a worn video tape: the rows sway and
             tear, the bottom rows jump at the head switch, the colours smear
             a little, and now and then the tracking slips.

    Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
    Needs: SH4ZAM

    This is a title card's tape look, built from three of the library's
    parts:

    - The rows' timing (sh4der_timebase.h): how far each row of the picture
      sits sideways, field by field. Drum flutter sways the rows slowly by
      about a pixel. The head switch moves the bottom few rows (under a
      640 x 480 screen's safe area) a few pixels, the other way every field.
    - The picture as bands (sh4der_ca.h, sh4der_ca_channel_rows): the
      picture is a frame texture drawn as horizontal bands, each row moved
      by its shift, once per colour channel with a small colour split
      between them, the smear of a tape's colour signal.
    - The wear (sh4der_film.h): the picture's brightness wanders a few per
      cent (a multiply rectangle), a few faint scratches come and go, and a
      few short white streaks a frame are the tape's dropouts.

    Every SH4DER_VHS_GLITCH_EVERY_S seconds the tracking slips for
    SH4DER_VHS_GLITCH_S seconds: the sway grows, and a torn band of rows with
    white noise in it rolls up the picture. Nothing flashes: the brightness
    never swings by more than 3 % and moves at under 3 cycles a second.

    How to use it:

    1. At load: sh4der_vhs_init(&vhs, 640, 480). Put the picture in a frame
       texture: sh4der_ca_setup(&g, 0, 1), then sh4der_pvrx_txr_upload of 640 x 480
       RGB565 texels (a row of 640 after the other) into g.tex[0], a PVR DMA copy. Compile
       the wear's two headers with sh4der_vhs_headers.
    2. Once a frame, before the scene: sh4der_vhs_frame(&vhs, t, &frame),
       t in seconds.
    3. In the opaque list: sh4der_vhs_draw_op (the picture's green channel).
    4. In the translucent list, first: sh4der_vhs_draw_tr (red and blue
       added, then the wear). Then the client's text and menus, at a depth
       over SH4DER_VHS_Z_WEAR, so they stay sharp and still.

    sh4der_ca_setup sets the PVR's one texture stride register to 640: a
    client that also draws stride textures of another width sets it again
    (pvr_txr_set_stride) while no render runs.

    The rows' timing is a port of parts of NTSCRT by Finn McKenty (MIT): a
    program that uses this module credits NTSCRT, as sh4der_timebase.h says.

    Maths: SH4ZAM through sh4der_core.h (multiply-add, clamp, saturate,
    floor). By hand: the integer hashes (sh4der_film.h's).

    Maturity: wiki/features.md
    Wiki page: wiki/effects/vhs.md
    The effect: a title screen's picture as an old tape plays it.
    Typical use: a title card or a menu's background; the menu's own text
      drawn over it, still.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL): see the PVR glossary in README.md.
*/

#ifndef SH4DER_VHS_H
#define SH4DER_VHS_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_timebase.h"
#include "sh4der_film.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning (sh4der_vhs_init) */
/**@{*/
#define SH4DER_VHS_FLUTTER           0.5f   /**< \brief Drum flutter: the rows sway by about a pixel either way. */
#define SH4DER_VHS_HEAD_US           0.6f   /**< \brief Head switching step, microseconds: the bottom few rows jump 6 to 10 pixels at 640 wide. */
#define SH4DER_VHS_SMEAR             0.6f   /**< \brief Colour split between the channels (sh4der_ca_channel_rows's strength). */
#define SH4DER_VHS_FLICKER           0.015f /**< \brief Brightness wander depth: 3 % peak to peak. */
#define SH4DER_VHS_GLITCH_EVERY_S    13.0f  /**< \brief Seconds between two tracking slips. */
#define SH4DER_VHS_GLITCH_S          0.45f  /**< \brief How long a slip lasts, seconds. */
#define SH4DER_VHS_GLITCH_FLUTTER    1.5f   /**< \brief Drum flutter during a slip. */
#define SH4DER_VHS_GLITCH_TENSION    0.3f   /**< \brief Tape tension during a slip: the top rows hook sideways. */
#define SH4DER_VHS_BAND_PX           18.0f  /**< \brief Height of the torn band a slip rolls up the picture, pixels. */
#define SH4DER_VHS_TEAR_PX           14.0f  /**< \brief Largest sideways tear of a row inside the band, pixels. */
#define SH4DER_VHS_DROPOUTS          3u     /**< \brief Most white streaks a frame outside a slip. */
#define SH4DER_VHS_SEED              7u     /**< \brief Picks where the scratches, streaks and tears fall. */
/**@}*/

/** \name Limits */
/**@{*/
#define SH4DER_VHS_STEP_PX           4.0f   /**< \brief A mesh row every this many pixels of the picture. */
#define SH4DER_VHS_ROWS_MAX          121u   /**< \brief Most mesh rows: a 480 row picture at SH4DER_VHS_STEP_PX, both ends. */
#define SH4DER_VHS_SIM_ROWS          240u   /**< \brief Rows the tape model works out; a mesh row takes the nearest. */
#define SH4DER_VHS_OVERSCAN          24.0f  /**< \brief Pixels of picture past each side edge; no row moves further. */
#define SH4DER_VHS_QUADS_MAX         24u    /**< \brief Most wear quads a frame. */
#define SH4DER_VHS_BAND_NOISE        8u     /**< \brief White noise streaks in the torn band, a frame. */
#define SH4DER_VHS_Z_PICTURE         1.5f   /**< \brief Depth of the picture's bands. */
#define SH4DER_VHS_Z_WEAR            2.5f   /**< \brief Depth of the wear; the client's text goes over this. */
/**@}*/

/** \brief The tape and its wear. Fill with sh4der_vhs_init, then change what you need. */
typedef struct sh4der_vhs {
    sh4der_timebase_t tb;           /**< \brief The deck (its flutter and tension are set a frame from the fields below). */
    sh4der_timebase_state_t st;     /**< \brief The television's lock, carried from field to field. */
    sh4der_film_t film;             /**< \brief The brightness wander, the scratches and the specks the streaks come from. */
    float w, h;                     /**< \brief The picture's size on screen, pixels (h at most SH4DER_VHS_STEP_PX x (SH4DER_VHS_ROWS_MAX - 1)). */
    float flutter;                  /**< \brief Drum flutter outside a slip. */
    float smear;                    /**< \brief Colour split. */
    float glitch_every_s;           /**< \brief Seconds between slips (0: never). */
    float glitch_s;                 /**< \brief A slip's length, seconds. */
    float glitch_flutter;           /**< \brief Flutter during a slip. */
    float glitch_tension;           /**< \brief Tension during a slip. */
    float band_px;                  /**< \brief The torn band's height. */
    float tear_px;                  /**< \brief The band's largest tear. */
    uint32_t dropouts;              /**< \brief Most streaks a frame outside a slip. */
    uint32_t seed;                  /**< \brief Any number. */
    uint32_t field;                 /**< \brief Fields played: one a sh4der_vhs_frame. */
} sh4der_vhs_t;

/** \brief One flat quad of the wear: a scratch, a streak or the band's noise, blended over the picture by its alpha. */
typedef struct sh4der_vhs_quad {
    float x, y, w, h;               /**< \brief Pixels. */
    uint32_t argb;                  /**< \brief Its colour and alpha. */
} sh4der_vhs_quad_t;

/** \brief One frame of the tape: the mesh rows and their shifts, the brightness, the wear. */
typedef struct sh4der_vhs_frame {
    float row_y[SH4DER_VHS_ROWS_MAX];       /**< \brief The mesh rows' heights, pixels, top to bottom. */
    float row_shift[SH4DER_VHS_ROWS_MAX];   /**< \brief Their sideways shifts, pixels, within +- SH4DER_VHS_OVERSCAN. */
    unsigned rows;                          /**< \brief How many. */
    uint32_t flicker_argb;                  /**< \brief The multiply rectangle's colour (0xffffffff: no change). */
    sh4der_vhs_quad_t quad[SH4DER_VHS_QUADS_MAX];
    unsigned quads;
    int glitch;                             /**< \brief 1 while the tracking slips. */
    int model_ok;                           /**< \brief 0 when the tape model gave no rows this frame (the rows then sit still). */
} sh4der_vhs_frame_t;

/** \brief The DEFAULTS above for a picture w x h pixels on screen. */
static inline void sh4der_vhs_init(sh4der_vhs_t *v, float w, float h) {
    if (!v) {
        return;
    }
    sh4der_timebase_init(&v->tb, SH4DER_VHS_SIM_ROWS, w);
    v->tb.head_switch_us = SH4DER_VHS_HEAD_US;
    v->tb.line_noise = 0u;                  /* a few hundredths of a pixel, and the model's costliest part */
    sh4der_timebase_reset(&v->st);
    sh4der_film_init(&v->film, w, h);
    v->film.flicker = SH4DER_VHS_FLICKER;
    v->film.weave_px = 0.0f;                /* a tape has no gate */
    v->film.scratch_alpha_lo = 0.06f;
    v->film.scratch_alpha_hi = 0.14f;
    v->film.specks_min = 0u;
    v->film.specks_max = SH4DER_VHS_DROPOUTS;
    v->film.speck_dark = 0.0f;              /* a dropout is white */
    v->film.seed = SH4DER_VHS_SEED;
    v->w = w;
    v->h = h;
    v->flutter = SH4DER_VHS_FLUTTER;
    v->smear = SH4DER_VHS_SMEAR;
    v->glitch_every_s = SH4DER_VHS_GLITCH_EVERY_S;
    v->glitch_s = SH4DER_VHS_GLITCH_S;
    v->glitch_flutter = SH4DER_VHS_GLITCH_FLUTTER;
    v->glitch_tension = SH4DER_VHS_GLITCH_TENSION;
    v->band_px = SH4DER_VHS_BAND_PX;
    v->tear_px = SH4DER_VHS_TEAR_PX;
    v->dropouts = SH4DER_VHS_DROPOUTS;
    v->seed = SH4DER_VHS_SEED;
    v->field = 0u;
}

static inline void sh4der_vhs_quad_(sh4der_vhs_frame_t *f, float x, float y, float w, float h, uint32_t argb) {
    if (f->quads < SH4DER_VHS_QUADS_MAX) {
        sh4der_vhs_quad_t *q = &f->quad[f->quads++];

        q->x = x;
        q->y = y;
        q->w = w;
        q->h = h;
        q->argb = argb;
    }
}

/** \brief How far into a tracking slip time `t` is, 0 .. 1, or -1 outside one. None in the first period. */
static inline float sh4der_vhs_glitch_at(const sh4der_vhs_t *v, float t) {
    float phase;

    if (!(v->glitch_every_s > 0.0f) || !(v->glitch_s > 0.0f) || !(t >= v->glitch_every_s) || !sh4der_finite_(t)) {
        return -1.0f;
    }
    phase = t - v->glitch_every_s * sh4der_floor_(t * sh4der_div_(1.0f, v->glitch_every_s));
    return phase < v->glitch_s ? phase * sh4der_div_(1.0f, v->glitch_s) : -1.0f;
}

/** \brief One frame of the tape at time `t` (seconds) into `out`: plays one field of the deck. Returns the mesh rows
    (0 for a bad block or a picture taller than the mesh holds). */
static inline unsigned sh4der_vhs_frame(sh4der_vhs_t *v, float t, sh4der_vhs_frame_t *out) {
    float sim[SH4DER_VHS_SIM_ROWS];
    const float ft = t - SH4DER_FILM_TIME_MAX_S * sh4der_floor_(t * (1.0f / SH4DER_FILM_TIME_MAX_S));   /* the wear's clock, folded */
    float band_y = -1.0e9f, g;
    unsigned r, n, k;

    if (!v || !out || !(v->w > 0.0f) || !(v->h > 0.0f) || v->h > SH4DER_VHS_STEP_PX * (float)(SH4DER_VHS_ROWS_MAX - 1u)) {
        return 0u;
    }
    g = sh4der_vhs_glitch_at(v, t);
    out->glitch = g >= 0.0f;
    out->quads = 0u;
    v->tb.flutter = out->glitch ? v->glitch_flutter : v->flutter;
    v->tb.tension = out->glitch ? v->glitch_tension : 0.0f;
    out->model_ok = sh4der_timebase_field(&v->tb, &v->st, v->field, sim) == SH4DER_VHS_SIM_ROWS;
    for (r = 0; out->model_ok && r < SH4DER_VHS_SIM_ROWS; r++) {
        if (!sh4der_finite_(sim[r])) {
            out->model_ok = 0;
        }
    }
    if (!out->model_ok) {                   /* no rows this field: still rows, and the lock starts again */
        sh4der_timebase_reset(&v->st);
    }
    if (out->glitch) {                      /* the torn band rolls from under the picture to over its top */
        band_y = v->h - g * (v->h + v->band_px);
    }
    n = (unsigned)(v->h * (1.0f / SH4DER_VHS_STEP_PX)) + 1u;
    for (r = 0; r < n; r++) {
        const float y = r + 1u == n ? v->h : (float)r * SH4DER_VHS_STEP_PX;
        unsigned s = (unsigned)(y * sh4der_div_((float)SH4DER_VHS_SIM_ROWS, v->h));
        float shift;

        if (s >= SH4DER_VHS_SIM_ROWS) {
            s = SH4DER_VHS_SIM_ROWS - 1u;
        }
        shift = out->model_ok ? sim[s] : 0.0f;
        if (y >= band_y && y <= band_y + v->band_px) {   /* a row in the band: torn its own way, every field */
            shift += v->tear_px * (2.0f * sh4der_film_hash01_(v->seed, 100u + r, v->field) - 1.0f);
        }
        out->row_y[r] = y;
        out->row_shift[r] = sh4der_clamp_(shift, -SH4DER_VHS_OVERSCAN, SH4DER_VHS_OVERSCAN);
    }
    out->rows = n;
    out->flicker_argb = sh4der_film_exposure_argb(&v->film, ft, NULL, 0.0f);
    for (k = 0; k < SH4DER_FILM_SCRATCH_SLOTS; k++) {   /* faint scratches */
        sh4der_film_scratch_t s;

        if (sh4der_film_scratch(&v->film, k, ft, &s)) {
            sh4der_vhs_quad_(out, s.x, 0.0f, 1.0f, v->h, ((uint32_t)(s.alpha * 255.0f) << 24) | (s.light ? 0xffffffu : 0u));
        }
    }
    {                                       /* dropouts: the film's specks as short white streaks along a row */
        sh4der_film_speck_t sp[SH4DER_FILM_SPECKS_MAX];
        const unsigned ns = sh4der_film_specks(&v->film, ft, sp, SH4DER_FILM_SPECKS_MAX);

        for (k = 0; k < ns; k++) {
            sh4der_vhs_quad_(out, sp[k].x, sp[k].y, 6.0f + 10.0f * sp[k].size, 1.0f, ((uint32_t)(sp[k].alpha * 200.0f) << 24) | 0xffffffu);
        }
    }
    if (out->glitch) {                      /* noise in the band */
        for (k = 0; k < SH4DER_VHS_BAND_NOISE; k++) {
            const float x = sh4der_film_hash01_(v->seed, 200u + k, v->field) * v->w;
            const float y = band_y + sh4der_film_hash01_(v->seed, 300u + k, v->field) * v->band_px;
            const float len = 20.0f + 60.0f * sh4der_film_hash01_(v->seed, 400u + k, v->field);

            if (y >= 0.0f && y < v->h) {
                sh4der_vhs_quad_(out, x, y, len, 1.0f, 0x60ffffffu);
            }
        }
    }
    v->field++;
    return n;
}

#ifdef _arch_dreamcast
/* ------------------------------------------------------------------------ */
/* The Dreamcast side: the bands through sh4der_ca_channel_rows (src/sh4der_ca.c), and the wear
   through the store queues (ksma_sqsend.h). */
#include <dc/pvr.h>
#include <ksma_sqsend.h>
#include "sh4der_ca.h"

/** \brief The wear's two headers: the brightness (a multiply) and the quads (blended by alpha), translucent list. */
typedef struct sh4der_vhs_hdr {
    pvr_poly_hdr_t mul, blend;
} sh4der_vhs_hdr_t;

static inline void sh4der_vhs_headers(sh4der_vhs_hdr_t *h) {
    pvr_poly_cxt_t c;

    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_DESTCOLOR;
    c.blend.dst = PVR_BLEND_ZERO;
    pvr_poly_compile(&h->mul, &c);
    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&h->blend, &c);
}

static inline void sh4der_vhs_rect_(const pvr_poly_hdr_t *hdr, float x, float y, float w, float h, float z, uint32_t argb) {
    uint32_t sq = ksma_sqsend_begin();
    unsigned i;

    sq = ksma_sqsend_hdr(sq, hdr);
    for (i = 0; i < 4u; i++) {
        const uint32_t flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        sq = ksma_sqsend_vtx(sq, flags, x + ((i & 1u) ? w : 0.0f), y + ((i & 2u) ? h : 0.0f), z,
                             0.0f, 0.0f, argb);
    }
    ksma_sqsend_end(sq);
}

/** \brief Inside the opaque list: the picture (frame texture `i` of `g`) as bands, its green channel. Returns the
    triangles sent (0: nothing drawn). */
static inline unsigned sh4der_vhs_draw_op(const sh4der_ca_gpu_t *g, unsigned i, const sh4der_vhs_t *v, const sh4der_vhs_frame_t *f) {
    return sh4der_ca_channel_rows(g, i, SH4DER_CA_GREEN, v->smear, v->w, v->h, SH4DER_VHS_Z_PICTURE, f->row_y, f->row_shift, f->rows,
                                  SH4DER_VHS_OVERSCAN);
}

/** \brief Inside the translucent list, before the client's own polygons: the picture's red and blue added, then the
    wear. Returns the triangles sent. */
static inline unsigned sh4der_vhs_draw_tr(const sh4der_ca_gpu_t *g, unsigned i, const sh4der_vhs_t *v, const sh4der_vhs_frame_t *f,
                                          const sh4der_vhs_hdr_t *h) {
    unsigned tris, k;

    tris = sh4der_ca_channel_rows(g, i, SH4DER_CA_RED, v->smear, v->w, v->h, SH4DER_VHS_Z_PICTURE, f->row_y, f->row_shift, f->rows,
                                  SH4DER_VHS_OVERSCAN);
    tris += sh4der_ca_channel_rows(g, i, SH4DER_CA_BLUE, v->smear, v->w, v->h, SH4DER_VHS_Z_PICTURE, f->row_y, f->row_shift, f->rows,
                                   SH4DER_VHS_OVERSCAN);
    if (f->flicker_argb != 0xffffffffu) {
        sh4der_vhs_rect_(&h->mul, 0.0f, 0.0f, v->w, v->h, SH4DER_VHS_Z_WEAR, f->flicker_argb);
        tris += 2u;
    }
    for (k = 0; k < f->quads; k++) {
        const sh4der_vhs_quad_t *q = &f->quad[k];

        sh4der_vhs_rect_(&h->blend, q->x, q->y, q->w, q->h, SH4DER_VHS_Z_WEAR + 0.1f, q->argb);
        tris += 2u;
    }
    return tris;
}

#endif /* _arch_dreamcast */

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_VHS_H */
