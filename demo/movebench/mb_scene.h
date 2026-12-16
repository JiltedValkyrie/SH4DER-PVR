/* SH4DER-PVR: the props, textures and camera the moving-object benches draw.
   demo/movebench/mb_scene.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS

   Everything here is made at load time; no file is read.

   Two prop shapes, each baked as a KOSMOS Maths mesh (ksma_mesh.h) in the strip-ordered form:
     crate   a box, 0.7 units a side: six faces of one 4-vertex strip each, 24 vertices and
             12 triangles. Each face has its own shade.
     barrel  an open tube, 0.8 units across and 1 unit tall: 12 rings of 25 vertices (the seam
             column twice, for the texture), 300 vertices in all. Each pair of rings is one
             strip of 50 vertices: 11 strips, 550 vertices and 528 triangles sent per draw. Its
             shade follows a fixed light.
   Each shape is baked once per material. The two materials use two checker textures (64 x 64,
   RGB565, uploaded by pvr_txr_load at start), the strip length of the build and the vertex
   colour times the texture. Both shapes wind every outside face counter-clockwise as the eye
   sees it (ksma_mesh.h's rule), so a build with MB_CULL_CW 1 drops only the faces turned away;
   with MB_CULL_CW 0 nothing is culled.

   Each vertex also has a unit normal (mb_shape_normal), kept beside the mesh for the lighting
   bench. The baked records are in the order the strips send them; the normals are in the
   order of the source vertices, and mb_shape_t keeps the strip list that maps one to the other.

   The camera stands at (0, 0, MB_CAMERA_Z) in the world and looks along +z with y up, so the
   view matrix (mb_view_m) is a move by -MB_CAMERA_Z along z, not the identity: a matrix
   product taken in the wrong order moves the props on screen. Props stand on a grid in the
   plane z = depth in front of the camera, which mb_grid_place picks so the whole grid is on
   screen. */

#ifndef MB_SCENE_H
#define MB_SCENE_H

#include <kos.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_mesh.h>

#include "mb_harness.h"

#define MB_FOCAL            420.0f
#define MB_NEAR_Z           0.0625f
#define MB_FAR_Z            1000.0f
#define MB_GUARD            2.0f
#define MB_CAMERA_Z         (-3.0f)     /* the camera's place on the world's z axis */

#define MB_SHAPES           2u
#define MB_SHAPE_CRATE      0u
#define MB_SHAPE_BARREL     1u
#define MB_MATERIALS        2u

#define MB_CRATE_HALF       0.35f
#define MB_CRATE_FACES      6u
#define MB_CRATE_FACE_VERTS 4u
#define MB_CRATE_VERTS      (MB_CRATE_FACES * MB_CRATE_FACE_VERTS)

#define MB_BARREL_RADIUS    0.4f
#define MB_BARREL_HEIGHT    1.0f
#define MB_BARREL_SEGMENTS  24u
#define MB_BARREL_COLUMNS   (MB_BARREL_SEGMENTS + 1u)
#define MB_BARREL_RINGS     12u
#define MB_BARREL_VERTS     (MB_BARREL_COLUMNS * MB_BARREL_RINGS)
#define MB_BARREL_STRIPS    (MB_BARREL_RINGS - 1u)
#define MB_BARREL_STRIP_LEN (MB_BARREL_COLUMNS * 2u)

#define MB_SRC_VERTS_MAX    MB_BARREL_VERTS
/* Strip lists, source and baked: each strip is its count and its indices. */
#define MB_STRIP_WORDS_MAX  (MB_BARREL_STRIPS * (MB_BARREL_STRIP_LEN + 1u))
/* Baked records: the barrel sends the most. */
#define MB_BAKED_VERTS_MAX  (MB_BARREL_STRIPS * MB_BARREL_STRIP_LEN)

#define MB_TEX_SIDE         64u
#define MB_TEX_CHECK        8u           /* texels a checker square */
#define MB_TEX_BYTES        (MB_TEX_SIDE * MB_TEX_SIDE * 2u)

/* Prop spacing on the grid, and the share of the screen the grid may cover. */
#define MB_GRID_CELL        1.4f
#define MB_GRID_FILL        0.9f

#define MB_OPAQUE_ALPHA     0xff000000u
#define MB_GREY_MIN         0.35f

