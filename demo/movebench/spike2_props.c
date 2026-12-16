/* SH4DER-PVR spike: lit props, the light worked out in C, in a pass, or in the send.
   demo/movebench/spike2_props.c (build: demo/movebench/build.py --spike 2)
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS

   256 open barrels (mb_scene.h) orbit the camera as they do in spike 3. Each frame, each
   barrel gets its world matrix, and its View x World is classified (ksma_mesh_classify).
   The barrels that are wholly in view are lit with two coloured lights and an ambient colour,
   the colour of each vertex worked out from its normal:
     - the key light: the direction the barrels' baked shade follows (mb_bake_light);
     - the fill light: from straight above;
     - the ambient colour.
   Both lights are given in view space and moved into the barrel's own space each frame.

   The rows. Each row's per-barrel work is in its own function, kept out of line, so the
   code of each row sits at its own place in the instruction cache.
     2.0 UNLIT SEND   The floor the lit rows are measured against. Each fast barrel is sent with
                      ksma_mesh_send from its own records: no light, no copy. A clipped barrel
                      is copied (shz_memcpy32) and drawn by ksma_mesh_draw_with, as in the rest.
     2.1 LIGHT PASS   The barrel's records are copied (shz_memcpy32). A separate C pass then
                      lights each copied vertex, and ksma_mesh_send sends the copy.
     2.2 FUSED        One C loop copies each record and lights it, then ksma_mesh_send sends
                      the copy.
     2.3 LIT SEND     ksma_mesh_send_lit2 lights each vertex as it sends. XMTRX holds
                      Screen x View x World for this send, so no copy is made and no C light
                      pass runs. The light moves into the barrel's space by XMTRX: XMTRX is
                      set to View x World, transposed, the two directions transformed, and
                      transposed back.
     2.4 LIT SEND, TRANSPOSE  As 2.3, but the two directions move into the barrel's space with
                      SH4ZAM's shz_mat4x4_transform_vec3_transpose instead of XMTRX. The view
                      has no rotation, so the 3 x 3 part of View x World is the barrel's own
                      world rotation, and the call takes the barrel's world matrix.
     2.5 LIGHT2 IN PLACE  ksma_light2_pass writes the colour of each vertex straight into the
                      shared barrel mesh's own records, as an SH-4 loop. No copy is made. The
                      records are sent as they are. Before each send, the barrel's View x World
                      is loaded again, since the pass uses XMTRX. Because the records are
                      shared, a send of the mesh with another light must wait until this send
                      has gone.
     2.6 LIGHT2 COPY  The barrel's records are copied (shz_memcpy32). ksma_light2_pass then
                      writes the colour of each copied vertex, and ksma_mesh_send sends the
                      copy. This is 2.5 with the copy, so the cost of the copy shows.

   Every row runs twice, in order: pass 1 (rows 2.0 to 2.6), then pass 2 (the same rows again).
   Pass 2 shows whether the numbers hold on a second run. Its rows and screenshots are marked
   "pass 2".

   The copy rows (2.1, 2.2, 2.6) and the lit rows (2.3, 2.4, 2.5) share the same header rule: a
   barrel's header is sent only when the material changes. A barrel that is cut by the view's
   edges (KSMA_MESH_CLIPPED) takes the C copy path in every row except 2.5, since
   ksma_mesh_send_lit2 does not clip; in 2.5 it is lit in place and drawn by mb_draw_mesh.
   A culled barrel is counted and not sent.

   Each row prints its result line through dcload (mb_harness.h), and the light check: the
   object-space key light summed over the barrels sent in the last frame, and how many barrels
   that was. The screenshots of the rows are written by sh4der_netshot after each row. Their
   pictures agree to a few ulps; the lit send's screen maths is not bit for bit the same as
   ksma_mesh_send's.

   Ending: as every moving-object bench: a row stops early after MB_ROW_MAX_MS, and the bench
   stops when the PVR does not take a frame in time (mb_harness.h). Then the PVR is shut down,
   the results pages (mb_results.h) stay up for a while or until A + B + X + Y + Start, and main
   returns to dcload-ip. */

#define PROG             "movebench s2"
#define PG_PREFIX        PROG   /* the results pages' lines through dcload */

#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_mesh.h>
#include <ksma_mesh_lit2.h>
#include <ksma_light2_pass.h>

