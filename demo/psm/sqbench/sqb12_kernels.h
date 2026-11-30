/* SH4DER-PVR: the rotation shapes the town uses, each in the float form it has now and in 16-bit angle (u16) forms.
   demo/psm/sqbench/sqb12_kernels.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../../../LICENSE.
   Needs: SH4ZAM

   One function a variant, all static inline, plain C over SH4ZAM: the console spike (sqb12_spike.c) wraps each in
   its own noipa runner, and the host test (test/sqb12_test.c) runs the same bodies against a double-precision
   reference. Angles in: radians in [0, 2 pi) for the float forms, 65536 to a turn for the u16 forms.

   Shapes:
     sin/cos of one angle         sq_sc_*    (the primitive every town rotation starts from)
     a model's matrix, rows form  sq_mat_*   (bearing about y, then tilt about x, and a position; 16 floats out)
     the camera's forward and up  sq_view_*  (yaw, pitch; 6 floats out)

   The matrix is the town's mover matrix without the hip offset: p' = (p, 1) x M, rows r[0..3] the images of x, y, z
   and the origin. The hip offset (0.1 m about x) is three multiply-adds on the held sin/cos and is not part of any
   SH4ZAM call, so no variant carries it.

   Settings and figures: wiki/methods/u16-angles.md. */

#ifndef SQB12_KERNELS_H
#define SQB12_KERNELS_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define SQ_TWO_PI   6.2831853f
#define SQ_U16_PER_RAD (65536.0f / 6.2831853f)

/* ---- sin/cos of one angle ---- */
static inline void sq_sc_f(float a, float *s, float *c) {
    const shz_sincos_t sc = shz_sincosf(a);
    *s = sc.sin; *c = sc.cos;
}
static inline float sq_wrap2pi_(float a) {
    if (a >= SQ_TWO_PI) a -= SQ_TWO_PI;
    if (a < 0.0f) a += SQ_TWO_PI;
    return a;
}
static inline void sq_sc_f_town_wrap(float a, float *s, float *c) { sq_sc_f(sq_wrap2pi_(a), s, c); }
static inline void sq_sc_f_shz_wrap(float a, float *s, float *c) { sq_sc_f(shz_wrapf(a, 0.0f, SQ_TWO_PI), s, c); }
static inline void sq_sc_u16(uint16_t a, float *s, float *c) {
    const shz_sincos_t sc = shz_sincosu16(a);
    *s = sc.sin; *c = sc.cos;
}