/* The light the shapes' baked shade follows, towards the light, unit length. */
static const float mb_bake_light[3] = { 0.48f, 0.64f, -0.6f };

/* One prop shape: its source (each vertex once, with its normal) and one baked mesh for each
   material. */
typedef struct mb_shape {
    ksma_mesh_vtx_t src[MB_SRC_VERTS_MAX];
    uint16_t src_strips[MB_STRIP_WORDS_MAX];
    float normal[MB_SRC_VERTS_MAX][4] __attribute__((aligned(8)));
    uint32_t src_count;
    uint32_t src_strip_words;
    uint32_t triangles;
    ksma_mesh_vtx_t baked[MB_MATERIALS][MB_BAKED_VERTS_MAX];
    uint16_t baked_strips[MB_MATERIALS][MB_STRIP_WORDS_MAX];
    ksma_mesh_t mesh[MB_MATERIALS];
} mb_shape_t;

static mb_shape_t mb_shapes[MB_SHAPES];
static pvr_poly_hdr_t mb_hdr[MB_MATERIALS] __attribute__((aligned(32)));
static uint16_t mb_tex_pixels[MB_TEX_BYTES / 2u] __attribute__((aligned(32)));
static pvr_ptr_t mb_tex[MB_MATERIALS];
static ksma_mesh_view_t mb_view;
static shz_mat4x4_t mb_view_m __attribute__((aligned(32)));

/* The two checker colours of each material, RGB565. */
static const uint16_t mb_tex_colours[MB_MATERIALS][2] = {
    { 0xffffu, 0xad55u },
    { 0xfef0u, 0xb4a6u },
};

static inline uint32_t mb_grey_argb(float level) {
    const float clamped = shz_fmaxf(MB_GREY_MIN, shz_fminf(1.0f, level));
    const uint32_t g = (uint32_t)(clamped * 255.0f);

    return MB_OPAQUE_ALPHA | (g << 16) | (g << 8) | g;
}

/* The baked shade of a vertex with unit normal n: a floor plus the fixed light. */
static inline uint32_t mb_shade(const float n[3]) {
    const float d = shz_dot6f(n[0], n[1], n[2],
                              mb_bake_light[0], mb_bake_light[1], mb_bake_light[2]);

    return mb_grey_argb(MB_GREY_MIN + (1.0f - MB_GREY_MIN) * shz_fmaxf(0.0f, d));
}

static inline void mb_vertex_set(mb_shape_t *s, uint32_t i, const float p[3], const float n[3],
                          float u, float v) {
    ksma_mesh_vtx_t *r = &s->src[i];

    r->x = p[0];
    r->y = p[1];
    r->z = p[2];
    r->u = u;
    r->v = v;
    r->argb = mb_shade(n);
    r->cmd = 0u;
    r->spare = 0u;
    s->normal[i][0] = n[0];
    s->normal[i][1] = n[1];
    s->normal[i][2] = n[2];
    s->normal[i][3] = 0.0f;
}

/* The crate's six faces: the normal's axis, then the two axes across the face, in the order
   that makes the face wind counter-clockwise seen from outside (the sign of the normal flips
   with the face, and so does the order). */
static const uint8_t mb_crate_axes[MB_CRATE_FACES][3] = {
    { 0u, 2u, 1u },
    { 0u, 1u, 2u },
    { 1u, 0u, 2u },
    { 1u, 2u, 0u },
    { 2u, 1u, 0u },
    { 2u, 0u, 1u },
};
static const float mb_crate_corner_uv[MB_CRATE_FACE_VERTS][2] = {
    { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f },
};

static inline void mb_crate_build(mb_shape_t *s) {
    uint32_t face;
    uint32_t at = 0u;
    uint32_t words = 0u;

    for (face = 0u; face < MB_CRATE_FACES; face++) {
        const uint8_t *ax = mb_crate_axes[face];
        const float sign = (face & 1u) ? -1.0f : 1.0f;
        uint32_t c;

        s->src_strips[words++] = (uint16_t)MB_CRATE_FACE_VERTS;
        for (c = 0u; c < MB_CRATE_FACE_VERTS; c++) {
            float p[3];
            float n[3] = { 0.0f, 0.0f, 0.0f };
            const float *uv = mb_crate_corner_uv[c];

            p[ax[0]] = sign * MB_CRATE_HALF;
            p[ax[1]] = (2.0f * uv[0] - 1.0f) * MB_CRATE_HALF;
            p[ax[2]] = (2.0f * uv[1] - 1.0f) * MB_CRATE_HALF;
            n[ax[0]] = sign;
            mb_vertex_set(s, at, p, n, uv[0], uv[1]);
            s->src_strips[words++] = (uint16_t)at;
            at++;
        }
    }
    s->src_count = at;
    s->src_strip_words = words;
}

