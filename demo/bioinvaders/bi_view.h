/* Bio Invaders: what a frame draws, as vertex records, with no KallistiOS in it

   demo/bioinvaders/bi_view.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   The game is seen through a round eyepiece in the middle of the screen. The microscope's place (the crosshair) is
   the view's middle, and BI_K screen pixels are one micrometre. bi_view_build turns the game's state (bi_sim.h) into
   these sets of vertex records for one frame:

     cone   the tissue's cells, one flat cone each, for the hidden picture the library's cells effect makes
            (include/sh4der_cells.h): BI_TW x BI_TW pixels, the depth test keeping the nearest cone
     body   the germs, the white cells and the big eaters as soft blobs, for the hidden pictures the blobs effect cuts
            at two levels: the bodies, and the same blobs cut lower as their rims (include/sh4der_blobs.h)
     nuc    the white cells' and the eaters' nuclei, blobs of their own in a third picture
     show_rim, show_body, show_nuc
            the three blob pictures on screen, as textured quads over only the tiles of the picture a blob touches
            (BI_TILES x BI_TILES tiles; tiles side by side in a row are joined into one quad), so the rest of the
            eyepiece costs no fill
     op     the screen's opaque shapes: the vessel, its wall and gates, the red cells, the cracks
     ghost  a white cell's glow through the vessel's wall: discs in the opaque list behind the wall, drawn with the
            depth compare LESS so they show only where the wall covers the cell (include/sh4der_xray.h)
     eye    the eyepiece's mask, black out to the screen's corners, sent after the ghosts so it covers them
     ring   the alarm's light rings: a disc of the library's light rings effect (include/sh4der_ripple.h), its waves
            running out from where the alarm sounded, inside a band that grows with the alarm's age
     tr     the screen's translucent shapes: the burners' circles, the eaters' circles, the crosshair, the
            thermometer, the energy, the arrows on the rim toward what is out of view, and text
     haze   the focus: two sheets drawn with table fog in mode 2 (include/sh4der_fogcurve.h), one just over the
            tissue and one over everything but the marks on the glass. Each sheet's alpha is the fog table at its
            own depth, and haze_tbl is that table for this frame's focus: clear round the depth in focus, hazy away
            from it. Shallow focus leaves the tissue a little soft; deep focus washes out the cells on top

   Every set is whole strips of three or four records, the last record of each ended, so a sender walks them by their
   end marks. Shapes that would pass a set's room are left out and counted in `dropped`.
   demo/bioinvaders/test/bi_view_test.c checks the counts and the places on the host. */

#ifndef BI_VIEW_H
#define BI_VIEW_H

#include "bi_sim.h"
#include "sh4der_sqsend.h"
#include "sh4der_blobs.h"
#include "sh4der_cells.h"
#include "sh4der_fogcurve.h"
#include "sh4der_ripple.h"
#include "sh4der_hiscore.h"

#define BI_SCR_CX       320.0f
#define BI_SCR_CY       240.0f
#define BI_WIN          480.0f          /* the square of the screen the hidden pictures cover, pixels */
#define BI_EYE_R        232.0f          /* the eyepiece's radius on screen */
#define BI_K            4.0f            /* screen pixels per micrometre */
#define BI_TW           256u            /* a hidden picture's side */
#define BI_TK           (BI_K * 256.0f / BI_WIN)   /* a hidden picture's pixels per micrometre */
#define BI_GRID         16.0f           /* the tissue cells' spacing, micrometres */
#define BI_CONE_SIDES   10u
#define BI_CONE_R       (1.3f * BI_GRID * BI_TK)
#define BI_THR_BODY     128u            /* the blobs' sum cut here is a body */
#define BI_THR_RIM      88u             /* ... and here its rim */
#define BI_THR_NUC      128u
#define BI_SEAM_D0      0.30f           /* a tissue cell is clear to this share of its cone's radius */
#define BI_SEAM_D1      0.40f           /* ... and the seam's colour from here out */
#define BI_TILES        8u              /* the blob pictures are shown in BI_TILES x BI_TILES tiles, only where a blob is */
#define BI_RING_SPEED   3.0f            /* the alarm's waves per second, outward */
#define BI_HAZE_FAR     32.0f           /* the screen's fog table: depths 1 .. 6 fall on entries 64 .. 120 */
#define BI_HAZE_DEEP    0.15f           /* the haze over the tissue when the focus is shallow */
#define BI_HAZE_TOP     0.60f           /* ... and over the cells on top when it is deep */

#define BI_CONES_MAX    220u
#define BI_BODY_MAX     96u
#define BI_NUC_MAX      32u
#define BI_OP_MAX       1536u           /* records */
#define BI_TR_MAX       16384u
#define BI_SHOW_MAX     (BI_TILES * BI_TILES / 2u * 4u)    /* at most one run in two tiles of a row */
#define BI_GHOST_MAX    768u
#define BI_EYE_MAX      192u
#define BI_RING_MAX     (SH4DER_RIPPLE_CELLS * 4u)
#define BI_HAZE_MAX     8u

/* depths (1/w): higher is nearer */
#define BI_Z_FLOOR      1.0f
#define BI_Z_DEEP       1.5f            /* the haze sheet over the tissue */
#define BI_Z_VESSEL     2.0f            /* the blood, the red cells in it, the cracks */
#define BI_Z_GHOST      3.0f            /* the glow through the wall: shows only over what is nearer than this */
#define BI_Z_UNDER      4.0f            /* translucent shapes under the cells */
#define BI_Z_RIM        5.0f
#define BI_Z_BODY       5.1f
#define BI_Z_NUC        5.2f
#define BI_Z_WALL       5.5f            /* the vessel's wall and its gates: over the cells, which glow through it */
#define BI_Z_OVER       6.0f            /* the haze sheet over the cells */
#define BI_Z_MASK       10.0f
#define BI_Z_HUD        12.0f

