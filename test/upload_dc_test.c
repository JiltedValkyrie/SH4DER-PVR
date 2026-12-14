/* SH4DER-PVR: the upload test, Dreamcast only

   test/upload_dc_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM, KallistiOS, and the screenshot code in tools/netload/sh4der_netload.c

   What it does. Each scene draws one picture: a bright light square, with a dark block in front of
   it, on a blue background. The glow, the shadow shafts and the focus effect are each drawn over
   that picture, one scene after another, for a fixed number of frames. Every frame copies the
   effect's texture into video memory through the effect's own upload call, and the frame's
   input (the same picture) is the effect's source. When a scene's frames are done, it takes one
   screenshot as a file through dcload and prints one line with the copies that ended and the
   copies that were refused. It prints a line after each start-up step. It then shuts down what it
   started and returns from main. No button is pressed.

   Build: make build/upload_dc_test.elf SH4ZAM=<checkout>
   Run: start dc-tool-ip from D:\ with -t <console address> -x build\upload_dc_test.elf, and send its
   output to a log file on J:. The screenshots are J:\dev\kosmos-scratch\pvr-shots\upload-<scene>.raw
*/

#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include "sh4der_frame.h"
#include "sh4der_glow.h"
#include "sh4der_shafts.h"
#include "sh4der_focus.h"
#include "sh4der_pvrx.h"
#include "sh4der_netload.h"

#define FRAMES_PER_SCENE  120u
#define SHOT_PREFIX       "/pc/j/dev/kosmos-scratch/pvr-shots/upload-"
#define SCREEN_W          640.0f
#define SCREEN_H          480.0f
#define DRAW_Z            10.0f
#define BG_R              0.20f
#define BG_G              0.38f
#define BG_B              0.72f
#define BG_ARGB           0xff3361b8u
#define BG_RGB565         0x3317u
#define SUN_X0            272.0f
#define SUN_X1            368.0f
#define SUN_Y0            120.0f
#define SUN_Y1            216.0f
#define SUN_ARGB          0xfffff0c0u
#define SUN_RGB565        0xffffu
#define BLOCK_X0          272.0f
#define BLOCK_X1          368.0f
#define BLOCK_Y0          196.0f
#define BLOCK_Y1          252.0f
#define BLOCK_ARGB        0xff202020u
#define BLOCK_RGB565      0x0000u
#define GLOW_STRENGTH     1.0f
#define GLOW_KEEP         128u
#define SHAFTS_SU         0.5f
#define SHAFTS_SV         0.35f
#define SHAFTS_FACING     0.9f
#define SHAFTS_STRENGTH   0.5f
#define RGB565_R_MAX      31u
#define RGB565_G_MAX      63u
#define RGB565_B_MAX      31u
#define SCENE_COUNT       3u

enum scene { SCENE_GLOW, SCENE_SHAFTS, SCENE_FOCUS };

static const char *const scene_name[SCENE_COUNT] = { "glow", "shafts", "focus" };

static sh4der_glow_t glow;
static sh4der_shafts_gpu_t shafts;
static sh4der_focus_gpu_t focus;
static sh4der_focus_mask_t focus_mask;
static pvr_poly_hdr_t sun_hdr;
static pvr_poly_hdr_t block_hdr;
static uint16_t glow_grid[SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y];
static uint16_t raw_grid[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y];
static uint16_t shade_map[SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H] __attribute__((aligned(32)));
static uint16_t blurred[SH4DER_FOCUS_TEX_W * SH4DER_FOCUS_TEX_H] __attribute__((aligned(32)));
static int shafts_drawn;

/* The picture's colour at screen pixel (px, py): the block, then the light, then the background. */
static uint16_t picture_at(int px, int py) {
    if (px >= BLOCK_X0 && px < BLOCK_X1 && py >= BLOCK_Y0 && py < BLOCK_Y1)
        return BLOCK_RGB565;
    if (px >= SUN_X0 && px < SUN_X1 && py >= SUN_Y0 && py < SUN_Y1)
        return SUN_RGB565;
    return BG_RGB565;
}

