/* SH4DER-PVR demo tool: a host picture of the cat-and-mouse scene, skin only (no fur shells), as PPM files.
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM and the room's data (see catmouse_scene_test.c).

   usage: catmouse_preview <out dir> <time> [<time> ...]   writes <out dir>/cm_<time x 10>.ppm for each time, 640 x 480.
   It draws what the program's opaque list draws: the room's three lightmapped quads (through the STRONG look), the furniture
   with its baked vertex colours, and each animal's cells in their patch colours with the light on them, through the same
   cameras, poses and cut at the near plane. A depth buffer and flat triangles; it is a check of shape, place and colour, not of
   the fur or the PVR. Never overwrites a file. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "ao4_scene.h"
#include "ao4_room.h"
#include "sh4der_aolook.h"
#include "sh4der_critter.h"
#include "catmouse_shots.h"

#define W 640
#define H 480

static uint8_t pix[H][W][3];
static float zbuf[H][W];
static ao4_scene_t room;
static sh4der_boxfur_t cat, mouse;
static sh4der_chase_cam_t cam;

typedef struct { float x, y, iw, u, v; float rgb[3]; } sv_t;

static void unpack(uint32_t c, float rgb[3]) {
    rgb[0] = (float)((c >> 16) & 255u) * (1.0f / 255.0f); rgb[1] = (float)((c >> 8) & 255u) * (1.0f / 255.0f); rgb[2] = (float)(c & 255u) * (1.0f / 255.0f);
}

/* One triangle; `lm` (a surface index, or -1) takes its colour from the lightmap: texel x base + offset. */
static void tri(const sv_t *a, const sv_t *b, const sv_t *c, int lm, const float base[3], const float off[3]) {
    const float minx = fminf(a->x, fminf(b->x, c->x)), maxx = fmaxf(a->x, fmaxf(b->x, c->x)), miny = fminf(a->y, fminf(b->y, c->y)), maxy = fmaxf(a->y, fmaxf(b->y, c->y));
    const float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    int x, y;

    if (fabsf(area) < 1.0e-6f) return;
    for (y = (int)fmaxf(miny, 0.0f); y <= (int)fminf(maxy, H - 1.0f); y++)
        for (x = (int)fmaxf(minx, 0.0f); x <= (int)fminf(maxx, W - 1.0f); x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            const float w0 = ((b->x - px) * (c->y - py) - (b->y - py) * (c->x - px)) / area;
            const float w1 = ((c->x - px) * (a->y - py) - (c->y - py) * (a->x - px)) / area;
            const float w2 = 1.0f - w0 - w1;
            float iw, rgb[3];
            int k;

            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
            iw = w0 * a->iw + w1 * b->iw + w2 * c->iw;
            if (iw <= zbuf[y][x]) continue;
            zbuf[y][x] = iw;
            if (lm >= 0) {
                const room_surf_t *f = &room_surf[lm];
                const float u = w0 * a->u + w1 * b->u + w2 * c->u, v = w0 * a->v + w1 * b->v + w2 * c->v;
                const int tx = (int)fminf(fmaxf(u * (float)f->w, 0.0f), (float)f->w - 1.0f), ty = (int)fminf(fmaxf(v * (float)f->h, 0.0f), (float)f->h - 1.0f);
                const float share = sh4der_aolook_share(SH4DER_AOLOOK_STRONG, ao4_open(room_lm[lm][ty * f->w + tx], 0));

                for (k = 0; k < 3; k++) rgb[k] = share * base[k] + off[k];
            } else {
                for (k = 0; k < 3; k++) rgb[k] = w0 * a->rgb[k] + w1 * b->rgb[k] + w2 * c->rgb[k];
            }
            for (k = 0; k < 3; k++) pix[y][x][k] = (uint8_t)(fminf(fmaxf(rgb[k], 0.0f), 1.0f) * 255.0f + 0.5f);
        }
}

