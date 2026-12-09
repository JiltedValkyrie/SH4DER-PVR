/*
   ███╗   ███╗ ██████╗ ██████╗ ██████╗  ██████╗ ██╗  ██╗
   ████╗ ████║██╔═══██╗██╔══██╗██╔══██╗██╔═══██╗╚██╗██╔╝
   ██╔████╔██║██║   ██║██║  ██║██████╔╝██║   ██║ ╚███╔╝
   ██║╚██╔╝██║██║   ██║██║  ██║██╔══██╗██║   ██║ ██╔██╗
   ██║ ╚═╝ ██║╚██████╔╝██████╔╝██████╔╝╚██████╔╝██╔╝ ██╗
   ╚═╝     ╚═╝ ╚═════╝ ╚═════╝ ╚═════╝  ╚═════╝ ╚═╝  ╚═╝

   SH4DER-PVR: modifier-volume masks (closed prisms the PVR tests every pixel against, for no fill: the surfaces inside
   them drawn darker, or the shape of a mask)

   sh4der_modbox.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: a prism extruded along a light (sh4der_modbox_extrude) takes the light's direction as fixed; build it
   again if the light moves.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: inclusion prisms in the opaque modifier list, receivers compiled through sh4der_modbox_receiver, the
               cheap shadow switched on once per frame (pvr_set_shadow_scale(1, SH4DER_MODBOX_SCALE))
   Do:         keep every prism wholly in front of the near plane (sh4der_modbox_project refuses one that is not);
               reach a prism's bottom cap under every surface it must mark; give faces that turn away from a light
               the darkened colour themselves, with no modifier bit
   Do not:     put a volume in the translucent list; send part of a prism (an open volume marks the wrong pixels);
               build on what an exclusion volume does until the console has shown which reading it follows
   See:        wiki/effects/modbox.md (settings, human guide), README.md "The modbox effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_modbox.h
    \brief   Modifier-volume masks: closed prisms that mark, for every pixel, whether the surface there is inside.

    How it works. The PVR keeps one flag per pixel for the opaque list. A modifier volume is a closed shape sent as
    triangles in the opaque modifier list; for every pixel the chip counts the volume's triangles in front of the
    nearest opaque surface, and an odd count means the surface is inside. An inclusion volume sets the flag where the
    surface is inside it. A polygon compiled with the modifier bit then draws in a second way where the flag is set: in
    the cheap shadow mode its colour is multiplied by one scale for the whole frame (pvr_set_shadow_scale). The test is
    exact and costs no fill: the volumes are never drawn.

    What an exclusion volume does is not settled. The hardware manual's words say it makes the inside of the volume
    area 0 (sh4der_modbox_apply's SH4DER_MODBOX_WORDS). The formula on the same page, and a model of the chip, say the
    flag becomes "flag AND inside" for every pixel the volume covers on the screen, and pixels it never covers keep
    their flag (SH4DER_MODBOX_FORMULA). The two give opposite answers inside the volume's screen outline. A console
    test with one inclusion box and one exclusion box over a floor decides it.

    Use.
      1. At load: sh4der_modbox_hdrs for an inclusion pair (and an exclusion pair if you test them); one receiver
         header per surface kind, through sh4der_modbox_receiver. The program's pvr_init must give the opaque modifier
         list bins (opb_sizes[1], PVR_BINSIZE_16).
      2. Each frame: build each prism in world space (sh4der_modbox_box, sh4der_modbox_extrude for a flat convex
         shape pushed along a light, or sh4der_modbox_prism), then sh4der_modbox_project with the frame's view
         (sh4der_modbox_view). A 0 means a corner is not in front of the near plane: leave that prism out whole.
      3. Draw the receivers in the opaque list. Then open PVR_LIST_OP_MOD and sh4der_modbox_send each prism in the
         order their flags combine; close the list.

    The model. sh4der_modbox_inside is the prism's own test in world space; sh4der_modbox_sample counts the prism's
    projected triangles in front of a surface at one pixel sample, as the chip does; sh4der_modbox_apply combines a
    volume with the flag under each reading of the manual. A program reads a render back and compares it with these.

    No allocation, no globals.

    Maturity: wiki/features.md
    The effect: shadows that wrap exactly over every step and edge; a mask with the shape of any closed solid.
    Typical use: a shadow puppet or a cloud's shadow over uneven ground, a spotlight's reach, a window that shows a
    second look of the surfaces behind it.
    Use it for: marking the pixels whose surface lies inside a closed convex shape, with no work per pixel.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_MODBOX_H
#define SH4DER_MODBOX_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_guard.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

#define SH4DER_MODBOX_SIDES_MAX   8u        /**< \brief A prism's base corners at most. */
#define SH4DER_MODBOX_CORNERS_MAX 16u       /**< \brief Twice the base corners: the top cap, then the bottom cap. */
#define SH4DER_MODBOX_TRIS_MAX    28u       /**< \brief A prism's triangles at most: 4 n - 4 for n base corners. */
#define SH4DER_MODBOX_SCALE       0.5f      /**< \brief The cheap shadow's scale: a marked surface's colour times this. */
#define SH4DER_MODBOX_LIFT        0.05f     /**< \brief World units the top cap sits off a card, along the light. */
#define SH4DER_MODBOX_NEAR        0.3f      /**< \brief World units: the near plane a prism must lie beyond. */