#define BI_C_SEAM       0x5a6b58u       /* between the tissue's cells */
#define BI_C_LUMEN      0xa82c3cu
#define BI_C_WALL       0x6e1826u
#define BI_C_RED        0xd4505eu
#define BI_C_RIM        0x1c2430u       /* the cells' outlines */
#define BI_C_NUC        0x6a3fa0u
#define BI_C_GHOST      0xc890a8u       /* a white cell seen through the wall */
#define BI_C_ALARM      0xfff0a0u
#define BI_C_HAZE       0xdcc0bcu       /* what is out of focus washes toward: the tissue's mean */

typedef sh4der_sqsend_rec_t bi_rec_t;

typedef struct bi_view {
    float cx, cy;                       /* the view's middle, micrometres */
    float time;                         /* the frame's clock, for what only wobbles */
    bi_rec_t cone[BI_CONES_MAX * BI_CONE_SIDES * 3u];
    bi_rec_t body[BI_BODY_MAX * 4u], nuc[BI_NUC_MAX * 4u];
    bi_rec_t show_rim[BI_SHOW_MAX], show_body[BI_SHOW_MAX], show_nuc[BI_SHOW_MAX];
    bi_rec_t op[BI_OP_MAX], ghost[BI_GHOST_MAX], eye[BI_EYE_MAX], ring[BI_RING_MAX], tr[BI_TR_MAX], haze[BI_HAZE_MAX];
    unsigned ncone, nbody, nnuc, nshow_rim, nshow_body, nshow_nuc, nop, nghost, neye, nring, ntr, nhaze;    /* records */
    unsigned dropped;
    uint8_t mask[2][BI_TILES * BI_TILES];       /* the tiles a body blob (0) or a nucleus blob (1) touches */
    float haze_tbl[SH4DER_FOGCURVE_TABLE];      /* the fog table for this frame's focus, far depth BI_HAZE_FAR */
    bi_rec_t disc[SH4DER_RIPPLE_VERTS];         /* the alarm's disc before it is cut into strips */
} bi_view_t;

/* ---- places -------------------------------------------------------------------------------------------------------- */

static inline float bi_sx(const bi_view_t *v, float x) { return BI_SCR_CX + (x - v->cx) * BI_K; }
static inline float bi_sy(const bi_view_t *v, float y) { return BI_SCR_CY - (y - v->cy) * BI_K; }
static inline float bi_tx(const bi_view_t *v, float x) { return 0.5f * (float)BI_TW + (x - v->cx) * BI_TK; }
static inline float bi_ty(const bi_view_t *v, float y) { return 0.5f * (float)BI_TW - (y - v->cy) * BI_TK; }

/* The crosshair held where the view still shows the field. */
static inline void bi_view_clamp(float *x, float *y) {
    *x = sh4der_clamp_(*x, BI_X0 + 30.0f, BI_X1 - 30.0f);
    *y = sh4der_clamp_(*y, BI_Y0 + 30.0f, BI_Y1 - 25.0f);
}

static inline uint32_t bi_hash_(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}

/* ---- shapes into a set of records ---------------------------------------------------------------------------------- */

typedef struct bi_out { bi_rec_t *rec; unsigned *n, max, *dropped; } bi_out_t;

static inline bi_rec_t *bi_take_(const bi_out_t *o, unsigned n) {
    bi_rec_t *r;
    unsigned i;

    if (*o->n + n > o->max) { (*o->dropped)++; return NULL; }
    r = o->rec + *o->n;
    *o->n += n;
    for (i = 0; i < n; i++) { r[i].flags = i + 1u == n ? 0xf0000000u : 0xe0000000u; r[i].u = r[i].v = 0.0f; r[i].oargb = 0u; }
    return r;
}

static inline void bi_put_(bi_rec_t *r, float x, float y, float z, uint32_t argb) { r->x = x; r->y = y; r->z = z; r->argb = argb; }

static inline void bi_quad(const bi_out_t *o, float x0, float y0, float x1, float y1, float z, uint32_t argb) {
    bi_rec_t *r = bi_take_(o, 4u);

    if (!r) return;
    bi_put_(r, x0, y0, z, argb); bi_put_(r + 1, x1, y0, z, argb); bi_put_(r + 2, x0, y1, z, argb); bi_put_(r + 3, x1, y1, z, argb);
}

static inline void bi_tri(const bi_out_t *o, float ax, float ay, float bx, float by, float cx, float cy, float z, uint32_t argb) {
    bi_rec_t *r = bi_take_(o, 3u);

    if (!r) return;
    bi_put_(r, ax, ay, z, argb); bi_put_(r + 1, bx, by, z, argb); bi_put_(r + 2, cx, cy, z, argb);
}

/* a disc of `sides` triangles: `mid` at the middle, `edge` at the rim */
static inline void bi_disc(const bi_out_t *o, float x, float y, float r, unsigned sides, float z, uint32_t mid, uint32_t edge) {
    const float step = 6.2831853f / (float)sides;
    float s0 = 0.0f, c0 = 1.0f;
    unsigned i;

    for (i = 0; i < sides; i++) {
        bi_rec_t *q = bi_take_(o, 3u);
        float s1, c1;

        sh4der_sincos_(step * (float)(i + 1u), &s1, &c1);
        if (q) { bi_put_(q, x, y, z, mid); bi_put_(q + 1, x + r * c0, y + r * s0, z, edge); bi_put_(q + 2, x + r * c1, y + r * s1, z, edge); }
        s0 = s1; c0 = c1;
    }
}

