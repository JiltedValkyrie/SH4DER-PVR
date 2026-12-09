/*
   ██████╗  █████╗ ██╗  ██╗███████╗██╗   ██╗██╗███████╗██╗    ██╗
   ██╔══██╗██╔══██╗██║ ██╔╝██╔════╝██║   ██║██║██╔════╝██║    ██║
   ██████╔╝███████║█████╔╝ █████╗  ██║   ██║██║█████╗  ██║ █╗ ██║
   ██╔══██╗██╔══██║██╔═██╗ ██╔══╝  ╚██╗ ██╔╝██║██╔══╝  ██║███╗██║
   ██████╔╝██║  ██║██║  ██╗███████╗ ╚████╔╝ ██║███████╗╚███╔███╔╝
   ╚═════╝ ╚═╝  ╚═╝╚═╝  ╚═╝╚══════╝  ╚═══╝  ╚═╝╚══════╝ ╚══╝╚══╝

   SH4DER-PVR: baked views (a small rigid model turned by the PVR's texture filter, from views stored at load)

   sh4der_bakeview.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: a light baked into the keys keeps its direction against the line of sight, not the world.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: 16 yaw keys (SH4DER_BAKEVIEW_YAW) and 9 pitch keys, the x and y textures baked at load, a 64 x 64 RGB565
               render target with dithering off, read back after its render in the same frame
   Do:         round each object's angles to whole filter steps (sh4der_bakeview_cell does); give every row quad 1/w = 1.0
               and cover its pixel row whole; read HALF_OFFSET once and pass its two bits as `sample` and `half`; turn
               the slopes by the object's roll (sh4der_bakeview_roll) when it banks
   Do not:     use it for the ground or anything large and near (one depth for the whole object); leave dithering on (the
               codes must reach the target exactly); mix another palette format into the same scene (the format is global)
   See:        wiki/effects/bakeview.md (settings, human guide), README.md "The bakeview effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_bakeview.h
    \brief   Baked views: the PVR works out where every vertex of a small rigid model lands on screen, with no transform.
             At load the SH-4 stores each vertex's place as seen from a grid of directions (the keys). Each frame one
             filtered quad a row reads, for every vertex at once, the four keys nearest the object's real direction and
             blends them; the SH-4 reads the result back and turns each code into a screen position through a small table.

    The keys. A key is a yaw (a turn about the model's up axis: SH4DER_BAKEVIEW_YAW steps round a full turn) and a pitch
    (nose up or down: SH4DER_BAKEVIEW_PITCH steps from -90 to +90 degrees). Key (i, j) is the rotation Rx(pitch j) Ry(yaw i)
    (sh4der_bakeview_key). For each vertex and key the baker keeps the rotated x and y over the model's radius, biased into
    one byte (sh4der_bakeview_code: -1 is 0, +1 is 255).

    The textures. 256 x 256 texels, 8-bit palette indices, twiddled, one texture a coordinate. Each vertex owns a block of
    (yaw + 1) x pitch texels: the yaw keys plus a copy of the first, so a blend wraps from the last key to the first. Blocks
    run left to right, then down (sh4der_bakeview_layout). The palette is a plain ramp in ARGB8888 (entry k holds k in each
    channel), so a filtered texel keeps all 8 bits (sh4der_bakeview_palette).

    Each frame, for each object:
      1. sh4der_bakeview_los: the line of sight from the eye to the object's centre, as three rows.
      2. sh4der_bakeview_rel and sh4der_bakeview_angles: the object's turn against that line as yaw, pitch and roll.
      3. sh4der_bakeview_cell: the key cell and the filter weights (whole 1/32 steps, as the PVR's filter has them).
      4. sh4der_bakeview_row for each row of blocks: one quad one pixel tall in a small render target, its texture
         coordinates stepping one block a pixel, aimed at the middle of each weight step. Bilinear filtering does the blend.
      5. After the render, read the target back (sh4der_pvrx_vram_download). Pixel p of a row holds vertex p's blended
         code in its green 6 bits.
      6. sh4der_bakeview_table: 64 screen positions for the object, one a code; each vertex's x and y are two look-ups.

    Roll. The keys hold yaw and pitch only. A turn about the line of sight (the roll from sh4der_bakeview_angles) turns
    every finished vertex in the plane square to that line, about the object's centre, so it needs no keys of its own:
    sh4der_bakeview_roll turns the two slopes of sh4der_bakeview_screen by the roll, and the tables built from the turned
    slopes place every vertex rolled. The look-ups per vertex stay the same; the roll costs one sine and one cosine per
    object. A banking craft, a barrel roll, a coin that spins edge on: all through the same stored views.

    The model of the chip. sh4der_bakeview_filter gives the byte the PVR's bilinear filter produces at a texture coordinate:
    the half texel taken off when HALF_OFFSET bit 2 is set, 5-bit weights, each blend cut down by a shift. These rules are
    REPORTED from a hardware model; the read-back of a render target is the test of them. Every row's coordinates sit in
    the middle of a weight step, so a coordinate cut a little low still gives the same byte.

    Depth: one 1/w for the whole object (weak perspective). A large object near the camera needs a true transform.

    No allocation, no globals. SH4ZAM through sh4der_core.h (sines, cosines, the arc sine and arc tangent, the floor).

    Maturity: wiki/features.md
    The effect: rigid objects turned by the PVR from views stored at load.
    Typical use: a squadron of small craft, a flock, debris, anything small and rigid in numbers.
    Use it for: many small rigid objects whose transform would cost the SH-4 per vertex.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_BAKEVIEW_H
#define SH4DER_BAKEVIEW_H

#include <stddef.h>
#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_normalmap.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

#define SH4DER_BAKEVIEW_SIDE   256u   /**< \brief A key texture's side in texels. */
#define SH4DER_BAKEVIEW_YAW    16u    /**< \brief Yaw keys in a full turn (8 is the coarse table; at most SIDE - 1). */
#define SH4DER_BAKEVIEW_PITCH  9u     /**< \brief Pitch keys from -90 to +90 degrees, both ends kept. */
#define SH4DER_BAKEVIEW_STEPS  32u    /**< \brief Weight steps between two texels in the PVR's bilinear filter. */
#define SH4DER_BAKEVIEW_CODES  64u    /**< \brief Codes a read-back gives (the 6 green bits of an RGB565 target). */