#include "mb_harness.h"
#include "mb_scene.h"
#include "mb_draw.h"
/* The bar page holds seven rows at a step of 16 pixels (its default step is 18). */
#define MB_BAR_STEP      16
#include "mb_results.h"

#define SHOT_PREFIX      MB_SHOT_DIR "s2-"

#define PROPS            256u
#define PROP_SET_NAME    "256 barrels"
#define SH4_CYCLES_PER_US 200          /* the SH-4 clock: 200 MHz, so 200 cycles a microsecond */
#define ORBIT_PER_FRAME  0.004f         /* radians */
#define SPIN_PER_FRAME   0.03f          /* radians */
#define DIST_MIN         4.0f
#define DIST_MAX         40.0f
#define HEIGHT_SHARE     0.5f           /* of the view's half height at the prop's distance */
#define RANDOM_SEED      0x2545f491u
#define RANDOM_MUL       1664525u
#define RANDOM_ADD       1013904223u
#define RANDOM_UNIT      (1.0f / 16777216.0f)
#define TITLE_HOLD_MS    1500u
#define CHECK_SCALE      1000.0f        /* the light check is printed in thousandths */
#define SHOT_NAME_LEN    24u            /* "row2-5-p2" and its end, with room to spare */
#define NORMAL_FLOATS    4u             /* nx, ny, nz, 0 for each record */
#define PASSES           2u             /* each row runs this many times, in order */
#define SET_NAME_PASS1   "p1"           /* the results page column is 11 characters wide */
#define SET_NAME_PASS2   "p2"
#define NOINLINE         __attribute__((noinline))

enum {
    ROW_UNLIT,
    ROW_PASS,
    ROW_FUSED,
    ROW_LIT,
    ROW_LIT_T,
    ROW_LIGHT2,
    ROW_LIGHT2_COPY,
    ROWS
};

static const char *const row_names[ROWS] = {
    "2.0 UNLIT SEND",
    "2.1 LIGHT PASS",
    "2.2 FUSED",
    "2.3 LIT SEND",
    "2.4 LIT SEND, TRANSPOSE",
    "2.5 LIGHT2 IN PLACE",
    "2.6 LIGHT2 COPY",
};

/* The rows' names on the results pages. */
static const char *const row_short[ROWS] = {
    "2.0 unlit",
    "2.1 pass",
    "2.2 fused",
    "2.3 lit send",
    "2.4 lit tr",
    "2.5 in place",
    "2.6 copy",
};

static const char *const row_whats[ROWS] = {
    "Plain ksma_mesh_send: no light, no copy.",
    "Copy, then a light pass, then the send.",
    "Copy and light in one loop, then the send.",
    "Light in ksma_mesh_send_lit2, XMTRX transpose.",
    "As 2.3, the light by SH4ZAM's transpose.",
    "Light2 in the shared records, then send.",
    "Copy, then ksma_light2_pass, then the send.",
};

/* The name of each pass, on the row lines and the results pages. */
static const char *const set_names[PASSES] = {
    SET_NAME_PASS1,
    SET_NAME_PASS2,
};

/* The lights, in view space. The key light is the direction the barrels' baked shade uses. */
static const float fill_dir[3] = { 0.0f, 1.0f, 0.0f };
static const float amb_colour[3] = { 0.12f, 0.12f, 0.14f };
static const float key_colour[3] = { 0.75f, 0.70f, 0.60f };
static const float fill_colour[3] = { 0.10f, 0.16f, 0.26f };

/* Where each prop orbits: its starting angle round the camera, its distance and height. */
typedef struct orbit {
    float angle;
    float dist;
    float height;
    float spin;
} orbit_t;

static orbit_t orbits[PROPS];
static float pos[PROPS][3];
static float spin_now[PROPS];
static uint16_t draw_order[PROPS];
static shz_mat4x4_t world[PROPS] __attribute__((aligned(32)));
static shz_mat4x4_t screen_m __attribute__((aligned(32)));
static shz_mat4x4_t screen_view __attribute__((aligned(32)));
static shz_vec3_t key_view;
static shz_vec3_t fill_view;
static uint32_t random_state;

/* The normals of the barrel's records, in record order (the strip order the send uses). */
static float rec_normal[MB_BAKED_VERTS_MAX][NORMAL_FLOATS] __attribute__((aligned(8)));
/* The copy of a barrel's records, lit, for the copy rows and for a clipped barrel. */
static ksma_mesh_vtx_t scratch_vtx[MB_BAKED_VERTS_MAX] __attribute__((aligned(32)));
/* The light of the barrel being drawn: rebuilt for each barrel. */
static ksma_mesh_light2_t prop_light __attribute__((aligned(8)));