/* a ring between two radii */
static inline void bi_ring(const bi_out_t *o, float x, float y, float r0, float r1, unsigned sides, float z, uint32_t argb) {
    const float step = 6.2831853f / (float)sides;
    float s0 = 0.0f, c0 = 1.0f;
    unsigned i;

    for (i = 0; i < sides; i++) {
        bi_rec_t *q = bi_take_(o, 4u);
        float s1, c1;

        sh4der_sincos_(step * (float)(i + 1u), &s1, &c1);
        if (q) {
            bi_put_(q, x + r0 * c0, y + r0 * s0, z, argb); bi_put_(q + 1, x + r1 * c0, y + r1 * s0, z, argb);
            bi_put_(q + 2, x + r0 * c1, y + r0 * s1, z, argb); bi_put_(q + 3, x + r1 * c1, y + r1 * s1, z, argb);
        }
        s0 = s1; c0 = c1;
    }
}

/* Text in the 4 x 5 font of include/sh4der_hiscore.h, `px` screen pixels per font pixel, its top left at (x, y).
   Each run of lit pixels in a row is one quad. Returns the width drawn. */
static inline float bi_text(const bi_out_t *o, float x, float y, float px, const char *s, float z, uint32_t argb) {
    const float x0 = x;

    for (; *s; s++, x += 5.0f * px) {
        const uint32_t g = sh4der_hiscore_glyph(*s);
        int r, c;

        for (r = 0; r < 5; r++)
            for (c = 0; c < 4; c++) {
                int c1 = c;

                if (!(g & (1u << (19 - (r * 4 + c))))) continue;
                while (c1 + 1 < 4 && (g & (1u << (19 - (r * 4 + c1 + 1))))) c1++;
                bi_quad(o, x + (float)c * px, y + (float)r * px, x + (float)(c1 + 1) * px, y + (float)(r + 1) * px, z, argb);
                c = c1;
            }
    }
    return x - x0 - (x > x0 ? px : 0.0f);
}

static inline float bi_text_w(const char *s, float px) {
    const size_t n = strlen(s);

    return n ? ((float)n * 5.0f - 1.0f) * px : 0.0f;
}

static inline void bi_text_mid(const bi_out_t *o, float cx, float y, float px, const char *s, float z, uint32_t argb) {
    bi_text(o, cx - 0.5f * bi_text_w(s, px), y, px, s, z, argb);
}

/* a textured quad: u0 .. u1 across, v0 .. v1 down; the offset colour `oargb` */
static inline void bi_quad_uv_(const bi_out_t *o, float x0, float y0, float x1, float y1, float z, float u0, float v0, float u1, float v1,
                               uint32_t argb, uint32_t oargb) {
    bi_rec_t *r = bi_take_(o, 4u);
    unsigned i;

    if (!r) return;
    for (i = 0; i < 4u; i++) {
        bi_put_(r + i, (i & 1u) ? x1 : x0, (i & 2u) ? y1 : y0, z, argb);
        r[i].u = (i & 1u) ? u1 : u0;
        r[i].v = (i & 2u) ? v1 : v0;
        r[i].oargb = oargb;
    }
}

/* ---- the hidden pictures ------------------------------------------------------------------------------------------- */

/* a tissue cell of the grid: its middle, pushed a little off the lattice by a hash of its place */
static inline void bi_cell_at(int i, int j, float *x, float *y) {
    const uint32_t h = bi_hash_((uint32_t)(i * 7919 + j * 104729 + 12345));

    *x = BI_GRID * ((float)i + ((j & 1) ? 0.5f : 0.0f)) + 2.5f * ((float)(h & 255u) * (1.0f / 127.5f) - 1.0f);
    *y = BI_GRID * 0.866f * (float)j + 2.5f * ((float)((h >> 8) & 255u) * (1.0f / 127.5f) - 1.0f);
}

/* the grid cell a point lies in, near enough: its row and column */
static inline void bi_cell_of(float x, float y, int *i, int *j) {
    *j = (int)sh4der_floor_(y * (1.0f / (BI_GRID * 0.866f)) + 0.5f);
    *i = (int)sh4der_floor_(x * (1.0f / BI_GRID) - ((*j & 1) ? 0.5f : 0.0f) + 0.5f);
}

static inline void bi_view_cones_(bi_view_t *v, const bi_sim_t *s, float focus) {
    const float half = 0.5f * BI_WIN / BI_K + 1.3f * BI_GRID;
    const int j0 = (int)sh4der_floor_((v->cy - half) * (1.0f / (BI_GRID * 0.866f))), j1 = (int)sh4der_floor_((v->cy + half) * (1.0f / (BI_GRID * 0.866f))) + 1;
    const int i0 = (int)sh4der_floor_((v->cx - half) * (1.0f / BI_GRID)) - 1, i1 = (int)sh4der_floor_((v->cx + half) * (1.0f / BI_GRID)) + 1;
    int sick[24][2], nsick = 0, i, j, k;

    /* the cells with a hider inside, shown while it is huntable or the focus is deep */
    for (k = 0; k < BI_GERMS_MAX && nsick < 24; k++) {
        const bi_germ_t *g = &s->germ[k];

        if (g->state != BI_G_HIDDEN || !(g->seen > 0.0f || focus >= BI_LOOK_FOCUS)) continue;
        bi_cell_of(g->x, g->y, &sick[nsick][0], &sick[nsick][1]);
        nsick++;
    }
    v->ncone = 0;
    for (j = j0; j <= j1; j++)
        for (i = i0; i <= i1; i++) {
            const uint32_t h = bi_hash_((uint32_t)(i * 31337 + j * 7717 + 99));
            const float shade = 0.9f + 0.1f * (float)(h & 255u) * (1.0f / 255.0f);
            uint32_t rgb;
            float x, y;

            bi_cell_at(i, j, &x, &y);
            if (y > BI_WALL_Y - 5.0f || y < BI_Y0 - BI_GRID || x < BI_X0 - BI_GRID || x > BI_X1 + BI_GRID) continue;
            if (v->ncone + BI_CONE_SIDES * 3u > BI_CONES_MAX * BI_CONE_SIDES * 3u) { v->dropped++; continue; }
            rgb = 0xff000000u | ((uint32_t)(246.0f * shade) << 16) | ((uint32_t)(200.0f * shade) << 8) | (uint32_t)(198.0f * shade);
            for (k = 0; k < nsick; k++) if (sick[k][0] == i && sick[k][1] == j) rgb = 0xffc8b0f0u;
            v->ncone += sh4der_cells_cone(v->cone + v->ncone, bi_tx(v, x), bi_ty(v, y), BI_CONE_R, BI_CONE_SIDES,
                                          (float)(h >> 16) * (6.2831853f / 65536.0f), SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, rgb);
        }
}