/* The colour of one cell of a grid of cols x rows cells over the screen, at the cell's centre. */
static uint16_t cell_at(int x, int y, int cols, int rows) {
    const int px = (int)(((float)x + 0.5f) * SCREEN_W / (float)cols);
    const int py = (int)(((float)y + 0.5f) * SCREEN_H / (float)rows);

    return picture_at(px, py);
}

static void fill_inputs(void) {
    int x, y;

    for (y = 0; y < SH4DER_GLOW_GRID_Y; y++)
        for (x = 0; x < SH4DER_GLOW_GRID_X; x++)
            glow_grid[y * SH4DER_GLOW_GRID_X + x] =
                cell_at(x, y, SH4DER_GLOW_GRID_X, SH4DER_GLOW_GRID_Y);
    for (y = 0; y < SH4DER_FRAME_GRID_Y; y++)
        for (x = 0; x < SH4DER_FRAME_GRID_X; x++)
            raw_grid[y * SH4DER_FRAME_GRID_X + x] =
                cell_at(x, y, SH4DER_FRAME_GRID_X, SH4DER_FRAME_GRID_Y);
    for (y = 0; y < SH4DER_FOCUS_TEX_H; y++)
        for (x = 0; x < SH4DER_FOCUS_TEX_W; x++) {
            const int sx = x < SH4DER_FOCUS_SRC_W ? x : SH4DER_FOCUS_SRC_W - 1;
            const int sy = y < SH4DER_FOCUS_SRC_H ? y : SH4DER_FOCUS_SRC_H - 1;

            blurred[y * SH4DER_FOCUS_TEX_W + x] = cell_at(sx, sy, SH4DER_FOCUS_SRC_W,
                                                          SH4DER_FOCUS_SRC_H);
        }
}

/* One screen quad in the open list: a header, then four vertices as a strip. */
static void quad(const pvr_poly_hdr_t *hdr, float x0, float y0, float x1, float y1, float z,
                 uint32_t argb) {
    int i;

    pvr_prim((void *)hdr, sizeof *hdr);
    for (i = 0; i < 4; i++) {
        pvr_vertex_t *v = pvr_dr_target();

        v->flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v->x = i & 1 ? x1 : x0;
        v->y = i & 2 ? y1 : y0;
        v->z = z;
        v->u = 0.0f;
        v->v = 0.0f;
        v->argb = argb;
        v->oargb = 0u;
        pvr_dr_commit(v);
    }
}

/* Compile an untextured opaque header for the first list: depth always passes, so the order of
   the quads decides what shows. */
static void compile_col(pvr_poly_hdr_t *hdr) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    pvr_poly_compile(hdr, &cxt);
}

/* The picture itself, in the first list: the light, then the block in front of it. */
static void draw_picture(void) {
    quad(&sun_hdr, SUN_X0, SUN_Y0, SUN_X1, SUN_Y1, DRAW_Z, SUN_ARGB);
    quad(&block_hdr, BLOCK_X0, BLOCK_Y0, BLOCK_X1, BLOCK_Y1, DRAW_Z, BLOCK_ARGB);
}

#ifdef UPLOAD_TEST_BEFORE
/* The library before the change: its uploads were CPU copies with no result, and it kept no
   counts. */
static int glow_copy(void) {
    sh4der_glow_upload(&glow, glow_grid);
    return 0;
}

static int shafts_copy(void) {
    sh4der_shafts_upload(&shafts, shade_map);
    return 0;
}

static int focus_copy(void) {
    sh4der_focus_upload(&focus, blurred);
    return 0;
}

static void counts(uint32_t *copied, uint32_t *refused) {
    *copied = 0u;
    *refused = 0u;
}
#else
static int glow_copy(void) {
    return sh4der_glow_upload(&glow, glow_grid, NULL);
}

static int shafts_copy(void) {
    return sh4der_shafts_upload(&shafts, shade_map);
}

static int focus_copy(void) {
    return sh4der_focus_upload(&focus, blurred);
}

static void counts(uint32_t *copied, uint32_t *refused) {
    sh4der_pvrx_txr_counts(copied, refused);
}
#endif