/* The light check: the key light's object-space sum over the barrels sent in a frame. */
static float check_sum;
static uint32_t check_n;
static float last_sum;
static uint32_t last_n;
/* Vertices sent over a row's measured frames: the last frame's count, summed each frame. */
static uint64_t verts_row;
/* Barrels drawn by the C copy path in the frame being drawn, and in the last frame. */
static uint32_t clipped_n;
static uint32_t last_clipped;

/* One result for each row of each pass: results[pass * ROWS + row]. */
static mb_result_t results[PASSES * ROWS];
/* Time spent in prop_light_make in the frame being drawn, and over a row's measured frames. */
static uint64_t light_frame_ns;
static uint64_t light_row_ns;

static uint32_t material_of(uint32_t prop) {
    return prop & 1u;
}

/* A float in [0, 1). Load time only. */
static float random_unit(void) {
    random_state = random_state * RANDOM_MUL + RANDOM_ADD;
    return (float)(random_state >> 8) * RANDOM_UNIT;
}

/* Each prop's orbit, and the draw order by material. Load time only. */
static void props_place(void) {
    const float span = HEIGHT_SHARE * mb_view.clip.ky;
    uint32_t m;
    uint32_t i;
    uint32_t at = 0u;

    random_state = RANDOM_SEED;
    for (i = 0u; i < PROPS; i++) {
        orbit_t *o = &orbits[i];

        o->angle = shz_fmaf(2.0f, random_unit(), -1.0f) * SHZ_F_PI;
        o->dist = shz_fmaf(DIST_MAX - DIST_MIN, random_unit(), DIST_MIN);
        o->height = shz_fmaf(2.0f, random_unit(), -1.0f) * (span * o->dist);
        o->spin = 2.0f * SHZ_F_PI * random_unit();
    }
    for (m = 0u; m < MB_MATERIALS; m++) {
        for (i = 0u; i < PROPS; i++) {
            if (material_of(i) == m) {
                draw_order[at++] = (uint16_t)i;
            }
        }
    }
}

/* Every prop's place and spin for frame f: on its circle round the camera. */
static void props_move(uint32_t f) {
    const float orbit = (float)f * ORBIT_PER_FRAME;
    const float spin = (float)f * SPIN_PER_FRAME;
    uint32_t i;

    for (i = 0u; i < PROPS; i++) {
        const orbit_t *o = &orbits[i];
        const shz_sincos_t sc = shz_sincosf(o->angle + orbit);

        pos[i][0] = o->dist * sc.sin;
        pos[i][1] = o->height;
        pos[i][2] = shz_fmaf(o->dist, sc.cos, MB_CAMERA_Z);
        spin_now[i] = o->spin + spin;
    }
}

/* A prop's world matrix, and XMTRX set to View x World for it. */
static void prop_view_world(uint32_t i) {
    shz_mat4x4_init_rotation_y(&world[i], spin_now[i]);
    shz_mat4x4_set_translation(&world[i], pos[i][0], pos[i][1], pos[i][2]);
    shz_xmtrx_load_apply_4x4(&mb_view_m, &world[i]);
}

/* XMTRX set to Screen x View x World for prop i, for ksma_mesh_send_lit2. */
static void prop_screen_view_world(uint32_t i) {
    shz_xmtrx_load_apply_4x4(&screen_view, &world[i]);
}

/* The two lights' directions in the prop's own space, from XMTRX holding View x World. The
   transpose of the 3 x 3 part turns a view-space direction into the prop's space. XMTRX is
   back on View x World when this returns. */
static void light_dirs_by_xmtrx(shz_vec3_t *d0, shz_vec3_t *d1) {
    shz_xmtrx_transpose();
    *d0 = shz_xmtrx_transform_vec3(key_view);
    *d1 = shz_xmtrx_transform_vec3(fill_view);
    shz_xmtrx_transpose();
}

/* The lights' directions in the prop's space by SH4ZAM's transpose of the world matrix. The
   view has no rotation, so the 3 x 3 part of View x World is the world's own. */
static void light_dirs_by_transpose(uint32_t i, shz_vec3_t *d0, shz_vec3_t *d1) {
    *d0 = shz_mat4x4_transform_vec3_transpose(&world[i], key_view);
    *d1 = shz_mat4x4_transform_vec3_transpose(&world[i], fill_view);
}