/* one blob into the bodies or the nuclei: its middle in micrometres, its half side in a hidden picture's pixels */
static inline void bi_blob_(bi_view_t *v, int nuc, float x, float y, float r, uint32_t rgb, unsigned strength) {
    bi_rec_t *rec = nuc ? v->nuc : v->body;
    unsigned *n = nuc ? &v->nnuc : &v->nbody;
    const unsigned max = (nuc ? BI_NUC_MAX : BI_BODY_MAX) * 4u;
    sh4der_blobs_t b;

    b.x = bi_tx(v, x); b.y = bi_ty(v, y); b.r = r;
    if (b.x + r < 0.0f || b.x - r > (float)BI_TW || b.y + r < 0.0f || b.y - r > (float)BI_TW) return;
    if (*n + 4u > max) { v->dropped++; return; }
    b.argb = (strength << 24) | (rgb & 0xffffffu);
    sh4der_blobs_quad(rec + *n, &b, 1.0f);
    *n += 4u;
    {                                       /* the tiles its quad touches: the sum is 0 outside every quad */
        const float k = (float)BI_TILES / (float)BI_TW, last = (float)(BI_TILES - 1u);
        const int x0 = (int)sh4der_clamp_(sh4der_floor_((b.x - r) * k), 0.0f, last), x1 = (int)sh4der_clamp_(sh4der_floor_((b.x + r) * k), 0.0f, last);
        const int y0 = (int)sh4der_clamp_(sh4der_floor_((b.y - r) * k), 0.0f, last), y1 = (int)sh4der_clamp_(sh4der_floor_((b.y + r) * k), 0.0f, last);
        int i, j;

        for (j = y0; j <= y1; j++)
            for (i = x0; i <= x1; i++) v->mask[nuc ? 1 : 0][j * (int)BI_TILES + i] = 1u;
    }
}

static inline uint32_t bi_germ_rgb(unsigned type) {
    static const uint32_t c[BI_TYPES] = { 0xd0e038u, 0x38d8e0u, 0xff7818u, 0xb060e8u, 0x8ea040u };

    return c[type < BI_TYPES ? type : 0];
}

static inline void bi_view_blobs_(bi_view_t *v, const bi_sim_t *s, float focus) {
    const float t = v->time;
    unsigned shown = 0, room;
    int i, k;

    v->nbody = v->nnuc = 0;
    memset(v->mask, 0, sizeof v->mask);

    /* the white cells and the eaters first: they are never the ones left out */
    for (i = 0; i < BI_WHITES_MAX; i++) {
        const bi_white_t *w = &s->white[i];
        const float ph = (float)i * 1.9f;

        if (w->state == BI_W_NONE) continue;
        if (w->state == BI_W_DEAD) {
            bi_blob_(v, 0, w->x - 1.0f, w->y, 14.0f, 0x808890u, 150u);
            bi_blob_(v, 0, w->x + 1.2f, w->y - 0.6f, 12.0f, 0x808890u, 150u);
            continue;
        }
        if (w->state == BI_W_SQUEEZE) {                          /* long and thin through the wall */
            bi_blob_(v, 0, w->x, w->y + 2.0f, 13.0f, 0xe8f0ffu, 160u);
            bi_blob_(v, 0, w->x, w->y - 1.0f, 13.0f, 0xe8f0ffu, 160u);
            bi_blob_(v, 0, w->x, w->y - 4.0f, 14.0f, 0xe8f0ffu, 160u);
        } else {
            bi_blob_(v, 0, w->x, w->y, 20.0f, 0xe8f0ffu, 160u);
            for (k = 0; k < 2 && w->state != BI_W_BLOOD; k++) {
                float sn, cs;

                sh4der_sincos_(ph + 3.1416f * (float)k + 0.9f * shz_sinf(1.3f * t + ph + (float)k), &sn, &cs);
                bi_blob_(v, 0, w->x + 2.4f * cs, w->y + 2.4f * sn, 14.0f, 0xe8f0ffu, 150u);
            }
        }
        bi_blob_(v, 1, w->x - 0.8f, w->y + 0.4f, 9.0f, BI_C_NUC, 200u);
        bi_blob_(v, 1, w->x + 0.9f, w->y - 0.3f, 9.0f, BI_C_NUC, 200u);
    }
    for (i = 0; i < BI_EATERS_MAX; i++) {
        const bi_eater_t *e = &s->eater[i];
        const float grow = 1.0f + 0.012f * (float)(e->eaten > 40u ? 40u : e->eaten);

        if (!e->on) continue;
        bi_blob_(v, 0, e->x, e->y, 30.0f * grow, 0xc8a0ffu, 170u);
        for (k = 0; k < 5; k++) {
            float sn, cs;

            sh4der_sincos_(1.2566f * (float)k + 0.5f * shz_sinf(0.8f * t + (float)(k + i)), &sn, &cs);
            bi_blob_(v, 0, e->x + 4.5f * grow * cs, e->y + 4.5f * grow * sn, 20.0f * grow, 0xc8a0ffu, 150u);
        }
        bi_blob_(v, 1, e->x, e->y, 15.0f, BI_C_NUC, 210u);
    }

    /* the germs: two blobs each, that pull apart as a division nears; one blob each when the view holds more
       germs than there is room for pairs */
    for (i = 0; i < BI_GERMS_MAX; i++) shown += s->germ[i].state != BI_G_NONE && sh4der_abs_(s->germ[i].x - v->cx) < 70.0f && sh4der_abs_(s->germ[i].y - v->cy) < 70.0f;
    room = BI_BODY_MAX - v->nbody / 4u;
    for (i = 0; i < BI_GERMS_MAX; i++) {
        const bi_germ_t *g = &s->germ[i];
        const uint32_t rgb = bi_germ_rgb(g->type);
        float r = 12.0f + 5.0f * bi_germ_coat(g), apart, sn, cs;
        unsigned strength = 160u;

        if (g->state == BI_G_NONE) continue;
        if (g->state == BI_G_HIDDEN) {
            if (!(g->seen > 0.0f || focus >= BI_LOOK_FOCUS)) continue;
            strength = g->seen > 0.0f ? 160u : 140u;
        }
        if (g->state == BI_G_HELD) r *= 0.5f + 0.5f * sh4der_sat_(s->white[g->by].t);     /* shrinks as it is eaten */
        if (2u * shown > room) { bi_blob_(v, 0, g->x, g->y, r + 2.0f, rgb, strength); continue; }
        apart = 0.9f + 1.5f * sh4der_sat_(1.0f - g->t_div * 0.5f);
        sh4der_sincos_((float)i * 2.4f + 0.3f * shz_sinf(0.9f * t + (float)i), &sn, &cs);
        bi_blob_(v, 0, g->x + apart * cs, g->y + apart * sn, r, rgb, strength);
        bi_blob_(v, 0, g->x - apart * cs, g->y - apart * sn, r, rgb, strength);
    }
}