/** \brief How a volume combines with the pixel flag. */
enum {
    SH4DER_MODBOX_INCLUDE,              /**< \brief The flag is set where the surface is inside. */
    SH4DER_MODBOX_EXCLUDE               /**< \brief Unsettled: see the readings. */
};

/** \brief The readings of what an exclusion volume does (an inclusion volume is "flag OR inside" in every one). */
enum {
    SH4DER_MODBOX_WORDS,                /**< \brief The manual's words: the inside becomes area 0 (flag AND NOT inside). */
    SH4DER_MODBOX_FORMULA,              /**< \brief The manual's formula: where the volume covers the screen, flag AND inside. */
    SH4DER_MODBOX_IGNORED,              /**< \brief The volume changes nothing. */
    SH4DER_MODBOX_UNION,                /**< \brief The volume acts as an inclusion one. */
    SH4DER_MODBOX_READINGS
};

/** \brief A closed convex prism: corners 0 .. n-1 are the top cap, n .. 2n-1 the bottom cap, corner n + i under
    corner i; plane k is a face's outward normal and offset, a point q inside when n . q < d for every face (the n
    sides, then the top cap, then the bottom cap). */
typedef struct {
    unsigned n;
    float p[SH4DER_MODBOX_CORNERS_MAX][3];
    float plane[SH4DER_MODBOX_SIDES_MAX + 2u][4];
} sh4der_modbox_t;

/** \brief A view: the eye, its right, up and forward axes (unit), the focal length and the screen centre in pixels,
    and the near plane's depth. A point's view space is (x right, y up, z depth in front). */
typedef struct { float eye[3], r[3], u[3], f[3], focal, cx, cy, near; } sh4der_modbox_view_t;

/* a - b */
static inline void sh4der_modbox_sub_(const float a[3], const float b[3], float out[3]) {
    out[0] = a[0] - b[0]; out[1] = a[1] - b[1]; out[2] = a[2] - b[2];
}

/** \brief A prism from its two caps, n corners each, corner i of `bottom` under corner i of `top`, both caps convex
    and in the same turning order, each side's four corners on one plane. Returns 0 (and n 0) when n is under 3 or
    over SH4DER_MODBOX_SIDES_MAX or a face has no area. */
static inline int sh4der_modbox_prism(sh4der_modbox_t *m, const float (*top)[3], const float (*bottom)[3], unsigned n) {
    float mid[3] = { 0.0f, 0.0f, 0.0f };
    unsigned i, k;

    m->n = 0u;
    if (n < 3u || n > SH4DER_MODBOX_SIDES_MAX) return 0;
    for (i = 0; i < n; i++)
        for (k = 0; k < 3u; k++) {
            m->p[i][k] = top[i][k];
            m->p[n + i][k] = bottom[i][k];
            mid[k] += top[i][k] + bottom[i][k];
        }
    for (k = 0; k < 3u; k++) mid[k] *= sh4der_div_(0.5f, (float)n);
    for (i = 0; i < n + 2u; i++) {
        /* three corners of face i: a side (top i, top i+1, bottom i), the top cap (0, 1, 2), the bottom cap */
        const float *a, *b, *c;
        float e1[3], e2[3], nv[3], len2, d;

        if (i < n) { a = m->p[i]; b = m->p[(i + 1u) % n]; c = m->p[n + i]; }
        else if (i == n) { a = m->p[0]; b = m->p[1]; c = m->p[2]; }
        else { a = m->p[n]; b = m->p[n + 1u]; c = m->p[n + 2u]; }
        sh4der_modbox_sub_(b, a, e1);
        sh4der_modbox_sub_(c, a, e2);
        sh4der_cross_(e1, e2, nv);
        len2 = sh4der_len3_(nv[0], nv[1], nv[2]);
        if (!(len2 > 1e-12f)) return 0;
        sh4der_norm3_(nv);
        d = sh4der_dot3_(nv, a);
        if (sh4der_dot3_(nv, mid) > d) { nv[0] = -nv[0]; nv[1] = -nv[1]; nv[2] = -nv[2]; d = -d; }   /* outward */
        for (k = 0; k < 3u; k++) m->plane[i][k] = nv[k];
        m->plane[i][3] = d;
    }
    m->n = n;
    return 1;
}