static inline void mb_barrel_build(mb_shape_t *s) {
    const float step = 2.0f * SHZ_F_PI / (float)MB_BARREL_SEGMENTS;
    const float ring_h = MB_BARREL_HEIGHT / (float)(MB_BARREL_RINGS - 1u);
    uint32_t ring;
    uint32_t col;
    uint32_t words = 0u;

    for (ring = 0u; ring < MB_BARREL_RINGS; ring++) {
        for (col = 0u; col < MB_BARREL_COLUMNS; col++) {
            const shz_sincos_t sc = shz_sincosf((float)col * step);
            const float n[3] = { sc.cos, 0.0f, sc.sin };
            const float p[3] = { MB_BARREL_RADIUS * sc.cos,
                                 (float)ring * ring_h - 0.5f * MB_BARREL_HEIGHT,
                                 MB_BARREL_RADIUS * sc.sin };
            const float u = (float)col / (float)MB_BARREL_SEGMENTS;
            const float v = (float)ring / (float)(MB_BARREL_RINGS - 1u);

            mb_vertex_set(s, ring * MB_BARREL_COLUMNS + col, p, n, u, v);
        }
    }
    for (ring = 0u; ring < MB_BARREL_STRIPS; ring++) {
        s->src_strips[words++] = (uint16_t)MB_BARREL_STRIP_LEN;
        for (col = 0u; col < MB_BARREL_COLUMNS; col++) {
            s->src_strips[words++] = (uint16_t)((ring + 1u) * MB_BARREL_COLUMNS + col);
            s->src_strips[words++] = (uint16_t)(ring * MB_BARREL_COLUMNS + col);
        }
    }
    s->src_count = MB_BARREL_VERTS;
    s->src_strip_words = words;
}

/* Triangles one draw of the shape sends: each strip of n vertices gives n - 2. */
static inline uint32_t mb_strip_triangles(const uint16_t *strips, uint32_t words) {
    uint32_t at = 0u;
    uint32_t tris = 0u;

    while (at < words) {
        const uint32_t n = strips[at];

        tris += n - 2u;
        at += n + 1u;
    }
    return tris;
}

/* Bakes the shape once for each material. Returns 0 when a bake refuses. */
static inline int mb_shape_bake(mb_shape_t *s) {
    const ksma_mesh_src_t src = {
        .vtx = s->src,
        .vtx_count = s->src_count,
        .strips = s->src_strips,
        .strips_len = s->src_strip_words,
    };
    uint32_t m;

    s->triangles = mb_strip_triangles(s->src_strips, s->src_strip_words);
    for (m = 0u; m < MB_MATERIALS; m++) {
        if (!ksma_mesh_bake(&s->mesh[m], s->baked[m], MB_BAKED_VERTS_MAX,
                            s->baked_strips[m], MB_STRIP_WORDS_MAX, &src, KSMA_MESH_STRIPS,
                            &mb_hdr[m])) {
            return 0;
        }
    }
    return 1;
}

/* One checker texture into video memory by pvr_txr_load. Returns 0 when there is no room. */
static inline int mb_texture_make(uint32_t m) {
    uint32_t x;
    uint32_t y;

    for (y = 0u; y < MB_TEX_SIDE; y++) {
        for (x = 0u; x < MB_TEX_SIDE; x++) {
            const uint32_t odd = ((x / MB_TEX_CHECK) ^ (y / MB_TEX_CHECK)) & 1u;

            mb_tex_pixels[y * MB_TEX_SIDE + x] = mb_tex_colours[m][odd];
        }
    }
    mb_tex[m] = pvr_mem_malloc(MB_TEX_BYTES);
    if (!mb_tex[m]) {
        return 0;
    }
    pvr_txr_load(mb_tex_pixels, mb_tex[m], MB_TEX_BYTES);
    return 1;
}