/* The blob pictures on screen: one textured quad per run of marked tiles in a row. The rims and the bodies share the
   bodies' tiles (a rim is the same blobs cut lower, so it never passes their quads); the rims and the nuclei are a flat
   colour where the picture's bit is set, through the offset colour. */
static inline void bi_view_show_(bi_view_t *v) {
    const bi_out_t rim = { v->show_rim, &v->nshow_rim, BI_SHOW_MAX, &v->dropped }, body = { v->show_body, &v->nshow_body, BI_SHOW_MAX, &v->dropped };
    const bi_out_t nuc = { v->show_nuc, &v->nshow_nuc, BI_SHOW_MAX, &v->dropped };
    const float step = BI_WIN / (float)BI_TILES, left = BI_SCR_CX - 0.5f * BI_WIN, top = BI_SCR_CY - 0.5f * BI_WIN, uk = 1.0f / (float)BI_TILES;
    unsigned m, row, a, b;

    v->nshow_rim = v->nshow_body = v->nshow_nuc = 0;
    for (m = 0; m < 2u; m++)
        for (row = 0; row < BI_TILES; row++)
            for (a = 0; a < BI_TILES; a = b) {
                const uint8_t *line = &v->mask[m][row * BI_TILES];
                const float y0 = top + step * (float)row, v0 = uk * (float)row;
                float x0, x1;

                if (!line[a]) { b = a + 1u; continue; }
                for (b = a + 1u; b < BI_TILES && line[b]; b++) ;
                x0 = left + step * (float)a; x1 = left + step * (float)b;
                if (m == 0u) {
                    bi_quad_uv_(&rim, x0, y0, x1, y0 + step, BI_Z_RIM, uk * (float)a, v0, uk * (float)b, v0 + uk, 0xff000000u, 0xff000000u | BI_C_RIM);
                    bi_quad_uv_(&body, x0, y0, x1, y0 + step, BI_Z_BODY, uk * (float)a, v0, uk * (float)b, v0 + uk, 0xffffffffu, 0u);
                } else {
                    bi_quad_uv_(&nuc, x0, y0, x1, y0 + step, BI_Z_NUC, uk * (float)a, v0, uk * (float)b, v0 + uk, 0xff000000u, 0xff000000u | BI_C_NUC);
                }
            }
}

/* ---- the screen ---------------------------------------------------------------------------------------------------- */

