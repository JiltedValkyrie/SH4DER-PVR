/* SH4DER-PVR spike: cull each prop by its bounding sphere before any of its setup.
   demo/movebench/spike3_cull.c (build: demo/movebench/build.py --spike 3)
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS

   Props (mb_scene.h) are scattered all round the camera, on circles 4 to 40 units away, and
   orbit it slowly while they spin, so about a fifth of them are in view at any time and the
   set in view keeps changing. Every frame, in every row, each prop's position and bounding
   sphere are worked out first (props_move: the part timed as setup on the result line).

   A prop that is drawn needs this work first, which the rows call its setup:
     - its world matrix (a turn about y and its place);
     - View x World in XMTRX (shz_xmtrx_load_apply_4x4);
     - the light's direction and half vector moved into the prop's own space: XMTRX
       transposed, the two directions transformed, XMTRX transposed back (what the lighting
       spike needs per prop).

   The rows:
     3.1 LATE CULL    Every prop gets its setup; ksma_mesh_draw's sphere test then culls the
                      ones out of view.
     3.2 EARLY CULL   All the spheres are tested against the six planes of the view first
                      (ksma_planes6_cull_batch: one FTRV and two FIPRs a sphere). Only the props
                      that pass get their setup and ksma_mesh_draw.
     3.3 EARLY, HEADER ONCE  As 3.2, and the polygon header is sent only when the material
                      changes (ksma_mesh_classify, then ksma_mesh_send).
   The bench runs scene by scene: all three rows on one scene, then the next, the largest
   last, so a scene the PVR cannot take costs only its own rows. The scenes: 256 crates, 1,024
   crates and 256 barrels. A frame that would send more than MB_VERTEX_BUDGET counts the props
   left over as "no room" instead of filling the vertex buffer.

   Each row prints its line through dcload (mb_harness.h). The objects counted are every prop;
   culled counts both the early test's and the mesh draw's. The early rows' draw time holds
   the batch sphere test as well. On the barrel scene each row also writes a screenshot to the
   PC: the three pictures must match.

   Each row also prints a light check: the object-space light summed over the props drawn in
   its last frame, and how many props that was. The rows should draw the same props; a prop at
   the edge of the view can pass one sphere test and fail the other, so a small difference
   between the early rows and the late row is possible.

   Ending: as every moving-object bench: a row stops early after MB_ROW_MAX_MS, and the bench
   stops when the PVR does not take a frame in time (mb_harness.h). Then the PVR is shut down,
   the results pages (mb_results.h) stay up for at most MB_RESULTS_HOLD_MS or until A + B + X +
   Y + Start, and main returns to dcload-ip. */

#define PROG             "movebench s3"
#define PG_PREFIX        PROG   /* the results pages' lines through dcload */

#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_mesh.h>
#include <ksma_planes.h>

#include "mb_harness.h"
#include "mb_scene.h"
#include "mb_draw.h"
#include "mb_results.h"

#define SHOT_PREFIX      MB_SHOT_DIR "movebench-s3-" MB_STRING(MB_TAG) "-"

#define MB_AXES_IN_PLANE 2.0f           /* |x| + |z| of an orbit point is at most 2 x its radius */
#define PROPS_MAX        1024u
#define SPHERE_FLOATS    4u             /* x, y, z, radius */
#define SPHERE_STRIDE    (SPHERE_FLOATS * 4u)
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
#define SHOT_SET         2u             /* the barrel scene */
#define SHOT_NAME_LEN    16u

enum {
    ROW_LATE,
    ROW_EARLY,
    ROW_EARLY_HEADER_ONCE,
    ROWS
};

static const char *const row_names[ROWS] = {
    "3.1 LATE CULL",
    "3.2 EARLY CULL",
    "3.3 EARLY, HEADER ONCE",
};

/* The rows' names on the results pages. */
static const char *const row_short[ROWS] = {
    "3.1 late",
    "3.2 early",
    "3.3 early hdr1",
};

static const char *const row_whats[ROWS] = {
    "Setup for every prop; the draw culls.",
    "Spheres culled first; setup if seen.",
    "As 3.2, header only on a new material.",
};

