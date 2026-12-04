/*
   SH4DER-PVR: fxcam (the effect world's camera for the rest of a scene: the yaw of a test walk, the chase camera kit,
   and a world quad cut at the near plane as one strip)

   sh4der_fxcam.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: sh4der_fxcam_pose from a sh4der_campath.h pose, then sh4der_fxcam_quad for the scene's own quads with the
               same world, so the scene and the weather meet in depth
   Do:         give sh4der_fxcam_quad a near depth above 0; send its records behind the scene's own header
   Do not:     use sh4der_fxcam_chase on a screen other than 640 x 480 (the chase kit's centre is fixed at 320, 240)
   See:        wiki/effects/fxcam.md (human guide), README.md "The fxcam helper"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_fxcam.h
    \brief   The effect world's camera (sh4der_fxbase.h) shared with the rest of a scene.

    The axes. World metres, +y up. The effect world's camera (sh4der_fx_camera) faces (sin yaw, cos yaw) on the ground at
    yaw 0 along +z, a positive yaw turning toward +x. A test walk's pose (sh4der_campath.h) faces (sin yaw, -cos yaw):
    yaw 0 along -z. sh4der_fxcam_yaw turns one into the other (fx yaw = pi - walk yaw; the same sum turns it back), and
    sh4der_fxcam_pose sets the world's camera at a walk's pose.

    The chase kit. sh4der_fxcam_chase fills a sh4der_chase_cam_t (sh4der_chase.h) with the world's eye, axes and focal
    length, so the kit's projection (sh4der_chase_cam_point) and its matrix for ksma_pvr_project put a point where the
    effects do, on a 640 x 480 screen.

    The quad. sh4der_fxcam_quad takes four world corners in order round a convex quad, a texture place and a colour
    each, cuts it at a near depth in the world's view (the corners behind are moved to the near plane, the texture place
    and each colour channel carried along) and writes it as one strip of 3 to 5 records (corners 0, 1, n-1, 2, n-2), the
    last ended (EOL): screen x and y from the world's focal length and centre, z the world's depth key (z_base + z_scale
    / depth, sh4der_fx_depth). A quad that lies wholly behind gives 0. The puddles' quads go through it.

    No allocation, no globals; SH4ZAM maths; no call loads or reads XMTRX.

    Version and maturity: wiki/status/maturity.md
    The effect: none; the world the effects fall in drawn from the effects' own camera.
    Developed for: the weather cost run (demo/weather): the street and the house, cut where the eye stands in them.
    Use it for: a scene's own ground and walls next to the effect world's particles; a test walk driving that camera.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_FXCAM_H
#define SH4DER_FXCAM_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_fxbase.h"
#include "sh4der_emit.h"
#include "sh4der_campath.h"
#include "sh4der_chase.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \brief A walk's yaw (sh4der_campath.h, yaw 0 along -z) as the effect world's (yaw 0 along +z), or the other way:
    pi - yaw. C only. */
static inline float sh4der_fxcam_yaw(float yaw) { return SHZ_F_PI - yaw; }

/** \brief The world's camera at a walk's pose: the eye at eye_y metres over (pose x, pose z), the pose's heading, a
    pitch (radians, positive up), a vertical field of view (radians) and the screen's size in pixels. Returns what
    sh4der_fx_camera returns (0: nothing is drawn this frame). C only. */
static inline int sh4der_fxcam_pose(sh4der_fxworld_t *world, const sh4der_campath_pose_t *pose, float eye_y, float pitch, float fov_y,
                                    int w, int h) {
    return sh4der_fx_camera(world, pose->x, eye_y, pose->z, sh4der_fxcam_yaw(pose->yaw), pitch, fov_y, w, h);
}

/** \brief The chase kit's camera from the world's: the same eye, forward, right and up, and focal length in pixels. The
    kit's centre is 320, 240: a 640 x 480 screen. C only. */
static inline void sh4der_fxcam_chase(const sh4der_fxworld_t *world, sh4der_chase_cam_t *c) {
    unsigned k;

    for (k = 0; k < 3u; k++) { c->e[k] = world->eye[k]; c->f[k] = world->fwd[k]; c->r[k] = world->right[k]; c->u[k] = world->up[k]; }
    c->focal = world->focal_px;
}

/* a corner in the view, with its texture place and colour */
typedef struct sh4der_fxcam_pt_ { float v[3], u, t; uint32_t argb; } sh4der_fxcam_pt_t;

/* two colours a share k of the way, each channel (the same colour comes back unchanged) */
static inline uint32_t sh4der_fxcam_argb_lerp_(uint32_t a, uint32_t b, float k) {
    uint32_t out = 0u;
    unsigned s;

    if (a == b) return a;
    for (s = 0; s < 32u; s += 8u) {
        const float ca = (float)((a >> s) & 0xFFu), cb = (float)((b >> s) & 0xFFu);

        out |= (uint32_t)(sh4der_clamp_(sh4der_lerp_(ca, cb, k), 0.0f, 255.0f) + 0.5f) << s;
    }
    return out;
}

/** \brief A world quad (corners p in order round it, texture places uv, colours argb) cut at `near` metres of view depth
    and written to `out` as one strip of 3 to 5 records, the last ended. Returns the records written; 0 when no part is in
    front or near is not above 0. C only. */
static inline unsigned sh4der_fxcam_quad(const sh4der_fxworld_t *world, const float p[4][3], const float uv[4][2], const uint32_t argb[4],
                                         float near, sh4der_emit_rec_t out[5]) {
    sh4der_fxcam_pt_t q[4], c[5];
    unsigned i, n = 0u;

    if (!(near > 0.0f)) return 0u;
    for (i = 0; i < 4u; i++) {
        sh4der_fx_to_view(world, p[i], q[i].v);
        q[i].u = uv[i][0]; q[i].t = uv[i][1];
        q[i].argb = argb[i];
    }
    for (i = 0; i < 4u; i++) {
        const sh4der_fxcam_pt_t *a = &q[i], *b = &q[(i + 1u) % 4u];
        const int ai = a->v[2] >= near, bi = b->v[2] >= near;

        if (ai) c[n++] = *a;
        if (ai != bi) {
            const float k = (near - a->v[2]) * sh4der_div_(1.0f, b->v[2] - a->v[2]);
            sh4der_fxcam_pt_t *m = &c[n++];
            unsigned j;

            for (j = 0; j < 3u; j++) m->v[j] = sh4der_lerp_(a->v[j], b->v[j], k);
            m->v[2] = near;
            m->u = sh4der_lerp_(a->u, b->u, k);
            m->t = sh4der_lerp_(a->t, b->t, k);
            m->argb = sh4der_fxcam_argb_lerp_(a->argb, b->argb, k);
        }
    }
    if (n < 3u) return 0u;
    for (i = 0; i < n; i++) {
        const sh4der_fxcam_pt_t *v = &c[i == 0u ? 0u : (i & 1u) ? (i + 1u) / 2u : n - i / 2u];
        const float iz = shz_invf(v->v[2]);

        out[i].flags = i + 1u == n ? 0xF0000000u : 0xE0000000u;
        out[i].x = sh4der_fma_(v->v[0] * iz, world->focal_px, world->cx);
        out[i].y = sh4der_fma_(v->v[1] * iz, -world->focal_px, world->cy);
        out[i].z = sh4der_fma_(world->z_scale, iz, world->z_base);
        out[i].u = v->u; out[i].v = v->t;
        out[i].argb = v->argb;
        out[i].oargb = 0u;
    }
    return n;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_FXCAM_H */