static inline void mb_header_make(uint32_t m) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED,
                     MB_TEX_SIDE, MB_TEX_SIDE, mb_tex[m], PVR_FILTER_BILINEAR);
    cxt.gen.culling = MB_CULL_CW ? PVR_CULLING_CW : PVR_CULLING_NONE;
    pvr_poly_compile(&mb_hdr[m], &cxt);
    mb_hdr[m].m0.strip_len = MB_STRIP_LEN_ENUM;
}

/* The projection and view volume every mesh draw uses. The props never scale, so the
   view's scale is 1. */
static inline void mb_view_make(void) {
    const float kx = MB_SCREEN_W * 0.5f * shz_invf(MB_FOCAL);
    const float ky = MB_SCREEN_H * 0.5f * shz_invf(MB_FOCAL);

    mb_view.sx = MB_FOCAL;
    mb_view.sy = MB_FOCAL;
    mb_view.cx = MB_SCREEN_W * 0.5f;
    mb_view.cy = MB_SCREEN_H * 0.5f;
    mb_view.zs = 1.0f;
    mb_view.oargb = 0u;
    mb_view.clip.kx = kx;
    mb_view.clip.ky = ky;
    mb_view.clip.gkx = MB_GUARD * kx;
    mb_view.clip.gky = MB_GUARD * ky;
    mb_view.clip.near_z = MB_NEAR_Z;
    mb_view.clip.far_z = MB_FAR_Z;
    mb_view.scale = 1.0f;
    ksma_mesh_view_set(&mb_view);
    shz_mat4x4_init_identity(&mb_view_m);
    shz_mat4x4_set_translation(&mb_view_m, 0.0f, 0.0f, -MB_CAMERA_Z);
}

/* Textures, headers, both shapes baked, and the view. Load time only. Returns 0 on a
   failure, after printing which. */
static inline int mb_scene_make(const char *prog) {
    uint32_t m;

    for (m = 0u; m < MB_MATERIALS; m++) {
        if (!mb_texture_make(m)) {
            printf("%s: no video memory for texture %lu\n", prog, (unsigned long)m);
            return 0;
        }
        mb_header_make(m);
    }
    mb_crate_build(&mb_shapes[MB_SHAPE_CRATE]);
    mb_barrel_build(&mb_shapes[MB_SHAPE_BARREL]);
    for (m = 0u; m < MB_SHAPES; m++) {
        if (!mb_shape_bake(&mb_shapes[m])) {
            printf("%s: shape %lu did not bake\n", prog, (unsigned long)m);
            return 0;
        }
    }
    mb_view_make();
    return 1;
}

/* Frees the textures. Call before mb_end. */
static inline void mb_scene_free(void) {
    uint32_t m;

    for (m = 0u; m < MB_MATERIALS; m++) {
        if (mb_tex[m]) {
            pvr_mem_free(mb_tex[m]);
            mb_tex[m] = NULL;
        }
    }
}

/* World positions for `count` props, `cols` wide, centred in front of the camera at the depth
   where the whole grid fits on screen. Writes each prop's position as x, y, z. */
static inline void mb_grid_place(float (*pos)[3], uint32_t count, uint32_t cols) {
    const uint32_t rows = (count + cols - 1u) / cols;
    const float half_w = 0.5f * MB_GRID_CELL * (float)cols;
    const float half_h = 0.5f * MB_GRID_CELL * (float)rows;
    const float depth_w = half_w * shz_invf(mb_view.clip.kx * MB_GRID_FILL);
    const float depth_h = half_h * shz_invf(mb_view.clip.ky * MB_GRID_FILL);
    const float depth = shz_fmaxf(depth_w, depth_h);
    uint32_t i;

    for (i = 0u; i < count; i++) {
        const uint32_t c = i % cols;
        const uint32_t r = i / cols;

        pos[i][0] = shz_fmaf((float)c + 0.5f, MB_GRID_CELL, -half_w);
        pos[i][1] = shz_fmaf(-((float)r + 0.5f), MB_GRID_CELL, half_h);
        pos[i][2] = depth + MB_CAMERA_Z;
    }
}

#endif /* MB_SCENE_H */