typedef struct prop_set {
    uint32_t shape;
    uint32_t count;
    const char *name;
} prop_set_t;

#define SETS 3u

static const prop_set_t sets[SETS] = {
    { MB_SHAPE_CRATE, 256u, "256 crates" },
    { MB_SHAPE_CRATE, 1024u, "1024 crates" },
    { MB_SHAPE_BARREL, 256u, "256 barrels" },
};

static const char *const set_names[SETS] = {
    "256 crates",
    "1024 crates",
    "256 barrels",
};

/* Where each prop orbits: its starting angle round the camera, its distance and height. */
typedef struct orbit {
    float angle;
    float dist;
    float height;
    float spin;
} orbit_t;

static orbit_t orbits[PROPS_MAX];
static float spheres[PROPS_MAX][SPHERE_FLOATS] __attribute__((aligned(8)));
static float spin_now[PROPS_MAX];
static uint8_t cull_codes[PROPS_MAX];
static shz_mat4x4_t world[PROPS_MAX] __attribute__((aligned(32)));
/* The light's direction and half vector in each prop's own space, as the setup leaves them. */
static shz_vec3_t light_obj[PROPS_MAX][2];
/* The frame, counted from 1, in which each prop was last drawn (sent fast or clipped). */
static uint32_t drawn_frame[PROPS_MAX];
static uint32_t frame_count;
static uint16_t draw_order[PROPS_MAX];
static ksma_planes6_t view_planes __attribute__((aligned(8)));
static shz_vec3_t light_view;
static shz_vec3_t half_view;
static uint32_t random_state;

static mb_result_t results[SETS][ROWS];

static uint32_t material_of(uint32_t prop) {
    return prop & 1u;
}

/* A float in [0, 1). Load time only. */
static float random_unit(void) {
    random_state = random_state * RANDOM_MUL + RANDOM_ADD;
    return (float)(random_state >> 8) * RANDOM_UNIT;
}

/* A prop's sphere radius for the early test: the mesh's radius grown as ksma_mesh_classify
   grows it (KSMA_MESH_MARGIN of the radius plus |x| + |y| + |z| of the centre in view space),
   with that sum taken at its largest along the orbit, so the early test never culls a prop
   the mesh's own test would draw. */
static float padded_radius(float radius, const orbit_t *o) {
    const float largest = radius + MB_AXES_IN_PLANE * o->dist + shz_fabsf(o->height);

    return shz_fmaf(largest, KSMA_MESH_MARGIN, radius);
}

/* Each prop's orbit, and the draw order by material, for one scene. Load time only. */
static void set_place(const prop_set_t *set) {
    const float radius = mb_shapes[set->shape].mesh[0].radius;
    uint32_t m;
    uint32_t i;
    uint32_t at = 0u;

    random_state = RANDOM_SEED;
    for (i = 0u; i < set->count; i++) {
        orbit_t *o = &orbits[i];
        const float span = HEIGHT_SHARE * mb_view.clip.ky;

        o->angle = shz_fmaf(2.0f, random_unit(), -1.0f) * SHZ_F_PI;
        o->dist = shz_fmaf(DIST_MAX - DIST_MIN, random_unit(), DIST_MIN);
        o->height = shz_fmaf(shz_fmaf(2.0f, random_unit(), -1.0f), span * o->dist, 0.0f);
        o->spin = 2.0f * SHZ_F_PI * random_unit();
        spheres[i][3] = padded_radius(radius, o);
    }
    for (m = 0u; m < MB_MATERIALS; m++) {
        for (i = 0u; i < set->count; i++) {
            if (material_of(i) == m) {
                draw_order[at++] = (uint16_t)i;
            }
        }
    }
}

/* Every prop's place and bounding sphere for frame f: on its circle round the camera. The
   props' own centres are their origins, so a sphere's centre is the prop's position. */