/* Makes prop_light for prop i, with the directions found by the row's method. */
static void prop_light_make(uint32_t i, int by_transpose) {
    shz_vec3_t d0 = shz_vec3_init(0.0f, 0.0f, 0.0f);
    shz_vec3_t d1 = shz_vec3_init(0.0f, 0.0f, 0.0f);

    if (by_transpose) {
        light_dirs_by_transpose(i, &d0, &d1);
    } else {
        light_dirs_by_xmtrx(&d0, &d1);
    }
    ksma_mesh_light2_make(&prop_light, d0, d1, 1.0f, amb_colour, key_colour, fill_colour,
                          MB_OPAQUE_ALPHA);
}

/* One prop's light goes into the light check. */
static void light_check_note(void) {
    check_sum += prop_light.l0.x + prop_light.l0.y;
    check_n++;
}

/* Makes prop i's light and adds its time to the frame's light setup bucket. */
static void light_make_timed(uint32_t i, int by_transpose) {
    const uint64_t start = mb_now_ns();

    prop_light_make(i, by_transpose);
    light_frame_ns += mb_now_ns() - start;
    light_check_note();
}

/* Copies the barrel's records as they are, for the unlit row. */
static void records_copy_plain(const ksma_mesh_t *src) {
    shz_memcpy32(scratch_vtx, src->vtx, src->vtx_count * sizeof(ksma_mesh_vtx_t));
}

/* Makes the copy of the barrel's records in scratch_vtx, unlit, with the light pass after it
   (row 2.1). */
static void records_copy_then_light(const ksma_mesh_t *src) {
    uint32_t k;

    shz_memcpy32(scratch_vtx, src->vtx, src->vtx_count * sizeof(ksma_mesh_vtx_t));
    for (k = 0u; k < src->vtx_count; k++) {
        scratch_vtx[k].argb = ksma_mesh_lit2_argb_c(rec_normal[k], &prop_light);
    }
}

/* Copies one record and lights it, in the one loop (rows 2.2 and the clipped barrels). */
static void record_copy_lit(const ksma_mesh_vtx_t *s, ksma_mesh_vtx_t *d, uint32_t k) {
    d->x = s->x;
    d->y = s->y;
    d->z = s->z;
    d->u = s->u;
    d->v = s->v;
    d->cmd = s->cmd;
    d->spare = s->spare;
    d->argb = ksma_mesh_lit2_argb_c(rec_normal[k], &prop_light);
}

static void records_copy_fused(const ksma_mesh_t *src) {
    uint32_t k;

    for (k = 0u; k < src->vtx_count; k++) {
        record_copy_lit(&src->vtx[k], &scratch_vtx[k], k);
    }
}

/* Copies the barrel's records, then lights the copy in one SH-4 pass (row 2.6). The pass uses
   XMTRX for the lights, so View x World for prop i is loaded again for the send. */
static void records_copy_light2(const ksma_mesh_t *src, uint32_t i) {
    shz_memcpy32(scratch_vtx, src->vtx, src->vtx_count * sizeof(ksma_mesh_vtx_t));
    ksma_light2_pass(&scratch_vtx[0].argb, sizeof(ksma_mesh_vtx_t), rec_normal, &prop_light,
                     src->vtx_count);
    shz_xmtrx_load_apply_4x4(&mb_view_m, &world[i]);
}

/* Lights the barrel's own records in place (row 2.5). The mesh holds its records as const, but
   this bench owns the barrel mesh's records and rewrites only their colour words (word 5) before
   each send. The pass uses XMTRX, so View x World for prop i is loaded again for the send. */
static void records_light2_in_place(const ksma_mesh_t *mesh, uint32_t i) {
    /* Cast away const: the bench owns these records. */
    ksma_mesh_vtx_t *mesh_vtx = (ksma_mesh_vtx_t *)mesh->vtx;

    ksma_light2_pass(&mesh_vtx[0].argb, sizeof(ksma_mesh_vtx_t), rec_normal, &prop_light,
                     mesh->vtx_count);
    shz_xmtrx_load_apply_4x4(&mb_view_m, &world[i]);
}

