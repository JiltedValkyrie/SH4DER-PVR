/* SH4DER-PVR: the near-plane clip test, Dreamcast only

   test/near_clip_dc_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS, and the screenshot code in
   tools/netload/sh4der_netload.c

   What it does. A flat ground grid lies 1.2 units below the eye, turned 25 degrees, and runs
   from behind the eye to far in front of it. Its strips go through KOSMOS Maths' strip walk
   (ksma_strips_send). Each triangle that crosses the near plane, 2 units in front of the eye,
   comes back from the walk and is cut by ksma_strips_near_send, which sends only the part in
   front. On screen the ground ends in a straight, level edge near the bottom; below it is the
   background.

   The program, in order, with one result line for each step:
   1. The worked answers of KOSMOS Maths' near-clip tests (near_clip_cases.h), on the console.
   2. A batch sweep in RAM: the whole grid walked and clipped into RAM in batches of every size
      from the smallest a clipped triangle fits in to one batch for the whole grid. When a
      batch runs out, a new one starts, and a clip that had no room is made again in it. Each
      run must give the same triangles, in the same order, as one roomy batch. The sweep finds
      the smallest batch size at which a clip had to wait for a new batch.
   3. Scene "full": the grid sent to the tile accelerator in one batch for 60 frames, then a
      screenshot.
   4. Scene "batches": the same in batches of the size found in step 2, then a screenshot. The
      picture must match "full": the triangles that waited for a new batch are drawn whole.
   It then shuts down what it started and returns from main. No button is pressed.

   Build: make build/near_clip_dc_test.elf SH4ZAM=<checkout>
   Run: start dc-tool-ip from D:\ with -t <console address> -x build\near_clip_dc_test.elf,
   and send its output to a log file on J:. The screenshots are
   J:\dev\kosmos-scratch\pvr-shots\near-clip-<scene>.raw
*/

#include <kos.h>
#include "sh4der_reset.h"
#include <stdint.h>
#include <stdio.h>

#include <ksma_fill.h>
#include <ksma_project.h>
#include <ksma_sqsend.h>
#include <ksma_strips.h>

#include "sh4der_netload.h"
#include "sh4der_pvrx.h"

/* The worked answers report through this test's own lines. */
#define NC_FAIL_LINES 8u
static unsigned nc_checks;
static unsigned nc_fails;

static void nc_report(int ok, const char *what, int line) {
    nc_checks++;
    if (ok)
        return;
    if (nc_fails < NC_FAIL_LINES)
        printf("near clip test: worked answer FAILED, near_clip_cases.h line %d: %s\n", line,
               what);
    nc_fails++;
}

#define NC_CHECK(cond, what) nc_report((cond) != 0, (what), __LINE__)
#include "near_clip_cases.h"

#define SHOT_PREFIX      "/pc/j/dev/kosmos-scratch/pvr-shots/near-clip-"
#define FRAMES_PER_SCENE 60u

#define GRID_COLS        13u          /* vertices across a row */
#define GRID_ROWS        16u          /* rows, from behind the eye to far ahead */
#define GRID_VERTS       (GRID_COLS * GRID_ROWS)
#define GRID_STRIPS      (GRID_ROWS - 1u)
#define STRIP_VERTS      (2u * GRID_COLS)
#define INDEX_WORDS      (GRID_STRIPS * (1u + STRIP_VERTS))
#define GRID_X0          (-6.0f)      /* first column, view-space units */
#define GRID_DX          1.0f
#define GRID_Z0          (-3.3f)      /* first row, behind the eye */
#define GRID_DZ          1.7f
#define GROUND_Y         (-1.2f)      /* the ground's height under the eye */
#define YAW_COS          0.906307787f /* the grid turned 25 degrees about the vertical */
#define YAW_SIN          0.422618262f
#define GROUND_ARGB_A    0xff3c8c3cu
#define GROUND_ARGB_B    0xff9ad06au

#define NEAR_Z           2.0f         /* the near plane, in front of the eye */
#define PROJ_SX          320.0f       /* screen x = CX + x SX / z */
#define PROJ_SY          320.0f       /* screen y = CY - y SY / z */
#define PROJ_CX          320.0f
#define PROJ_CY          240.0f
#define PROJ_ZS          1.0f         /* depth word = ZS / z */
#define RESERVE          NC_RESERVE   /* the walk's floor, its smallest allowed */
#define BATCH_MIN        (RESERVE + 4u)  /* the smallest batch a two-triangle piece fits in */
#define CAPTURE_VERTS    2048u        /* each RAM buffer: every triangle as its own run */
#define STEPS_MAX        100000u      /* walk and clip calls in one frame, against a loop */

#define BG_R             0.08f
#define BG_G             0.10f
#define BG_B             0.22f

/* One frame's counts from the walk and the clip. */
typedef struct {
    uint32_t batches;
    uint32_t clip_retries;
    uint32_t handed_back;
    uint32_t sent;
    int over;                         /* a batch sent more than its budget */
    int stuck;                        /* a clip found no room in a new batch, or a loop */
} frame_counts_t;