static inline void bi_view_screen_(bi_view_t *v, const bi_sim_t *s, float focus) {
    const bi_out_t op = { v->op, &v->nop, BI_OP_MAX, &v->dropped }, tr = { v->tr, &v->ntr, BI_TR_MAX, &v->dropped };
    const bi_out_t ghost = { v->ghost, &v->nghost, BI_GHOST_MAX, &v->dropped }, eye = { v->eye, &v->neye, BI_EYE_MAX, &v->dropped };
    const float wall = bi_sy(v, BI_WALL_Y), top = bi_sy(v, BI_Y1 + 40.0f), left = BI_SCR_CX - 0.5f * BI_WIN, right = BI_SCR_CX + 0.5f * BI_WIN;
    unsigned sector = 0;
    int i;

    /* the vessel: the blood, the wall along its lower edge, the seams of the wall's cells, the gates. The wall is
       nearer than the cells, so a white cell under it is hidden and glows through it as a ghost */
    if (wall > 0.0f) {
        bi_quad(&op, left, top, right, wall, BI_Z_VESSEL, 0xff000000u | BI_C_LUMEN);
        bi_quad(&op, left, wall - 3.0f * BI_K, right, wall + 1.0f * BI_K, BI_Z_WALL, 0xff000000u | BI_C_WALL);
        for (i = (int)sh4der_floor_((v->cx - 70.0f) * (1.0f / 15.0f)); i <= (int)((v->cx + 70.0f) * (1.0f / 15.0f)) + 1; i++) {
            const float x = bi_sx(v, 15.0f * (float)i);

            bi_quad(&op, x - 1.0f, wall - 3.0f * BI_K, x + 1.0f, wall + 1.0f * BI_K, BI_Z_WALL + 0.02f, 0xff3c0c16u);
        }
        for (i = 0; i < 14; i++) {                               /* red cells riding the blood */
            const uint32_t h = bi_hash_((uint32_t)i * 2654435761u + 7u);
            const float span = BI_X1 - BI_X0 + 40.0f, speed = 26.0f + (float)(h & 15u);
            float x = (float)(h >> 8 & 1023u) * (span / 1024.0f) + speed * v->time;
            const float y = BI_WALL_Y + 6.0f + (float)(h >> 20 & 15u) * 1.4f;

            x = BI_X0 - 20.0f + (x - span * sh4der_floor_(x * (1.0f / span)));
            if (sh4der_abs_(x - v->cx) > 66.0f) continue;
            bi_disc(&op, bi_sx(v, x), bi_sy(v, y), 3.6f * BI_K, 8u, BI_Z_VESSEL + 0.3f, 0xff000000u | BI_C_WALL, 0xff000000u | BI_C_RED);
        }
        for (i = 0; i < BI_GATES_MAX; i++) {
            const float x = bi_sx(v, s->gate[i].x);

            if (!s->gate[i].on) continue;
            bi_quad(&op, x - 3.0f * BI_K, wall - 3.0f * BI_K, x + 3.0f * BI_K, wall + 1.0f * BI_K, BI_Z_WALL + 0.04f, 0xffffe0a0u);
            bi_tri(&op, x - 4.0f * BI_K, wall + 1.0f * BI_K, x + 4.0f * BI_K, wall + 1.0f * BI_K, x, wall + 5.0f * BI_K, BI_Z_WALL + 0.04f, 0xffffe0a0u);
        }
    }

    /* the cracks that show: a dark tear, filling pale as it is plugged */
    for (i = 0; i < (int)s->cracks; i++) {
        const bi_crack_t *c = &s->crack[i];
        const float x = bi_sx(v, c->x), y = bi_sy(v, c->y), k = BI_K;

        if (!c->found) continue;
        bi_tri(&op, x - 6.0f * k, y + 1.0f * k, x + 1.0f * k, y - 5.0f * k, x + 2.0f * k, y + 1.5f * k, BI_Z_VESSEL, 0xff101410u);
        bi_tri(&op, x - 1.0f * k, y - 1.0f * k, x + 6.0f * k, y - 2.0f * k, x + 1.0f * k, y + 5.0f * k, BI_Z_VESSEL, 0xff101410u);
        if (c->plug > 0.0f) bi_disc(&op, x, y, 5.0f * k * c->plug, 8u, BI_Z_VESSEL + 0.1f, 0xfff0e8d8u, 0xffb0a898u);
    }

    /* the white cells under the wall: a soft disc each, shown only where the wall covers them */
    for (i = 0; i < BI_WHITES_MAX; i++) {
        const bi_white_t *w = &s->white[i];
        const float k = BI_K / BI_TK;      /* a hidden picture's pixels to the screen's */
        const uint32_t mid = 0xff000000u | BI_C_GHOST, edge = 0xff000000u | BI_C_WALL;

        if (w->state < BI_W_SQUEEZE || w->state > BI_W_EAT || w->y < BI_WALL_Y - 12.0f || sh4der_abs_(w->x - v->cx) > 70.0f) continue;
        if (w->state == BI_W_SQUEEZE) {    /* long and thin through the wall, as its blobs */
            bi_disc(&ghost, bi_sx(v, w->x), bi_sy(v, w->y + 2.0f), 0.5f * 13.0f * k, 8u, BI_Z_GHOST, mid, edge);
            bi_disc(&ghost, bi_sx(v, w->x), bi_sy(v, w->y - 1.0f), 0.5f * 13.0f * k, 8u, BI_Z_GHOST, mid, edge);
        } else {
            bi_disc(&ghost, bi_sx(v, w->x), bi_sy(v, w->y), 0.5f * 20.0f * k, 8u, BI_Z_GHOST, mid, edge);
        }
    }

    /* the eyepiece: black outside the circle, out to the screen's corners */
    {
        const unsigned sides = 48u;
        float s0 = 0.0f, c0 = 1.0f;
        unsigned k;

        for (k = 0; k < sides; k++) {
            bi_rec_t *q = bi_take_(&eye, 4u);
            float s1, c1;

            sh4der_sincos_(6.2831853f * (float)(k + 1u) / (float)sides, &s1, &c1);
            if (q) {
                bi_put_(q, BI_SCR_CX + BI_EYE_R * c0, BI_SCR_CY + BI_EYE_R * s0, BI_Z_MASK, 0xff000000u);
                bi_put_(q + 1, BI_SCR_CX + 440.0f * c0, BI_SCR_CY + 440.0f * s0, BI_Z_MASK, 0xff000000u);
                bi_put_(q + 2, BI_SCR_CX + BI_EYE_R * c1, BI_SCR_CY + BI_EYE_R * s1, BI_Z_MASK, 0xff000000u);
                bi_put_(q + 3, BI_SCR_CX + 440.0f * c1, BI_SCR_CY + 440.0f * s1, BI_Z_MASK, 0xff000000u);
            }
            s0 = s1; c0 = c1;
        }
    }

    /* under the cells: the burners' poison, the eaters' circles */
    for (i = 0; i < BI_GERMS_MAX; i++) {
        const float r = bi_germ_burn_r(&s->germ[i]);

        if (r > 0.0f && sh4der_abs_(s->germ[i].x - v->cx) < 90.0f && sh4der_abs_(s->germ[i].y - v->cy) < 90.0f)
            bi_disc(&tr, bi_sx(v, s->germ[i].x), bi_sy(v, s->germ[i].y), r * BI_K, 16u, BI_Z_UNDER, 0x66ff5010u, 0x00ff5010u);
    }
    for (i = 0; i < BI_EATERS_MAX; i++)
        if (s->eater[i].on)
            bi_ring(&tr, bi_sx(v, s->eater[i].x), bi_sy(v, s->eater[i].y), (BI_EATER_R - 0.6f) * BI_K, BI_EATER_R * BI_K, 32u, BI_Z_UNDER, 0x50c8a0ffu);

    /* the crosshair, ringed while the focus is deep enough to show the hiders */
    {
        const uint32_t c = focus >= BI_LOOK_FOCUS ? 0xd0a0c0ffu : 0xd0ffffffu;

        bi_quad(&tr, BI_SCR_CX - 14.0f, BI_SCR_CY - 1.0f, BI_SCR_CX - 5.0f, BI_SCR_CY + 1.0f, BI_Z_HUD, c);
        bi_quad(&tr, BI_SCR_CX + 5.0f, BI_SCR_CY - 1.0f, BI_SCR_CX + 14.0f, BI_SCR_CY + 1.0f, BI_Z_HUD, c);
        bi_quad(&tr, BI_SCR_CX - 1.0f, BI_SCR_CY - 14.0f, BI_SCR_CX + 1.0f, BI_SCR_CY - 5.0f, BI_Z_HUD, c);
        bi_quad(&tr, BI_SCR_CX - 1.0f, BI_SCR_CY + 5.0f, BI_SCR_CX + 1.0f, BI_SCR_CY + 14.0f, BI_Z_HUD, c);
        if (focus >= BI_LOOK_FOCUS) bi_ring(&tr, BI_SCR_CX, BI_SCR_CY, BI_LOOK_R * BI_K - 1.5f, BI_LOOK_R * BI_K, 40u, BI_Z_HUD, 0x70a0c0ffu);
    }

    /* arrows on the rim toward germs and open cracks out of view: one per twelfth of the circle */
    for (i = 0; i < BI_GERMS_MAX + (int)s->cracks; i++) {
        const int crack = i >= BI_GERMS_MAX;
        float x, y, d2, inv, sn, cs, ax, ay;
        unsigned sec;

        if (crack) {
            const bi_crack_t *c = &s->crack[i - BI_GERMS_MAX];

            if (!c->found || !bi_crack_open(c)) continue;
            x = c->x; y = c->y;
        } else {
            if (s->germ[i].state == BI_G_NONE || s->germ[i].state == BI_G_HIDDEN) continue;
            x = s->germ[i].x; y = s->germ[i].y;
        }
        x -= v->cx; y -= v->cy;
        d2 = sh4der_len2_(x, y);
        if (d2 < (BI_EYE_R / BI_K) * (BI_EYE_R / BI_K)) continue;
        inv = shz_inv_sqrtf(d2);
        cs = x * inv; sn = -y * inv;                             /* screen y runs down */
        sec = (unsigned)((shz_atan2f(sn, cs) + 3.1415927f) * (12.0f / 6.2831853f)) % 12u;
        if (sector & (1u << (sec + (crack ? 12u : 0u)))) continue;
        sector |= 1u << (sec + (crack ? 12u : 0u));
        ax = BI_SCR_CX + (BI_EYE_R - 6.0f) * cs; ay = BI_SCR_CY + (BI_EYE_R - 6.0f) * sn;
        bi_tri(&tr, ax, ay, ax - 14.0f * cs - 7.0f * sn, ay - 14.0f * sn + 7.0f * cs, ax - 14.0f * cs + 7.0f * sn, ay - 14.0f * sn - 7.0f * cs,
               BI_Z_HUD, crack ? 0xe0ffffffu : 0xe0000000u | bi_germ_rgb(s->germ[i].type));
    }

    /* the thermometer on the left, the energy on the right, the score at the top right */
    {
        const float f = sh4der_sat_(s->fever), y0 = 110.0f, y1 = 370.0f, yf = y1 - (y1 - y0) * f;
        const uint32_t hot = 0xff000000u | ((uint32_t)255u << 16) | ((uint32_t)(220.0f * (1.0f - f)) << 8) | 0x20u;
        char num[12];

        bi_quad(&tr, 26.0f, y0 - 4.0f, 46.0f, y1 + 4.0f, BI_Z_HUD, 0xc0101820u);
        bi_quad(&tr, 30.0f, yf, 42.0f, y1, BI_Z_HUD + 0.1f, hot);
        bi_disc(&tr, 36.0f, y1 + 14.0f, 14.0f, 12u, BI_Z_HUD + 0.1f, hot, hot);
        for (i = 0; i < s->energy && i < 24; i++) {
            const float y = 370.0f - 11.0f * (float)i;

            bi_quad(&tr, 598.0f, y - 8.0f, 612.0f, y, BI_Z_HUD, i < BI_COST_GATE ? 0xffffe0a0u : i < BI_COST_PLUG ? 0xfff0e8d8u : 0xffc8a0ffu);
        }
        sh4der_hiscore_number(num, bi_score(s));
        bi_text(&tr, 628.0f - bi_text_w(num, 3.0f), 24.0f, 3.0f, num, BI_Z_HUD, 0xffffffffu);
    }
}