/* The scratch copy as a mesh: the source's header, strips and sphere, with the lit records. */
static void mesh_on_scratch(ksma_mesh_t *copy, const ksma_mesh_t *src) {
    copy->hdr = src->hdr;
    copy->hdr_clip = src->hdr_clip;
    copy->flags = src->flags;
    copy->vtx = scratch_vtx;
    copy->strips = src->strips;
    copy->vtx_count = src->vtx_count;
    copy->strips_len = src->strips_len;
    copy->send_count = src->send_count;
    copy->strip_count = src->strip_count;
    copy->form = src->form;
    copy->centre[0] = src->centre[0];
    copy->centre[1] = src->centre[1];
    copy->centre[2] = src->centre[2];
    copy->radius = src->radius;
}

/* 1 when the header and the barrel's vertices fit in the frame's budget. */
static int room_for(const mb_draw_t *d, const ksma_mesh_t *mesh) {
    const uint32_t hdr = mesh->hdr != d->current_hdr ? 1u : 0u;

    return d->budget >= mesh->send_count + hdr;
}

/* The fast send of a lit barrel: the header when it changes, then ksma_mesh_send_lit2 into the
   store queues. Returns KSMA_MESH_FAST, or KSMA_MESH_NO_ROOM when the budget is short. */
static int lit_send(mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles) {
    const int new_hdr = mesh->hdr != d->current_hdr;
    const uint32_t need = mesh->send_count + (new_hdr ? 1u : 0u);
    uintptr_t addr;

    if (d->budget < need) {
        d->r->no_room++;
        return KSMA_MESH_NO_ROOM;
    }
    if (new_hdr) {
        d->sq = sh4der_sqsend_hdr32(d->sq, mesh->hdr);
        d->current_hdr = mesh->hdr;
        d->r->headers++;
    }
    addr = d->sq;
    ksma_mesh_send_lit2(mesh, &mb_view, rec_normal, &prop_light, &addr, 1);
    d->sq = (uint32_t)addr;
    d->budget -= need;
    d->r->triangles += triangles;
    d->r->fast++;
    return KSMA_MESH_FAST;
}

/* Row 2.0: the barrel's own records, sent as they are. */
static NOINLINE void row_unlit_send(mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles) {
    (void)mb_draw_send_fast(d, mesh, triangles);
}

/* Row 2.1: copy, then the light pass in C, then the send. */
static NOINLINE void row_pass_send(mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles) {
    ksma_mesh_t copy;

    records_copy_then_light(mesh);
    mesh_on_scratch(&copy, mesh);
    (void)mb_draw_send_fast(d, &copy, triangles);
}

/* Row 2.2: copy and light in one C loop, then the send. */
static NOINLINE void row_fused_send(mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles) {
    ksma_mesh_t copy;

    records_copy_fused(mesh);
    mesh_on_scratch(&copy, mesh);
    (void)mb_draw_send_fast(d, &copy, triangles);
}

/* Rows 2.3 and 2.4: the light is already in prop_light. XMTRX takes Screen x View x World,
   and the lit send does the rest. */
static NOINLINE void row_lit_send(mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles,
                                  uint32_t i) {
    prop_screen_view_world(i);
    (void)lit_send(d, mesh, triangles);
}

/* Row 2.5: ksma_light2_pass writes the colours into the mesh's records, then the send. */
static NOINLINE void row_light2_send(mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles,
                                     uint32_t i) {
    records_light2_in_place(mesh, i);
    (void)mb_draw_send_fast(d, mesh, triangles);
}

/* Row 2.6: copy, then ksma_light2_pass in an SH-4 loop, then the send. */
static NOINLINE void row_light2_copy_send(mb_draw_t *d, const ksma_mesh_t *mesh,
                                          uint32_t triangles, uint32_t i) {
    ksma_mesh_t copy;

    records_copy_light2(mesh, i);
    mesh_on_scratch(&copy, mesh);
    (void)mb_draw_send_fast(d, &copy, triangles);
}

/* A barrel wholly in view: lit by the row's method and sent. */
static void prop_fast(unsigned row, mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles,
                      uint32_t i) {
    const int by_transpose = row == ROW_LIT_T;

    d->r->objects++;
    if (!room_for(d, mesh)) {
        d->r->no_room++;
        return;
    }
    if (row == ROW_UNLIT) {
        row_unlit_send(d, mesh, triangles);
        return;
    }
    light_make_timed(i, by_transpose);
    if (row == ROW_LIT || row == ROW_LIT_T) {
        row_lit_send(d, mesh, triangles, i);
    } else if (row == ROW_PASS) {
        row_pass_send(d, mesh, triangles);
    } else if (row == ROW_FUSED) {
        row_fused_send(d, mesh, triangles);
    } else if (row == ROW_LIGHT2) {
        row_light2_send(d, mesh, triangles, i);
    } else {
        row_light2_copy_send(d, mesh, triangles, i);
    }
}