static float grid_xf[GRID_VERTS * 8u] __attribute__((aligned(32)));
static uint8_t grid_codes[GRID_VERTS];
static uint32_t grid_argb[GRID_VERTS];
static uint16_t grid_idx[INDEX_WORDS];
static ksma_strips_vtx_t roomy_run[CAPTURE_VERTS] __attribute__((aligned(32)));
static ksma_strips_vtx_t batch_run[CAPTURE_VERTS] __attribute__((aligned(32)));
static pvr_poly_hdr_t ground_hdr __attribute__((aligned(32)));
static ksma_strips_t walk_template;
static int failures;

/* Each vertex in view space (x right, y up, z ahead), with its near code and colour. */
static void build_grid(void) {
    unsigned r;
    unsigned c;

    for (r = 0u; r < GRID_ROWS; r++) {
        for (c = 0u; c < GRID_COLS; c++) {
            const unsigned i = r * GRID_COLS + c;
            const float gx = GRID_X0 + GRID_DX * (float)c;
            const float gz = GRID_Z0 + GRID_DZ * (float)r;
            float *v = &grid_xf[8u * i];

            v[0] = YAW_COS * gx + YAW_SIN * gz;
            v[1] = GROUND_Y;
            v[2] = YAW_COS * gz - YAW_SIN * gx;
            v[3] = 0.0f;
            v[4] = 0.0f;
            grid_codes[i] = v[2] < NEAR_Z ? KSMA_PROJECT_NEAR : 0u;
            grid_argb[i] = ((r + c) & 1u) ? GROUND_ARGB_B : GROUND_ARGB_A;
        }
    }
}

/* One strip per pair of rows, nearest first: a count, then the two rows' vertices in turn. */
static void build_strips(void) {
    unsigned r;
    unsigned c;
    unsigned k = 0u;

    for (r = 0u; r < GRID_STRIPS; r++) {
        grid_idx[k++] = (uint16_t)STRIP_VERTS;
        for (c = 0u; c < GRID_COLS; c++) {
            grid_idx[k++] = (uint16_t)(r * GRID_COLS + c);
            grid_idx[k++] = (uint16_t)((r + 1u) * GRID_COLS + c);
        }
    }
}

/* The walk's fixed fields: the grid, the masks and the projection. */
static void build_walk(void) {
    ksma_zero_bytes(&walk_template, sizeof(walk_template));
    walk_template.xf = grid_xf;
    walk_template.codes = grid_codes;
    walk_template.argb = grid_argb;
    walk_template.oargb = 0u;
    walk_template.sx = PROJ_SX;
    walk_template.sy = PROJ_SY;
    walk_template.cx = PROJ_CX;
    walk_template.cy = PROJ_CY;
    walk_template.zs = PROJ_ZS;
    walk_template.reject_mask = KSMA_PROJECT_NEAR;
    walk_template.clip_mask = KSMA_PROJECT_NEAR;
    walk_template.cull = 0u;
}

/* An untextured opaque header with culling off. */
static void compile_ground(void) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&ground_hdr, &cxt);
}

/* Step 2. Returns the smallest batch size at which a clip waited for a new batch, 0 if none. */
static uint32_t batch_sweep(void) {
    uint32_t roomy;
    uint32_t batch;
    uint32_t batches;
    uint32_t retries;
    uint32_t chosen = 0u;
    unsigned bad = 0u;

    roomy = nc_walk_batches(&walk_template, grid_idx, INDEX_WORDS, NEAR_Z, CAPTURE_VERTS,
                            roomy_run, CAPTURE_VERTS, &batches, &retries);
    if (roomy == NC_WALK_FAILED || batches != 1u) {
        printf("near clip test: sweep FAILED, the roomy walk did not finish in one batch\n");
        failures++;
        return 0u;
    }
    for (batch = BATCH_MIN; batch <= roomy + 2u; batch++) {
        const uint32_t got = nc_walk_batches(&walk_template, grid_idx, INDEX_WORDS, NEAR_Z,
                                             batch, batch_run, CAPTURE_VERTS, &batches,
                                             &retries);

        if (got == NC_WALK_FAILED || !nc_same_triangles(roomy_run, roomy, batch_run, got)) {
            if (bad < NC_FAIL_LINES)
                printf("near clip test: sweep FAILED at batch size %lu\n",
                       (unsigned long)batch);
            bad++;
        }
        if (retries != 0u && chosen == 0u)
            chosen = batch;
    }
    printf("near clip test: sweep, batch sizes %lu to %lu, grid %lu vertices in one batch, "
           "%u failed, first clip that waited for a new batch at size %lu\n",
           (unsigned long)BATCH_MIN, (unsigned long)(roomy + 2u), (unsigned long)roomy, bad,
           (unsigned long)chosen);
    if (bad != 0u || chosen == 0u)
        failures++;
    return chosen;
}