#define SH4DER_BAKEVIEW_PI_    3.14159265358979f

/** \brief Where the keys sit in a texture. */
typedef struct {
    unsigned yaw;        /**< yaw keys in a full turn */
    unsigned bw, bh;     /**< one block: yaw + 1 by SH4DER_BAKEVIEW_PITCH texels */
    unsigned across;     /**< blocks across the texture, and pixels in a row quad */
    unsigned rows_max;   /**< rows of blocks the texture holds */
} sh4der_bakeview_layout_t;

/** \brief The layout for `yaw` keys a turn (2 .. SIDE - 1). Returns 0 and sets nothing for a count out of range. */
static inline int sh4der_bakeview_layout(sh4der_bakeview_layout_t *l, unsigned yaw) {
    if (!l || yaw < 2u || yaw >= SH4DER_BAKEVIEW_SIDE) return 0;
    l->yaw = yaw;
    l->bw = yaw + 1u;
    l->bh = SH4DER_BAKEVIEW_PITCH;
    l->across = SH4DER_BAKEVIEW_SIDE / l->bw;
    l->rows_max = SH4DER_BAKEVIEW_SIDE / l->bh;
    return 1;
}

/** \brief Rows of blocks that `n` entries (vertices, or faces for a light) take. */
static inline unsigned sh4der_bakeview_rows(const sh4der_bakeview_layout_t *l, unsigned n) {
    return (n + l->across - 1u) / l->across;
}

/** \brief Most entries one texture holds. */
static inline unsigned sh4der_bakeview_max(const sh4der_bakeview_layout_t *l) {
    return l->across * l->rows_max;
}