static void props_move(uint32_t count, uint32_t f) {
    const float orbit = (float)f * ORBIT_PER_FRAME;
    const float spin = (float)f * SPIN_PER_FRAME;
    uint32_t i;

    for (i = 0u; i < count; i++) {
        const orbit_t *o = &orbits[i];
        const shz_sincos_t sc = shz_sincosf(o->angle + orbit);

        spheres[i][0] = shz_fmaf(o->dist, sc.sin, 0.0f);
        spheres[i][1] = o->height;
        spheres[i][2] = shz_fmaf(o->dist, sc.cos, MB_CAMERA_Z);
        spin_now[i] = o->spin + spin;
    }
}

/* A drawn prop's setup: world matrix, View x World in XMTRX, and the light in its space. */
static void prop_setup(uint32_t i) {
    shz_mat4x4_init_rotation_y(&world[i], spin_now[i]);
    shz_mat4x4_set_translation(&world[i], spheres[i][0], spheres[i][1], spheres[i][2]);
    shz_xmtrx_load_apply_4x4(&mb_view_m, &world[i]);
    shz_xmtrx_transpose();
    light_obj[i][0] = shz_xmtrx_transform_vec3(light_view);
    light_obj[i][1] = shz_xmtrx_transform_vec3(half_view);
    shz_xmtrx_transpose();
}

static void draw_prop(unsigned row, mb_draw_t *d, const mb_shape_t *shape, uint32_t i) {
    const ksma_mesh_t *mesh = &shape->mesh[material_of(i)];
    int path;

    prop_setup(i);
    if (row == ROW_EARLY_HEADER_ONCE) {
        path = mb_draw_header_once(d, mesh, shape->triangles);
    } else {
        path = mb_draw_mesh(d, mesh, shape->triangles, KSMA_MESH_DRAW_AUTO);
    }
    if (path == KSMA_MESH_FAST || path == KSMA_MESH_CLIPPED) {
        drawn_frame[i] = frame_count;
    }
}

/* Every prop's sphere against the view's six planes, into cull_codes: 0 for a prop to draw. */
static void spheres_cull(uint32_t count) {
    ksma_planes6_load(&view_planes);
    ksma_planes6_cull_batch(cull_codes, &view_planes, &spheres[0][0], SPHERE_STRIDE, count);
}

static void props_draw(unsigned row, const prop_set_t *set, mb_result_t *r) {
    const mb_shape_t *shape = &mb_shapes[set->shape];
    const int early = row != ROW_LATE;
    mb_draw_t d;
    uint32_t k;

    if (early) {
        spheres_cull(set->count);
    }
    mb_draw_begin(&d, r);
    for (k = 0u; k < set->count; k++) {
        const uint32_t i = draw_order[k];

        if (early && cull_codes[i]) {
            r->objects++;
            r->culled++;
            continue;
        }
        draw_prop(row, &d, shape, i);
    }
    mb_draw_end(&d);
}

static void frame(unsigned row, const prop_set_t *set, mb_result_t *r, uint32_t f) {
    mb_frame_t clock;

    if (!mb_frame_open(&clock)) {
        r->stalled = 1u;
        return;
    }
    frame_count++;
    props_move(set->count, f);
    mb_frame_setup_done(&clock);
    props_draw(row, set, r);
    mb_frame_close(&clock, r, f >= MB_WARM_FRAMES);
}

/* The light in object space summed over the props drawn in the last frame, in thousandths.
   It shows the setup ran, and it reads what the setup wrote, so the compiler keeps that work.
   A prop culled in that frame still holds an older frame's light and is left out. */
static void light_check_print(uint32_t count) {
    float sum = 0.0f;
    uint32_t drawn = 0u;
    uint32_t i;

    for (i = 0u; i < count; i++) {
        if (drawn_frame[i] != frame_count) {
            continue;
        }
        sum += light_obj[i][0].x + light_obj[i][1].y;
        drawn++;
    }
    printf("  light check: %ld over %lu props drawn in the last frame\n",
           (long)(sum * CHECK_SCALE), (unsigned long)drawn);
}