/* A barrel that the view's edges cut: lit in C on the copy and drawn by ksma_mesh_draw_with,
   which clips it. Every row does this. */
static void prop_clipped(unsigned row, mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles,
                         uint32_t i) {
    ksma_mesh_t copy;

    clipped_n++;
    if (row == ROW_LIGHT2) {
        light_make_timed(i, 0);
        records_light2_in_place(mesh, i);
        (void)mb_draw_mesh(d, mesh, triangles, KSMA_MESH_DRAW_AUTO);
        return;
    }
    if (row == ROW_UNLIT) {
        records_copy_plain(mesh);
    } else {
        light_make_timed(i, row == ROW_LIT_T);
        if (row == ROW_LIGHT2_COPY) {
            records_copy_light2(mesh, i);
        } else {
            records_copy_fused(mesh);
        }
    }
    mesh_on_scratch(&copy, mesh);
    (void)mb_draw_mesh(d, &copy, triangles, KSMA_MESH_DRAW_AUTO);
}

static void prop_draw(unsigned row, mb_draw_t *d, const mb_shape_t *shape, uint32_t i) {
    const ksma_mesh_t *mesh = &shape->mesh[material_of(i)];
    int path;

    prop_view_world(i);
    path = ksma_mesh_classify(mesh, &mb_view, mb_view.scale);
    if (path == KSMA_MESH_FAST) {
        prop_fast(row, d, mesh, shape->triangles, i);
    } else if (path == KSMA_MESH_CLIPPED) {
        prop_clipped(row, d, mesh, shape->triangles, i);
    } else {
        d->r->objects++;
        d->r->culled++;
    }
}

static void props_draw(unsigned row, mb_result_t *r) {
    const mb_shape_t *shape = &mb_shapes[MB_SHAPE_BARREL];
    mb_draw_t d;
    uint32_t k;

    check_sum = 0.0f;
    check_n = 0u;
    clipped_n = 0u;
    light_frame_ns = 0u;
    mb_draw_begin(&d, r);
    for (k = 0u; k < PROPS; k++) {
        prop_draw(row, &d, shape, draw_order[k]);
    }
    mb_draw_end(&d);
    last_sum = check_sum;
    last_n = check_n;
    last_clipped = clipped_n;
}

static void frame(unsigned row, mb_result_t *r, uint32_t f) {
    mb_frame_t clock;

    if (!mb_frame_open(&clock)) {
        r->stalled = 1u;
        return;
    }
    props_move(f);
    mb_frame_setup_done(&clock);
    props_draw(row, r);
    if (f >= MB_WARM_FRAMES) {
        light_row_ns += light_frame_ns;
        verts_row += r->vertices;
    }
    mb_frame_close(&clock, r, f >= MB_WARM_FRAMES);
}

/* How many barrels the last frame drew, how many were refused for lack of room, and how many
   took the C copy path because the view cut them. The cap is the frame's vertex budget (d->budget
   in mb_draw.h): each barrel takes its send count plus a header when the material changes. */
static void barrels_print(const mb_result_t *r) {
    printf("  barrels drawn %lu of %u (no room %lu, culled %lu), clipped %lu\n",
           (unsigned long)r->drawn, (unsigned)PROPS, (unsigned long)r->no_room,
           (unsigned long)r->culled, (unsigned long)last_clipped);
}

/* The key light's object-space sum over the barrels sent in the last frame, in thousandths.
   It shows the light was worked out for the barrels drawn. */
static void light_check_print(void) {
    printf("  light check: %ld over %lu props drawn in the last frame\n",
           (long)(last_sum * CHECK_SCALE), (unsigned long)last_n);
}

/* The light setup's time per frame over the row's measured frames, on the row's line. */
static void light_setup_print(const mb_result_t *r) {
    printf("  light setup us %lu per frame\n", mb_us(r, light_row_ns));
}

/* Cycles a vertex for the row: its SH-4 time per frame times the clock, over the vertices sent
   per frame. The second figure takes the row 2.0 of the same pass off first, so it is the cost
   the light adds over the unlit floor. Whole cycles, integer maths, once at the row's end. */