/** \brief A value in -1 .. 1 as the stored byte (held at the ends). */
static inline uint8_t sh4der_bakeview_code(float v) {
    const float b = sh4der_clamp_(v * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f + 0.5f;
    return (uint8_t)b;
}

/** \brief Key (i, j) as a rotation, rows first: q = r p. Yaw i turns about y, then pitch j turns about x. */
static inline void sh4der_bakeview_key(const sh4der_bakeview_layout_t *l, unsigned i, unsigned j, float r[9]) {
    float sy, cy, sp, cp;

    sh4der_sincos_(2.0f * SH4DER_BAKEVIEW_PI_ * (float)i / (float)l->yaw, &sy, &cy);
    sh4der_sincos_(-0.5f * SH4DER_BAKEVIEW_PI_ + SH4DER_BAKEVIEW_PI_ * (float)j / (float)(SH4DER_BAKEVIEW_PITCH - 1u), &sp, &cp);
    r[0] = cy;       r[1] = 0.0f; r[2] = sy;
    r[3] = sp * sy;  r[4] = cp;   r[5] = -sp * cy;
    r[6] = -cp * sy; r[7] = sp;   r[8] = cp * cy;
}

/** \brief The texel of entry `e`'s key (i, j) in a twiddled texture. */
static inline unsigned sh4der_bakeview_texel(const sh4der_bakeview_layout_t *l, unsigned e, unsigned i, unsigned j) {
    return sh4der_normalmap_twiddle((e % l->across) * l->bw + i, (e / l->across) * l->bh + j);
}

/** \brief Bake the x, y and z keys of `n` vertices (`xyz` every `stride` bytes, in the model's space about its centre) over
    `radius`, into three twiddled SIDE x SIDE textures (any may be NULL; z, toward the eye, is for a depth a vertex). Texels
    no vertex owns are left as they are. Returns 0 and writes nothing when the vertices do not fit or the radius is not
    above 0. */
static inline int sh4der_bakeview_bake_xyz(const sh4der_bakeview_layout_t *l, const float *xyz, size_t stride, unsigned n,
                                           float radius, uint8_t *tex_x, uint8_t *tex_y, uint8_t *tex_z) {
    unsigned e, i, j;
    float inv;

    if (!l || !xyz || n > sh4der_bakeview_max(l) || !(radius > 0.0f)) return 0;
    inv = sh4der_div_(1.0f, radius);
    for (j = 0; j < l->bh; j++)
        for (i = 0; i < l->bw; i++) {
            float r[9];

            sh4der_bakeview_key(l, i, j, r);
            for (e = 0; e < n; e++) {
                const float *p = (const float *)((const char *)xyz + (size_t)e * stride);
                const unsigned t = sh4der_bakeview_texel(l, e, i, j);

                if (tex_x) tex_x[t] = sh4der_bakeview_code(sh4der_dot3_(r, p) * inv);
                if (tex_y) tex_y[t] = sh4der_bakeview_code(sh4der_dot3_(r + 3, p) * inv);
                if (tex_z) tex_z[t] = sh4der_bakeview_code(sh4der_dot3_(r + 6, p) * inv);
            }
        }
    return 1;
}

/** \brief Bake a brightness a face for each key: `ambient` + `key` x the light on the face's unit normal (`nrm` every
    `stride` bytes, the model's space), held in 0 .. 1, as a byte (0 is black, 255 full). `light` is the unit direction
    toward the light against the line of sight (x right, y up, z toward the eye). Returns 0 and writes nothing when the
    faces do not fit. */
static inline int sh4der_bakeview_bake_light(const sh4der_bakeview_layout_t *l, const float *nrm, size_t stride, unsigned n,
                                             const float light[3], float ambient, float key, uint8_t *tex) {
    unsigned e, i, j;

    if (!l || !nrm || !light || !tex || n > sh4der_bakeview_max(l)) return 0;
    for (j = 0; j < l->bh; j++)
        for (i = 0; i < l->bw; i++) {
            float r[9];

            sh4der_bakeview_key(l, i, j, r);
            for (e = 0; e < n; e++) {
                const float *q = (const float *)((const char *)nrm + (size_t)e * stride);
                const float w[3] = { sh4der_dot3_(r, q), sh4der_dot3_(r + 3, q), sh4der_dot3_(r + 6, q) };
                const float b = ambient + key * shz_fmaxf(sh4der_dot3_(w, light), 0.0f);

                tex[sh4der_bakeview_texel(l, e, i, j)] = sh4der_bakeview_code(2.0f * b - 1.0f);
            }
        }
    return 1;
}

/** \brief The line of sight from `eye` to `centre` as three rows (right, up, toward the eye), with `up` the camera's up.
    Returns 0 when the eye is at the centre or looks straight along `up`. */
static inline int sh4der_bakeview_los(const float eye[3], const float centre[3], const float up[3], float b[9]) {
    float z[3] = { eye[0] - centre[0], eye[1] - centre[1], eye[2] - centre[2] }, x[3], y[3];

    if (!(sh4der_dot3_(z, z) > 1e-12f)) return 0;
    sh4der_norm3_(z);
    sh4der_cross_(up, z, x);
    if (!(sh4der_dot3_(x, x) > 1e-12f)) return 0;
    sh4der_norm3_(x);
    sh4der_cross_(z, x, y);
    b[0] = x[0]; b[1] = x[1]; b[2] = x[2];
    b[3] = y[0]; b[4] = y[1]; b[5] = y[2];
    b[6] = z[0]; b[7] = z[1]; b[8] = z[2];
    return 1;
}

/** \brief The object's turn against the line of sight: r = b m, with `m` the object's model-to-world rotation (rows
    first: world = m p) and `b` from sh4der_bakeview_los. */
static inline void sh4der_bakeview_rel(const float b[9], const float m[9], float r[9]) {
    unsigned i, k;

    for (i = 0; i < 3u; i++)
        for (k = 0; k < 3u; k++)
            r[3u * i + k] = b[3u * i] * m[k] + b[3u * i + 1u] * m[3u + k] + b[3u * i + 2u] * m[6u + k];
}

/** \brief A camera for sh4der_bakeview_screen: the eye, unit right, up and forward axes, the focal length in pixels and the
    screen's centre (screen y runs down). */
typedef struct {
    float eye[3], right[3], up[3], fwd[3];
    float focal, cx, cy;
} sh4der_bakeview_cam_t;

/** \brief Where an object lands on screen: its centre in pixels, its depth along the camera's forward axis, and how a
    step along the line of sight's right and up rows (b from sh4der_bakeview_los) moves it on screen, in pixels a unit
    (jx: dX along right, dX along up; jy the same for Y). A point near the centre at line-of-sight offsets (x, y) lands
    at X + jx[0] x + jx[1] y, Y + jy[0] x + jy[1] y: away from the screen's middle the screen is not square to the line
    of sight, and these slopes carry that. A step along the line of sight itself does not move the point on screen.
    Returns 0 when the centre is not in front of the eye. */
static inline int sh4der_bakeview_screen(const sh4der_bakeview_cam_t *c, const float centre[3], const float b[9],
                                         float *X, float *Y, float *depth, float jx[2], float jy[2]) {
    const float d[3] = { centre[0] - c->eye[0], centre[1] - c->eye[1], centre[2] - c->eye[2] };
    const float z = sh4der_dot3_(c->fwd, d), rx = sh4der_dot3_(c->right, d), uy = sh4der_dot3_(c->up, d);
    float iz, gx[3], gy[3];
    unsigned k;

    if (!(z > 1e-4f)) return 0;
    iz = sh4der_div_(1.0f, z);
    *X = c->cx + c->focal * rx * iz;
    *Y = c->cy - c->focal * uy * iz;
    *depth = z;
    for (k = 0; k < 3u; k++) {          /* the gradients of X and Y with the point */
        gx[k] = c->focal * (c->right[k] - rx * iz * c->fwd[k]) * iz;
        gy[k] = -c->focal * (c->up[k] - uy * iz * c->fwd[k]) * iz;
    }
    jx[0] = sh4der_dot3_(gx, b);
    jx[1] = sh4der_dot3_(gx, b + 3);
    jy[0] = sh4der_dot3_(gy, b);
    jy[1] = sh4der_dot3_(gy, b + 3);
    return 1;
}

/** \brief Turn the slopes of sh4der_bakeview_screen (jx, jy, in place) by a roll about the line of sight, in radians,
    as sh4der_bakeview_angles gives it (r = Rz(roll) Rx(pitch) Ry(yaw), Rz turning the line of sight's right row toward
    its up row). A vertex the keys place at line-of-sight offsets (x, y) before the roll lands, with the turned slopes,
    at X + jx[0] x + jx[1] y, Y + jy[0] x + jy[1] y: where the rolled vertex lands with the slopes as they were. Build
    the tables (sh4der_bakeview_table) from the turned slopes. A roll of 0 leaves them as they are. */
static inline void sh4der_bakeview_roll(float roll, float jx[2], float jy[2]) {
    float s, c;
    const float x0 = jx[0], x1 = jx[1], y0 = jy[0], y1 = jy[1];

    sh4der_sincos_(roll, &s, &c);
    jx[0] = x0 * c + x1 * s;
    jx[1] = x1 * c - x0 * s;
    jy[0] = y0 * c + y1 * s;
    jy[1] = y1 * c - y0 * s;
}

/** \brief Split `r` into Rz(roll) Rx(pitch) Ry(yaw): yaw in -pi .. pi, pitch in -pi/2 .. pi/2. Straight up or down, roll is
    0 and the yaw takes the whole turn. */
static inline void sh4der_bakeview_angles(const float r[9], float *yaw, float *pitch, float *roll) {
    const float s = sh4der_clamp_(r[7], -1.0f, 1.0f);

    *pitch = shz_asinf(s);
    if (sh4der_abs_(s) < 0.99999f) {
        *yaw = shz_atan2f(-r[6], r[8]);
        *roll = shz_atan2f(-r[1], r[4]);
    } else {
        *yaw = shz_atan2f(r[2], r[0]);
        *roll = 0.0f;
    }
}

/** \brief The key cell for a yaw and a pitch, and the filter's weights across it in whole steps (0 .. 31). */
typedef struct {
    unsigned i, j;     /**< the lower yaw and pitch keys */
    unsigned wu, wv;   /**< weights toward the next key, in 1/32 steps */
} sh4der_bakeview_cell_t;

/** \brief Find the cell of a yaw (any radians) and a pitch (held in -pi/2 .. pi/2), each fraction rounded to the nearest
    whole step. The yaw and pitch the cell shows are sh4der_bakeview_cell_yaw and _pitch. */
static inline void sh4der_bakeview_cell(const sh4der_bakeview_layout_t *l, float yaw, float pitch, sh4der_bakeview_cell_t *c) {
    const float turn = 2.0f * SH4DER_BAKEVIEW_PI_;
    const float a = (yaw - turn * sh4der_floor_(yaw * (1.0f / turn))) * ((float)l->yaw / turn);
    const float b = sh4der_clamp_((pitch + 0.5f * SH4DER_BAKEVIEW_PI_) * ((float)(SH4DER_BAKEVIEW_PITCH - 1u) / SH4DER_BAKEVIEW_PI_),
                                  0.0f, (float)(SH4DER_BAKEVIEW_PITCH - 1u));
    unsigned i = (unsigned)a, j = (unsigned)b, wu, wv;

    if (i >= l->yaw) i = l->yaw - 1u;
    if (j >= SH4DER_BAKEVIEW_PITCH - 1u) j = SH4DER_BAKEVIEW_PITCH - 1u;
    wu = (unsigned)((a - (float)i) * (float)SH4DER_BAKEVIEW_STEPS + 0.5f);
    wv = j == SH4DER_BAKEVIEW_PITCH - 1u ? 0u : (unsigned)((b - (float)j) * (float)SH4DER_BAKEVIEW_STEPS + 0.5f);
    if (wu >= SH4DER_BAKEVIEW_STEPS) { wu = 0u; i = (i + 1u) % l->yaw; }
    if (wv >= SH4DER_BAKEVIEW_STEPS) { wv = 0u; j++; }
    c->i = i; c->j = j; c->wu = wu; c->wv = wv;
}

/** \brief The yaw a cell shows, in radians (0 .. 2 pi). */
static inline float sh4der_bakeview_cell_yaw(const sh4der_bakeview_layout_t *l, const sh4der_bakeview_cell_t *c) {
    return 2.0f * SH4DER_BAKEVIEW_PI_ * ((float)c->i + (float)c->wu * (1.0f / SH4DER_BAKEVIEW_STEPS)) / (float)l->yaw;
}

/** \brief The pitch a cell shows, in radians. */
static inline float sh4der_bakeview_cell_pitch(const sh4der_bakeview_cell_t *c) {
    return -0.5f * SH4DER_BAKEVIEW_PI_
         + SH4DER_BAKEVIEW_PI_ * ((float)c->j + (float)c->wv * (1.0f / SH4DER_BAKEVIEW_STEPS)) / (float)(SH4DER_BAKEVIEW_PITCH - 1u);
}

/** \brief One row quad: x0 .. x1 by y0 .. y1 in the target's pixels, u from u0 at x0 to u1 at x1, v the same along it. */
typedef struct {
    float x0, y0, x1, y1;
    float u0, u1, v;
} sh4der_bakeview_row_t;

/** \brief The quad for row of blocks `brow`, its first pixel at (x0, y0). `sample` is where in a pixel the PVR samples
    (0.5 when HALF_OFFSET bit 0 is set) and `half` the half texel its filter takes off (0.5 when bit 2 is set). Pixel p of
    the row then reads entry brow x across + p, each coordinate in the middle of its weight step. */
static inline void sh4der_bakeview_row(const sh4der_bakeview_layout_t *l, const sh4der_bakeview_cell_t *c, unsigned brow,
                                       float x0, float y0, float sample, float half, sh4der_bakeview_row_t *q) {
    const float k = 1.0f / (float)SH4DER_BAKEVIEW_SIDE;
    const float base = (float)c->i + half + ((float)c->wu + 0.5f) * (1.0f / SH4DER_BAKEVIEW_STEPS);

    q->x0 = x0;
    q->x1 = x0 + (float)l->across;
    q->y0 = y0;
    q->y1 = y0 + 1.0f;
    q->u0 = (base - (float)l->bw * sample) * k;
    q->u1 = (base + (float)l->bw * ((float)l->across - sample)) * k;
    q->v = ((float)(brow * l->bh + c->j) + half + ((float)c->wv + 0.5f) * (1.0f / SH4DER_BAKEVIEW_STEPS)) * k;
}

/** \brief The byte the PVR's bilinear filter gives from a twiddled SIDE x SIDE texture at texel coordinates (U, V) (u and
    v times SIDE), with `half` as in sh4der_bakeview_row. The texture repeats. */
static inline unsigned sh4der_bakeview_filter(const uint8_t *tex, float U, float V, float half) {
    const float tu = U - half, tv = V - half;
    const float fu = sh4der_floor_(tu), fv = sh4der_floor_(tv);
    const int iu = (int)fu, iv = (int)fv;
    const unsigned m = SH4DER_BAKEVIEW_SIDE - 1u;
    const unsigned u0 = (unsigned)iu & m, u1 = (unsigned)(iu + 1) & m, v0 = (unsigned)iv & m, v1 = (unsigned)(iv + 1) & m;
    const unsigned wu = (unsigned)((tu - fu) * (float)SH4DER_BAKEVIEW_STEPS), wv = (unsigned)((tv - fv) * (float)SH4DER_BAKEVIEW_STEPS);
    const unsigned a = tex[sh4der_normalmap_twiddle(u0, v0)], b = tex[sh4der_normalmap_twiddle(u1, v0)];
    const unsigned c = tex[sh4der_normalmap_twiddle(u0, v1)], d = tex[sh4der_normalmap_twiddle(u1, v1)];
    const unsigned top = (a * (SH4DER_BAKEVIEW_STEPS - wu) + b * wu) >> 5;
    const unsigned bot = (c * (SH4DER_BAKEVIEW_STEPS - wu) + d * wu) >> 5;

    return (top * (SH4DER_BAKEVIEW_STEPS - wv) + bot * wv) >> 5;
}

/** \brief The byte the PVR gives at pixel p of a row quad (the model of one read-back pixel, before the 6-bit cut). */
static inline unsigned sh4der_bakeview_pixel(const uint8_t *tex, const sh4der_bakeview_row_t *q, unsigned p, float sample, float half) {
    const float t = ((float)p + sample) / (q->x1 - q->x0);
    const float U = (q->u0 + (q->u1 - q->u0) * t) * (float)SH4DER_BAKEVIEW_SIDE;

    return sh4der_bakeview_filter(tex, U, q->v * (float)SH4DER_BAKEVIEW_SIDE, half);
}

/** \brief The read-back code of a byte: the 6 green bits it becomes in an RGB565 target with dithering off. */
static inline unsigned sh4der_bakeview_g6(unsigned byte) {
    return byte >> 2;
}

/** \brief The code of an RGB565 pixel read back. */
static inline unsigned sh4der_bakeview_g6_565(uint16_t px) {
    return (px >> 5) & 63u;
}

/** \brief The value -1 .. 1 a code stands for, with its lowest `drop` bits ignored (0 keeps all 6; each code sits in the
    middle of the bytes that give it). */
static inline float sh4der_bakeview_value(unsigned code, unsigned drop) {
    const unsigned base = (code >> drop) << drop;
    const float mid = (float)base + 0.5f * (float)((1u << drop) - 1u);

    return (4.0f * mid + 1.5f) * (2.0f / 255.0f) - 1.0f;
}

/** \brief The object's 64 screen positions along one axis: code c gives centre + scale x the value it stands for.
    `scale` is the radius on screen in pixels, negative for an axis that runs the other way (screen y down). */
static inline void sh4der_bakeview_table(float out[SH4DER_BAKEVIEW_CODES], float centre, float scale, unsigned drop) {
    unsigned c;

    for (c = 0; c < SH4DER_BAKEVIEW_CODES; c++) out[c] = centre + scale * sh4der_bakeview_value(c, drop);
}

#ifdef _arch_dreamcast
/** \brief Set the palette format to ARGB8888 and fill palette bank `bank` (0 .. 3) with the ramp: entry k holds k in every
    channel. The format is the whole chip's: every palette texture in the scene reads ARGB8888. */
static inline void sh4der_bakeview_palette(unsigned bank) {
    unsigned k;

    pvr_set_pal_format(PVR_PAL_ARGB8888);
    for (k = 0; k < 256u; k++) pvr_set_pal_entry(bank * 256u + k, 0xff000000u | (k * 0x010101u));
}

/** \brief The opaque header for one key texture: 8-bit palette bank `bank`, twiddled, bilinear, the texel's colour as it
    is, depth always, no culling. */
static inline void sh4der_bakeview_hdr(pvr_poly_hdr_t *h, pvr_ptr_t tex, unsigned bank) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(bank) | PVR_TXRFMT_TWIDDLED,
                     SH4DER_BAKEVIEW_SIDE, SH4DER_BAKEVIEW_SIDE, tex, PVR_FILTER_BILINEAR);
    cxt.txr.env = PVR_TXRENV_REPLACE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(h, &cxt);
}

/** \brief Send one row quad (after its texture's header, inside the open opaque list): four vertices, 1/w 1.0. */
static inline void sh4der_bakeview_send_row(const sh4der_bakeview_row_t *q) {
    pvr_vertex_t v[4];
    unsigned k;

    for (k = 0; k < 4u; k++) {
        v[k].flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[k].x = (k & 2u) ? q->x1 : q->x0;
        v[k].y = (k & 1u) ? q->y1 : q->y0;
        v[k].z = 1.0f;
        v[k].u = (k & 2u) ? q->u1 : q->u0;
        v[k].v = q->v;
        v[k].argb = 0xffffffffu;
        v[k].oargb = 0u;
    }
    pvr_prim(v, sizeof v);
}
#endif

#endif /* SH4DER_BAKEVIEW_H */