/* The alarm's light rings: one disc over the alarm's reach, its band of waves running out as the alarm ages (the
   alarm lasts half a second: bi_sim.h sets alarm_t to 0.5). Each cell of the disc becomes one strip; a cell whose
   corners are all clear is left out, so the disc costs fill only inside the band. */
static inline void bi_view_ring_(bi_view_t *v, const bi_sim_t *s) {
    static const unsigned order[2][4] = { { 0u, 1u, 2u, 0u }, { 0u, 1u, 3u, 2u } };     /* a cell's loop as a strip */
    const bi_out_t o = { v->ring, &v->nring, BI_RING_MAX, &v->dropped };
    float centre[3], au[3] = { 0.0f, 0.0f, 0.0f }, av[3] = { 0.0f, 0.0f, 0.0f }, age, front;
    unsigned j, k, c, idx[4];

    v->nring = 0;
    if (s->alarm_t <= 0.0f) return;
    age = 0.5f - s->alarm_t;
    front = sh4der_sat_(2.0f * age);
    centre[0] = bi_sx(v, s->alarm_x); centre[1] = bi_sy(v, s->alarm_y); centre[2] = BI_Z_UNDER + 0.1f;
    au[0] = av[1] = BI_ALARM_R * BI_K;
    sh4der_ripple_disc(v->disc, centre, au, av, front, SH4DER_RIPPLE_WIDTH, 1.0f - 0.5f * front, BI_C_ALARM,
                       sh4der_ripple_word(SH4DER_RIPPLE_CONTRAST, sh4der_ripple_q(age, BI_RING_SPEED)));
    for (j = 0; j < SH4DER_RIPPLE_BANDS; j++)
        for (k = 0; k < SH4DER_RIPPLE_SECTORS; k++) {
            const unsigned n = sh4der_ripple_cell(j, k, idx);
            uint32_t lit = 0;
            bi_rec_t *r;

            for (c = 0; c < n; c++) lit |= v->disc[idx[c]].argb >> 24;
            if (!lit || !(r = bi_take_(&o, n))) continue;
            for (c = 0; c < n; c++) {
                const uint32_t flags = r[c].flags;

                r[c] = v->disc[idx[order[n == 4u][c]]];
                r[c].flags = flags;
            }
        }
}