static void cycles_print(const mb_result_t *r, const mb_result_t *floor) {
    const int64_t cpu = (int64_t)mb_us(r, r->cpu_ns);
    const int64_t floor_cpu = (int64_t)mb_us(floor, floor->cpu_ns);
    const int64_t frames = (int64_t)r->frames;
    int64_t total;
    int64_t over;

    if (verts_row == 0u || frames == 0) {
        printf("  cycles a vertex: -- (no vertices sent)\n");
        return;
    }
    total = cpu * SH4_CYCLES_PER_US * frames / (int64_t)verts_row;
    over = (cpu - floor_cpu) * SH4_CYCLES_PER_US * frames / (int64_t)verts_row;
    printf("  cycles a vertex: %ld total, %ld over the unlit floor\n", (long)total, (long)over);
}

/* The screenshot of one row of one pass, taken with the PVR idle. The row and the pass name
   the file: pass 1 is row2-<row>, pass 2 is row2-<row>-p2. */
static void row_shot(unsigned pass, unsigned row) {
    char name[SHOT_NAME_LEN];

    if (sh4der_pvrx_wait_idle() < 0) {
        mb_stalled = 1u;
        return;
    }
    if (pass == 0u) {
        snprintf(name, sizeof name, "row2-%u", row);
    } else {
        snprintf(name, sizeof name, "row2-%u-p%u", row, pass + 1u);
    }
    if (sh4der_netshot(name) != 0) {
        printf("%s: screenshot %s failed\n", PROG, name);
    }
}

static void row_run(unsigned pass, unsigned row) {
    mb_result_t *r = &results[pass * ROWS + row];
    mb_row_clock_t clock;
    uint32_t f;

    light_row_ns = 0u;
    verts_row = 0u;
    mb_row_begin(&clock, r);
    for (f = 0u; !mb_row_done(&clock, r, f); f++) {
        if (f == MB_WARM_FRAMES) {
            mb_measure_begin(&clock);
        }
        frame(row, r, f);
    }
    mb_row_end(r);
    if (!mb_quit) {
        mb_result_print(PROG, row_names[row], set_names[pass], r);
        barrels_print(r);
        light_check_print();
        light_setup_print(r);
        cycles_print(r, &results[pass * ROWS + ROW_UNLIT]);
    }
    if (!mb_stop()) {
        row_shot(pass, row);
    }
}

/* The card before the rows: each row's name and what it does. */
/* The card holds MB_CARD_LINES (18) lines: the title, two lines for each row, and three more. */
static void title_card(void) {
    unsigned row;

    mb_card_line("Light the barrels: %s", PROP_SET_NAME);
    for (row = 0u; row < ROWS; row++) {
        mb_card_line("%s", row_names[row]);
        mb_card_line("  %s", row_whats[row]);
    }
    mb_card_line("Frames: %s with the PVR, strip length %d", mb_mode_name(), MB_STRIP_LEN);
    mb_card_line("%u frames to settle, %u timed, %u s a row max.",
                 (unsigned)MB_WARM_FRAMES, (unsigned)MB_MEAS_FRAMES,
                 (unsigned)(MB_ROW_MAX_MS / MB_MS_PER_S));
    mb_card_line("A+B+X+Y+Start ends the bench.");
    mb_card_show(TITLE_HOLD_MS);
}

/* The results pages' table: every row on the one scene, once per pass. */
static const mb_table_t table = {
    .title = "LIT PROPS",
    .row_names = row_short,
    .rows = ROWS,
    .set_names = set_names,
    .sets = PASSES,
    .results = &results[0],
};

/* The SH-4's draw time per frame for each row of each pass, for the results pages. */
static void draw_time_lines(void) {
    unsigned pass;
    unsigned row;

    pg_say("");
    pg_say("SH-4 draw time per frame, us. The lit rows' time includes the light.");
    for (pass = 0u; pass < PASSES; pass++) {
        for (row = 0u; row < ROWS; row++) {
            const mb_result_t *r = &results[pass * ROWS + row];

            if (r->frames == 0u) {
                pg_say("%-14s %-22s %8s", row_short[row], set_names[pass], "--");
                continue;
            }
            pg_say("%-14s %-22s %8lu", row_short[row], set_names[pass],
                   mb_us(r, r->draw_ns));
        }
    }
}

/* Each pass runs every row in order. The scene is the same on each pass. */
/* The barrel's baked colour words, kept so row 2.0 can start from them again after row 2.5
   has lit the shared records in place. */