/** \brief An upright box from corner lo to corner hi (lo below hi on every axis): its top at hi[1], its bottom at lo[1]. */
static inline int sh4der_modbox_box(sh4der_modbox_t *m, const float lo[3], const float hi[3]) {
    const float top[4][3] = { { lo[0], hi[1], lo[2] }, { hi[0], hi[1], lo[2] }, { hi[0], hi[1], hi[2] }, { lo[0], hi[1], hi[2] } };
    const float bot[4][3] = { { lo[0], lo[1], lo[2] }, { hi[0], lo[1], lo[2] }, { hi[0], lo[1], hi[2] }, { lo[0], lo[1], hi[2] } };

    return sh4der_modbox_prism(m, top, bot, 4u);
}

/** \brief A flat convex shape of n corners pushed along a light: `dir` is the way the light travels (any length, with a
    downward part), the top cap sits `lift` along it from the shape and the bottom cap on the plane y = floor_y. Returns 0
    when the light does not travel down or a corner is not above floor_y. */
static inline int sh4der_modbox_extrude(sh4der_modbox_t *m, const float (*poly)[3], unsigned n, const float dir[3], float lift, float floor_y) {
    float top[SH4DER_MODBOX_SIDES_MAX][3], bot[SH4DER_MODBOX_SIDES_MAX][3], l[3] = { dir[0], dir[1], dir[2] }, ily;
    unsigned i, k;

    m->n = 0u;
    if (n < 3u || n > SH4DER_MODBOX_SIDES_MAX) return 0;
    sh4der_norm3_(l);
    if (!(l[1] < -1e-3f)) return 0;
    ily = shz_invf(l[1]);
    for (i = 0; i < n; i++) {
        const float y = poly[i][1] + lift * l[1];
        const float t = (floor_y - y) * ily;

        if (!(y > floor_y)) return 0;
        for (k = 0; k < 3u; k++) {
            top[i][k] = poly[i][k] + lift * l[k];
            bot[i][k] = top[i][k] + t * l[k];
        }
        bot[i][1] = floor_y;
    }
    return sh4der_modbox_prism(m, (const float (*)[3])top, (const float (*)[3])bot, n);
}

/** \brief 1 when the world point q is inside the prism (on the inner side of every face). */
static inline int sh4der_modbox_inside(const sh4der_modbox_t *m, const float q[3]) {
    unsigned i;

    if (!m->n) return 0;
    for (i = 0; i < m->n + 2u; i++)
        if (!(sh4der_dot3_(m->plane[i], q) < m->plane[i][3])) return 0;
    return 1;
}

/** \brief The prism's triangles: 4 n - 4 (0 for an empty prism). */
static inline unsigned sh4der_modbox_ntri(const sh4der_modbox_t *m) { return m->n ? 4u * m->n - 4u : 0u; }

/** \brief Triangle k's three corners (indices into m->p): the top cap's fan, the bottom cap's fan, then two per side. */
static inline void sh4der_modbox_tri(const sh4der_modbox_t *m, unsigned k, unsigned idx[3]) {
    const unsigned n = m->n;

    if (k < n - 2u) { idx[0] = 0u; idx[1] = k + 1u; idx[2] = k + 2u; return; }
    k -= n - 2u;
    if (k < n - 2u) { idx[0] = n; idx[1] = n + k + 2u; idx[2] = n + k + 1u; return; }
    k -= n - 2u;
    {
        const unsigned s = k >> 1, t = (s + 1u) % n;

        if (k & 1u) { idx[0] = t; idx[1] = n + t; idx[2] = n + s; }
        else        { idx[0] = s; idx[1] = t;     idx[2] = n + s; }
    }
}

