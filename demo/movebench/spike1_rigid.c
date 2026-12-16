/* SH4DER-PVR spike: rigid moving props, one matrix each.
   demo/movebench/spike1_rigid.c (build: demo/movebench/build.py --spike 1)
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS

   A grid of props (mb_scene.h) spins in front of the camera. Each prop has its own world
   matrix, rebuilt every frame. Every prop is on screen and in front of the near plane, so the
   mesh path's sphere test sends every one down the fast path. The props are drawn grouped by
   material: half use one texture, half the other.

   The rows differ only in how each prop gets its matrix and how it is sent:
     1.1 TWO PASSES   View x World made into RAM (shz_xmtrx_load_apply_store_4x4) and loaded
                      back; the mesh sent by the clipping path (ksma_mesh_draw_with,
                      KSMA_MESH_DRAW_FALLBACK): transformed into a RAM buffer, then walked.
     1.2 STORED       The same matrix handling; the mesh sent by ksma_mesh_draw, which takes
                      the fused transform-and-send loop.
     1.3 IN XMTRX     View x World made in XMTRX by shz_xmtrx_load_apply_4x4: nothing goes
                      back to RAM; then ksma_mesh_draw.
     1.4 HEADER ONCE  As 1.3, but the polygon header is sent only when the material changes:
                      ksma_mesh_classify, then ksma_mesh_send for a fast prop.
   The bench runs scene by scene: all four rows on one scene, then the next, the largest last,
   so a scene the PVR cannot take costs only its own rows. The scenes: 64 and 256 crates (24
   vertices), and 64 and 72 barrels (300 vertices, 550 sent). The budget
   (MB_VERTEX_BUDGET) holds up to 74 barrels at strip length 2; the estimate behind it is
   working, so 72 leaves a little room.

   Each row prints its line through dcload (mb_harness.h): the SH-4's time, split into the
   setup (the world matrices) and the draw, the draw per prop, the wait for the PVR, the TA's
   list time, the render time and the frame period, then the last frame's counts. On the
   64-barrel scene each row also writes a screenshot to the PC, so the pictures of the rows can
   be compared: they must match.

   A row stops early after MB_ROW_MAX_MS, and the whole bench stops when the PVR does not take
   a frame in time (mb_harness.h).

   Ending: after the last row the PVR is shut down and the results pages (mb_results.h) stay
   on the television for at most MB_RESULTS_HOLD_MS, or until A + B + X + Y + Start. Then main
   returns, so dcload-ip takes the console back. The same buttons during a row skip straight to
   that ending. */

#define PROG             "movebench s1"
#define PG_PREFIX        PROG   /* the results pages' lines through dcload */

#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_mesh.h>

#include "mb_harness.h"
#include "mb_scene.h"
#include "mb_draw.h"
#include "mb_results.h"

#define SHOT_PREFIX      MB_SHOT_DIR "movebench-s1-" MB_STRING(MB_TAG) "-"

#define PROPS_MAX        256u
#define SPIN_PER_FRAME   0.03f          /* radians */
#define SPIN_PHASE_STEP  0.37f          /* radians between neighbouring props */
#define TITLE_HOLD_MS    1500u
#define SHOT_SET         2u             /* the 64-barrel scene */
#define SHOT_NAME_LEN    16u

enum {
    ROW_TWO_PASS,
    ROW_STORED,
    ROW_XMTRX,
    ROW_HEADER_ONCE,
    ROWS
};

static const char *const row_names[ROWS] = {
    "1.1 TWO PASSES",
    "1.2 STORED",
    "1.3 IN XMTRX",
    "1.4 HEADER ONCE",
};

/* The rows' names on the results pages. */
static const char *const row_short[ROWS] = {
    "1.1 two pass",
    "1.2 stored",
    "1.3 xmtrx",
    "1.4 hdr once",
};

static const char *const row_whats[ROWS] = {
    "Matrix to RAM and back; clipping path.",
    "Matrix to RAM and back; fast path.",
    "Matrix made in XMTRX; fast path.",
    "As 1.3, header only on a new material.",
};

typedef struct prop_set {
    uint32_t shape;
    uint32_t count;
    uint32_t cols;
    const char *name;
} prop_set_t;

#define SETS 4u

static const prop_set_t sets[SETS] = {
    { MB_SHAPE_CRATE, 64u, 8u, "64 crates" },
    { MB_SHAPE_CRATE, 256u, 16u, "256 crates" },
    { MB_SHAPE_BARREL, 64u, 8u, "64 barrels" },
    { MB_SHAPE_BARREL, 72u, 9u, "72 barrels" },
};

static const char *const set_names[SETS] = {
    "64 crates",
    "256 crates",
    "64 barrels",
    "72 barrels",
};

static shz_mat4x4_t world[PROPS_MAX] __attribute__((aligned(32)));
static shz_mat4x4_t view_world __attribute__((aligned(32)));
static float prop_pos[PROPS_MAX][3];
/* The props in draw order: every prop of material 0, then every prop of material 1. */
static uint16_t draw_order[PROPS_MAX];

static mb_result_t results[SETS][ROWS];

static uint32_t material_of(uint32_t prop) {
    return prop & 1u;
}