/* The haze at a depth z (1/w) for a focus (0 shallow .. 1 deep), 0 .. 1: the depth's place between the cells on top
   (BI_Z_OVER, place 0) and the tissue (BI_Z_DEEP, place 1), and a smooth rise as that place moves away from the
   focus. The most it rises to runs from BI_HAZE_TOP on top to BI_HAZE_DEEP in the tissue. */
static inline float bi_haze_value(float z, float focus) {
    const float place = sh4der_sat_((BI_Z_OVER - z) * (1.0f / (BI_Z_OVER - BI_Z_DEEP)));
    const float most = BI_HAZE_TOP + (BI_HAZE_DEEP - BI_HAZE_TOP) * place;
    const float t = sh4der_sat_((sh4der_abs_(place - sh4der_sat_(focus)) - 0.15f) * (1.0f / 0.55f));

    return most * t * t * (3.0f - 2.0f * t);
}

/* this frame's fog table and the sheets that read it; a sheet the table leaves clear is not drawn */
static inline void bi_view_haze_(bi_view_t *v, float focus) {
    const bi_out_t o = { v->haze, &v->nhaze, BI_HAZE_MAX, &v->dropped };
    const float left = BI_SCR_CX - 0.5f * BI_WIN, right = BI_SCR_CX + 0.5f * BI_WIN;
    unsigned k;

    for (k = 0; k < SH4DER_FOGCURVE_TABLE; k++)
        v->haze_tbl[k] = bi_haze_value(sh4der_fogcurve_scale(k) * (1.0f / BI_HAZE_FAR), focus);
    v->nhaze = 0;
    if (sh4der_fogcurve_at(v->haze_tbl, BI_HAZE_FAR, BI_Z_DEEP) > 0.008f) bi_quad(&o, left, 0.0f, right, 480.0f, BI_Z_DEEP, 0xffffffffu);
    if (sh4der_fogcurve_at(v->haze_tbl, BI_HAZE_FAR, BI_Z_OVER) > 0.008f) bi_quad(&o, left, 0.0f, right, 480.0f, BI_Z_OVER, 0xffffffffu);
}

/* One frame's records from the game's state. (x, y): where the microscope looks; focus 0 shallow .. 1 deep; time:
   the frame's clock in seconds. */
static inline void bi_view_build(bi_view_t *v, const bi_sim_t *s, float x, float y, float focus, float time) {
    v->cx = x; v->cy = y;
    bi_view_clamp(&v->cx, &v->cy);
    v->time = time;
    v->nop = v->nghost = v->neye = v->ntr = 0;
    v->dropped = 0;
    bi_view_cones_(v, s, focus);
    bi_view_blobs_(v, s, focus);
    bi_view_show_(v);
    bi_view_screen_(v, s, focus);
    bi_view_ring_(v, s);
    bi_view_haze_(v, focus);
}

/* The length of the strip that starts at rec[i] (3 or 4, by its end mark), or 0 at the set's end. */
static inline unsigned bi_strip_len(const bi_rec_t *rec, unsigned i, unsigned n) {
    unsigned k;

    for (k = i; k < n; k++) if (rec[k].flags == 0xf0000000u) return k - i + 1u;
    return 0u;
}

#endif