/** \brief A view from `eye` toward `target`, world up +y; `focal` in pixels, (cx, cy) the screen centre. Returns 0 when
    the eye looks straight up or down or at itself. */
static inline int sh4der_modbox_view(sh4der_modbox_view_t *v, const float eye[3], const float target[3], float focal, float cx, float cy, float near) {
    static const float up[3] = { 0.0f, 1.0f, 0.0f };
    unsigned k;

    for (k = 0; k < 3u; k++) { v->eye[k] = eye[k]; v->f[k] = target[k] - eye[k]; }
    sh4der_norm3_(v->f);
    sh4der_cross_(v->f, up, v->r);
    if (!(sh4der_len3_(v->r[0], v->r[1], v->r[2]) > 1e-8f)) return 0;
    sh4der_norm3_(v->r);
    sh4der_cross_(v->r, v->f, v->u);
    v->focal = focal; v->cx = cx; v->cy = cy; v->near = near;
    return 1;
}

/** \brief A world point in view space. */
static inline void sh4der_modbox_to_view(const sh4der_modbox_view_t *v, const float w[3], float out[3]) {
    float d[3];

    sh4der_modbox_sub_(w, v->eye, d);
    out[0] = sh4der_dot3_(d, v->r);
    out[1] = sh4der_dot3_(d, v->u);
    out[2] = sh4der_dot3_(d, v->f);
}

/** \brief A view-space point on the screen: x and y in pixels, z the PVR's depth 1/w. The point must lie in front. */
static inline void sh4der_modbox_to_screen(const sh4der_modbox_view_t *v, const float vw[3], float scr[3]) {
    const float iz = shz_invf(vw[2]);

    scr[0] = v->cx + v->focal * vw[0] * iz;
    scr[1] = v->cy - v->focal * vw[1] * iz;
    scr[2] = iz;
}

/** \brief The prism's corners in view space (`vw`) and on the screen (`scr`). Returns 0 when a corner is not beyond
    the view's near plane: the prism cannot be sent whole, so send none of it. */
static inline int sh4der_modbox_project(const sh4der_modbox_view_t *v, const sh4der_modbox_t *m, float scr[][3], float vw[][3]) {
    unsigned i;

    if (!m->n) return 0;
    for (i = 0; i < 2u * m->n; i++) {
        sh4der_modbox_to_view(v, m->p[i], vw[i]);
        if (!(vw[i][2] > v->near)) return 0;
        sh4der_modbox_to_screen(v, vw[i], scr[i]);
    }
    return 1;
}

/** \brief 1 when the screen triangle a, b, c covers the sample (px, py), with *iz its 1/w there. A sample on an edge
    counts on either side: a model that compares with the chip leaves the pixels at edges out. */
static inline int sh4der_modbox_covers(const float a[3], const float b[3], const float c[3], float px, float py, float *iz) {
    const float area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
    float w0, w1, w2, k;

    if (sh4der_abs_(area) < 1e-6f) return 0;
    w0 = (b[0] - px) * (c[1] - py) - (b[1] - py) * (c[0] - px);
    w1 = (c[0] - px) * (a[1] - py) - (c[1] - py) * (a[0] - px);
    w2 = (a[0] - px) * (b[1] - py) - (a[1] - py) * (b[0] - px);
    if (area < 0.0f) { w0 = -w0; w1 = -w1; w2 = -w2; }
    if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) return 0;
    k = shz_invf(area < 0.0f ? -area : area);
    *iz = (w0 * a[2] + w1 * b[2] + w2 * c[2]) * k;
    return 1;
}

/** \brief The chip's test at one pixel sample: *covered is 1 when any of the prism's triangles covers (px, py), *inside
    is 1 when an odd number of them lies in front of the surface there (1/w above `surface_iz`). `scr` is from
    sh4der_modbox_project. */
static inline void sh4der_modbox_sample(const sh4der_modbox_t *m, const float scr[][3], float px, float py, float surface_iz,
                                        int *inside, int *covered) {
    const unsigned nt = sh4der_modbox_ntri(m);
    unsigned k, idx[3], front = 0u, hit = 0u;
    float iz;

    for (k = 0; k < nt; k++) {
        sh4der_modbox_tri(m, k, idx);
        if (!sh4der_modbox_covers(scr[idx[0]], scr[idx[1]], scr[idx[2]], px, py, &iz)) continue;
        hit++;
        front += iz > surface_iz;
    }
    *covered = hit > 0u;
    *inside = (int)(front & 1u);
}