/* Grid positions and the draw order for one scene. Load time only. */
static void set_place(const prop_set_t *set) {
    uint32_t m;
    uint32_t i;
    uint32_t at = 0u;

    mb_grid_place(prop_pos, set->count, set->cols);
    for (m = 0u; m < MB_MATERIALS; m++) {
        for (i = 0u; i < set->count; i++) {
            if (material_of(i) == m) {
                draw_order[at++] = (uint16_t)i;
            }
        }
    }
}

/* Each prop's world matrix for frame f: a turn about y, then its place on the grid. */
static void props_move(uint32_t count, uint32_t f) {
    uint32_t i;

    for (i = 0u; i < count; i++) {
        const float angle = (float)f * SPIN_PER_FRAME + (float)i * SPIN_PHASE_STEP;

        shz_mat4x4_init_rotation_y(&world[i], angle);
        shz_mat4x4_set_translation(&world[i], prop_pos[i][0], prop_pos[i][1], prop_pos[i][2]);
    }
}

/* XMTRX = View x World of prop i, by the row's way. */
static void matrix_load(unsigned row, uint32_t i) {
    if (row == ROW_TWO_PASS || row == ROW_STORED) {
        shz_xmtrx_load_apply_store_4x4(&view_world, &mb_view_m, &world[i]);
        shz_xmtrx_load_4x4(&view_world);
    } else {
        shz_xmtrx_load_apply_4x4(&mb_view_m, &world[i]);
    }
}

static void draw_prop(unsigned row, mb_draw_t *d, const mb_shape_t *shape, uint32_t i) {
    const ksma_mesh_t *mesh = &shape->mesh[material_of(i)];

    matrix_load(row, i);
    if (row == ROW_TWO_PASS) {
        mb_draw_mesh(d, mesh, shape->triangles, KSMA_MESH_DRAW_FALLBACK);
    } else if (row == ROW_HEADER_ONCE) {
        mb_draw_header_once(d, mesh, shape->triangles);
    } else {
        mb_draw_mesh(d, mesh, shape->triangles, KSMA_MESH_DRAW_AUTO);
    }
}

/* Every prop of the scene into the opaque list. */
static void props_draw(unsigned row, const prop_set_t *set, mb_result_t *r) {
    const mb_shape_t *shape = &mb_shapes[set->shape];
    mb_draw_t d;
    uint32_t k;

    mb_draw_begin(&d, r);
    for (k = 0u; k < set->count; k++) {
        draw_prop(row, &d, shape, draw_order[k]);
    }
    mb_draw_end(&d);
}

static void frame(unsigned row, const prop_set_t *set, mb_result_t *r, uint32_t f) {
    mb_frame_t clock;

    if (!mb_frame_open(&clock)) {
        r->stalled = 1u;
        return;
    }
    props_move(set->count, f);
    mb_frame_setup_done(&clock);
    props_draw(row, set, r);
    mb_frame_close(&clock, r, f >= MB_WARM_FRAMES);
}

/* The screenshot of one row on the shot scene, taken with the PVR idle. */
static void row_shot(unsigned row) {
    char name[SHOT_NAME_LEN];

    if (sh4der_pvrx_wait_idle() < 0) {
        mb_stalled = 1u;
        return;
    }
    snprintf(name, sizeof name, "row1-%u", row + 1u);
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
    }
    if (set_index == SHOT_SET && !mb_stop()) {
        row_shot(row);
    }
}

/* The card before a scene: the scene and every row that runs on it. */
static void title_card(uint32_t set_index) {
    unsigned row;

    mb_card_line("Moving props: %s", sets[set_index].name);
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
    .title = "MOVING PROPS",
    .row_names = row_short,
    .rows = ROWS,
    .set_names = set_names,
    .sets = SETS,
    .results = &results[0][0],
};

/* The SH-4's draw time per prop for each row and scene, for the results pages. */
static void draw_per_prop_lines(void) {
    unsigned row;
    uint32_t i;

    pg_say("");
    pg_say("SH-4 draw time per prop, us:");
    for (i = 0u; i < SETS; i++) {
        for (row = 0u; row < ROWS; row++) {
            const unsigned long per = mb_draw_cus_per_object(&results[i][row]);

            if (results[i][row].frames == 0u) {
                pg_say("%-14s %-11s %8s", row_short[row], set_names[i], "--");
                continue;
            }
            pg_say("%-14s %-11s %5lu.%02lu", row_short[row], set_names[i], per / 100ul,
                   per % 100ul);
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
    printf("%s: crate %lu vertices sent a draw, %lu triangles; barrel %lu sent, %lu triangles\n",
           PROG, (unsigned long)mb_shapes[MB_SHAPE_CRATE].mesh[0].send_count,
           (unsigned long)mb_shapes[MB_SHAPE_CRATE].triangles,
           (unsigned long)mb_shapes[MB_SHAPE_BARREL].mesh[0].send_count,
           (unsigned long)mb_shapes[MB_SHAPE_BARREL].triangles);
    rows_run();
    (void)sh4der_pvrx_wait_idle();   /* the PVR no longer reads the textures */
    mb_scene_free();
    mb_end();
    quit_in_rows = mb_quit;
    mb_results_text(&table);
    draw_per_prop_lines();
    mb_results_show(&table);
    mb_buttons_off();
    printf("%s: done%s%s\n", PROG, quit_in_rows ? " (stopped by the buttons)" : "",
           mb_stalled ? " (stopped: the PVR did not take a frame)" : "");
    return 0;
}
