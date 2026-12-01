/* SH4DER-PVR demo: the shots of the cat-and-mouse program: which shot a time is in, and the camera for it.
   demo/fur/catmouse_shots.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   Plain C with no KallistiOS, so the host test (demo/fur/test/catmouse_scene_test.c) runs the same cameras the program does.
   Include room_data.h (ao4_room.h) first. The program loops three shots: the whole room for 15 s, the cat close for 8 s,
   the mouse close for 8 s. The close-ups look where the animal was a moment ago (a gentle lag) from the room's open side
   (x ahead, z behind: the two walls are at x = -3 and z = 3), so the eye never meets a wall or the furniture. */

#ifndef CATMOUSE_SHOTS_H
#define CATMOUSE_SHOTS_H

#include "sh4der_chase.h"

#define SHOT_ROOM     15.0f
#define SHOT_CAT       8.0f
#define SHOT_MOUSE     8.0f
#define SHOT_TOTAL    (SHOT_ROOM + SHOT_CAT + SHOT_MOUSE)
#define LAG_CAT        0.35f             /* a close-up looks at where its animal was this long ago: a gentle lag; the mouse darts, so its lag is short */
#define LAG_MOUSE      0.08f
#define CAT_RADIUS     0.75f             /* a sphere round each animal's body, metres: an animal whose sphere reaches the near plane is not drawn */
#define MOUSE_RADIUS   0.22f
#define NEAR_PLANE     0.30f             /* metres: the room is cut here, animals are kept farther than this */
#define FOCAL        640.0f
#define SHOT_EYE_SCALE 0.7f              /* the room's eye this share of the way out along the model picture's line (ao4_room.h's AO4_ROOM_CAM) */

/* The shot at time t: 0 the room, 1 the cat, 2 the mouse, and the time in the shot. */
static inline unsigned shot_of(float t, float *in_shot) {
    const float k = t - SHOT_TOTAL * sh4der_floor_(t * sh4der_recip_pos_(SHOT_TOTAL));

    if (k < SHOT_ROOM) { *in_shot = k; return 0u; }
    if (k < SHOT_ROOM + SHOT_CAT) { *in_shot = k - SHOT_ROOM; return 1u; }
    *in_shot = k - SHOT_ROOM - SHOT_CAT;
    return 2u;
}

/* 1 when an animal whose body is at (x, y, z) with the given sphere radius is wholly in front of the near plane: it is drawn
   whole or not at all (the projector does not cut). */
static inline int catmouse_in_front(const sh4der_chase_cam_t *cam, const float p[3], float radius) {
    const float d[3] = { p[0] - cam->e[0], p[1] - cam->e[1], p[2] - cam->e[2] };

    return sh4der_dot3_(d, cam->f) - radius > NEAR_PLANE;
}

/* The camera at time t. */
static inline void catmouse_camera(const sh4der_chase_t *chase, float t, sh4der_chase_cam_t *cam) {
    float tl, sn, cs;
    const unsigned shot = shot_of(t, &tl);

    if (shot == 0u) {                          /* the room from outside its two walls, the eye swinging across and the view following the action */
        const float ang = room_cam_angle + 0.35f * shz_cosf(SHZ_F_PI * tl * (1.0f / SHOT_ROOM)), r = room_cam_radius * SHOT_EYE_SCALE * 1.1f;
        float eye[3], at[3], mx = 0.0f, mz = 0.0f;
        unsigned k;

        for (k = 0; k < 5u; k++) {             /* the middle of the two over 4 s: it moves slowly */
            sh4der_chase_cat_t c;
            sh4der_chase_mouse_t m;

            sh4der_chase_at(chase, t - 2.0f + (float)k, &c, &m);
            mx += 0.1f * (c.x + m.x); mz += 0.1f * (c.z + m.z);
        }
        at[0] = 0.3f * room_target[0] + 0.7f * mx; at[1] = 0.7f; at[2] = 0.3f * room_target[2] + 0.7f * mz;
        sh4der_sincos_(ang, &sn, &cs);
        eye[0] = room_target[0] + r * cs; eye[1] = room_eye[1] * SHOT_EYE_SCALE; eye[2] = room_target[2] + r * sn;
        sh4der_chase_cam_look(cam, eye, at, FOCAL);
    } else {                                   /* a close-up: where the animal was LAG s ago */
        sh4der_chase_cat_t lc;
        sh4der_chase_mouse_t lm;
        float tgt[3];
        float az;

        sh4der_chase_at(chase, t - (shot == 1u ? LAG_CAT : LAG_MOUSE), &lc, &lm);
        if (shot == 1u) { tgt[0] = lc.x; tgt[1] = 0.22f; tgt[2] = lc.z; } else { tgt[0] = lm.x; tgt[1] = 0.06f; tgt[2] = lm.z; }
        /* the eye sits on the line from the animal toward the room's open corner (x +3, z -3), swung a little each way: there are only low things between */
        az = shz_atan2f(-3.0f - tgt[2], 3.0f - tgt[0]) + 0.30f * shz_sinf(SHZ_F_TAU * tl * (1.0f / SHOT_CAT));
        if (shot == 1u) sh4der_chase_follow(cam, tgt, az, 2.0f, 1.5f, FOCAL);
        else            sh4der_chase_follow(cam, tgt, az, 1.3f, 0.50f, FOCAL);
    }
}

#endif /* CATMOUSE_SHOTS_H */