/** \brief The pixel flag after one volume: `kind` SH4DER_MODBOX_INCLUDE or _EXCLUDE, `reading` how an exclusion volume
    is read (SH4DER_MODBOX_WORDS ..), `inside` and `covered` the volume's test at the pixel. */
static inline int sh4der_modbox_apply(int flag, int kind, unsigned reading, int inside, int covered) {
    if (kind == SH4DER_MODBOX_INCLUDE) return flag || inside;
    switch (reading) {
    case SH4DER_MODBOX_WORDS:   return flag && !inside;
    case SH4DER_MODBOX_FORMULA: return covered ? flag && inside : flag;
    case SH4DER_MODBOX_UNION:   return flag || inside;
    default:                    return flag;
    }
}

#ifdef _arch_dreamcast
/** \brief The two headers of one kind of volume in the opaque modifier list, no culling: `first` goes before every
    triangle but a volume's last, `last` before its last (it closes the volume as an inclusion or an exclusion one). */
static inline void sh4der_modbox_hdrs(pvr_mod_hdr_t *first, pvr_mod_hdr_t *last, int kind) {
    pvr_mod_compile(first, PVR_LIST_OP_MOD, PVR_MODIFIER_OTHER_POLY, PVR_CULLING_NONE);
    pvr_mod_compile(last, PVR_LIST_OP_MOD, kind == SH4DER_MODBOX_EXCLUDE ? PVR_MODIFIER_EXCLUDE_LAST_POLY : PVR_MODIFIER_INCLUDE_LAST_POLY,
                    PVR_CULLING_NONE);
}

/** \brief Makes a polygon context a receiver: the modifier bit on, the cheap shadow mode (one colour set, scaled
    inside). Call it on a context for the opaque list before pvr_poly_compile. */
static inline void sh4der_modbox_receiver(pvr_poly_cxt_t *cxt) {
    cxt->fmt.modifier = true;
    cxt->gen.modifier_mode = false;
}

/** \brief Sends one prism inside the open opaque modifier list: each triangle tested with sh4der_tri_area_ok in view
    space (a triangle with no area is drawn by the chip as a line, so it is dropped; it covers no pixel), `first` before
    the kept triangles, `last` before the last of them. `scr` and `vw` are from sh4der_modbox_project. Returns the
    triangles sent; 0 sends nothing. */
static inline unsigned sh4der_modbox_send(const sh4der_modbox_t *m, const float scr[][3], const float vw[][3], float near,
                                          const pvr_mod_hdr_t *first, const pvr_mod_hdr_t *last) {
    static pvr_modifier_vol_t t __attribute__((aligned(32)));
    unsigned keep[SH4DER_MODBOX_TRIS_MAX];
    const unsigned nt = sh4der_modbox_ntri(m);
    unsigned k, n = 0u, idx[3];

    if (!sh4der_poly_hdr_ok((const uint32_t *)first) || !sh4der_poly_hdr_ok((const uint32_t *)last)) return 0u;
    for (k = 0; k < nt; k++) {
        sh4der_modbox_tri(m, k, idx);
        if (sh4der_tri_area_ok(vw[idx[0]], vw[idx[1]], vw[idx[2]], near, SH4DER_GUARD_MIN_AREA2)) keep[n++] = k;
    }
    for (k = 0; k < n; k++) {
        if (k == 0u && n > 1u) pvr_prim((void *)first, sizeof *first);
        if (k + 1u == n) pvr_prim((void *)last, sizeof *last);
        sh4der_modbox_tri(m, keep[k], idx);
        t.flags = PVR_CMD_VERTEX_EOL;
        t.ax = scr[idx[0]][0]; t.ay = scr[idx[0]][1]; t.az = scr[idx[0]][2];
        t.bx = scr[idx[1]][0]; t.by = scr[idx[1]][1]; t.bz = scr[idx[1]][2];
        t.cx = scr[idx[2]][0]; t.cy = scr[idx[2]][1]; t.cz = scr[idx[2]][2];
        t.d1 = t.d2 = t.d3 = t.d4 = t.d5 = t.d6 = 0u;
        pvr_prim(&t, sizeof t);
    }
    return n;
}
#endif

#endif /* SH4DER_MODBOX_H */
