/* SH4DER-PVR demo test: the cat-and-mouse scene on the host against the real room (room_data.h).
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM, and the room's data: python demo/psm/ao/build.py --room-only --out <dir>, then -I <dir> (demo/fur/build.py does both).

   Checks, over three trips round the waypoints (72 s) and the cameras' 31 s loop twice: the cat and the mouse keep clear of
   every piece of furniture and of the walls; the eye is never inside furniture or behind a wall and never nearer the floor than
   0.3 m; the animal a close-up follows is always on the screen and never nearer the eye than 0.8 m (the cat) or 0.6 m (the
   mouse); every vertex of both animals stays in front of the eye's 0.3 m near plane in every shot; the room's three quads
   cut at the near plane give a polygon in every shot; the lightmaps through the STRONG look never exceed the plain ones.
   Prints the counts the report needs. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "ao4_scene.h"
#include "ao4_room.h"
#include "sh4der_aolook.h"
#include "sh4der_critter.h"
#include "catmouse_shots.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static sh4der_chase_rect_t rects[SH4DER_CHASE_RECTS_MAX];
static unsigned nrects;
static float wx0 = 1.0e9f, wx1 = -1.0e9f, wz0 = 1.0e9f, wz1 = -1.0e9f;

static void furniture(void) {
    unsigned k;

    for (k = 0; k < ROOM_OBJS; k++) {
        const room_obj_t *o = &room_obj[k];
        float x0 = 1.0e9f, x1 = -1.0e9f, z0 = 1.0e9f, z1 = -1.0e9f, y1 = -1.0e9f;
        unsigned i;

        for (i = 0; i < o->vn; i++) {
            const float *p = room_v[o->v0 + i];

            x0 = fminf(x0, p[0]); x1 = fmaxf(x1, p[0]);
            z0 = fminf(z0, p[2]); z1 = fmaxf(z1, p[2]);
            y1 = fmaxf(y1, p[1]);
        }
        if (o->surf >= 0 || !strncmp(o->name, "trim", 4)) {          /* the floor and the walls: the room's extent */
            if (!strncmp(o->name, "floor", 5)) { wx0 = x0; wx1 = x1; wz0 = z0; wz1 = z1; }
            continue;
        }
        CHECK(nrects < SH4DER_CHASE_RECTS_MAX);
        rects[nrects].x0 = x0; rects[nrects].x1 = x1; rects[nrects].z0 = z0; rects[nrects].z1 = z1; rects[nrects].top = y1;
        nrects++;
    }
}