/* The copies of one frame, between scenes. */
static void frame_uploads(enum scene s) {
    const float toward = sh4der_shafts_toward(SHAFTS_FACING);
    const float depth = sh4der_shafts_depth(SHAFTS_STRENGTH, toward);

    switch (s) {
    case SCENE_GLOW:
        glow_copy();
        break;
    case SCENE_SHAFTS:
        sh4der_shafts_map(shade_map, SH4DER_GLOW_TEX_W, raw_grid, SHAFTS_SU, SHAFTS_SV, depth);
        shafts_drawn = shafts_copy() == 0;
        break;
    case SCENE_FOCUS:
        focus_copy();
        break;
    default:
        break;
    }
}

/* The effect's draw, inside the translucent list. */
static void frame_draw(enum scene s) {
    switch (s) {
    case SCENE_GLOW:
        sh4der_glow_draw_halo(&glow, 0.0f, 0.0f, SCREEN_W, SCREEN_H, DRAW_Z, GLOW_STRENGTH,
                              SH4DER_GLOW_RADIUS, 0.0f);
        break;
    case SCENE_SHAFTS:
        if (shafts_drawn)
            sh4der_shafts_draw(&shafts, SHAFTS_SU, SHAFTS_SV,
                               sh4der_shafts_scale(SHAFTS_STRENGTH), SCREEN_W, SCREEN_H, DRAW_Z);
        break;
    case SCENE_FOCUS:
        sh4der_focus_submit(&focus, &focus_mask, DRAW_Z);
        break;
    default:
        break;
    }
}

/* One scene: its frames, then one screenshot and one result line. */
static void run_scene(enum scene s) {
    uint32_t copied0 = 0u, refused0 = 0u, copied1 = 0u, refused1 = 0u;
    unsigned f;
    int shot;

    counts(&copied0, &refused0);
    for (f = 0u; f < FRAMES_PER_SCENE; f++) {
        sh4der_pvrx_wait_idle();
        frame_uploads(s);
        sh4der_pvrx_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        draw_picture();
        pvr_list_finish();
        pvr_list_begin(PVR_LIST_TR_POLY);
        frame_draw(s);
        pvr_list_finish();
        sh4der_pvrx_scene_finish();
    }
    sh4der_pvrx_wait_idle();
    counts(&copied1, &refused1);
    shot = sh4der_netshot(scene_name[s]);
    printf("upload test: %s, %u frames, copies ended %lu, refused %lu, shot %s\n",
           scene_name[s], FRAMES_PER_SCENE, (unsigned long)(copied1 - copied0),
           (unsigned long)(refused1 - refused0), shot == 0 ? "written" : "FAILED");
}

int main(void) {
    int ok = 1;
    unsigned s;

    pvr_init_defaults();
    sh4der_pvrx_wait_hook(1);
    printf("upload test: pvr up\n");
    pvr_set_bg_color(BG_R, BG_G, BG_B);
    if (sh4der_glow_init(&glow) == 0) {
        printf("upload test: glow init FAILED\n");
        ok = 0;
    } else {
        glow.keep = GLOW_KEEP;
        printf("upload test: glow ready\n");
    }
    if (sh4der_shafts_init(&shafts) != 0) {
        printf("upload test: shafts init FAILED\n");
        ok = 0;
    } else {
        printf("upload test: shafts ready\n");
    }
    if (sh4der_focus_init(&focus) != 0) {
        printf("upload test: focus init FAILED\n");
        ok = 0;
    } else {
        printf("upload test: focus ready\n");
    }
    compile_col(&sun_hdr);
    compile_col(&block_hdr);
    fill_inputs();
    sh4der_shafts_clear(shade_map, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);
    sh4der_focus_mask_default(&focus_mask, SH4DER_FOCUS_DISC);
    sh4der_netshot_files(SHOT_PREFIX);
    printf("upload test: inputs ready, %u frames per scene\n", FRAMES_PER_SCENE);

    for (s = 0u; ok && s < SCENE_COUNT; s++)
        run_scene((enum scene)s);

    printf("upload test: done, shutting down\n");
    sh4der_pvrx_wait_idle();
    sh4der_shafts_shutdown(&shafts);
    sh4der_glow_free(&glow);
    if (focus.tex) {
        pvr_mem_free(focus.tex);
        focus.tex = NULL;
    }
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    return ok ? 0 : 1;
}