static int project(const float p[3], sv_t *o) {
    float s[3];

    const float depth = sh4der_chase_cam_point(&cam, p, s);

    o->x = s[0]; o->y = s[1]; o->iw = s[2];
    return depth > NEAR_PLANE - 0.001f;
}

/* A polygon cut at the near plane, as a fan. */
static void poly(const sh4der_chase_vert_t *in, unsigned n, int lm, const float base[3], const float off[3]) {
    sh4der_chase_vert_t out[SH4DER_CHASE_CLIP_MAX];
    sv_t v[SH4DER_CHASE_CLIP_MAX];
    unsigned m = sh4der_chase_cam_clip(&cam, NEAR_PLANE, in, n, out), i;

    if (m < 3u) return;
    for (i = 0; i < m; i++) { project(out[i].p, &v[i]); v[i].u = out[i].u; v[i].v = out[i].v; unpack(out[i].argb, v[i].rgb); }
    for (i = 1; i + 1u < m; i++) tri(&v[0], &v[i], &v[i + 1u], lm, base, off);
}

static uint32_t furn_colour(unsigned v) {
    const float open = sh4der_aolook_share(SH4DER_AOLOOK_STRONG, ao4_open(room.ao[v], 0));
    const float ndl = sh4der_dot3_(room.n[v], room.sun), l = ao4_amb[AO4_CLAY] * open + ao4_sunc[AO4_CLAY] * (ndl > 0.0f ? ndl : 0.0f);
    const unsigned g = (unsigned)(sh4der_sat_(AO4_CLAY_GREY * l) * 255.0f + 0.5f);

    return 0xff000000u | (g << 16) | (g << 8) | g;
}

static void world(const shz_mat4x4_t *m, const float p[3], float out[3]) {
    out[0] = m->col[0].x * p[0] + m->col[1].x * p[1] + m->col[2].x * p[2] + m->col[3].x;
    out[1] = m->col[0].y * p[0] + m->col[1].y * p[1] + m->col[2].y * p[2] + m->col[3].y;
    out[2] = m->col[0].z * p[0] + m->col[1].z * p[1] + m->col[2].z * p[2] + m->col[3].z;
}

static void animal(const sh4der_boxfur_t *a, const shz_mat4x4_t *pose, float radius, const float body[3]) {
    uint32_t p, c;

    if (!catmouse_in_front(&cam, body, radius)) return;
    for (p = 0; p < a->parts; p++) {
        float ll[3];
        const float lw[3] = { room.sun[0], room.sun[1], room.sun[2] };

        sh4der_boxfur_light_local(&pose[p], lw, ll);
        for (c = a->vert0[p] / 4u; c < a->vert0[p + 1u] / 4u; c++) {
            sv_t v[4];
            uint32_t k;
            float rgb[3];

            unpack(a->rgb[c], rgb);
            for (k = 0; k < 4u; k++) {
                const sh4der_boxfur_vtx_t *vt = &a->v[c * 4u + k];
                float w[3];
                const float grey = (float)sh4der_fur_grey(shz_vec3_init(ll[0], ll[1], ll[2]), shz_vec3_init(vt->nrm[0], vt->nrm[1], vt->nrm[2]), 0.45f) * (1.0f / 255.0f);
                int j;

                world(&pose[p], vt->pos, w);
                project(w, &v[k]);
                for (j = 0; j < 3; j++) v[k].rgb[j] = rgb[j] * grey;
            }
            tri(&v[0], &v[1], &v[2], -1, 0, 0);
            tri(&v[1], &v[2], &v[3], -1, 0, 0);
        }
    }
}

