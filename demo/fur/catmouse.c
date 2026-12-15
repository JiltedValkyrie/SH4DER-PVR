/*
 *    ██████╗ █████╗ ████████╗    ██╗    ███╗   ███╗ ██████╗ ██╗   ██╗███████╗███████╗
 *   ██╔════╝██╔══██╗╚══██╔══╝    ╚═╝    ████╗ ████║██╔═══██╗██║   ██║██╔════╝██╔════╝
 *   ██║     ███████║   ██║              ██╔████╔██║██║   ██║██║   ██║███████╗█████╗
 *   ██║     ██╔══██║   ██║              ██║╚██╔╝██║██║   ██║██║   ██║╚════██║██╔══╝
 *   ╚██████╗██║  ██║   ██║              ██║ ╚═╝ ██║╚██████╔╝╚██████╔╝███████║███████╗
 *    ╚═════╝╚═╝  ╚═╝   ╚═╝              ╚═╝     ╚═╝ ╚═════╝  ╚═════╝ ╚══════╝╚══════╝
 *
 * SH4DER-PVR demo: a block cat chases a block mouse round the clay living room, both in shell fur.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * The scene is the glue; the routines are the library's: the fur (include/sh4der_fur.h), the box animals and their cell
 * meshes (include/sh4der_boxfur.h), the cat and mouse rigs (include/sh4der_critter.h), the chase and the cameras
 * (include/sh4der_chase.h). The room is the baked clay living room of demo/psm/ao (room_data.h): its flat surfaces are one
 * quad each with a baked occlusion lightmap, the furniture has the occlusion baked a vertex, and both are read through the
 * STRONG look of include/sh4der_aolook.h (the share squared). Nothing is baked at load: the occlusion is data.
 *
 * The program loops three shots by itself: the whole room for 15 s, the cat close for 8 s, the mouse close for 8 s. The chase
 * runs on one clock underneath, so both animals keep moving through every shot. A held for two seconds goes back to the suite's menu.
 *
 * One frame:
 *   1. The chase at this time, both rigs posed, the camera for the shot.
 *   2. Each animal's shell count from its distance (fewer shells close: close fur fills more of the screen).
 *   3. Opaque list: the room's lightmapped quads (cut at the near plane, the eye may be inside the room), the furniture, then
 *      each animal's skin and bare parts. Each furry part is projected with camera x its pose, all cells in one batch.
 *   4. Translucent list: each animal's shells 1 .. n - 1, inner to outer, gravity's droop in the matrix, one batch a shell.
 *   5. The shot's name in the corner.
 *
 * Status: PROTOTYPE, NOT RUN on a console. Every value below is ADVISED, not measured.
 */

#include <kos.h>
#include "sh4der_reset.h"
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ao4_scene.h"
#include "ao4_room.h"
#include "sh4der_aolook.h"
#include "sh4der_fur.h"
#include "sh4der_boxfur.h"
#include "sh4der_chase.h"
#include "sh4der_critter.h"
#include "sh4der_sqsend.h"
#include "sh4der_pvrx.h"
#include "sh4der_page.h"
#include "sh4der_suite.h"
#include "catmouse_shots.h"


/* The fur. SHELLS_* are the most; sh4der_boxfur_lod lowers them as the animal comes close. ADVISED. */
#define CAT_SHELLS_MAX    12u
#define CAT_SHELLS_MIN     6u
#define MOUSE_SHELLS_MAX  10u
#define MOUSE_SHELLS_MIN   8u
#define LOD_NEAR         1.6f
#define LOD_FAR          5.0f
#define CAT_LENGTH       0.0175f
#define MOUSE_LENGTH     0.010f
#define FUR_ROOT         0.6f
#define FUR_AMBIENT      0.45f
#define TEX_SIZE         64u
#define TEX_BYTES        (TEX_SIZE * TEX_SIZE * 2u)
#define TEX_SEED         3u
#define TEX_COVER        38u

#define LABEL_W          512u
#define LABEL_H          16u
#define LABEL_CELL       128u
#define LABEL_Y          424.0f
#define LABEL_Z          10.0f

#define FURN_V_MAX       (AO4_STRIP_MAX * 3u)
#define SCREEN_H         480.0f

static const char *const label_text[3] = { "ROOM", "CAT CLOSE-UP", "MOUSE CLOSE-UP" };