static uint32_t baked_argb[MB_MATERIALS][MB_BAKED_VERTS_MAX];

static void baked_colours_save(void) {
    const mb_shape_t *shape = &mb_shapes[MB_SHAPE_BARREL];
    unsigned mat;
    uint32_t k;

    for (mat = 0u; mat < MB_MATERIALS; mat++) {
        for (k = 0u; k < shape->mesh[mat].vtx_count; k++) {
            baked_argb[mat][k] = shape->mesh[mat].vtx[k].argb;
        }
    }
}

/* Puts the baked colours back into the shared records, outside the timed frames. */
static void baked_colours_restore(void) {
    const mb_shape_t *shape = &mb_shapes[MB_SHAPE_BARREL];
    unsigned mat;
    uint32_t k;

    for (mat = 0u; mat < MB_MATERIALS; mat++) {
        /* The bench owns these records; ksma_mesh_t holds them as const. */
        ksma_mesh_vtx_t *vtx = (ksma_mesh_vtx_t *)shape->mesh[mat].vtx;

        for (k = 0u; k < shape->mesh[mat].vtx_count; k++) {
            vtx[k].argb = baked_argb[mat][k];
        }
    }
}

static void rows_run(void) {
    unsigned pass;
    unsigned row;

    title_card();
    props_place();
    baked_colours_save();
    for (pass = 0u; pass < PASSES && !mb_stop(); pass++) {
        for (row = 0u; row < ROWS && !mb_stop(); row++) {
            if (row == ROW_UNLIT) {
                baked_colours_restore();
            }
            row_run(pass, row);
        }
    }
}

/* The barrel records' normals, in record order: the strip walk of the source, as the bake
   wrote the records. Load time only. */
static void record_normals_make(const mb_shape_t *s) {
    uint32_t at = 0u;
    uint32_t k = 0u;

    while (at < s->src_strip_words) {
        const uint32_t n = s->src_strips[at];
        uint32_t j;

        for (j = 1u; j <= n; j++) {
            const uint32_t src = s->src_strips[at + j];

            rec_normal[k][0] = s->normal[src][0];
            rec_normal[k][1] = s->normal[src][1];
            rec_normal[k][2] = s->normal[src][2];
            rec_normal[k][3] = 0.0f;
            k++;
        }
        at += n + 1u;
    }
}

/* The lights in view space, and Screen x View for the lit send. Load time only. */
static void lights_make(void) {
    key_view = shz_vec3_init(mb_bake_light[0], mb_bake_light[1], mb_bake_light[2]);
    fill_view = shz_vec3_init(fill_dir[0], fill_dir[1], fill_dir[2]);
    ksma_screen_matrix(&screen_m, &mb_view);
    shz_mat4x4_mult(&screen_view, &screen_m, &mb_view_m);
}

int main(int argc, char **argv) {
    uint32_t quit_in_rows;

    (void)argc;
    (void)argv;
    printf("%s: started, frames %s, strip length %d, vertex buffer %d KiB\n", PROG,
           mb_mode_name(), MB_STRIP_LEN, MB_VERTEX_BUF_KB);
    mb_start(SHOT_PREFIX);
    if (!mb_scene_make(PROG)) {
        mb_scene_free();
        mb_end();
        mb_buttons_off();
        return 1;
    }
    record_normals_make(&mb_shapes[MB_SHAPE_BARREL]);
    lights_make();
    printf("%s: barrels that fit a frame: %lu of %u (budget %lu vertices, %lu sent per barrel "
           "plus its header)\n", PROG,
           (unsigned long)(MB_VERTEX_BUDGET / (mb_shapes[MB_SHAPE_BARREL].mesh[0].send_count + 1u)),
           (unsigned)PROPS, (unsigned long)MB_VERTEX_BUDGET,
           (unsigned long)mb_shapes[MB_SHAPE_BARREL].mesh[0].send_count);
    rows_run();
    (void)sh4der_pvrx_wait_idle();   /* the PVR no longer reads the textures */
    mb_scene_free();
    mb_end();
    quit_in_rows = mb_quit;
    mb_results_text(&table);
    draw_time_lines();
    mb_results_show(&table);
    mb_buttons_off();
    printf("%s: done%s%s\n", PROG, quit_in_rows ? " (stopped by the buttons)" : "",
           mb_stalled ? " (stopped: the PVR did not take a frame)" : "");
    return 0;
}