/* The screenshot of one row on the shot scene, taken with the PVR idle. */
static void row_shot(unsigned row) {
    char name[SHOT_NAME_LEN];

    if (sh4der_pvrx_wait_idle() < 0) {
        mb_stalled = 1u;
        return;
    }
    snprintf(name, sizeof name, "row3-%u", row + 1u);
    if (sh4der_netshot(name) != 0) {
        printf("%s: screenshot %s failed\n", PROG, name);
    }
}

static void row_run(unsigned row, uint32_t set_index) {
    const prop_set_t *set = &sets[set_index];
    mb_result_t *r = &results[set_index][row];
    mb_row_clock_t clock;
    uint32_t f;

    mb_row_begin(&clock, r);
    for (f = 0u; !mb_row_done(&clock, r, f); f++) {
        if (f == MB_WARM_FRAMES) {
            mb_measure_begin(&clock);
        }
        frame(row, set, r, f);
    }
    mb_row_end(r);
    if (!mb_quit) {
        mb_result_print(PROG, row_names[row], set->name, r);
        light_check_print(set->count);
    }
    if (set_index == SHOT_SET && !mb_stop()) {
        row_shot(row);
    }
}

/* The card before a scene: the scene and every row that runs on it. */
static void title_card(uint32_t set_index) {
    unsigned row;

    mb_card_line("Cull before setup: %s", sets[set_index].name);
    mb_card_line("");
    for (row = 0u; row < ROWS; row++) {
        mb_card_line("%s", row_names[row]);
        mb_card_line("  %s", row_whats[row]);
    }
    mb_card_line("");
    mb_card_line("Frames: %s with the PVR", mb_mode_name());
    mb_card_line("Strip length in headers: %d", MB_STRIP_LEN);
    mb_card_line("%u frames to settle, then %u timed",
                 (unsigned)MB_WARM_FRAMES, (unsigned)MB_MEAS_FRAMES);
    mb_card_line("a row, at most %u s a row.", (unsigned)(MB_ROW_MAX_MS / MB_MS_PER_S));
    mb_card_line("A+B+X+Y+Start ends the bench.");
    mb_card_show(TITLE_HOLD_MS);
}

/* The results pages' table: every row on every scene. */
static const mb_table_t table = {
    .title = "CULL BEFORE SETUP",
    .row_names = row_short,
    .rows = ROWS,
    .set_names = set_names,
    .sets = SETS,
    .results = &results[0][0],
};

/* The SH-4's draw time per frame for each row and scene, for the results pages. */
static void draw_time_lines(void) {
    unsigned row;
    uint32_t i;

    pg_say("");
    pg_say("SH-4 draw time per frame, us. The early rows' time");
    pg_say("includes the batch sphere test.");
    for (i = 0u; i < SETS; i++) {
        for (row = 0u; row < ROWS; row++) {
            const mb_result_t *r = &results[i][row];

            if (r->frames == 0u) {
                pg_say("%-14s %-11s %8s", row_short[row], set_names[i], "--");
                continue;
            }
            pg_say("%-14s %-11s %8lu", row_short[row], set_names[i], mb_us(r, r->draw_ns));
        }
    }
}

static void rows_run(void) {
    unsigned row;
    uint32_t i;

    for (i = 0u; i < SETS && !mb_stop(); i++) {
        title_card(i);
        set_place(&sets[i]);
        for (row = 0u; row < ROWS && !mb_stop(); row++) {
            row_run(row, i);
        }
    }
}

/* The view's planes for the early test, and the light in view space. Load time only. */
static void cull_and_light_make(void) {
    const shz_vec3_t towards_eye = shz_vec3_init(0.0f, 0.0f, -1.0f);

    ksma_planes6_from_view(&view_planes, &mb_view_m, MB_FOCAL, MB_SCREEN_W * 0.5f,
                           MB_SCREEN_H * 0.5f, MB_NEAR_Z, MB_FAR_Z);
    light_view = shz_vec3_init(mb_bake_light[0], mb_bake_light[1], mb_bake_light[2]);
    half_view = shz_vec3_normalize(shz_vec3_add(light_view, towards_eye));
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
    cull_and_light_make();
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