typedef struct {
    sh4der_boxfur_t     fur;
    sh4der_fur_params_t params;
    shz_mat4x4_t        pose[SH4DER_BOXFUR_PARTS_MAX];
    uint8_t             grey[SH4DER_BOXFUR_CELLS_MAX * 4u];
    uint16_t            idx[SH4DER_BOXFUR_CELLS_MAX * 4u];
    uint32_t            parts;
    uint32_t            shells;                /* this frame's */
    /* one array then the other, 24,576 bytes apart: not a multiple of the operand cache's 16 KB */
    ksma_sqsend_rec_t shell[SH4DER_BOXFUR_CELLS_MAX * 4u];
    ksma_sqsend_rec_t screen[SH4DER_BOXFUR_CELLS_MAX * 4u];
} animal_t;

static animal_t cat, mouse;
static sh4der_chase_t chase;
static ao4_scene_t room;                       /* the room's mesh, occlusion and sun; about 330 KB */
static ksma_sqsend_rec_t furn_src[FURN_V_MAX], furn_scr[FURN_V_MAX];
static uint16_t furn_vtx[FURN_V_MAX];          /* the room vertex a record is */
static uint16_t furn_idx[FURN_V_MAX];
static float    furn_depth[AO4_V_MAX];
static uint32_t furn_argb[AO4_V_MAX];
static uint32_t furn_tris;

static pvr_ptr_t           lm_mem[ROOM_SURFS], fur_tex, label_tex;
static pvr_poly_hdr_t      h_op, h_lm[ROOM_SURFS], h_fur, h_label;
static shz_vec3_t          light_world, gravity_world;
static sh4der_chase_cam_t  cam;
static shz_mat4x4_t        cam_mtx;

/* ---- the room ------------------------------------------------------------------------------------------------------ */

/* The clay look with the STRONG occlusion: the ambient share squared, the sun by N.L. */
static uint32_t furn_colour(unsigned v) {
    const float open = sh4der_aolook_share(SH4DER_AOLOOK_STRONG, ao4_open(room.ao[v], 0));
    const float ndl = sh4der_dot3_(room.n[v], room.sun), l = ao4_amb[AO4_CLAY] * open + ao4_sunc[AO4_CLAY] * (ndl > 0.0f ? ndl : 0.0f);
    const unsigned g = (unsigned)(sh4der_sat_(AO4_CLAY_GREY * l) * 255.0f + 0.5f);

    return 0xff000000u | (g << 16) | (g << 8) | g;
}

static void build_room(void) {
    unsigned st, k = 0, i, tri = 0;

    ao4_build_room(&room);
    for (i = 0; i < room.vn; i++) furn_argb[i] = furn_colour(i);
    for (st = 0; st < room.surf_strips; st++) k += room.slen[st];
    for (st = room.surf_strips; st < room.strips; st++) {
        for (i = 0; i < room.slen[st] && i < 3u; i++, k++) {
            const unsigned v = room.idx[k], r = tri * 3u + i;

            furn_vtx[r] = (uint16_t)v;
            furn_src[r].flags = i == 2u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            furn_src[r].x = room.p[v][0]; furn_src[r].y = room.p[v][1]; furn_src[r].z = room.p[v][2];
            furn_src[r].u = furn_src[r].v = 0.0f;
            furn_src[r].argb = furn_argb[v]; furn_src[r].oargb = 0u;
        }
        tri++;
    }
    furn_tris = tri;
}

/* A lightmap as RGB565 greys: the baked byte through the STRONG look. */
static void lightmap565(unsigned s, uint16_t *px) {
    const unsigned n = (unsigned)room_surf[s].w * room_surf[s].h;

    for (unsigned k = 0; k < n; k++) {
        const unsigned a = (unsigned)(sh4der_aolook_share(SH4DER_AOLOOK_STRONG, ao4_open(room_lm[s][k], 0)) * 255.0f + 0.5f);

        px[k] = (uint16_t)(((a >> 3) << 11) | ((a >> 2) << 5) | (a >> 3));
    }
}