static void frame(const sh4der_chase_t *chase, float t, const char *path) {
    sh4der_chase_cat_t cs;
    sh4der_chase_mouse_t ms;
    shz_mat4x4_t cp[SH4DER_CRITTER_CAT_PARTS], mp[SH4DER_CRITTER_MOUSE_PARTS];
    unsigned i, st, k = 0;
    FILE *f;

    memset(pix, 0, sizeof pix);
    for (i = 0; i < W * H; i++) { ((float *)zbuf)[i] = 0.0f; ((uint8_t *)pix)[i * 3] = 205; ((uint8_t *)pix)[i * 3 + 1] = 209; ((uint8_t *)pix)[i * 3 + 2] = 219; }
    sh4der_chase_at(chase, t, &cs, &ms);
    sh4der_critter_cat_pose(&cs, cp);
    sh4der_critter_mouse_pose(&ms, mp);
    catmouse_camera(chase, t, &cam);
    for (i = 0; i < ROOM_SURFS; i++) {
        sh4der_chase_vert_t in[4];
        uint32_t b, o;
        float base[3], off[3];
        unsigned c;

        ao4_room_colours(&room, i, AO4_CLAY, &b, &o);
        unpack(b, base); unpack(o, off);
        for (c = 0; c < 4u; c++) { float uv[2]; ao4_room_quad(i, c, in[c].p, uv); in[c].u = uv[0]; in[c].v = uv[1]; in[c].argb = 0xffffffffu; }
        poly(in, 4u, (int)i, base, off);
    }
    for (st = 0; st < room.surf_strips; st++) k += room.slen[st];
    for (st = room.surf_strips; st < room.strips; st++) {
        sh4der_chase_vert_t in[3];

        for (i = 0; i < 3u; i++) {
            const unsigned v = room.idx[k + i];

            in[i].p[0] = room.p[v][0]; in[i].p[1] = room.p[v][1]; in[i].p[2] = room.p[v][2]; in[i].u = in[i].v = 0.0f; in[i].argb = furn_colour(v);
        }
        k += room.slen[st];
        poly(in, 3u, -1, 0, 0);
    }
    {
        const float cb[3] = { cp[0].col[3].x, cp[0].col[3].y, cp[0].col[3].z }, mb[3] = { mp[0].col[3].x, mp[0].col[3].y, mp[0].col[3].z };

        animal(&cat, cp, CAT_RADIUS, cb);
        animal(&mouse, mp, MOUSE_RADIUS, mb);
    }
    f = fopen(path, "rb");
    if (f) { fclose(f); fprintf(stderr, "not overwriting %s\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "not overwriting / cannot write %s\n", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    fwrite(pix, 1, sizeof pix, f);
    fclose(f);
    {
        float tl;
        const unsigned shot = shot_of(t, &tl);

        printf("wrote %s (shot %u at %.2f s, cat mode %u at %.2f, %.2f, mouse at %.2f, %.2f, eye %.2f, %.2f, %.2f, forward %.2f, %.2f, %.2f)\n", path, shot, tl, cs.mode, cs.x, cs.z, ms.x, ms.z,
               cam.e[0], cam.e[1], cam.e[2], cam.f[0], cam.f[1], cam.f[2]);
    }
}

int main(int argc, char **argv) {
    static const float waypoints[3][2] = { { 2.1f, -1.6f }, { 1.4f, 0.1f }, { -1.0f, -0.6f } };
    sh4der_chase_t chase;
    int a;

    if (argc < 3) { fprintf(stderr, "usage: catmouse_preview <out dir> <time> ...\n"); return 2; }
    ao4_build_room(&room);
    sh4der_boxfur_init(&cat); sh4der_boxfur_init(&mouse);
    if (!sh4der_critter_cat_build(&cat, 5u) || !sh4der_critter_mouse_build(&mouse, 9u)) return 1;
    sh4der_chase_default(&chase);
    chase.n = 3u;
    memcpy(chase.w, waypoints, sizeof waypoints);
    if (!sh4der_chase_init(&chase)) return 1;
    for (a = 2; a < argc; a++) {
        char path[512];
        const float t = (float)atof(argv[a]);

        snprintf(path, sizeof path, "%s/cm_%04d.ppm", argv[1], (int)(t * 10.0f + 0.5f));
        frame(&chase, t, path);
    }
    return 0;
}