/* The ground to the tile accelerator in batches of `batch` vertices, in the opaque list, as
   "Drawing without holes" in ksma_strips.h says. The batches only count vertices here: they
   all go into one list. */
static void send_ground(uint32_t batch, frame_counts_t *fc) {
    ksma_strips_t w = walk_template;
    uint32_t sq;
    uint32_t steps;

    ksma_strips_begin(&w, grid_idx, INDEX_WORDS, batch, RESERVE);
    sq = ksma_sqsend_begin();
    sq = ksma_sqsend_hdr(sq, &ground_hdr);
    for (steps = 0u; steps < STEPS_MAX; steps++) {
        uint32_t spent;

        if (!ksma_strips_send(&w, &sq)) {
            if (w.budget > w.reserve)
                break;   /* the list is done */
            fc->sent += batch - w.budget;
            w.budget = batch;
            fc->batches++;
            continue;
        }
        fc->handed_back++;
        spent = ksma_strips_near_send(&w, &sq, NEAR_Z);
        if (spent == KSMA_STRIPS_NEAR_NO_ROOM) {
            fc->sent += batch - w.budget;
            w.budget = batch;
            fc->batches++;
            fc->clip_retries++;
            spent = ksma_strips_near_send(&w, &sq, NEAR_Z);
            if (spent == KSMA_STRIPS_NEAR_NO_ROOM) {
                fc->stuck = 1;
                break;
            }
        }
        w.budget -= spent;
    }
    if (steps == STEPS_MAX)
        fc->stuck = 1;
    if (w.budget > batch)
        fc->over = 1;
    fc->sent += batch - w.budget;
    ksma_sqsend_end(sq);
}

/* One frame: the opaque list, skipped with its sends when KallistiOS refuses to open it. */
static int draw_ground(uint32_t batch, frame_counts_t *fc) {
    ksma_zero_bytes(fc, sizeof(*fc));
    fc->batches = 1u;
    if (pvr_list_begin(PVR_LIST_OP_POLY) != 0)
        return 0;
    send_ground(batch, fc);
    pvr_list_finish();
    return 1;
}

/* Steps 3 and 4: the frames, then one screenshot and one result line. */
static void run_scene(const char *name, uint32_t batch) {
    sh4der_pvrx_ta_t ta_start;
    sh4der_pvrx_ta_t ta_end;
    sh4der_pvrx_ta_t ta_used;
    frame_counts_t fc;
    uint32_t ta_count = 0u;
    unsigned drawn = 0u;
    unsigned f;
    unsigned e;
    int over = 0;
    int stuck = 0;
    int shot;

    sh4der_pvrx_ta_errors(&ta_start);
    for (f = 0u; f < FRAMES_PER_SCENE; f++) {
        sh4der_pvrx_wait_idle();
        sh4der_pvrx_scene_begin();
        drawn += (unsigned)draw_ground(batch, &fc);
        sh4der_pvrx_scene_finish();
        over |= fc.over;
        stuck |= fc.stuck;
    }
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&ta_end);
    sh4der_pvrx_ta_since(&ta_end, &ta_start, &ta_used);
    for (e = 0u; e < SH4DER_PVRX_TA_EVENTS; e++)
        ta_count += ta_used.n[e];
    shot = sh4der_netshot(name);
    printf("near clip test: %s, batch %lu, %u of %u frames drawn, last frame %lu vertices in "
           "%lu batches, %lu triangles clipped, %lu waited for a new batch, %s%s, "
           "TA errors %lu (overflow %d), shot %s\n", name, (unsigned long)batch, drawn,
           FRAMES_PER_SCENE, (unsigned long)fc.sent, (unsigned long)fc.batches,
           (unsigned long)fc.handed_back, (unsigned long)fc.clip_retries,
           over ? "OVER A BATCH" : "within every batch", stuck ? ", STUCK" : "",
           (unsigned long)ta_count, sh4der_pvrx_ta_overflow(&ta_used),
           shot == 0 ? "written" : "FAILED");
    if (drawn != FRAMES_PER_SCENE || over || stuck || shot != 0)
        failures++;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    sh4der_reset_install();
    uint32_t batch;

    nc_run_all();
    printf("near clip test: worked answers, %u checks, %u failed\n", nc_checks, nc_fails);
    if (nc_fails != 0u)
        failures++;

    build_grid();
    build_strips();
    build_walk();
    batch = batch_sweep();

    if (pvr_init_defaults() != 0) {
        printf("near clip test: pvr_init_defaults FAILED, no scenes drawn\n");
        return 1;
    }
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    pvr_set_bg_color(BG_R, BG_G, BG_B);
    compile_ground();
    sh4der_netshot_files(SHOT_PREFIX);
    printf("near clip test: pvr up, %u frames per scene\n", FRAMES_PER_SCENE);

    run_scene("full", CAPTURE_VERTS);
    if (batch != 0u)
        run_scene("batches", batch);

    printf("near clip test: done, %d failures, shutting down\n", failures);
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    return failures != 0 ? 1 : 0;
}