/* A convex polygon of up to 5 corners, already cut at the near plane, as one strip in the camera's screen. */
static void send_poly(const sh4der_chase_vert_t *v, unsigned n, uint32_t oargb) {
    static pvr_vertex_t q[SH4DER_CHASE_CLIP_MAX] __attribute__((aligned(32)));
    unsigned i, lo = 0, hi = n;

    for (i = 0; i < n; i++) {                  /* fan order to strip order: 0, 1, n - 1, 2, n - 2, ... */
        const sh4der_chase_vert_t *c = (i == 0u) ? &v[0] : (i & 1u) ? &v[++lo] : &v[--hi];
        float s[3];

        sh4der_chase_cam_point(&cam, c->p, s);
        q[i].flags = i + 1u == n ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        q[i].x = s[0]; q[i].y = s[1]; q[i].z = s[2];
        q[i].u = c->u; q[i].v = c->v; q[i].argb = c->argb; q[i].oargb = oargb;
    }
    pvr_prim(q, n * sizeof q[0]);
}

static void draw_room(void) {
    sh4der_chase_vert_t in[4], out[SH4DER_CHASE_CLIP_MAX];
    uint32_t sq;
    unsigned i, t, good = 0u;

    for (i = 0; i < ROOM_SURFS; i++) {
        uint32_t base, offset;
        unsigned c, n;

        ao4_room_colours(&room, i, AO4_CLAY, &base, &offset);
        for (c = 0; c < 4u; c++) { float uv[2]; ao4_room_quad(i, c, in[c].p, uv); in[c].u = uv[0]; in[c].v = uv[1]; in[c].argb = base; }
        n = sh4der_chase_cam_clip(&cam, NEAR_PLANE, in, 4u, out);
        if (n < 3u) continue;
        pvr_prim(&h_lm[i], sizeof h_lm[0]);
        send_poly(out, n, offset);
    }

    for (i = 0; i < room.vn; i++) {            /* the furniture: whole triangles in one batch, the cut ones one by one */
        const float d[3] = { room.p[i][0] - cam.e[0], room.p[i][1] - cam.e[1], room.p[i][2] - cam.e[2] };

        furn_depth[i] = sh4der_dot3_(d, cam.f);
    }
    shz_xmtrx_load_4x4(&cam_mtx);
    ksma_pvr_project(furn_scr, furn_src, furn_tris * 3u);
    pvr_prim(&h_op, sizeof h_op);
    for (t = 0; t < furn_tris; t++) {
        const uint16_t a = furn_vtx[t * 3u], b = furn_vtx[t * 3u + 1u], c = furn_vtx[t * 3u + 2u];

        if (furn_depth[a] > NEAR_PLANE && furn_depth[b] > NEAR_PLANE && furn_depth[c] > NEAR_PLANE) {
            furn_idx[good * 3u] = (uint16_t)(t * 3u); furn_idx[good * 3u + 1u] = (uint16_t)(t * 3u + 1u); furn_idx[good * 3u + 2u] = (uint16_t)(t * 3u + 2u);
            good++;
        }
    }
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_model_batch(sq, furn_scr, furn_idx, good, 3u);
    sh4der_sqsend_end(sq);
    for (t = 0; t < furn_tris; t++) {          /* the few the eye is inside or beside */
        const uint16_t a = furn_vtx[t * 3u], b = furn_vtx[t * 3u + 1u], c = furn_vtx[t * 3u + 2u];
        sh4der_chase_vert_t tri[3];
        unsigned n, k;

        if (furn_depth[a] > NEAR_PLANE && furn_depth[b] > NEAR_PLANE && furn_depth[c] > NEAR_PLANE) continue;
        if (furn_depth[a] <= NEAR_PLANE && furn_depth[b] <= NEAR_PLANE && furn_depth[c] <= NEAR_PLANE) continue;
        for (k = 0; k < 3u; k++) {
            const uint16_t v = furn_vtx[t * 3u + k];

            tri[k].p[0] = room.p[v][0]; tri[k].p[1] = room.p[v][1]; tri[k].p[2] = room.p[v][2];
            tri[k].u = tri[k].v = 0.0f; tri[k].argb = furn_argb[v];
        }
        n = sh4der_chase_cam_clip(&cam, NEAR_PLANE, tri, 3u, out);
        if (n >= 3u) send_poly(out, n, 0u);
    }
}

/* ---- the animals --------------------------------------------------------------------------------------------------- */

static void animal_init(animal_t *a, float length, float sway) {
    uint32_t v;

    sh4der_fur_init(&a->params);
    a->params.length = length; a->params.sway = sway; a->params.ambient = FUR_AMBIENT; a->params.root = FUR_ROOT;
    sh4der_boxfur_idx(a->idx, a->fur.cells);
    for (v = 0; v < sh4der_boxfur_verts(&a->fur); v++) {
        /* Every record says plain vertex, but the last of a cell's four ends the strip. u, v and the offset colour never change. */
        a->shell[v].flags = SH4DER_BOXFUR_EOL(v) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        a->shell[v].u = a->fur.v[v].u; a->shell[v].v = a->fur.v[v].v;
        a->shell[v].oargb = 0u;
    }
}