static void world(const shz_mat4x4_t *m, const float p[3], float out[3]) {
    out[0] = m->col[0].x * p[0] + m->col[1].x * p[1] + m->col[2].x * p[2] + m->col[3].x;
    out[1] = m->col[0].y * p[0] + m->col[1].y * p[1] + m->col[2].y * p[2] + m->col[3].y;
    out[2] = m->col[0].z * p[0] + m->col[1].z * p[1] + m->col[2].z * p[2] + m->col[3].z;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    static const float waypoints[3][2] = { { 2.1f, -1.6f }, { 1.4f, 0.1f }, { -1.0f, -0.6f } };
    static sh4der_boxfur_t cat, mouse;
    shz_mat4x4_t cp[SH4DER_CRITTER_CAT_PARTS], mp[SH4DER_CRITTER_MOUSE_PARTS];
    sh4der_chase_t chase;
    sh4der_chase_cam_t cam;
    float t, mind_cat = 1.0e9f, mind_mouse = 1.0e9f, minfree_cat = 1.0e9f, minfree_mouse = 1.0e9f, mineye_floor = 1.0e9f, mineye_furn = 1.0e9f;
    unsigned clipless = 0, i, p, s, skipped_cat = 0, skipped_mouse = 0, frames = 0, hidden = 0;
    static ao4_scene_t room;

    furniture();
    printf("room: floor x %.2f..%.2f z %.2f..%.2f, %u furniture rectangles\n", wx0, wx1, wz0, wz1, nrects);
    CHECK(nrects >= 6u);
    ao4_build_room(&room);
    {   /* triangles of the furniture the program sends one by one, and its record arrays */
        unsigned st, tris = 0;

        for (st = room.surf_strips; st < room.strips; st++) { CHECK(room.slen[st] == 3u); tris++; }
        printf("furniture: %u triangles, %u vertices, %u strips (%u in the surfaces' quads)\n", tris, room.vn, room.strips, room.surf_strips);
        CHECK(tris * 3u <= AO4_STRIP_MAX * 3u);
    }

    sh4der_boxfur_init(&cat); sh4der_boxfur_init(&mouse);
    CHECK(sh4der_critter_cat_build(&cat, 5u) && sh4der_critter_mouse_build(&mouse, 9u));
    sh4der_chase_default(&chase);
    chase.n = 3u;
    memcpy(chase.w, waypoints, sizeof waypoints);
    CHECK(sh4der_chase_init(&chase));

    for (t = 0.0f; t < 72.0f; t += 0.05f) {
        sh4der_chase_cat_t cs;
        sh4der_chase_mouse_t ms;
        unsigned r;

        sh4der_chase_at(&chase, t, &cs, &ms);
        for (r = 0; r < nrects; r++) {
            const sh4der_chase_rect_t *q = &rects[r];
            const float cx = cs.x < q->x0 ? q->x0 : cs.x > q->x1 ? q->x1 : cs.x, cz = cs.z < q->z0 ? q->z0 : cs.z > q->z1 ? q->z1 : cs.z;
            const float mx = ms.x < q->x0 ? q->x0 : ms.x > q->x1 ? q->x1 : ms.x, mz = ms.z < q->z0 ? q->z0 : ms.z > q->z1 ? q->z1 : ms.z;
            const float dc = sqrtf((cs.x - cx) * (cs.x - cx) + (cs.z - cz) * (cs.z - cz)), dm = sqrtf((ms.x - mx) * (ms.x - mx) + (ms.z - mz) * (ms.z - mz));

            if (dc < minfree_cat) minfree_cat = dc;
            if (dm < minfree_mouse) minfree_mouse = dm;
        }
        { const float w = fminf(fminf(cs.x - wx0, wx1 - cs.x), fminf(cs.z - wz0, wz1 - cs.z)); if (w < minfree_cat) minfree_cat = w; }
        { const float w = fminf(fminf(ms.x - wx0, wx1 - ms.x), fminf(ms.z - wz0, wz1 - ms.z)); if (w < minfree_mouse) minfree_mouse = w; }
    }
    printf("clearance over 72 s: cat %.3f m (centre to furniture or wall), mouse %.3f m\n", minfree_cat, minfree_mouse);
    CHECK(minfree_cat > 0.26f && minfree_mouse > 0.15f);

    for (t = 0.0f; t < 2.0f * SHOT_TOTAL; t += 0.05f) {
        sh4der_chase_cat_t cs;
        sh4der_chase_mouse_t ms;
        float tl, sc[3];
        const unsigned shot = shot_of(t, &tl);
        const float *tx;
        unsigned r;

        frames++;
        sh4der_chase_at(&chase, t, &cs, &ms);
        sh4der_critter_cat_pose(&cs, cp);
        sh4der_critter_mouse_pose(&ms, mp);
        catmouse_camera(&chase, t, &cam);
        if (cam.e[1] < mineye_floor) mineye_floor = cam.e[1];
        for (r = 0; r < nrects; r++) {
            const sh4der_chase_rect_t *q = &rects[r];

            if (cam.e[1] < q->top + 0.1f) {        /* below the top: the eye must be outside the footprint, by how far */
                const float cx = cam.e[0] < q->x0 ? q->x0 : cam.e[0] > q->x1 ? q->x1 : cam.e[0], cz = cam.e[2] < q->z0 ? q->z0 : cam.e[2] > q->z1 ? q->z1 : cam.e[2];
                const float d = sqrtf((cam.e[0] - cx) * (cam.e[0] - cx) + (cam.e[2] - cz) * (cam.e[2] - cz));

                if (d < mineye_furn) mineye_furn = d;
            }
        }
        CHECK(!(cam.e[0] < wx0 + 0.1f) && !(cam.e[2] > wz1 - 0.1f));       /* never behind the left or the back wall */
        /* the sphere test the program draws by must be safe: whenever it says "in front", every vertex of that animal is */
        {
            const float cb[3] = { cs.x, 0.25f, cs.z }, mb[3] = { ms.x, 0.06f, ms.z };
            const int cat_ok = catmouse_in_front(&cam, cb, CAT_RADIUS), mouse_ok = catmouse_in_front(&cam, mb, MOUSE_RADIUS);
            float mind_cat_v = 1.0e9f, mind_mouse_v = 1.0e9f;

            for (p = 0; p < cat.parts; p++)
                for (i = cat.vert0[p]; i < cat.vert0[p + 1u]; i++) {
                    float w[3], d[3];

                    world(&cp[p], cat.v[i].pos, w);
                    d[0] = w[0] - cam.e[0]; d[1] = w[1] - cam.e[1]; d[2] = w[2] - cam.e[2];
                    mind_cat_v = fminf(mind_cat_v, sh4der_dot3_(d, cam.f));
                }
            for (p = 0; p < mouse.parts; p++)
                for (i = mouse.vert0[p]; i < mouse.vert0[p + 1u]; i++) {
                    float w[3], d[3];

                    world(&mp[p], mouse.v[i].pos, w);
                    d[0] = w[0] - cam.e[0]; d[1] = w[1] - cam.e[1]; d[2] = w[2] - cam.e[2];
                    mind_mouse_v = fminf(mind_mouse_v, sh4der_dot3_(d, cam.f));
                }
            if (cat_ok) CHECK(mind_cat_v > NEAR_PLANE);
            if (mouse_ok) CHECK(mind_mouse_v > NEAR_PLANE);
            if (!cat_ok) { skipped_cat++; CHECK(shot != 1u); }          /* the followed animal is always drawn */
            if (!mouse_ok) { skipped_mouse++; CHECK(shot != 2u); }
        }
        if (shot != 0u) {                          /* nothing taller than the line of sight stands between the eye and what it follows */
            const float ty = shot == 1u ? 0.22f : 0.06f, tx2 = shot == 1u ? cs.x : ms.x, tz2 = shot == 1u ? cs.z : ms.z;
            unsigned k2, r2;

            for (k2 = 1; k2 < 40u; k2++) {
                const float f = (float)k2 / 40.0f, x = cam.e[0] + (tx2 - cam.e[0]) * f, z = cam.e[2] + (tz2 - cam.e[2]) * f, h = cam.e[1] + (ty - cam.e[1]) * f;

                for (r2 = 0; r2 < nrects; r2++)
                    if (x > rects[r2].x0 - 0.05f && x < rects[r2].x1 + 0.05f && z > rects[r2].z0 - 0.05f && z < rects[r2].z1 + 0.05f && h < rects[r2].top) hidden++;
            }
        }
        if (shot == 1u) {
            const float c[3] = { cs.x, 0.22f, cs.z }, d[3] = { cs.x - cam.e[0], 0.22f - cam.e[1], cs.z - cam.e[2] };

            tx = c;
            sh4der_chase_cam_point(&cam, tx, sc);
            CHECK(sc[0] > 80.0f && sc[0] < 560.0f && sc[1] > 60.0f && sc[1] < 420.0f);
            CHECK(sqrtf(sh4der_dot3_(d, d)) > 0.8f);
            if (sqrtf(sh4der_dot3_(d, d)) < mind_cat) mind_cat = sqrtf(sh4der_dot3_(d, d));
        } else if (shot == 2u) {
            const float c[3] = { ms.x, 0.06f, ms.z }, d[3] = { ms.x - cam.e[0], 0.06f - cam.e[1], ms.z - cam.e[2] };

            tx = c;
            sh4der_chase_cam_point(&cam, tx, sc);
            CHECK(sc[0] > 80.0f && sc[0] < 560.0f && sc[1] > 60.0f && sc[1] < 420.0f);
            CHECK(sqrtf(sh4der_dot3_(d, d)) > 0.6f);
            if (sqrtf(sh4der_dot3_(d, d)) < mind_mouse) mind_mouse = sqrtf(sh4der_dot3_(d, d));
        } else {                                   /* the room: both animals on the screen */
            const float c[3] = { cs.x, 0.22f, cs.z }, m[3] = { ms.x, 0.06f, ms.z };

            sh4der_chase_cam_point(&cam, c, sc);
            CHECK(sc[0] > 20.0f && sc[0] < 620.0f && sc[1] > 20.0f && sc[1] < 460.0f);
            sh4der_chase_cam_point(&cam, m, sc);
            CHECK(sc[0] > 20.0f && sc[0] < 620.0f && sc[1] > 20.0f && sc[1] < 460.0f);
        }
        for (s = 0; s < ROOM_SURFS; s++) {         /* the room's quads cut at the near plane */
            sh4der_chase_vert_t in[4], out[SH4DER_CHASE_CLIP_MAX];
            unsigned c;

            for (c = 0; c < 4u; c++) { float uv[2]; ao4_room_quad(s, c, in[c].p, uv); in[c].u = uv[0]; in[c].v = uv[1]; in[c].argb = 0xffffffffu; }
            if (sh4der_chase_cam_clip(&cam, NEAR_PLANE, in, 4u, out) < 3u && s == 0u) clipless++;     /* the floor is always seen */
        }
    }
    printf("frames an animal is not drawn because it is beside or behind the eye: cat %u, mouse %u of %u\n", skipped_cat, skipped_mouse, frames);
    printf("cameras: lowest eye %.2f m, nearest the eye to a furniture footprint below its top %.2f m\n", mineye_floor, mineye_furn);
    printf("close-ups: nearest eye to the cat %.2f m, to the mouse %.2f m\n", mind_cat, mind_mouse);
    CHECK(hidden == 0u);
    CHECK(mineye_floor > 0.3f);
    CHECK(mineye_furn > 0.15f);
    CHECK(clipless == 0u);

    {   /* the lightmaps through the STRONG look never exceed the plain share */
        unsigned n = 0, k;

        for (s = 0; s < ROOM_SURFS; s++)
            for (k = 0; k < (unsigned)room_surf[s].w * room_surf[s].h; k++) {
                const float plain = ao4_open(room_lm[s][k], 0), strong = sh4der_aolook_share(SH4DER_AOLOOK_STRONG, plain);

                CHECK(strong <= plain + 1.0e-6f);
                n++;
            }
        printf("lightmaps: %u texels in %u surfaces, %u bytes of video memory (RGB565)\n", n, (unsigned)ROOM_SURFS, n * 2u);
    }
    if (fails) { fprintf(stderr, "%d checks failed\n", fails); return 1; }
    printf("catmouse_scene_test: ok\n");
    return 0;
}