/* ---- a model's matrix ---- */
static inline void sq_rows_(float r[16], float sb, float cb, float st, float ct, float x, float z) {
    r[0] = cb;       r[1] = 0.0f; r[2]  = sb;        r[3]  = 0.0f;
    r[4] = sb * st;  r[5] = ct;   r[6]  = -cb * st;  r[7]  = 0.0f;
    r[8] = -sb * ct; r[9] = st;   r[10] = cb * ct;   r[11] = 0.0f;
    r[12] = x;       r[13] = 0.0f; r[14] = -z;       r[15] = 1.0f;
}
/* the town's: two sincos of float radians, the rows built by hand */
static inline void sq_mat_town(float r[16], float b, float t, float x, float z) {
    float sb, cb, st, ct;
    sq_sc_f(b, &sb, &cb); sq_sc_f(t, &st, &ct);
    sq_rows_(r, sb, cb, st, ct, x, z);
}
/* the same, both angles wrapped first */
static inline void sq_mat_town_wrap(float r[16], float b, float t, float x, float z) {
    float sb, cb, st, ct;
    sq_sc_f_town_wrap(b, &sb, &cb); sq_sc_f_town_wrap(t, &st, &ct);
    sq_rows_(r, sb, cb, st, ct, x, z);
}
/* the town's rows from u16 angles */
static inline void sq_mat_town_u16(float r[16], uint16_t b, uint16_t t, float x, float z) {
    float sb, cb, st, ct;
    sq_sc_u16(b, &sb, &cb); sq_sc_u16(t, &st, &ct);
    sq_rows_(r, sb, cb, st, ct, x, z);
}
static inline void sq_pos_(float r[16], float x, float z) {
    r[12] = x; r[13] = 0.0f; r[14] = -z; r[15] = 1.0f;
}
/* SH4ZAM's yxz (float radians): the town's rows are yxz(-bearing, -tilt, 0) */
static inline void sq_mat_yxz(float r[16], float b, float t, float x, float z) {
    shz_xmtrx_init_rotation_yxz(-b, -t, 0.0f);
    shz_xmtrx_store_4x4((shz_mat4x4_t *)(void *)r);
    sq_pos_(r, x, z);
}
static inline void sq_mat_yxz_u16(float r[16], uint16_t b, uint16_t t, float x, float z) {
    shz_xmtrx_init_rotation_yxz_u16((uint16_t)(0u - b), (uint16_t)(0u - t), 0u);
    shz_xmtrx_store_4x4((shz_mat4x4_t *)(void *)r);
    sq_pos_(r, x, z);
}
/* the same two angles through SH4ZAM's y then x: no third angle for the FSCA to work on */
static inline void sq_mat_yx(float r[16], float b, float t, float x, float z) {
    shz_xmtrx_init_rotation_y(-b);
    shz_xmtrx_rotate_x(-t);
    shz_xmtrx_store_4x4((shz_mat4x4_t *)(void *)r);
    sq_pos_(r, x, z);
}
static inline void sq_mat_yx_u16(float r[16], uint16_t b, uint16_t t, float x, float z) {
    shz_xmtrx_init_rotation_y_u16((uint16_t)(0u - b));
    shz_xmtrx_rotate_x_u16((uint16_t)(0u - t));
    shz_xmtrx_store_4x4((shz_mat4x4_t *)(void *)r);
    sq_pos_(r, x, z);
}
/* a held sin and cos (the model's heading and tilt did not change): no FSCA at all */
static inline void sq_mat_held(float r[16], float sb, float cb, float st, float ct, float x, float z) {
    shz_xmtrx_init_rotation_y_xz(-sb, cb);
    shz_xmtrx_rotate_x_yz(st, ct);
    shz_xmtrx_store_4x4((shz_mat4x4_t *)(void *)r);
    sq_pos_(r, x, z);
}

/* ---- the camera's forward and up ---- */
static inline void sq_view_town(float o[6], float yaw, float pitch) {
    float sy, cy, sp, cp;
    sq_sc_f(yaw, &sy, &cy); sq_sc_f(pitch, &sp, &cp);
    o[0] = sy * cp; o[1] = -sp; o[2] = -cy * cp;
    o[3] = sy * sp; o[4] = cp;  o[5] = -cy * sp;
}
static inline void sq_view_town_u16(float o[6], uint16_t yaw, uint16_t pitch) {
    float sy, cy, sp, cp;
    sq_sc_u16(yaw, &sy, &cy); sq_sc_u16(pitch, &sp, &cp);
    o[0] = sy * cp; o[1] = -sp; o[2] = -cy * cp;
    o[3] = sy * sp; o[4] = cp;  o[5] = -cy * sp;
}
static inline void sq_view_vec3(float o[6], float yaw, float pitch) {
    const shz_vec3_t f = shz_vec3_rotate_yxz(shz_vec3_init(0.0f, 0.0f, -1.0f), -yaw, -pitch, 0.0f);
    const shz_vec3_t u = shz_vec3_rotate_yxz(shz_vec3_init(0.0f, 1.0f, 0.0f), -yaw, -pitch, 0.0f);
    o[0] = f.x; o[1] = f.y; o[2] = f.z; o[3] = u.x; o[4] = u.y; o[5] = u.z;
}
static inline void sq_view_vec3_u16(float o[6], uint16_t yaw, uint16_t pitch) {
    const uint16_t ny = (uint16_t)(0u - yaw), np = (uint16_t)(0u - pitch);
    const shz_vec3_t f = shz_vec3_rotate_yxz_u16(shz_vec3_init(0.0f, 0.0f, -1.0f), ny, np, 0u);
    const shz_vec3_t u = shz_vec3_rotate_yxz_u16(shz_vec3_init(0.0f, 1.0f, 0.0f), ny, np, 0u);
    o[0] = f.x; o[1] = f.y; o[2] = f.z; o[3] = u.x; o[4] = u.y; o[5] = u.z;
}

#endif /* SQB12_KERNELS_H */