/* The grey of every part from the sun, once a frame. */
static void animal_light(animal_t *a) {
    const float l[3] = { light_world.x, light_world.y, light_world.z };
    uint32_t p;

    for (p = 0; p < a->fur.parts; p++) {
        float ll[3];

        sh4der_boxfur_light_local(&a->pose[p], l, ll);
        sh4der_boxfur_light(&a->fur, a->fur.vert0[p], a->fur.vert0[p + 1u] - a->fur.vert0[p], ll, a->params.ambient, a->grey);
    }
}

/* Parts first .. last (furry parts for a shell, all for the skin) on shell `shell_no`, projected into a->screen. */
static void animal_project(animal_t *a, uint32_t p0, uint32_t p1, const sh4der_fur_shell_t *shell, const sh4der_fur_shell_t *bare, int droop) {
    uint32_t p;

    for (p = p0; p < p1; p++) {
        const uint32_t v0 = a->fur.vert0[p], n = a->fur.vert0[p + 1u] - v0;
        const sh4der_fur_shell_t *sh = a->fur.furry[p] ? shell : bare;

        sh4der_boxfur_strands(&a->fur, v0, n, sh->puff, &a->shell[0].x, 8u);
        sh4der_boxfur_argbs(&a->fur, v0, n, sh, a->grey, &a->shell[0].argb, 8u);
        shz_xmtrx_load_4x4(&cam_mtx);
        if (droop) { const shz_vec3_t d = sh4der_fur_droop(shell, gravity_world); shz_xmtrx_translate(d.x, d.y, d.z); }
        shz_xmtrx_apply_4x4(&a->pose[p]);
        ksma_pvr_project(&a->screen[v0], &a->shell[v0], n);
    }
}

/* The opaque pass of an animal: the furry skin (shell 0) and the bare parts, every cell in one batch. */
static void animal_skin(animal_t *a) {
    sh4der_fur_shell_t skin, bare;
    uint32_t sq;

    sh4der_fur_shell(&skin, &a->params, 0u);
    bare.puff = 0.0f; bare.droop = 0.0f; bare.alpha = 0xff000000u; bare.dark = SH4DER_FUR_DARK_ONE;
    animal_project(a, 0u, a->fur.parts, &skin, &bare, 0);
    pvr_prim(&h_op, sizeof h_op);
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_model_batch(sq, a->screen, a->idx, a->fur.cells, 4u);
    sh4der_sqsend_end(sq);
}

/* The translucent pass: shells 1 .. shells - 1, inner to outer, furry parts only. The furry cells are the first cells, so the
   same index list (0 .. 4 x cells - 1) sends them. */
static void animal_shells(animal_t *a) {
    sh4der_fur_shell_t shell;
    uint32_t furry_parts = 0u, i, sq;

    while (furry_parts < a->fur.parts && a->fur.furry[furry_parts]) furry_parts++;
    pvr_prim(&h_fur, sizeof h_fur);
    for (i = 1u; i < a->params.shells; i++) {
        sh4der_fur_shell(&shell, &a->params, i);
        animal_project(a, 0u, furry_parts, &shell, &shell, 1);
        sq = sh4der_sqsend_begin();
        sq = sh4der_sqsend_model_batch(sq, a->screen, a->idx, a->fur.furry_cells, 4u);
        sh4der_sqsend_end(sq);
    }
}

static float eye_dist(const animal_t *a) {
    const float c[3] = { a->pose[0].col[3].x - cam.e[0], a->pose[0].col[3].y - cam.e[1], a->pose[0].col[3].z - cam.e[2] };

    return sh4der_sqrt_(sh4der_dot3_(c, c));
}

/* ---- the screen ----------------------------------------------------------------------------------------------------- */

static void rect(float x0, float y0, float x1, float y1, float u0, float u1) {
    static pvr_vertex_t q[4] __attribute__((aligned(32)));
    const float xs[4] = { x0, x1, x0, x1 }, ys[4] = { y0, y0, y1, y1 }, us[4] = { u0, u1, u0, u1 }, vs[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

    for (int i = 0; i < 4; i++) {
        q[i].flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        q[i].x = xs[i]; q[i].y = ys[i]; q[i].z = LABEL_Z;
        q[i].u = us[i]; q[i].v = vs[i]; q[i].argb = 0xffffffffu; q[i].oargb = 0;
    }
    pvr_prim(q, sizeof q);
}

static void draw_label(unsigned shot) {
    const unsigned w = (unsigned)strlen(label_text[shot]) * PG_CW;
    const float x0 = 320.0f - (float)w * 0.5f;

    pvr_prim(&h_label, sizeof h_label);
    rect(x0, LABEL_Y, x0 + (float)w, LABEL_Y + (float)LABEL_H, (float)(shot * LABEL_CELL) * (1.0f / LABEL_W), (float)(shot * LABEL_CELL + w) * (1.0f / LABEL_W));
}

static void draw_frame(float t) {
    sh4der_chase_cat_t cs;
    sh4der_chase_mouse_t ms;
    float tl;
    const unsigned shot = shot_of(t, &tl);

    sh4der_chase_at(&chase, t, &cs, &ms);
    sh4der_critter_cat_pose(&cs, cat.pose);
    sh4der_critter_mouse_pose(&ms, mouse.pose);
    catmouse_camera(&chase, t, &cam);
    sh4der_chase_cam_matrix(&cam, &cam_mtx);
    cat.params.shells = sh4der_boxfur_lod(eye_dist(&cat), LOD_NEAR, LOD_FAR, CAT_SHELLS_MIN, CAT_SHELLS_MAX);
    mouse.params.shells = sh4der_boxfur_lod(eye_dist(&mouse), 0.9f, LOD_FAR, MOUSE_SHELLS_MIN, MOUSE_SHELLS_MAX);
    {   /* an animal is drawn whole or not at all: the projector does not cut at the near plane */
        const float cb[3] = { cat.pose[0].col[3].x, cat.pose[0].col[3].y, cat.pose[0].col[3].z };
        const float mb[3] = { mouse.pose[0].col[3].x, mouse.pose[0].col[3].y, mouse.pose[0].col[3].z };
        const int show_cat = catmouse_in_front(&cam, cb, CAT_RADIUS), show_mouse = catmouse_in_front(&cam, mb, MOUSE_RADIUS);

        if (show_cat) animal_light(&cat);
        if (show_mouse) animal_light(&mouse);

        pvr_wait_ready();
        pvr_scene_begin();

        pvr_list_begin(PVR_LIST_OP_POLY);
        draw_room();
        if (show_cat) animal_skin(&cat);
        if (show_mouse) animal_skin(&mouse);
        pvr_list_finish();

        pvr_list_begin(PVR_LIST_TR_POLY);
        if (show_cat) animal_shells(&cat);
        if (show_mouse) animal_shells(&mouse);
        draw_label(shot);
        pvr_list_finish();
    }

    sh4der_pvrx_scene_finish();
}

/* ---- startup -------------------------------------------------------------------------------------------------------- */

static void build_headers(void) {
    pvr_poly_cxt_t c;
    unsigned i;

    pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY);
    c.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&h_op, &c);
    for (i = 0; i < ROOM_SURFS; i++) {         /* a lightmap: texel x base + offset */
        pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, (int)room_surf[i].w, (int)room_surf[i].h, lm_mem[i], PVR_FILTER_BILINEAR);
        c.gen.culling = PVR_CULLING_NONE; c.gen.specular = 1;
        c.txr.env = PVR_TXRENV_MODULATE; c.txr.uv_clamp = PVR_UVCLAMP_UV;
        pvr_poly_compile(&h_lm[i], &c);
    }
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_TWIDDLED, (int)TEX_SIZE, (int)TEX_SIZE, fur_tex, PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;
    pvr_poly_compile(&h_fur, &c);
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, (int)LABEL_W, (int)LABEL_H, label_tex, PVR_FILTER_NEAREST);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS; c.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&h_label, &c);
}

static int build_textures(void) {
    static uint16_t tex[TEX_SIZE * TEX_SIZE], lm[128 * 128], label[LABEL_W * LABEL_H];
    unsigned i, l;

    for (i = 0; i < ROOM_SURFS; i++) {
        const unsigned bytes = (unsigned)room_surf[i].w * room_surf[i].h * 2u;

        lm_mem[i] = pvr_mem_malloc(bytes);
        if (!lm_mem[i]) return 0;
        lightmap565(i, lm);
        pvr_txr_load(lm, lm_mem[i], bytes);
    }
    sh4der_fur_texture(tex, TEX_SIZE * TEX_SIZE, TEX_SEED, TEX_COVER);
    fur_tex = pvr_mem_malloc(TEX_BYTES);
    if (!fur_tex) return 0;
    pvr_txr_load(tex, fur_tex, TEX_BYTES);
    for (l = 0; l < 3u; l++)
        for (i = 0; label_text[l][i]; i++) {
            const unsigned ch = (unsigned char)label_text[l][i];
            const uint8_t (*gl)[PG_CW] = pg_glyph[ch >= 32u && ch < 127u ? ch - 32u : 0u];

            for (unsigned y = 0; y < PG_CH; y++)
                for (unsigned x = 0; x < PG_CW; x++)
                    label[y * LABEL_W + l * LABEL_CELL + i * PG_CW + x] = (uint16_t)(((gl[y][x] >> 4) << 12) | 0x0fffu);
        }
    label_tex = pvr_mem_malloc(sizeof label);
    if (!label_tex) return 0;
    pvr_txr_load(label, label_tex, sizeof label);
    return 1;
}

/* the menu's start shuts the PVR down: the render-done hook goes off first */
static void leave_pvrx_(void) { sh4der_pvrx_wait_hook(0); }

int main(int argc, char **argv) {
    pvr_init_params_t init = pvr_default_params;
    static const float waypoints[3][2] = { { 2.1f, -1.6f }, { 1.4f, 0.1f }, { -1.0f, -0.6f } };   /* clear of the furniture: test/chase_test.c */
    uint64_t t0;

    (void)argc;
    (void)argv;

    suite_init();                       /* on the suite disc: the menu's binary into RAM, before anything else */
    sh4der_reset_install();
    pg_init();
    init.vertex_buf_size = 1024 * 1024; /* the room alone is about 270 KB of vertices and the shells more */
    init.opb_overflow_count = 4;
    pvr_init(&init);                    /* direct lists, no vertex DMA: the store-queue sender needs that */
    sh4der_pvrx_wait_hook(1);
    suite_leave_hook(leave_pvrx_);
    pvr_set_bg_color(AO4_BACKDROP_R, AO4_BACKDROP_G, AO4_BACKDROP_B);

    sh4der_boxfur_init(&cat.fur);
    sh4der_boxfur_init(&mouse.fur);
    if (!sh4der_critter_cat_build(&cat.fur, 5u) || !sh4der_critter_mouse_build(&mouse.fur, 9u)) {
        printf("catmouse: the animals did not fit\n");
        sh4der_pvrx_wait_hook(0);
        pvr_shutdown();
        return 1;
    }
    animal_init(&cat, CAT_LENGTH, 0.006f);
    animal_init(&mouse, MOUSE_LENGTH, 0.003f);
    build_room();
    sh4der_chase_default(&chase);
    chase.n = 3u;
    memcpy(chase.w, waypoints, sizeof waypoints);
    sh4der_chase_init(&chase);
    light_world   = shz_vec3_init(room.sun[0], room.sun[1], room.sun[2]);
    gravity_world = shz_vec3_init(0.0f, -2.0f, 0.0f);
    if (!build_textures()) {
        printf("catmouse: no video memory for the textures\n");
        sh4der_pvrx_wait_hook(0);
        pvr_shutdown();
        return 1;
    }
    build_headers();
    suite_music_keep();                 /* the menu's music carries on in this live view */
    t0 = timer_ms_gettime64();

    for (;;) {
        maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t   *st  = pad ? maple_dev_status(pad) : NULL;

        if (st) suite_hold_quit(st->buttons);                                   /* A held 2 s: the menu */
        if (st && (st->buttons & CONT_START) && !suite_present()) break;     /* no menu to go back to: START ends it */
        draw_frame((float)(timer_ms_gettime64() - t0) * 0.001f);
    }

    sh4der_pvrx_wait_idle();
    pvr_mem_free(label_tex);
    pvr_mem_free(fur_tex);
    for (unsigned i = 0; i < ROOM_SURFS; i++) pvr_mem_free(lm_mem[i]);
    sh4der_pvrx_wait_hook(0);
    suite_exit(SUITE_KEYS);             /* the menu (shuts the PVR down itself); comes back only on a disc with no menu */
    pvr_shutdown();
    return 0;
}
