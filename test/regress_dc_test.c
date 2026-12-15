/* SH4DER-PVR: the regression test, Dreamcast only

   test/regress_dc_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM, KallistiOS, KOSMOS Maths (through sh4der_sqsend.h), and the screenshot code in
   tools/netload/sh4der_netload.c

   What it does. Each scene draws one effect for FRAMES_PER_SCENE frames with no button input.
   The frame index is the only clock, so every run draws the same pictures. When a scene's frames
   are done, the program takes one screenshot as a file through dcload and prints one result line:
   the scene's name, the frames drawn, the TA error events and the texture copies of the scene.
   A scene whose setup fails prints a line and draws nothing. At the end the program shuts down
   what it started and returns from main, so dcload-ip comes back on the console.

   Built with OPB_DIAG=1, the program also prints the object-buffer overflow report
   (test/opb_diag.h): after each scene's result line, one line for each of its frames about TA
   event 0x0203, ASIC_EVT_PVR_OPB_OUTOFMEM in KallistiOS dc/asic.h. The lines are printed after
   the scene's frames, so printing does not change the frames' timing. The bin sizes and the
   spare object-buffer area are the same with or without the report.

   Build: make build/regress_dc_test.elf SH4ZAM=<checkout>
   With the overflow report: add OPB_DIAG=1 to that line. Make does not notice a change of
   OPB_DIAG, so when switching it on or off also add -W test/regress_dc_test.c.
   Two more options go in REGRESS_FLAGS, with the same -W: -DREGRESS_ONLY=torch:vhs runs only
   the named scenes (names as in the scene table, separated by colons), and -DOPB_SPARE_SETS=<n>
   sets the spare sets of tile bins (3 when not given).
   Run: start dc-tool-ip from D:\ with -t <console address> -x build\regress_dc_test.elf, and send
   its output to a log file on J:. The screenshots are
   J:\dev\kosmos-scratch\pvr-shots\regress-<scene>.raw
*/

#include <kos.h>
#include "sh4der_reset.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sh4der_pvrx.h"
#include "sh4der_sqsend.h"
#include "sh4der_netload.h"
#include "sh4der_frame.h"
#include "sh4der_glow.h"
#include "sh4der_shafts.h"
#include "sh4der_focus.h"
#include "sh4der_ca.h"
#include "sh4der_lens.h"
#include "sh4der_torch.h"
#include "sh4der_impact.h"
#include "sh4der_spark.h"
#include "sh4der_emit.h"
#include "sh4der_splash.h"
#include "sh4der_puddle.h"
#include "sh4der_trail.h"
#include "sh4der_bolt.h"
#include "sh4der_motes.h"
#include "sh4der_warp.h"
#include "sh4der_psm_a.h"
#include "sh4der_pl4nar.h"
#include "sh4der_bakeview.h"
#include "sh4der_bumplit.h"
#include "sh4der_ripple.h"
#include "sh4der_vhs.h"
#include "sh4der_depthfade.h"
#include "opb_diag.h"

#define FRAMES_PER_SCENE    120u
#define SHOT_PREFIX         "/pc/j/dev/kosmos-scratch/pvr-shots/regress-"
#define SCREEN_W            640.0f
#define SCREEN_H            480.0f
#define SCREEN_CX           (SCREEN_W * 0.5f)
#define SCREEN_CY           (SCREEN_H * 0.5f)
#define FRAME_DT_S          (1.0f / 60.0f)   /* the time one frame stands for, for the clock */
#define DRAW_Z              10.0f            /* the depth of the picture and of most overlays */
#define BG_R                0.20f
#define BG_G                0.38f
#define BG_B                0.72f
#define VERTEX_BUF_BYTES    (512 * 1024)
#define OPB_OPAQUE_BINS     PVR_BINSIZE_32
#define OPB_TRANSLUCENT_BINS PVR_BINSIZE_16
#define OPB_PUNCH_BINS      PVR_BINSIZE_8    /* the punch-through list needs bins to draw */
#ifndef OPB_SPARE_SETS
#define OPB_SPARE_SETS      3                /* spare sets of tile bins, as pvr_default_params */
#endif

/* The test picture: a light square with a dark block in front of it. */
#define PICTURE_SUN_X0      272.0f
#define PICTURE_SUN_X1      368.0f
#define PICTURE_SUN_Y0      120.0f
#define PICTURE_SUN_Y1      216.0f
#define PICTURE_BLOCK_X0    272.0f
#define PICTURE_BLOCK_X1    368.0f
#define PICTURE_BLOCK_Y0    196.0f
#define PICTURE_BLOCK_Y1    252.0f
#define PICTURE_SUN_ARGB    0xfffff0c0u
#define PICTURE_BLOCK_ARGB  0xff202020u
#define PICTURE_SUN_RGB565  0xffffu
#define PICTURE_BLOCK_RGB565 0x0000u
#define PICTURE_BG_RGB565   0x3317u
#define PICTURE_RGB565_R_MAX 31u
#define PICTURE_RGB565_G_MAX 63u
#define PICTURE_RGB565_B_MAX 31u

/* Glow, shadow shafts and focus. */
#define GLOW_NAME           "glow"
#define GLOW_STRENGTH       1.0f
#define GLOW_KEEP           128u
#define SHAFTS_NAME         "shafts"
#define SHAFTS_SU           0.5f
#define SHAFTS_SV           0.35f
#define SHAFTS_FACING       0.9f
#define SHAFTS_STRENGTH     0.5f
#define FOCUS_NAME          "focus"

/* The number of scene failures (setups, list opens and list closes) so far. */
static int failures;

/* Prints one line for a failed call and counts it. */
static void report_failure(const char *scene, const char *what) {
    printf("regress test: %s %s FAILED\n", scene, what);
    failures++;
}

/* Opens a list. Returns 1 when it is open; a failure is counted and returns 0, and then the
   caller sends nothing to that list and does not close it. */
static int open_list(const char *scene, pvr_list_t list) {
    if (pvr_list_begin(list) != 0) {
        report_failure(scene, "pvr_list_begin");
        return 0;
    }
    opb_diag_list_open((int)list);
    return 1;
}

/* Closes the list that open_list opened. */
static void close_list(const char *scene) {
    if (pvr_list_finish() != 0)
        report_failure(scene, "pvr_list_finish");
    opb_diag_list_closed();
}

/* How many times the DMA wait reads the busy bit before it gives up on a copy. */
#define REGRESS_DMA_IDLE_TRIES  2000000u
/* The bits of a texel index: one for each bit of x and of y, enough for 256 texels a side. */
#define REGRESS_TWIDDLE_BITS    8u

/* Waits for a PVR-DMA copy to stop. Returns 1 when the channel is idle. If the copy still runs
   after REGRESS_DMA_IDLE_TRIES reads of the busy bit, it is told to stop and a failure is
   reported. */
static int regress_wait_dma_idle(const char *scene) {
    unsigned tries;

    for (tries = 0u; tries < REGRESS_DMA_IDLE_TRIES; tries++) {
        if (!sh4der_pvrx_vram_download_busy())
            return 1;
    }
    sh4der_pvrx_vram_download_end();
    report_failure(scene, "read-back did not stop");
    return 0;
}

/* Spreads the low bits of v to the even bit positions: bit i of v goes to bit 2i. */
static unsigned regress_spread(unsigned v) {
    unsigned r = 0u;
    unsigned i;

    for (i = 0u; i < REGRESS_TWIDDLE_BITS; i++)
        r |= ((v >> i) & 1u) << (2u * i);
    return r;
}

/* Writes a side x side texture of 16-bit texels from in into out in the PVR's twiddled order: the
   bits of y on the even positions, the bits of x on the odd ones. This is the order the PVR's
   own 16-bit texture loader writes. */
static void regress_twiddle16(uint16_t *out, const uint16_t *in, unsigned side) {
    unsigned x;
    unsigned y;

    for (y = 0u; y < side; y++) {
        for (x = 0u; x < side; x++)
            out[regress_spread(y) | (regress_spread(x) << 1u)] = in[y * side + x];
    }
}

/* Compiles an untextured header for one list. The depth test always passes and the depth is
   written, so the order of the sends decides what is on top. */
static void compile_flat(pvr_poly_hdr_t *hdr, pvr_list_t list) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, list);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    pvr_poly_compile(hdr, &cxt);
}

/* Sends one screen quad under a compiled header, through the store queues: the header, then
   four vertices as a strip. x and y are screen pixels, z is the depth, argb the colour. */
static void send_quad(const pvr_poly_hdr_t *hdr, float x0, float y0, float x1, float y1,
                      float z, uint32_t argb) {
    uint32_t sq = sh4der_sqsend_begin();

    sq = sh4der_sqsend_hdr(sq, hdr);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, x0, y0, z, 0.0f, 0.0f, argb);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, x1, y0, z, 0.0f, 0.0f, argb);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, x0, y1, z, 0.0f, 0.0f, argb);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX_EOL, x1, y1, z, 0.0f, 0.0f, argb);
    sh4der_sqsend_end(sq);
}

/* The sum of the six TA error events in one reading. */
static uint32_t ta_total(const sh4der_pvrx_ta_t *t) {
    uint32_t sum = 0u;
    unsigned i;

    for (i = 0u; i < SH4DER_PVRX_TA_EVENTS; i++)
        sum += t->n[i];
    return sum;
}

/* The test picture's headers, compiled once for the opaque list. */
static pvr_poly_hdr_t picture_sun_hdr;
static pvr_poly_hdr_t picture_block_hdr;

/* Compiles the test picture's headers. Call it in each scene's setup. */
static void picture_setup(void) {
    compile_flat(&picture_sun_hdr, PVR_LIST_OP_POLY);
    compile_flat(&picture_block_hdr, PVR_LIST_OP_POLY);
}

/* Draws the test picture in its own opaque list, inside the scene. */
static void picture_draw(const char *scene) {
    if (!open_list(scene, PVR_LIST_OP_POLY))
        return;
    send_quad(&picture_sun_hdr, PICTURE_SUN_X0, PICTURE_SUN_Y0, PICTURE_SUN_X1,
              PICTURE_SUN_Y1, DRAW_Z, PICTURE_SUN_ARGB);
    send_quad(&picture_block_hdr, PICTURE_BLOCK_X0, PICTURE_BLOCK_Y0, PICTURE_BLOCK_X1,
              PICTURE_BLOCK_Y1, DRAW_Z, PICTURE_BLOCK_ARGB);
    close_list(scene);
}

/* ---- The picture as 16-bit RGB565 inputs for the glow, shafts and focus scenes ---- */

static sh4der_glow_t glow;
static sh4der_shafts_gpu_t shafts;
static sh4der_focus_gpu_t focus;
static sh4der_focus_mask_t focus_mask;
static uint16_t glow_grid[SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y];
static uint16_t raw_grid[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y];
static uint16_t shade_map[SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H] __attribute__((aligned(32)));
static uint16_t blurred[SH4DER_FOCUS_TEX_W * SH4DER_FOCUS_TEX_H] __attribute__((aligned(32)));
static int shafts_drawn;

/* The colour of the test picture at screen pixel (px, py). */
static uint16_t picture_at(int px, int py) {
    if (px >= PICTURE_BLOCK_X0 && px < PICTURE_BLOCK_X1 && py >= PICTURE_BLOCK_Y0 &&
        py < PICTURE_BLOCK_Y1)
        return PICTURE_BLOCK_RGB565;
    if (px >= PICTURE_SUN_X0 && px < PICTURE_SUN_X1 && py >= PICTURE_SUN_Y0 &&
        py < PICTURE_SUN_Y1)
        return PICTURE_SUN_RGB565;
    return PICTURE_BG_RGB565;
}

/* The colour of one cell of a grid of cols x rows cells over the screen, at the cell's centre. */
static uint16_t cell_at(int x, int y, int cols, int rows) {
    const int px = (int)(((float)x + 0.5f) * SCREEN_W / (float)cols);
    const int py = (int)(((float)y + 0.5f) * SCREEN_H / (float)rows);

    return picture_at(px, py);
}

/* Fills the glow grid, the raw grid and the focus input from the test picture. */
static void fill_inputs(void) {
    int x;
    int y;

    for (y = 0; y < SH4DER_GLOW_GRID_Y; y++) {
        for (x = 0; x < SH4DER_GLOW_GRID_X; x++)
            glow_grid[y * SH4DER_GLOW_GRID_X + x] =
                cell_at(x, y, SH4DER_GLOW_GRID_X, SH4DER_GLOW_GRID_Y);
    }
    for (y = 0; y < SH4DER_FRAME_GRID_Y; y++) {
        for (x = 0; x < SH4DER_FRAME_GRID_X; x++)
            raw_grid[y * SH4DER_FRAME_GRID_X + x] =
                cell_at(x, y, SH4DER_FRAME_GRID_X, SH4DER_FRAME_GRID_Y);
    }
    for (y = 0; y < SH4DER_FOCUS_TEX_H; y++) {
        for (x = 0; x < SH4DER_FOCUS_TEX_W; x++) {
            const int sx = x < SH4DER_FOCUS_SRC_W ? x : SH4DER_FOCUS_SRC_W - 1;
            const int sy = y < SH4DER_FOCUS_SRC_H ? y : SH4DER_FOCUS_SRC_H - 1;

            blurred[y * SH4DER_FOCUS_TEX_W + x] =
                cell_at(sx, sy, SH4DER_FOCUS_SRC_W, SH4DER_FOCUS_SRC_H);
        }
    }
}

/* ---- Scene: glow ---- */

static int glow_setup(void) {
    fill_inputs();
    if (sh4der_glow_init(&glow) == 0) {
        report_failure(GLOW_NAME, "init");
        return 0;
    }
    glow.keep = GLOW_KEEP;
    picture_setup();
    return 1;
}

static int glow_frame(unsigned frame) {
    (void)frame;
    sh4der_glow_upload(&glow, glow_grid, NULL);
    sh4der_pvrx_scene_begin();
    picture_draw(GLOW_NAME);
    if (open_list(GLOW_NAME, PVR_LIST_TR_POLY)) {
        sh4der_glow_draw_halo(&glow, 0.0f, 0.0f, SCREEN_W, SCREEN_H, DRAW_Z, GLOW_STRENGTH,
                              SH4DER_GLOW_RADIUS, 0.0f);
        close_list(GLOW_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void glow_teardown(void) {
    sh4der_glow_free(&glow);
}

/* ---- Scene: shafts ---- */

static int shafts_setup(void) {
    fill_inputs();
    if (sh4der_shafts_init(&shafts) != 0) {
        report_failure(SHAFTS_NAME, "init");
        return 0;
    }
    sh4der_shafts_clear(shade_map, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);
    picture_setup();
    return 1;
}

static int shafts_frame(unsigned frame) {
    const float toward = sh4der_shafts_toward(SHAFTS_FACING);
    const float depth = sh4der_shafts_depth(SHAFTS_STRENGTH, toward);

    (void)frame;
    sh4der_shafts_map(shade_map, SH4DER_GLOW_TEX_W, raw_grid, SHAFTS_SU, SHAFTS_SV, depth);
    shafts_drawn = sh4der_shafts_upload(&shafts, shade_map) == 0;
    sh4der_pvrx_scene_begin();
    picture_draw(SHAFTS_NAME);
    if (shafts_drawn && open_list(SHAFTS_NAME, PVR_LIST_TR_POLY)) {
        sh4der_shafts_draw(&shafts, SHAFTS_SU, SHAFTS_SV, sh4der_shafts_scale(SHAFTS_STRENGTH),
                           SCREEN_W, SCREEN_H, DRAW_Z);
        close_list(SHAFTS_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void shafts_teardown(void) {
    sh4der_shafts_shutdown(&shafts);
}

/* ---- Scene: focus ---- */

static int focus_setup(void) {
    fill_inputs();
    if (sh4der_focus_init(&focus) != 0) {
        report_failure(FOCUS_NAME, "init");
        return 0;
    }
    sh4der_focus_mask_default(&focus_mask, SH4DER_FOCUS_DISC);
    picture_setup();
    return 1;
}

static int focus_frame(unsigned frame) {
    (void)frame;
    sh4der_focus_upload(&focus, blurred);
    sh4der_pvrx_scene_begin();
    picture_draw(FOCUS_NAME);
    if (open_list(FOCUS_NAME, PVR_LIST_TR_POLY)) {
        sh4der_focus_submit(&focus, &focus_mask, DRAW_Z);
        close_list(FOCUS_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void focus_teardown(void) {
    if (focus.tex) {
        pvr_mem_free(focus.tex);
        focus.tex = NULL;
    }
}

/* ---- The scenes of the other parts follow below this line ---- */
/* ---- Scene: ca (chromatic aberration through the frame texture) ---- */

#define CA_NAME             "ca"
#define CA_HALF             0       /* 0: a full size 640 x 480 frame texture */
#define CA_TEXTURES         1u      /* one frame texture is enough: no temporal blend */
#define CA_TEXTURE_INDEX    0u
#define CA_STRENGTH         1.0f

static sh4der_ca_gpu_t ca_gpu;

static int ca_setup(void) {
    if (!sh4der_ca_setup(&ca_gpu, CA_HALF, CA_TEXTURES)) {
        report_failure(CA_NAME, "setup (video memory short)");
        printf("regress test: ca short by %u KB\n", ca_gpu.short_kb);
        return 0;
    }
    picture_setup();
    return 1;
}

/* Draws one colour channel of the frame texture over the screen. */
static void ca_channel(int chan, float z) {
    sh4der_ca_channel(&ca_gpu, CA_TEXTURE_INDEX, chan, CA_STRENGTH, SCREEN_W, SCREEN_H, z);
}

static int ca_frame(unsigned frame) {
    (void)frame;
    if (sh4der_ca_begin(&ca_gpu, CA_TEXTURE_INDEX) != 0)
        return 0;
    sh4der_pvrx_scene_begun();
    picture_draw(CA_NAME);
    sh4der_pvrx_scene_finish();

    sh4der_pvrx_scene_begin();
    if (open_list(CA_NAME, PVR_LIST_OP_POLY)) {
        ca_channel(SH4DER_CA_GREEN, DRAW_Z);
        close_list(CA_NAME);
    }
    if (open_list(CA_NAME, PVR_LIST_TR_POLY)) {
        ca_channel(SH4DER_CA_RED, DRAW_Z);
        ca_channel(SH4DER_CA_BLUE, DRAW_Z);
        close_list(CA_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void ca_teardown(void) {
    sh4der_ca_shutdown(&ca_gpu);
}

/* ---- Scene: lens (vignette, grain, damage wedges, flash) ---- */

#define LENS_NAME           "lens"
#define LENS_HIT_RIGHT      1.0f    /* the hit comes from the right and a little ahead */
#define LENS_HIT_FWD        0.3f
#define LENS_HIT_REPEAT     60u     /* frames between hits, so one is live at the end */
#define LENS_FLASH_FRAME    116u    /* the frame that fires the flash */
#define LENS_FLASH_PEAK     0.35f
#define LENS_FLASH_ADDITIVE 0
#define LENS_FLASH_R        0.60f
#define LENS_FLASH_G        0.80f
#define LENS_FLASH_B        1.00f

static sh4der_lens_hit_t lens_hits[SH4DER_LENS_HIT_MAX];
static sh4der_lens_flash_t lens_flash;
static const float lens_flash_rgb[3] = { LENS_FLASH_R, LENS_FLASH_G, LENS_FLASH_B };

static int lens_setup(void) {
    unsigned i;

    for (i = 0u; i < SH4DER_LENS_HIT_MAX; i++) {
        lens_hits[i].dx = 0.0f;
        lens_hits[i].dy = 0.0f;
        lens_hits[i].age = 0.0f;
        lens_hits[i].on = 0;
    }
    lens_flash.level = 0.0f;
    lens_flash.target = 0.0f;
    if (!sh4der_lens_init()) {
        report_failure(LENS_NAME, "init");
        return 0;
    }
    if (!sh4der_lens_ready())
        report_failure(LENS_NAME, "grain tile missing");
    if (!sh4der_lens_vignette_setup(SCREEN_W, SCREEN_H)) {
        report_failure(LENS_NAME, "vignette setup");
        return 0;
    }
    sh4der_lens_hit_add(lens_hits, SH4DER_LENS_HIT_MAX, LENS_HIT_RIGHT, LENS_HIT_FWD);
    picture_setup();
    return 1;
}

/* Fires the hit and the flash on their frames, then ages both. */
static void lens_update(unsigned frame) {
    if (frame > 0u && frame % LENS_HIT_REPEAT == 0u)
        sh4der_lens_hit_add(lens_hits, SH4DER_LENS_HIT_MAX, LENS_HIT_RIGHT, LENS_HIT_FWD);
    if (frame == LENS_FLASH_FRAME)
        sh4der_lens_flash_hit(&lens_flash, LENS_FLASH_PEAK);
    sh4der_lens_hit_tick(lens_hits, SH4DER_LENS_HIT_MAX, FRAME_DT_S);
    sh4der_lens_flash_step(&lens_flash, FRAME_DT_S);
}

static int lens_frame(unsigned frame) {
    lens_update(frame);
    sh4der_pvrx_scene_begin();
    picture_draw(LENS_NAME);
    if (open_list(LENS_NAME, PVR_LIST_TR_POLY)) {
        sh4der_lens_vignette_draw();
        sh4der_lens_grain(frame, SCREEN_W, SCREEN_H);
        sh4der_lens_hits_draw(lens_hits, SH4DER_LENS_HIT_MAX, SCREEN_W, SCREEN_H);
        sh4der_lens_flash_draw(&lens_flash, lens_flash_rgb, LENS_FLASH_ADDITIVE, SCREEN_W,
                               SCREEN_H);
        close_list(LENS_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

/* The grain tile (64 x 64 ARGB4444, 8 KB of video memory) is not freed here. sh4der_lens_forget
   has no free call for it, so the tile stays allocated for the rest of the run. */
static void lens_teardown(void) {
    sh4der_lens_forget();
}

/* ---- Scene: torch (flashlight carve and boost layers) ---- */

#define TORCH_NAME          "torch"
#define TORCH_Z             420.0f  /* translucent sort depth, under the lens overlays at 430 */
#define TORCH_BOOST_LIFT    2.0f    /* the boost sorts nearer than the carve */
#define TORCH_COS2          0.8597f /* cosine squared of the beam's half angle, about 22 degrees */
#define TORCH_FOCAL_PX      480.0f
#define TORCH_POWER         1.0f
#define TORCH_CARVE_K       1.0f

static pvr_poly_hdr_t torch_hdr[2];
static sh4der_torch_vert_t torch_carve[SH4DER_TORCH_VERTS];
static sh4der_torch_vert_t torch_boost[SH4DER_TORCH_VERTS];
static float torch_rx;
static float torch_ry;

static int torch_setup(void) {
    const float tan_r = sh4der_torch_tan_of_cos2(TORCH_COS2);

    sh4der_torch_headers(torch_hdr);
    sh4der_torch_radii(TORCH_FOCAL_PX, TORCH_FOCAL_PX, tan_r, &torch_rx, &torch_ry);
    picture_setup();
    return 1;
}

static int torch_frame(unsigned frame) {
    unsigned nb;
    unsigned nc;

    (void)frame;
    nb = sh4der_torch_boost_mesh(torch_boost, SCREEN_CX, SCREEN_CY, torch_rx, torch_ry,
                                 TORCH_POWER);
    nc = sh4der_torch_carve_mesh(torch_carve, SCREEN_CX, SCREEN_CY, torch_rx, torch_ry,
                                 TORCH_CARVE_K);
    sh4der_pvrx_scene_begin();
    picture_draw(TORCH_NAME);
    if (open_list(TORCH_NAME, PVR_LIST_TR_POLY)) {
        sh4der_torch_draw(&torch_hdr[0], torch_carve, nc, TORCH_Z);
        sh4der_torch_draw(&torch_hdr[1], torch_boost, nb, TORCH_Z + TORCH_BOOST_LIFT);
        close_list(TORCH_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void torch_teardown(void) {
    /* Nothing is held in video memory. */
}

/* ---- Scene: impact (a rocket hit and a bullet hit on the ground) ---- */

#define IMPACT_NAME         "impact"
#define IMPACT_SHEET_BYTES  (SH4DER_IMPACT_SHEET * SH4DER_IMPACT_SHEET * 2u)
#define IMPACT_FOCAL_PX     500.0f
#define IMPACT_NEAR_Z       0.1f
#define IMPACT_EYE_Y        1.5f
#define IMPACT_EYE_Z        (-5.0f)
#define IMPACT_ROCKET_X     (-1.0f)
#define IMPACT_ROCKET_Z     6.0f
#define IMPACT_BULLET_X     1.5f
#define IMPACT_BULLET_Z     3.0f
#define IMPACT_MIN_PX       1.0f
#define IMPACT_INSET        0.0f

static sh4der_impact_t impact_state;
static sh4der_spark_view_t impact_view;
static sh4der_impact_budget_t impact_budget;
static sh4der_spark_screen_t impact_screen;
static pvr_ptr_t impact_sheet;

/* A fixed camera looking along +z, a little above the ground. */
static void impact_view_fill(void) {
    impact_view.right[0] = 1.0f;
    impact_view.right[1] = 0.0f;
    impact_view.right[2] = 0.0f;
    impact_view.up[0] = 0.0f;
    impact_view.up[1] = 1.0f;
    impact_view.up[2] = 0.0f;
    impact_view.fwd[0] = 0.0f;
    impact_view.fwd[1] = 0.0f;
    impact_view.fwd[2] = 1.0f;
    impact_view.eye[0] = 0.0f;
    impact_view.eye[1] = IMPACT_EYE_Y;
    impact_view.eye[2] = IMPACT_EYE_Z;
    impact_view.near_z = IMPACT_NEAR_Z;
    impact_view.focal_px = IMPACT_FOCAL_PX;
    impact_view.min_px = IMPACT_MIN_PX;
    impact_view.inset = IMPACT_INSET;
    impact_view.cols = 1u;
    impact_view.rows = 1u;
}

static int impact_setup(void) {
    impact_sheet = pvr_mem_malloc(IMPACT_SHEET_BYTES);
    if (!impact_sheet) {
        report_failure(IMPACT_NAME, "sheet memory");
        return 0;
    }
    if (!sh4der_impact_init(impact_sheet)) {
        report_failure(IMPACT_NAME, "init");
        return 0;
    }
    sh4der_impact_reset(&impact_state);
    sh4der_impact_spawn(&impact_state, SH4DER_IMPACT_ROCKET, IMPACT_ROCKET_X, 0.0f,
                        IMPACT_ROCKET_Z);
    sh4der_impact_spawn(&impact_state, SH4DER_IMPACT_BULLET, IMPACT_BULLET_X, 0.0f,
                        IMPACT_BULLET_Z);
    impact_view_fill();
    impact_screen = sh4der_spark_screen_make(SCREEN_CX, SCREEN_CY, IMPACT_FOCAL_PX);
    picture_setup();
    return 1;
}

static int impact_frame(unsigned frame) {
    (void)frame;
    sh4der_impact_step(&impact_state, FRAME_DT_S);
    sh4der_impact_budget_init(&impact_budget, &impact_state);
    sh4der_pvrx_scene_begin();
    picture_draw(IMPACT_NAME);
    if (open_list(IMPACT_NAME, PVR_LIST_TR_POLY)) {
        sh4der_impact_draw_tr(&impact_state, &impact_view, &impact_screen, &impact_budget);
        close_list(IMPACT_NAME);
    }
    if (open_list(IMPACT_NAME, PVR_LIST_PT_POLY)) {
        sh4der_impact_draw_pt(&impact_state, &impact_view, &impact_screen, &impact_budget);
        close_list(IMPACT_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void impact_teardown(void) {
    if (impact_sheet) {
        pvr_mem_free(impact_sheet);
        impact_sheet = NULL;
    }
}
/* ---- Scene: spark ---- */

#define SPARK_NAME          "spark"
#define SPARK_ATLAS_SIDE    8
#define SPARK_ATLAS_TEXEL   0xffffu          /* one solid RGB565 colour */
#define SPARK_SPAWN_PERIOD  30u              /* frames between two sets of sparks */
#define SPARK_LIFE_S        1.0f
#define SPARK_FOCAL_PX      500.0f
#define SPARK_NEAR_Z        0.1f
#define SPARK_DEPTH         6.0f             /* where the sparks sit in front of the camera */
#define SPARK_FLASH_HALF    0.45f
#define SPARK_FLASH_SPIN    0.4f
#define SPARK_FLASH_Y       -1.3f
#define SPARK_FLASH_X       2.0f
#define SPARK_FLASH_ARGB    0xffffc040u
#define SPARK_STREAK_WIDTH  0.06f
#define SPARK_STREAK_ARGB   0xff60d0ffu
#define SPARK_STREAK_DROP   0.8f
#define SPARK_STREAK_SPAN   1.0f
#define SPARK_VEL_X         0.5f
#define SPARK_VEL_Y         0.6f
#define SPARK_GRAVITY_Y     -2.0f
#define SPARK_CELL          0u

static uint16_t spark_texels[SPARK_ATLAS_SIDE * SPARK_ATLAS_SIDE] __attribute__((aligned(32)));
static uint16_t spark_twiddled[SPARK_ATLAS_SIDE * SPARK_ATLAS_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t spark_tex;
static sh4der_spark_pool_t spark_pool;
static sh4der_spark_screen_t spark_screen;
static const float spark_gravity[3] = { 0.0f, SPARK_GRAVITY_Y, 0.0f };
static const sh4der_spark_view_t spark_view = {
    .right = { 1.0f, 0.0f, 0.0f },
    .up = { 0.0f, 1.0f, 0.0f },
    .fwd = { 0.0f, 0.0f, 1.0f },
    .eye = { 0.0f, 0.0f, 0.0f },
    .near_z = SPARK_NEAR_Z,
    .focal_px = SPARK_FOCAL_PX,
    .min_px = SH4DER_SPARK_MIN_PX,
    .inset = SH4DER_SPARK_INSET,
    .cols = 1,
    .rows = 1,
};

/* Fills the atlas with one colour, twiddles it and copies it into video memory by PVR DMA.
   Returns 0 when the copy is refused. */
static int spark_load_atlas(void) {
    unsigned i;

    for (i = 0; i < (unsigned)(SPARK_ATLAS_SIDE * SPARK_ATLAS_SIDE); i++)
        spark_texels[i] = SPARK_ATLAS_TEXEL;
    regress_twiddle16(spark_twiddled, spark_texels, SPARK_ATLAS_SIDE);
    return sh4der_pvrx_txr_upload(spark_tex, spark_twiddled, sizeof(spark_twiddled)) == 0;
}

/* Starts three flashes and one streak at fixed places below the test picture. */
static void spark_spawn(void) {
    const float flash_a[3] = { -SPARK_FLASH_X, SPARK_FLASH_Y, SPARK_DEPTH };
    const float flash_b[3] = { 0.0f, SPARK_FLASH_Y, SPARK_DEPTH };
    const float flash_c[3] = { SPARK_FLASH_X, SPARK_FLASH_Y, SPARK_DEPTH };
    const float tail[3] = { -SPARK_STREAK_SPAN, SPARK_FLASH_Y + SPARK_STREAK_DROP, SPARK_DEPTH };
    const float head[3] = { SPARK_STREAK_SPAN, SPARK_FLASH_Y + SPARK_STREAK_DROP, SPARK_DEPTH };
    const float vel[3] = { SPARK_VEL_X, SPARK_VEL_Y, 0.0f };

    sh4der_spark_billboard(&spark_pool, flash_a, SPARK_FLASH_HALF, 0.0f, SPARK_FLASH_ARGB,
                           SPARK_LIFE_S, SPARK_CELL, SH4DER_SPARK_KEEP);
    sh4der_spark_billboard(&spark_pool, flash_b, SPARK_FLASH_HALF, SPARK_FLASH_SPIN,
                           SPARK_FLASH_ARGB, SPARK_LIFE_S, SPARK_CELL, SH4DER_SPARK_KEEP);
    sh4der_spark_billboard(&spark_pool, flash_c, SPARK_FLASH_HALF, 0.0f, SPARK_FLASH_ARGB,
                           SPARK_LIFE_S, SPARK_CELL, 0u);
    sh4der_spark_streak(&spark_pool, tail, head, vel, SPARK_STREAK_WIDTH, SPARK_STREAK_ARGB,
                        SPARK_LIFE_S, SPARK_CELL,
                        SH4DER_SPARK_TAIL0 | SH4DER_SPARK_GRAVITY);
}

static void spark_teardown(void);

static int spark_setup(void) {
    spark_tex = pvr_mem_malloc(sizeof(spark_texels));
    if (spark_tex == NULL) {
        report_failure(SPARK_NAME, "pvr_mem_malloc");
        return 0;
    }
    if (!spark_load_atlas()) {
        report_failure(SPARK_NAME, "texture upload refused");
        spark_teardown();
        return 0;
    }
    if (sh4der_spark_init(spark_tex, SPARK_ATLAS_SIDE, SPARK_ATLAS_SIDE,
                          PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED) == 0) {
        report_failure(SPARK_NAME, "init");
        return 0;
    }
    sh4der_spark_reset(&spark_pool);
    spark_screen = sh4der_spark_screen_make(SCREEN_CX, SCREEN_CY, SPARK_FOCAL_PX);
    picture_setup();
    return 1;
}

static int spark_frame(unsigned frame) {
    if (frame % SPARK_SPAWN_PERIOD == 0u)
        spark_spawn();
    sh4der_spark_update(&spark_pool, FRAME_DT_S, spark_gravity);
    sh4der_pvrx_scene_begin();
    picture_draw(SPARK_NAME);
    if (open_list(SPARK_NAME, PVR_LIST_TR_POLY)) {
        sh4der_spark_draw(&spark_pool, &spark_view, &spark_screen);
        close_list(SPARK_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void spark_teardown(void) {
    if (spark_tex != NULL) {
        pvr_mem_free(spark_tex);
        spark_tex = NULL;
    }
}

/* ---- Scene: emit ---- */

#define EMIT_NAME           "emit"
#define EMIT_SEED           7
#define EMIT_WEIGHT         1.0f
#define EMIT_EYE_X          0.0f
#define EMIT_EYE_Y          1.6f
#define EMIT_EYE_Z          0.0f
#define EMIT_YAW            0.0f
#define EMIT_PITCH          -0.15f
#define EMIT_FOV_Y          1.0f
#define EMIT_SCREEN_W       ((int)SCREEN_W)
#define EMIT_SCREEN_H       ((int)SCREEN_H)
#define EMIT_BOX_INDEX      0
#define EMIT_BOX_HALF_X     20.0f
#define EMIT_BOX_HALF_Y     3.0f             /* the box stands on the ground at y = 0 */
#define EMIT_BOX_HALF_Z     20.0f
#define EMIT_BOX_FEATHER    2.0f
#define EMIT_BOX_WEIGHT     1.0f
#define EMIT_BOX_DRY        0

static sh4der_emit_t emit_rain;
static sh4der_fxworld_t emit_world;

/* Sets the one wet box that covers the view. Returns 1 when the world took it. */
static int emit_box(sh4der_fxworld_t *world) {
    return sh4der_fx_volume(world, EMIT_BOX_INDEX, 0.0f, EMIT_BOX_HALF_Y, 0.0f, EMIT_BOX_HALF_X,
                            EMIT_BOX_HALF_Y, EMIT_BOX_HALF_Z, EMIT_BOX_FEATHER, EMIT_BOX_WEIGHT,
                            EMIT_BOX_DRY);
}

static int emit_setup(void) {
    sh4der_emit_init(&emit_rain, EMIT_SEED);
    if (sh4der_emit_preset(&emit_rain, SH4DER_EMIT_RAIN) == 0) {
        report_failure(EMIT_NAME, "preset");
        return 0;
    }
    if (sh4der_emit_setup(&emit_rain) == 0) {
        report_failure(EMIT_NAME, "setup");
        return 0;
    }
    sh4der_fx_init(&emit_world, EMIT_SEED);
    if (emit_box(&emit_world) == 0) {
        report_failure(EMIT_NAME, "volume");
        return 0;
    }
    picture_setup();
    return 1;
}

static int emit_frame(unsigned frame) {
    (void)frame;
    if (sh4der_fx_camera(&emit_world, EMIT_EYE_X, EMIT_EYE_Y, EMIT_EYE_Z, EMIT_YAW, EMIT_PITCH,
                         EMIT_FOV_Y, EMIT_SCREEN_W, EMIT_SCREEN_H) == 0)
        return 0;
    sh4der_fx_step(&emit_world, FRAME_DT_S);
    sh4der_pvrx_scene_begin();
    picture_draw(EMIT_NAME);
    if (open_list(EMIT_NAME, PVR_LIST_TR_POLY)) {
        sh4der_emit_draw(&emit_rain, &emit_world, SH4DER_EMIT_TRI, EMIT_WEIGHT);
        close_list(EMIT_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void emit_teardown(void) {
    sh4der_emit_free(&emit_rain);
}

/* ---- Scene: splash ---- */

#define SPLASH_NAME         "splash"
#define SPLASH_SEED         11
#define SPLASH_WEIGHT       1.0f
#define SPLASH_EYE_X        0.0f
#define SPLASH_EYE_Y        1.6f
#define SPLASH_EYE_Z        0.0f
#define SPLASH_YAW          0.0f
#define SPLASH_PITCH        -0.45f           /* looks down so the ground fills the lower view */
#define SPLASH_FOV_Y        1.0f
#define SPLASH_SCREEN_W     ((int)SCREEN_W)
#define SPLASH_SCREEN_H     ((int)SCREEN_H)
#define SPLASH_BOX_INDEX    0
#define SPLASH_BOX_HALF_X   20.0f
#define SPLASH_BOX_HALF_Y   3.0f
#define SPLASH_BOX_HALF_Z   20.0f
#define SPLASH_BOX_FEATHER  2.0f
#define SPLASH_BOX_WEIGHT   1.0f
#define SPLASH_BOX_DRY      0

static sh4der_emit_t splash_rain;
static sh4der_fxworld_t splash_world;
static sh4der_splash_t splash_fx;

static int splash_setup(void) {
    sh4der_emit_init(&splash_rain, SPLASH_SEED);
    if (sh4der_emit_preset(&splash_rain, SH4DER_EMIT_RAIN) == 0) {
        report_failure(SPLASH_NAME, "preset");
        return 0;
    }
    if (sh4der_emit_setup(&splash_rain) == 0) {
        report_failure(SPLASH_NAME, "emit setup");
        return 0;
    }
    sh4der_splash_init(&splash_fx, SPLASH_SEED);
    if (sh4der_splash_setup(&splash_fx) == 0) {
        report_failure(SPLASH_NAME, "setup");
        return 0;
    }
    sh4der_fx_init(&splash_world, SPLASH_SEED);
    if (sh4der_fx_volume(&splash_world, SPLASH_BOX_INDEX, 0.0f, SPLASH_BOX_HALF_Y, 0.0f,
                         SPLASH_BOX_HALF_X, SPLASH_BOX_HALF_Y, SPLASH_BOX_HALF_Z,
                         SPLASH_BOX_FEATHER, SPLASH_BOX_WEIGHT, SPLASH_BOX_DRY) == 0) {
        report_failure(SPLASH_NAME, "volume");
        return 0;
    }
    picture_setup();
    return 1;
}

static int splash_frame(unsigned frame) {
    (void)frame;
    if (sh4der_fx_camera(&splash_world, SPLASH_EYE_X, SPLASH_EYE_Y, SPLASH_EYE_Z, SPLASH_YAW,
                         SPLASH_PITCH, SPLASH_FOV_Y, SPLASH_SCREEN_W, SPLASH_SCREEN_H) == 0)
        return 0;
    sh4der_fx_step(&splash_world, FRAME_DT_S);
    sh4der_pvrx_scene_begin();
    picture_draw(SPLASH_NAME);
    if (open_list(SPLASH_NAME, PVR_LIST_TR_POLY)) {
        sh4der_emit_draw(&splash_rain, &splash_world, SH4DER_EMIT_TRI, SPLASH_WEIGHT);
        sh4der_splash_draw(&splash_fx, &splash_rain, &splash_world, SPLASH_WEIGHT);
        close_list(SPLASH_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void splash_teardown(void) {
    sh4der_splash_free(&splash_fx);
    sh4der_emit_free(&splash_rain);
}

/* ---- Scene: puddle ---- */

#define PUDDLE_NAME         "puddle"
#define PUDDLE_SEED         13
#define PUDDLE_WEIGHT       1.0f
#define PUDDLE_RAIN         1.0f             /* the rain's weight for the wetness */
#define PUDDLE_PRESTEPS     300u             /* steps of SH4DER_FX_DT_MAX that fill the puddles */
#define PUDDLE_EYE_X        0.0f
#define PUDDLE_EYE_Y        1.6f
#define PUDDLE_EYE_Z        0.0f
#define PUDDLE_YAW          0.0f
#define PUDDLE_PITCH        -0.45f
#define PUDDLE_FOV_Y        1.0f
#define PUDDLE_SCREEN_W     ((int)SCREEN_W)
#define PUDDLE_SCREEN_H     ((int)SCREEN_H)
#define PUDDLE_BOX_INDEX    0
#define PUDDLE_BOX_HALF_X   20.0f
#define PUDDLE_BOX_HALF_Y   3.0f
#define PUDDLE_BOX_HALF_Z   20.0f
#define PUDDLE_BOX_FEATHER  2.0f
#define PUDDLE_BOX_WEIGHT   1.0f
#define PUDDLE_BOX_DRY      0
#define PUDDLE_SHARE        0.6f
#define PUDDLE_SIZE         1.2f
#define PUDDLE_RING_SIZE    0.2f
#define PUDDLE_RING_ALPHA   0.4f

static sh4der_splash_t puddle_atlas;
static sh4der_puddle_t puddle_fx;
static sh4der_fxworld_t puddle_world;

/* Steps the wetness and the world clock until the puddles are full. */
static void puddle_fill(void) {
    unsigned i;

    for (i = 0u; i < PUDDLE_PRESTEPS; i++) {
        sh4der_puddle_step(&puddle_fx, &puddle_world, PUDDLE_RAIN, SH4DER_FX_DT_MAX);
        sh4der_fx_step(&puddle_world, SH4DER_FX_DT_MAX);
    }
}

static int puddle_setup(void) {
    sh4der_splash_init(&puddle_atlas, PUDDLE_SEED);
    if (sh4der_splash_setup(&puddle_atlas) == 0) {
        report_failure(PUDDLE_NAME, "atlas");
        return 0;
    }
    sh4der_puddle_init(&puddle_fx, PUDDLE_SEED);
    sh4der_puddle_shape(&puddle_fx, PUDDLE_SHARE, PUDDLE_SIZE, PUDDLE_RING_SIZE,
                        PUDDLE_RING_ALPHA);
    if (sh4der_puddle_setup(&puddle_fx, &puddle_atlas) == 0) {
        report_failure(PUDDLE_NAME, "setup");
        return 0;
    }
    sh4der_fx_init(&puddle_world, PUDDLE_SEED);
    if (sh4der_fx_volume(&puddle_world, PUDDLE_BOX_INDEX, 0.0f, PUDDLE_BOX_HALF_Y, 0.0f,
                         PUDDLE_BOX_HALF_X, PUDDLE_BOX_HALF_Y, PUDDLE_BOX_HALF_Z,
                         PUDDLE_BOX_FEATHER, PUDDLE_BOX_WEIGHT, PUDDLE_BOX_DRY) == 0) {
        report_failure(PUDDLE_NAME, "volume");
        return 0;
    }
    puddle_fill();
    picture_setup();
    return 1;
}

static int puddle_frame(unsigned frame) {
    (void)frame;
    if (sh4der_fx_camera(&puddle_world, PUDDLE_EYE_X, PUDDLE_EYE_Y, PUDDLE_EYE_Z, PUDDLE_YAW,
                         PUDDLE_PITCH, PUDDLE_FOV_Y, PUDDLE_SCREEN_W, PUDDLE_SCREEN_H) == 0)
        return 0;
    sh4der_fx_step(&puddle_world, FRAME_DT_S);
    sh4der_puddle_step(&puddle_fx, &puddle_world, PUDDLE_RAIN, FRAME_DT_S);
    sh4der_pvrx_scene_begin();
    picture_draw(PUDDLE_NAME);
    if (open_list(PUDDLE_NAME, PVR_LIST_TR_POLY)) {
        sh4der_puddle_draw(&puddle_fx, NULL, &puddle_world, PUDDLE_WEIGHT);
        close_list(PUDDLE_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void puddle_teardown(void) {
    sh4der_puddle_free(&puddle_fx);
    sh4der_splash_free(&puddle_atlas);
}

/* ---- Scene: bolt ---- */

#define BOLT_NAME           "bolt"
#define BOLT_SEED           17u
#define BOLT_STRANDS        4u
#define BOLT_FOCAL_PX       500.0f
#define BOLT_NEAR_Z         0.1f
#define BOLT_DEPTH          6.0f
#define BOLT_ROOT_Y         2.0f
#define BOLT_LENGTH         3.5f
#define BOLT_X_FAR          2.5f
#define BOLT_X_NEAR         1.5f

static sh4der_bolt_t bolt_state;
static sh4der_bolt_params_t bolt_params;
static sh4der_bolt_anchor_t bolt_anchors[BOLT_STRANDS];
static sh4der_spark_screen_t bolt_screen;
static const sh4der_spark_view_t bolt_view = {
    .right = { 1.0f, 0.0f, 0.0f },
    .up = { 0.0f, 1.0f, 0.0f },
    .fwd = { 0.0f, 0.0f, 1.0f },
    .eye = { 0.0f, 0.0f, 0.0f },
    .near_z = BOLT_NEAR_Z,
    .focal_px = BOLT_FOCAL_PX,
    .min_px = SH4DER_SPARK_MIN_PX,
    .inset = SH4DER_SPARK_INSET,
    .cols = 1,
    .rows = 1,
};

/* Puts strand i at x, pointing straight down. */
static void bolt_anchor_set(unsigned i, float x) {
    bolt_anchors[i].root[0] = x;
    bolt_anchors[i].root[1] = BOLT_ROOT_Y;
    bolt_anchors[i].root[2] = BOLT_DEPTH;
    bolt_anchors[i].dir[0] = 0.0f;
    bolt_anchors[i].dir[1] = -1.0f;
    bolt_anchors[i].dir[2] = 0.0f;
    bolt_anchors[i].length = BOLT_LENGTH;
}

static int bolt_setup(void) {
    if (sh4der_bolt_init_draw() == 0) {
        report_failure(BOLT_NAME, "init_draw");
        return 0;
    }
    sh4der_bolt_params_default(&bolt_params);
    bolt_params.strands = BOLT_STRANDS;
    bolt_anchor_set(0u, -BOLT_X_FAR);
    bolt_anchor_set(1u, -BOLT_X_NEAR);
    bolt_anchor_set(2u, BOLT_X_NEAR);
    bolt_anchor_set(3u, BOLT_X_FAR);
    if (sh4der_bolt_init(&bolt_state, &bolt_params, bolt_anchors, BOLT_SEED) == 0) {
        report_failure(BOLT_NAME, "init");
        return 0;
    }
    bolt_screen = sh4der_spark_screen_make(SCREEN_CX, SCREEN_CY, BOLT_FOCAL_PX);
    picture_setup();
    return 1;
}

static int bolt_frame(unsigned frame) {
    (void)frame;
    sh4der_bolt_update(&bolt_state, &bolt_params, bolt_anchors, FRAME_DT_S);
    sh4der_pvrx_scene_begin();
    picture_draw(BOLT_NAME);
    if (open_list(BOLT_NAME, PVR_LIST_TR_POLY)) {
        sh4der_bolt_draw(&bolt_state, &bolt_params, bolt_anchors, &bolt_view, &bolt_screen);
        close_list(BOLT_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void bolt_teardown(void) {
    /* The bolt holds no video memory: nothing to free. */
}

/* ---- Scene: motes ---- */

#define MOTES_NAME          "motes"
#define MOTES_EMITTERS      3u
#define MOTES_SEED_STEP     1000u
#define MOTES_FOCAL_PX      500.0f
#define MOTES_NEAR_Z        0.1f
#define MOTES_DEPTH         8.0f
#define MOTES_ANCHOR_X      3.0f
#define MOTES_ANCHOR_Y      -1.0f
#define MOTES_RATE          20.0f
#define MOTES_LIFE_LO_S     3.0f
#define MOTES_LIFE_HI_S     5.0f
#define MOTES_BOX_XY        6.0f
#define MOTES_BOX_Z_LO      -2.0f
#define MOTES_BOX_Z_HI      2.0f
#define MOTES_VEL           0.3f
#define MOTES_ACC           0.0f
#define MOTES_SIZE_LO       0.1f
#define MOTES_SIZE_HI       0.3f
#define MOTES_ALPHA_IN      0.2f
#define MOTES_CLIP          0.333f
#define MOTES_COL_HOLD      0.3f
#define MOTES_COL_END       0.8f
#define MOTES_CULL_K        0.08f
#define MOTES_LOD_CUT       60.0f
#define MOTES_MIN_PX        2.0f
#define MOTES_MAX_PX        14.0f
#define MOTES_BIG_PX        10.0f
#define MOTES_BIG_K         0.8f
#define MOTES_FLAT_PX       3.0f
#define MOTES_MAX_DRAW      96u
#define MOTES_COLOR_ARGB    0xffffd890u
#define MOTES_FADE_ARGB     0xff603018u
#define MOTES_MASK_SIDE     16
#define MOTES_AXES          3u

static uint16_t motes_texels[MOTES_MASK_SIDE * MOTES_MASK_SIDE] __attribute__((aligned(32)));
static uint16_t motes_twiddled[MOTES_MASK_SIDE * MOTES_MASK_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t motes_tex;
static sh4der_motes_params_t motes_params;
static sh4der_motes_emitter_t motes_emitters[MOTES_EMITTERS];
static sh4der_motes_draw_t motes_draws[SH4DER_MOTES_DRAW_MAX];
static sh4der_spark_screen_t motes_screen;
static const sh4der_spark_view_t motes_view = {
    .right = { 1.0f, 0.0f, 0.0f },
    .up = { 0.0f, 1.0f, 0.0f },
    .fwd = { 0.0f, 0.0f, 1.0f },
    .eye = { 0.0f, 0.0f, 0.0f },
    .near_z = MOTES_NEAR_Z,
    .focal_px = MOTES_FOCAL_PX,
    .min_px = SH4DER_SPARK_MIN_PX,
    .inset = SH4DER_SPARK_INSET,
    .cols = 1,
    .rows = 1,
};

/* The look of the field: slow, small specks drifting in a box in front of the camera. */
static void motes_params_set(void) {
    unsigned i;

    sh4der_motes_params_default(&motes_params);
    motes_params.rate = MOTES_RATE;
    motes_params.life_lo = MOTES_LIFE_LO_S;
    motes_params.life_hi = MOTES_LIFE_HI_S;
    motes_params.box_xy = MOTES_BOX_XY;
    motes_params.box_z_lo = MOTES_BOX_Z_LO;
    motes_params.box_z_hi = MOTES_BOX_Z_HI;
    for (i = 0u; i < MOTES_AXES; i++) {
        motes_params.vel_lo[i] = -MOTES_VEL;
        motes_params.vel_hi[i] = MOTES_VEL;
        motes_params.acc_lo[i] = MOTES_ACC;
        motes_params.acc_hi[i] = MOTES_ACC;
    }
    motes_params.size_lo = MOTES_SIZE_LO;
    motes_params.size_hi = MOTES_SIZE_HI;
    motes_params.alpha_in = MOTES_ALPHA_IN;
    motes_params.clip = MOTES_CLIP;
    motes_params.col_hold = MOTES_COL_HOLD;
    motes_params.col_end = MOTES_COL_END;
    motes_params.cull_k = MOTES_CULL_K;
    motes_params.lod_cut = MOTES_LOD_CUT;
    motes_params.min_px = MOTES_MIN_PX;
    motes_params.max_px = MOTES_MAX_PX;
    motes_params.big_px = MOTES_BIG_PX;
    motes_params.big_k = MOTES_BIG_K;
    motes_params.flat_px = MOTES_FLAT_PX;
    motes_params.max_draw = MOTES_MAX_DRAW;
    motes_params.color_argb = MOTES_COLOR_ARGB;
    motes_params.fade_argb = MOTES_FADE_ARGB;
}

/* Three emitters across the view, each with its own seed. */
static void motes_emitters_set(void) {
    unsigned i;

    for (i = 0u; i < MOTES_EMITTERS; i++) {
        motes_emitters[i].anchor[0] = ((float)i - 1.0f) * MOTES_ANCHOR_X;
        motes_emitters[i].anchor[1] = (i & 1u) ? MOTES_ANCHOR_Y : -MOTES_ANCHOR_Y;
        motes_emitters[i].anchor[2] = MOTES_DEPTH;
        motes_emitters[i].seed = (i + 1u) * MOTES_SEED_STEP;
    }
}

static void motes_teardown(void);

static int motes_setup(void) {
    motes_tex = pvr_mem_malloc(sizeof(motes_texels));
    if (motes_tex == NULL) {
        report_failure(MOTES_NAME, "pvr_mem_malloc");
        return 0;
    }
    sh4der_motes_mask_make(motes_texels);
    regress_twiddle16(motes_twiddled, motes_texels, MOTES_MASK_SIDE);
    if (sh4der_pvrx_txr_upload(motes_tex, motes_twiddled, sizeof(motes_twiddled)) != 0) {
        report_failure(MOTES_NAME, "texture upload refused");
        motes_teardown();
        return 0;
    }
    if (sh4der_motes_init_masked(motes_tex, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_TWIDDLED) == 0) {
        report_failure(MOTES_NAME, "init_masked");
        return 0;
    }
    if (sh4der_motes_init_flat() == 0) {
        report_failure(MOTES_NAME, "init_flat");
        return 0;
    }
    motes_params_set();
    motes_emitters_set();
    motes_screen = sh4der_spark_screen_make(SCREEN_CX, SCREEN_CY, MOTES_FOCAL_PX);
    picture_setup();
    return 1;
}

static int motes_frame(unsigned frame) {
    const float t = (float)frame * FRAME_DT_S;
    const unsigned n = sh4der_motes_collect(&motes_params, motes_emitters, MOTES_EMITTERS, t,
                                            &motes_view, &motes_screen, motes_draws);

    sh4der_pvrx_scene_begin();
    picture_draw(MOTES_NAME);
    if (open_list(MOTES_NAME, PVR_LIST_PT_POLY)) {
        sh4der_motes_draw_masked(motes_draws, n, 1, &motes_view, &motes_screen);
        close_list(MOTES_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void motes_teardown(void) {
    if (motes_tex != NULL) {
        pvr_mem_free(motes_tex);
        motes_tex = NULL;
    }
}
/* ---- Scene: trail (motion blur from the picture already on screen) ---- */

#define TRAIL_NAME          "trail"
#define TRAIL_YAW_STEP      0.01f    /* radians a frame, far under SH4DER_TRAIL_CUT_RAD */
#define TRAIL_PITCH         0.0f
#define TRAIL_FOCAL_PX      560.0f   /* focal length in pixels, for both axes */
#define TRAIL_Z             20.0f    /* the depth of the first trail layer */

_Static_assert(TRAIL_YAW_STEP < SH4DER_TRAIL_CUT_RAD, "the trail yaw step must not be a cut");

static pvr_ptr_t trail_mask;
static sh4der_trail_t trail_state;
static sh4der_trail_frame_t trail_out;
static sh4der_trail_src_t trail_src;

static int trail_setup(void) {
    trail_mask = sh4der_trail_setup();
    if (!trail_mask) {
        report_failure(TRAIL_NAME, "setup (no video memory for the mask)");
        return 0;
    }
    sh4der_trail_reset(&trail_state);
    picture_setup();
    return 1;
}

static int trail_frame(unsigned frame) {
    const float yaw = TRAIL_YAW_STEP * (float)frame;

    sh4der_trail_step(&trail_state, yaw, TRAIL_PITCH, TRAIL_FOCAL_PX, TRAIL_FOCAL_PX, &trail_out);
    sh4der_trail_src_get(&trail_src);
    sh4der_pvrx_scene_begin();
    picture_draw(TRAIL_NAME);
    if (open_list(TRAIL_NAME, PVR_LIST_TR_POLY)) {
        sh4der_trail_draw(&trail_src, trail_mask, &trail_out, TRAIL_Z);
        close_list(TRAIL_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void trail_teardown(void) {
    if (trail_mask) {
        pvr_mem_free(trail_mask);
        trail_mask = NULL;
    }
}

/* ---- The frame texture and dither tile shared by the three warp scenes ---- */

#define WARP_SCALE          2.0f     /* frame pixels to screen pixels: 320 x 240 to 640 x 480 */
#define WARP_Z              1.0f
#define WARP_ARGB           0xffffffffu
#define WARP_STRIPE_PX      20       /* width of one stripe in the test picture */
#define WARP_TILE_TEXELS    64u
#define WARP_TILE_BYTES     (WARP_TILE_TEXELS * 2u)
#define WARP_TEX_BYTES      (SH4DER_WARP_TEX_W * SH4DER_WARP_TEX_H * 2u)
#define WARP_RING_CX        160.0f   /* the ring's centre, frame pixels */
#define WARP_RING_CY        120.0f
#define WARP_RING_FRAMES    90u      /* frames before the ring starts again */
#define WARP_RING_STRENGTH  1.0f

/* The picture sits in the top left of the texture, 320 texels to a row (the stride). */
static uint16_t warp_pixels[SH4DER_WARP_TEX_W * SH4DER_WARP_TEX_H] __attribute__((aligned(32)));
static uint16_t warp_tile_data[WARP_TILE_TEXELS] __attribute__((aligned(32)));
static int warp_data_ready;
static pvr_ptr_t warp_tex;
static pvr_ptr_t warp_tile;
static sh4der_warp_frame_t warp_rec;

/* The picture's colour at frame pixel (x, y): vertical stripes, red rising down the picture. */
static uint16_t warp_color_at(int x, int y) {
    const uint32_t red = ((uint32_t)y * PICTURE_RGB565_R_MAX) / (SH4DER_WARP_FRAME_H - 1u);
    const uint32_t green = ((x / WARP_STRIPE_PX) & 1) ? PICTURE_RGB565_G_MAX : 0u;
    const uint32_t blue = ((uint32_t)x * PICTURE_RGB565_B_MAX) / (SH4DER_WARP_FRAME_W - 1u);

    return (uint16_t)((red << 11) | (green << 5) | blue);
}

/* Fills the picture and the dither tile once. */
static void warp_data_make(void) {
    int x;
    int y;

    if (warp_data_ready)
        return;
    for (y = 0; y < SH4DER_WARP_FRAME_H; y++) {
        for (x = 0; x < SH4DER_WARP_FRAME_W; x++)
            warp_pixels[y * SH4DER_WARP_FRAME_W + x] = warp_color_at(x, y);
    }
    sh4der_warp_dither_tile(warp_tile_data);
    warp_data_ready = 1;
}

/* Frees the texture and the tile (either may be NULL). */
static void warp_resources_free(pvr_ptr_t *tex, pvr_ptr_t *tile) {
    if (*tex) {
        pvr_mem_free(*tex);
        *tex = NULL;
    }
    if (*tile) {
        pvr_mem_free(*tile);
        *tile = NULL;
    }
}

/* Takes video memory and loads the picture (and the tile, when tile is not NULL) by PVR DMA.
   Returns 1 when ready; on a failure it reports, frees what it took and returns 0. */
static int warp_resources_make(const char *scene, pvr_ptr_t *tex, pvr_ptr_t *tile) {
    static pvr_ptr_t no_tile;

    warp_data_make();
    *tex = pvr_mem_malloc(WARP_TEX_BYTES);
    if (!*tex) {
        report_failure(scene, "texture memory");
        return 0;
    }
    if (sh4der_pvrx_txr_upload(*tex, warp_pixels, WARP_TEX_BYTES) != 0) {
        report_failure(scene, "texture upload");
        warp_resources_free(tex, &no_tile);
        return 0;
    }
    if (!tile)
        return 1;
    *tile = pvr_mem_malloc(WARP_TILE_BYTES);
    if (!*tile) {
        report_failure(scene, "tile memory");
        warp_resources_free(tex, tile);
        return 0;
    }
    if (sh4der_pvrx_txr_upload(*tile, warp_tile_data, WARP_TILE_BYTES) != 0) {
        report_failure(scene, "tile upload");
        warp_resources_free(tex, tile);
        return 0;
    }
    return 1;
}

/* One expanding ring from the middle of the picture, restarting every WARP_RING_FRAMES. */
static void warp_rec_set(unsigned frame) {
    sh4der_warp_src_t *s = &warp_rec.src[0];

    warp_rec.n = 1u;
    s->kind = SH4DER_WARP_RING;
    s->cx = WARP_RING_CX;
    s->cy = WARP_RING_CY;
    s->age = (float)(frame % WARP_RING_FRAMES) * FRAME_DT_S;
    s->strength = WARP_RING_STRENGTH;
}

/* ---- Scene: warp (the ring mesh and the dither) ---- */

#define WARP_NAME           "warp"

static int warp_setup(void) {
    return warp_resources_make(WARP_NAME, &warp_tex, &warp_tile);
}

static int warp_frame(unsigned frame) {
    warp_rec_set(frame);
    pvr_txr_set_stride(SH4DER_WARP_FRAME_W);
    sh4der_pvrx_scene_begin();
    if (open_list(WARP_NAME, PVR_LIST_OP_POLY)) {
        sh4der_warp_draw_mesh(warp_tex, &warp_rec, SH4DER_WARP_GRID_X, SH4DER_WARP_GRID_Y,
                              WARP_SCALE, WARP_SCALE, WARP_Z, WARP_ARGB);
        close_list(WARP_NAME);
    }
    if (open_list(WARP_NAME, PVR_LIST_TR_POLY)) {
        sh4der_warp_draw_dither(warp_tile, WARP_SCALE, WARP_SCALE, WARP_Z);
        close_list(WARP_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void warp_teardown(void) {
    warp_resources_free(&warp_tex, &warp_tile);
}

/* ---- Scene: warp_blur (the radial blur) ---- */

#define WARPBLUR_NAME       "warp_blur"
/* The blur draws one copy only. The library sends each copy after the first with a translucent
   header, from inside one call, and this scene has only the opaque list open. Do not raise the
   count (src/sh4der_warp.c, the blur function). */
#define WARPBLUR_COPIES     1u
#define WARPBLUR_STRENGTH   1.0f
#define WARPBLUR_CX         160.0f   /* the zoom centre, frame pixels */
#define WARPBLUR_CY         120.0f

_Static_assert(WARPBLUR_COPIES >= 1u && WARPBLUR_COPIES <= SH4DER_WARP_BLUR_COPIES,
               "the blur copy count is out of range");

static pvr_ptr_t warpblur_tex;
static pvr_ptr_t warpblur_no_tile;

static int warpblur_setup(void) {
    return warp_resources_make(WARPBLUR_NAME, &warpblur_tex, NULL);
}

/* The blur draws its first copy in the opaque list and the rest in the translucent list, in
   one call. The opaque list stays open for the whole call. */
static int warpblur_frame(unsigned frame) {
    (void)frame;
    pvr_txr_set_stride(SH4DER_WARP_FRAME_W);
    sh4der_pvrx_scene_begin();
    if (open_list(WARPBLUR_NAME, PVR_LIST_OP_POLY)) {
        sh4der_warp_draw_blur(warpblur_tex, WARPBLUR_COPIES, WARPBLUR_STRENGTH, WARPBLUR_CX,
                              WARPBLUR_CY, WARP_SCALE, WARP_SCALE, WARP_Z);
        close_list(WARPBLUR_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void warpblur_teardown(void) {
    warp_resources_free(&warpblur_tex, &warpblur_no_tile);
}

/* ---- Scene: warp_pixel (the pixelate pass and the dither) ---- */

#define WARPPIXEL_NAME      "warp_pixel"

static pvr_ptr_t warppixel_tex;
static pvr_ptr_t warppixel_tile;

static int warppixel_setup(void) {
    return warp_resources_make(WARPPIXEL_NAME, &warppixel_tex, &warppixel_tile);
}

static int warppixel_frame(unsigned frame) {
    (void)frame;
    pvr_txr_set_stride(SH4DER_WARP_FRAME_W);
    sh4der_pvrx_scene_begin();
    if (open_list(WARPPIXEL_NAME, PVR_LIST_OP_POLY)) {
        sh4der_warp_draw_pixel(warppixel_tex, WARP_SCALE, WARP_SCALE, WARP_Z);
        close_list(WARPPIXEL_NAME);
    }
    if (open_list(WARPPIXEL_NAME, PVR_LIST_TR_POLY)) {
        sh4der_warp_draw_dither(warppixel_tile, WARP_SCALE, WARP_SCALE, WARP_Z);
        close_list(WARPPIXEL_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void warppixel_teardown(void) {
    warp_resources_free(&warppixel_tex, &warppixel_tile);
}

/* ---- Scene: psm_a (a box's shadow on a ground patch) ---- */

#define PSMA_NAME           "psm_a"
#define PSMA_PATCH_HALF     4.0f     /* the ground patch is 8 m square */
#define PSMA_BOX_HALF       0.6f
#define PSMA_BOX_CORNERS    8u
#define PSMA_BOX_TRIS       12u
#define PSMA_BOX_STRENGTH   1.0f
#define PSMA_LIGHT_X        0.4472136f   /* unit vector toward the sun, about 53 degrees up */
#define PSMA_LIGHT_Y        0.7155418f
#define PSMA_LIGHT_Z        0.5403023f
#define PSMA_SHADOW_R       0.35f
#define PSMA_SHADOW_G       0.35f
#define PSMA_SHADOW_B       0.38f
#define PSMA_Y_LO           -0.05f   /* the height window that receives the shadow */
#define PSMA_Y_HI           0.05f
#define PSMA_LAYER_Y        0.03f    /* the shadow layer floats a little above the ground */
#define PSMA_FLOOR_ARGB     0xff8a8a80u
#define PSMA_EYE_X          0.0f
#define PSMA_EYE_Y          5.5f
#define PSMA_EYE_Z          -8.5f
#define PSMA_AT_X           0.0f
#define PSMA_AT_Y           0.3f
#define PSMA_AT_Z           0.0f
#define PSMA_FOCAL_PX       560.0f
#define PSMA_NEAR_W         0.5f     /* nearest view depth that is drawn */
#define PSMA_FACES          6u

static sh4der_psm_a_target_t psma_target;
static sh4der_psm_a_t psma_a;
static pvr_poly_hdr_t psma_floor_hdr;
static pvr_poly_hdr_t psma_box_hdr;
static float psma_box_pos[PSMA_BOX_CORNERS][3];
static float psma_eye[3] = { PSMA_EYE_X, PSMA_EYE_Y, PSMA_EYE_Z };
static float psma_right[3];
static float psma_up[3];
static float psma_fwd[3];

static const uint16_t psma_box_idx[PSMA_BOX_TRIS][3] = {
    { 0, 1, 2 }, { 1, 3, 2 }, { 4, 6, 5 }, { 5, 6, 7 }, { 0, 4, 1 }, { 1, 4, 5 },
    { 2, 3, 6 }, { 3, 7, 6 }, { 0, 2, 4 }, { 2, 6, 4 }, { 1, 5, 3 }, { 3, 5, 7 },
};

/* One colour for each pair of triangles. */
static const uint32_t psma_face_argb[PSMA_FACES] = {
    0xffd84a3au, 0xffd84a3au, 0xff9a2e22u, 0xff9a2e22u, 0xffe8806au, 0xffe8806au,
};

/* The box's eight corners: a cube standing on the ground at the middle of the patch. */
static void psma_box_make(void) {
    unsigned i;

    for (i = 0u; i < PSMA_BOX_CORNERS; i++) {
        psma_box_pos[i][0] = (i & 1u) ? PSMA_BOX_HALF : -PSMA_BOX_HALF;
        psma_box_pos[i][1] = (i & 2u) ? 2.0f * PSMA_BOX_HALF : 0.0f;
        psma_box_pos[i][2] = (i & 4u) ? PSMA_BOX_HALF : -PSMA_BOX_HALF;
    }
}

/* The camera's three axes, from the eye looking at a point. */
static void psma_view_make(void) {
    const float at[3] = { PSMA_AT_X, PSMA_AT_Y, PSMA_AT_Z };
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    unsigned i;

    for (i = 0u; i < 3u; i++)
        psma_fwd[i] = at[i] - psma_eye[i];
    sh4der_norm3_(psma_fwd);
    sh4der_cross_(up, psma_fwd, psma_right);
    sh4der_norm3_(psma_right);
    sh4der_cross_(psma_fwd, psma_right, psma_up);
}

/* A world point to screen x, y and depth (one over the view depth). 0 when it is too near. */
static int psma_project(const float p[3], float out[3]) {
    const float d[3] = { p[0] - psma_eye[0], p[1] - psma_eye[1], p[2] - psma_eye[2] };
    const float depth = sh4der_dot3_(d, psma_fwd);
    float inv;

    if (depth < PSMA_NEAR_W)
        return 0;
    inv = sh4der_div_(1.0f, depth);
    out[0] = SCREEN_CX + PSMA_FOCAL_PX * sh4der_dot3_(d, psma_right) * inv;
    out[1] = SCREEN_CY - PSMA_FOCAL_PX * sh4der_dot3_(d, psma_up) * inv;
    out[2] = inv;
    return 1;
}

/* Corner i of the ground patch at height y, in strip order. */
static void psma_corner(unsigned i, float y, float out[3]) {
    out[0] = (i & 1u) ? PSMA_PATCH_HALF : -PSMA_PATCH_HALF;
    out[1] = y;
    out[2] = (i & 2u) ? PSMA_PATCH_HALF : -PSMA_PATCH_HALF;
}

static void psma_headers(void) {
    pvr_poly_cxt_t cxt;

    compile_flat(&psma_floor_hdr, PVR_LIST_OP_POLY);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&psma_box_hdr, &cxt);
}

/* Sends the ground patch as one strip. */
static void psma_floor_send(void) {
    float s[4][3];
    float p[3];
    unsigned i;
    uint32_t sq;

    for (i = 0u; i < 4u; i++) {
        psma_corner(i, 0.0f, p);
        if (!psma_project(p, s[i]))
            return;
    }
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, &psma_floor_hdr);
    for (i = 0u; i < 4u; i++) {
        const uint32_t cmd = (i == 3u) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        sq = sh4der_sqsend_vtx(sq, cmd, s[i][0], s[i][1], s[i][2], 0.0f, 0.0f, PSMA_FLOOR_ARGB);
    }
    sh4der_sqsend_end(sq);
}

/* Sends the box as twelve one-triangle strips under one header. */
static void psma_box_send(void) {
    float s[PSMA_BOX_CORNERS][3];
    unsigned i;
    unsigned k;
    uint32_t sq;

    for (i = 0u; i < PSMA_BOX_CORNERS; i++) {
        if (!psma_project(psma_box_pos[i], s[i]))
            return;
    }
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, &psma_box_hdr);
    for (i = 0u; i < PSMA_BOX_TRIS; i++) {
        for (k = 0u; k < 3u; k++) {
            const float *v = s[psma_box_idx[i][k]];
            const uint32_t cmd = (k == 2u) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

            sq = sh4der_sqsend_vtx(sq, cmd, v[0], v[1], v[2], 0.0f, 0.0f,
                                   psma_face_argb[i / 2u]);
        }
    }
    sh4der_sqsend_end(sq);
}

/* Sends the shadow layer over the ground patch: its header, then four receiver vertices. */
static void psma_layer_send(void) {
    const pvr_poly_hdr_t *layer = sh4der_psm_a_layer_header(&psma_target);
    pvr_vertex_t v[4];
    float p[3];
    float s[3];
    unsigned i;
    uint32_t sq;

    if (!layer)
        return;
    for (i = 0u; i < 4u; i++) {
        psma_corner(i, PSMA_LAYER_Y, p);
        if (!psma_project(p, s))
            return;
        if (!sh4der_psm_a_layer_vertex(&psma_a, p, s[0], s[1], s[2], i == 3u, &v[i]))
            return;
    }
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, layer);
    for (i = 0u; i < 4u; i++)
        sq = sh4der_sqsend_vtx(sq, v[i].flags, v[i].x, v[i].y, v[i].z, v[i].u, v[i].v, v[i].argb);
    sh4der_sqsend_end(sq);
}

static int psma_setup(void) {
    sh4der_psm_a_cfg_t cfg;

    sh4der_psm_a_cfg_default(&cfg);
    cfg.cut = SH4DER_PSM_A_CUT_NONE;   /* no tile table is cut */
    if (!sh4der_psm_a_target_init(&psma_target, &cfg)) {
        report_failure(PSMA_NAME, "target_init (no video memory)");
        return 0;
    }
    sh4der_psm_a_init(&psma_a, cfg.size, cfg.row);
    psma_box_make();
    psma_view_make();
    psma_headers();
    return 1;
}

/* The shadow pass: the box into the map. 1 when the pass ran, 0 when nothing was opened. */
static int psma_pass(void) {
    sh4der_psm_a_caster_t cast;
    unsigned bad;

    if (!sh4der_psm_a_begin(&psma_target, &psma_a))
        return 0;
    cast.pos = (const float (*)[3])psma_box_pos;
    cast.idx = psma_box_idx;
    cast.nt = PSMA_BOX_TRIS;
    cast.strength = PSMA_BOX_STRENGTH;
    cast.max_tris = 0u;
    (void)sh4der_psm_a_caster(&psma_target, &psma_a, &cast);
    sh4der_psm_a_end(&psma_target, &psma_a);
    bad = sh4der_psm_a_settle(&psma_target);
    if (bad)
        report_failure(PSMA_NAME, "settle (tile table not restored)");
    return 1;
}

static int psma_frame(unsigned frame) {
    static const float shadow[3] = { PSMA_SHADOW_R, PSMA_SHADOW_G, PSMA_SHADOW_B };
    static const float light[3] = { PSMA_LIGHT_X, PSMA_LIGHT_Y, PSMA_LIGHT_Z };
    static const float centre[3] = { 0.0f, 0.0f, 0.0f };
    int pass_ran = 0;

    (void)frame;
    sh4der_psm_a_begin_frame(&psma_a, shadow);
    if (!sh4der_psm_a_fit(&psma_a, light, centre, PSMA_PATCH_HALF, PSMA_Y_LO, PSMA_Y_HI))
        return 0;
    pass_ran = psma_pass();
    sh4der_pvrx_scene_begin();
    if (open_list(PSMA_NAME, PVR_LIST_OP_POLY)) {
        psma_floor_send();
        psma_box_send();
        close_list(PSMA_NAME);
    }
    if (pass_ran && open_list(PSMA_NAME, PVR_LIST_TR_POLY)) {
        psma_layer_send();
        close_list(PSMA_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void psma_teardown(void) {
    (void)sh4der_psm_a_release(&psma_target);
    sh4der_psm_a_target_free(&psma_target);
}

/* ---- Scene: pl4nar (a floor that reflects two boxes) ---- */

#define PL4NAR_NAME         "pl4nar"
#define PL4NAR_TARGET_W     256u
#define PL4NAR_TARGET_H     128u
#define PL4NAR_FOV          1.0f     /* vertical field of view, radians */
#define PL4NAR_NEAR         0.5f
#define PL4NAR_EYE_X        0.0f
#define PL4NAR_EYE_Y        3.0f
#define PL4NAR_EYE_Z        -9.0f
#define PL4NAR_AT_X         0.0f
#define PL4NAR_AT_Y         0.5f
#define PL4NAR_AT_Z         0.0f
#define PL4NAR_FLOOR_HALF   6.0f
#define PL4NAR_FLOOR_ARGB   0xff505860u
#define PL4NAR_BOXES        2u
#define PL4NAR_BOX_CORNERS  8u
#define PL4NAR_FACES        6u
#define PL4NAR_AXES         3u

typedef struct pl4nar_box {
    float cx;          /* the middle of the base, ground plane */
    float cz;
    float half;        /* half the side of the square base */
    float height;
} pl4nar_box_t;

typedef struct pl4nar_corner {
    float x;
    float y;
    float z;
    float u;
    float v;
    uint32_t argb;
} pl4nar_corner_t;

static const pl4nar_box_t pl4nar_boxes[PL4NAR_BOXES] = {
    { -1.5f, 0.0f, 0.7f, 1.4f },
    { 1.8f, 1.5f, 0.5f, 1.0f },
};

static const uint32_t pl4nar_face_argb[PL4NAR_FACES] = {
    0xffd84a3au, 0xff9a2e22u, 0xff3ad84au, 0xff229a2eu, 0xff3a4ad8u, 0xff222e9au,
};

static const float pl4nar_eye[3] = { PL4NAR_EYE_X, PL4NAR_EYE_Y, PL4NAR_EYE_Z };
static const float pl4nar_at[3] = { PL4NAR_AT_X, PL4NAR_AT_Y, PL4NAR_AT_Z };
static const float pl4nar_up[3] = { 0.0f, 1.0f, 0.0f };

static sh4der_pl4nar_target_t pl4nar_target;
static sh4der_pl4nar_view_t pl4nar_view;
static sh4der_pl4nar_plane_t pl4nar_plane = { { 0.0f, 1.0f, 0.0f }, 0.0f };
static sh4der_pl4nar_material_t pl4nar_mat;
static sh4der_pl4nar_row_t pl4nar_main[4];
static pvr_poly_hdr_t pl4nar_layer_hdr __attribute__((aligned(32)));
static pvr_poly_hdr_t pl4nar_floor_hdr;
static pvr_poly_hdr_t pl4nar_box_hdr;
static pl4nar_corner_t pl4nar_layer[4];

/* A world point through four matrix rows: x, y in pixels and z one over the view depth.
   0 when the point is behind the near limit. No matrix register is used. */
static int pl4nar_project(const sh4der_pl4nar_row_t row[4], const float p[3], float out[3]) {
    float c[4];
    unsigned i;

    for (i = 0u; i < 4u; i++) {
        c[i] = sh4der_fma_(row[i].x, p[0],
                           sh4der_fma_(row[i].y, p[1], sh4der_fma_(row[i].z, p[2], row[i].w)));
    }
    if (!(c[3] > SH4DER_PL4NAR_W_MIN))
        return 0;
    out[2] = sh4der_div_(1.0f, c[3]);
    out[0] = c[0] * out[2];
    out[1] = c[1] * out[2];
    return 1;
}

/* Corner i of the floor, in strip order. */
static void pl4nar_floor_corner(unsigned i, float out[3]) {
    out[0] = (i & 1u) ? PL4NAR_FLOOR_HALF : -PL4NAR_FLOOR_HALF;
    out[1] = 0.0f;
    out[2] = (i & 2u) ? PL4NAR_FLOOR_HALF : -PL4NAR_FLOOR_HALF;
}

/* Corner i (bit 0 is x, bit 1 is y, bit 2 is z) of a box. */
static void pl4nar_box_corner(const pl4nar_box_t *b, unsigned i, float out[3]) {
    out[0] = b->cx + ((i & 1u) ? b->half : -b->half);
    out[1] = (i & 2u) ? b->height : 0.0f;
    out[2] = b->cz + ((i & 4u) ? b->half : -b->half);
}

/* Sends one box as six quad strips under the box header, projected by the given rows. */
static void pl4nar_box_send(const sh4der_pl4nar_row_t row[4], const pl4nar_box_t *b) {
    float s[PL4NAR_BOX_CORNERS][3];
    float p[3];
    unsigned i;
    unsigned axis;
    unsigned side;
    unsigned k;
    uint32_t sq;

    for (i = 0u; i < PL4NAR_BOX_CORNERS; i++) {
        pl4nar_box_corner(b, i, p);
        if (!pl4nar_project(row, p, s[i]))
            return;
    }
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, &pl4nar_box_hdr);
    for (axis = 0u; axis < PL4NAR_AXES; axis++) {
        const unsigned b1 = (axis + 1u) % PL4NAR_AXES;
        const unsigned b2 = (axis + 2u) % PL4NAR_AXES;

        for (side = 0u; side < 2u; side++) {
            for (k = 0u; k < 4u; k++) {
                const unsigned idx = (side << axis) | ((k & 1u) << b1) | (((k >> 1) & 1u) << b2);
                const uint32_t cmd = (k == 3u) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

                sq = sh4der_sqsend_vtx(sq, cmd, s[idx][0], s[idx][1], s[idx][2], 0.0f, 0.0f,
                                       pl4nar_face_argb[axis * 2u + side]);
            }
        }
    }
    sh4der_sqsend_end(sq);
}

static void pl4nar_boxes_send(const sh4der_pl4nar_row_t row[4]) {
    unsigned i;

    for (i = 0u; i < PL4NAR_BOXES; i++)
        pl4nar_box_send(row, &pl4nar_boxes[i]);
}

/* The mirror pass's drawing: the boxes into the target, in the mirrored view. */
static void pl4nar_pass_draw(const sh4der_pl4nar_view_t *view, void *user) {
    (void)user;
    if (open_list(PL4NAR_NAME, PVR_LIST_OP_POLY)) {
        pl4nar_boxes_send(view->row);
        close_list(PL4NAR_NAME);
    }
}

static void pl4nar_headers(void) {
    pvr_poly_cxt_t cxt;

    compile_flat(&pl4nar_floor_hdr, PVR_LIST_OP_POLY);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&pl4nar_box_hdr, &cxt);
}

static int pl4nar_setup(void) {
    if (!sh4der_pl4nar_target_init(&pl4nar_target, PL4NAR_TARGET_W, PL4NAR_TARGET_H)) {
        report_failure(PL4NAR_NAME, "target_init");
        return 0;
    }
    if (!sh4der_pl4nar_viewproj_rows(pl4nar_main, NULL, pl4nar_eye, pl4nar_at, pl4nar_up,
                                     PL4NAR_FOV, PL4NAR_NEAR, SCREEN_W, SCREEN_H)) {
        report_failure(PL4NAR_NAME, "main view rows");
        return 0;
    }
    pl4nar_mat = sh4der_pl4nar_preset(SH4DER_PL4NAR_FLOOR);
    if (!sh4der_pl4nar_layer_header(&pl4nar_target, &pl4nar_layer_hdr, pl4nar_mat.additive)) {
        report_failure(PL4NAR_NAME, "layer_header");
        return 0;
    }
    pl4nar_headers();
    return 1;
}

/* Works out the four floor vertices of the layer: screen place, lookup and colour. The reflection
   view must be in the matrix register, and nothing may touch it until the last lookup. Returns 0
   when a corner cannot be drawn. */
static int pl4nar_layer_make(void) {
    unsigned i;

    sh4der_pl4nar_begin(&pl4nar_view);
    for (i = 0u; i < 4u; i++) {
        sh4der_pl4nar_sample_t smp;
        pl4nar_corner_t *c = &pl4nar_layer[i];
        float p[3];
        float s[3];

        pl4nar_floor_corner(i, p);
        if (!pl4nar_project(pl4nar_main, p, s))
            return 0;
        (void)sh4der_pl4nar_flat(&pl4nar_view, p, &pl4nar_mat, &smp);
        c->x = s[0];
        c->y = s[1];
        c->z = s[2];
        c->u = smp.u * pl4nar_target.u_scale;
        c->v = smp.v;
        c->argb = sh4der_pl4nar_argb(&smp, &pl4nar_mat);
    }
    return 1;
}

/* Sends the floor and the boxes in the screen's opaque list. */
static void pl4nar_screen_send(void) {
    float p[3];
    float s[4][3];
    unsigned i;
    uint32_t sq;

    for (i = 0u; i < 4u; i++) {
        pl4nar_floor_corner(i, p);
        if (!pl4nar_project(pl4nar_main, p, s[i]))
            return;
    }
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, &pl4nar_floor_hdr);
    for (i = 0u; i < 4u; i++) {
        const uint32_t cmd = (i == 3u) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        sq = sh4der_sqsend_vtx(sq, cmd, s[i][0], s[i][1], s[i][2], 0.0f, 0.0f, PL4NAR_FLOOR_ARGB);
    }
    sh4der_sqsend_end(sq);
    pl4nar_boxes_send(pl4nar_main);
}

/* Sends the reflection layer over the floor. */
static void pl4nar_layer_send(void) {
    uint32_t sq = sh4der_sqsend_begin();
    unsigned i;

    sq = sh4der_sqsend_hdr(sq, &pl4nar_layer_hdr);
    for (i = 0u; i < 4u; i++) {
        const pl4nar_corner_t *c = &pl4nar_layer[i];
        const uint32_t cmd = (i == 3u) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        sq = sh4der_sqsend_vtx(sq, cmd, c->x, c->y, c->z, c->u, c->v, c->argb);
    }
    sh4der_sqsend_end(sq);
}

static int pl4nar_frame(unsigned frame) {
    (void)frame;
    if (!sh4der_pl4nar_view_build(&pl4nar_view, &pl4nar_plane, pl4nar_eye, pl4nar_at,
                                  pl4nar_up, PL4NAR_FOV, PL4NAR_NEAR, (float)PL4NAR_TARGET_W,
                                  (float)PL4NAR_TARGET_H, SH4DER_PL4NAR_FADE_W))
        return 0;
    if (!sh4der_pl4nar_pass(&pl4nar_target, &pl4nar_view, pl4nar_pass_draw, NULL))
        return 0;
    const int layer_ok = pl4nar_layer_make();

    sh4der_pvrx_scene_begin();
    if (open_list(PL4NAR_NAME, PVR_LIST_OP_POLY)) {
        pl4nar_screen_send();
        close_list(PL4NAR_NAME);
    }
    if (layer_ok && open_list(PL4NAR_NAME, PVR_LIST_TR_POLY)) {
        pl4nar_layer_send();
        close_list(PL4NAR_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void pl4nar_teardown(void) {
    sh4der_pl4nar_target_free(&pl4nar_target);
}
/* ---- Scene: bakeview ----
   A small box turned by the texture filter: two key textures, a 64 x 64 target, a DMA read-back. */

#define BAKEVIEW_NAME             "bakeview"
#define BAKEVIEW_VERTS            8u
#define BAKEVIEW_FACES            6u
#define BAKEVIEW_CORNERS          4u
#define BAKEVIEW_KEYS             2u      /* the x keys and the y keys */
#define BAKEVIEW_KEY_BYTES        (SH4DER_BAKEVIEW_SIDE * SH4DER_BAKEVIEW_SIDE)
#define BAKEVIEW_TARGET_SIDE      64u
#define BAKEVIEW_TARGET_BYTES     (BAKEVIEW_TARGET_SIDE * BAKEVIEW_TARGET_SIDE * 2u)
#define BAKEVIEW_HALF_EDGE        1.0f
#define BAKEVIEW_RADIUS           1.7320508f   /* the corner distance: half edge times root 3 */
#define BAKEVIEW_YAW_RAD          0.6f
#define BAKEVIEW_PITCH_RAD        0.4f
#define BAKEVIEW_SCREEN_RADIUS_PX 90.0f
#define BAKEVIEW_CENTRE_X         140.0f
#define BAKEVIEW_CENTRE_Y         300.0f
#define BAKEVIEW_SAMPLE_BIT       1u      /* HALF_OFFSET bit 0: pixels sampled at their middle */
#define BAKEVIEW_HALF_BIT         4u      /* HALF_OFFSET bit 2: texel centres half a texel in */
#define BAKEVIEW_HALF_STEP        0.5f
#define BAKEVIEW_ROW_IW           1.0f
#define BAKEVIEW_ROW_ARGB         0xffffffffu
#define BAKEVIEW_PALETTE_BANK     0u
#define BAKEVIEW_KEY_YAWS         16u
#define BAKEVIEW_FACE_RED         0xffe05030u
#define BAKEVIEW_FACE_GREEN       0xff40c060u
#define BAKEVIEW_FACE_BLUE        0xff4070e0u
#define BAKEVIEW_FACE_YELLOW      0xffe0d040u
#define BAKEVIEW_FACE_PURPLE      0xffa050d0u
#define BAKEVIEW_FACE_CYAN        0xff40d0d0u

/* The corners of each face, counter-clockwise seen from outside. A corner's number is its bits:
   bit 0 is x above 0, bit 1 is y above 0, bit 2 is z above 0. */
static const uint8_t bakeview_face_corner[BAKEVIEW_FACES][BAKEVIEW_CORNERS] = {
    { 4u, 5u, 7u, 6u },
    { 1u, 0u, 2u, 3u },
    { 5u, 1u, 3u, 7u },
    { 0u, 4u, 6u, 2u },
    { 6u, 7u, 3u, 2u },
    { 0u, 1u, 5u, 4u }
};
/* The order of a face's corners as a strip. */
static const uint8_t bakeview_strip_order[BAKEVIEW_CORNERS] = { 0u, 1u, 3u, 2u };
static const uint32_t bakeview_face_argb[BAKEVIEW_FACES] = {
    BAKEVIEW_FACE_RED, BAKEVIEW_FACE_GREEN, BAKEVIEW_FACE_BLUE,
    BAKEVIEW_FACE_YELLOW, BAKEVIEW_FACE_PURPLE, BAKEVIEW_FACE_CYAN
};

static uint8_t bakeview_key[BAKEVIEW_KEYS][BAKEVIEW_KEY_BYTES] __attribute__((aligned(32)));
static uint16_t bakeview_read[BAKEVIEW_TARGET_SIDE * BAKEVIEW_TARGET_SIDE]
    __attribute__((aligned(32)));
static float bakeview_model[BAKEVIEW_VERTS][3];
static float bakeview_table_x[SH4DER_BAKEVIEW_CODES];
static float bakeview_table_y[SH4DER_BAKEVIEW_CODES];
static float bakeview_sx[BAKEVIEW_VERTS];
static float bakeview_sy[BAKEVIEW_VERTS];
static sh4der_bakeview_layout_t bakeview_layout;
static sh4der_bakeview_row_t bakeview_row[BAKEVIEW_KEYS];
static pvr_poly_hdr_t bakeview_key_hdr[BAKEVIEW_KEYS];
static pvr_poly_hdr_t bakeview_face_hdr;
static pvr_ptr_t bakeview_key_tex[BAKEVIEW_KEYS];
static pvr_ptr_t bakeview_target;

static void bakeview_teardown(void) {
    unsigned k;

    for (k = 0u; k < BAKEVIEW_KEYS; k++) {
        if (bakeview_key_tex[k])
            pvr_mem_free(bakeview_key_tex[k]);
        bakeview_key_tex[k] = NULL;
    }
    if (bakeview_target)
        pvr_mem_free(bakeview_target);
    bakeview_target = NULL;
}

/* The box's corner coordinate along one axis, from that axis's bit. */
static float bakeview_corner(unsigned bits, unsigned bit) {
    return (bits & bit) ? BAKEVIEW_HALF_EDGE : -BAKEVIEW_HALF_EDGE;
}

static void bakeview_build_model(void) {
    unsigned v;

    for (v = 0u; v < BAKEVIEW_VERTS; v++) {
        bakeview_model[v][0] = bakeview_corner(v, 1u);
        bakeview_model[v][1] = bakeview_corner(v, 2u);
        bakeview_model[v][2] = bakeview_corner(v, 4u);
    }
}

/* The row quads for one fixed view: the x keys in target row 0, the y keys in row 1. */
static void bakeview_build_rows(void) {
    sh4der_bakeview_cell_t cell;
    const uint32_t half_offset = PVR_GET(PVR_HALF_OFFSET);
    const float sample = (half_offset & BAKEVIEW_SAMPLE_BIT) ? BAKEVIEW_HALF_STEP : 0.0f;
    const float half = (half_offset & BAKEVIEW_HALF_BIT) ? BAKEVIEW_HALF_STEP : 0.0f;
    unsigned k;

    sh4der_bakeview_cell(&bakeview_layout, BAKEVIEW_YAW_RAD, BAKEVIEW_PITCH_RAD, &cell);
    for (k = 0u; k < BAKEVIEW_KEYS; k++)
        sh4der_bakeview_row(&bakeview_layout, &cell, 0u, 0.0f, (float)k, sample, half,
                            &bakeview_row[k]);
}

static int bakeview_setup(void) {
    unsigned k;

    bakeview_target = NULL;
    for (k = 0u; k < BAKEVIEW_KEYS; k++)
        bakeview_key_tex[k] = NULL;
    picture_setup();
    if (!sh4der_bakeview_layout(&bakeview_layout, BAKEVIEW_KEY_YAWS)) {
        report_failure(BAKEVIEW_NAME, "layout");
        return 0;
    }
    bakeview_build_model();
    if (!sh4der_bakeview_bake_xyz(&bakeview_layout, &bakeview_model[0][0], 3u * sizeof(float),
                                  BAKEVIEW_VERTS, BAKEVIEW_RADIUS, bakeview_key[0],
                                  bakeview_key[1], NULL)) {
        report_failure(BAKEVIEW_NAME, "bake");
        return 0;
    }
    for (k = 0u; k < BAKEVIEW_KEYS; k++)
        bakeview_key_tex[k] = pvr_mem_malloc(BAKEVIEW_KEY_BYTES);
    bakeview_target = pvr_mem_malloc(BAKEVIEW_TARGET_BYTES);
    if (!bakeview_key_tex[0] || !bakeview_key_tex[1] || !bakeview_target) {
        report_failure(BAKEVIEW_NAME, "video memory");
        bakeview_teardown();
        return 0;
    }
    sh4der_bakeview_palette(BAKEVIEW_PALETTE_BANK);
    for (k = 0u; k < BAKEVIEW_KEYS; k++) {
        /* The bake wrote the keys twiddled already, so they copy as they are. */
        if (sh4der_pvrx_txr_upload(bakeview_key_tex[k], bakeview_key[k],
                                   BAKEVIEW_KEY_BYTES) != 0) {
            report_failure(BAKEVIEW_NAME, "texture upload refused");
            bakeview_teardown();
            return 0;
        }
        sh4der_bakeview_hdr(&bakeview_key_hdr[k], bakeview_key_tex[k], BAKEVIEW_PALETTE_BANK);
    }
    compile_flat(&bakeview_face_hdr, PVR_LIST_TR_POLY);
    bakeview_build_rows();
    sh4der_bakeview_table(bakeview_table_x, BAKEVIEW_CENTRE_X, BAKEVIEW_SCREEN_RADIUS_PX, 0u);
    sh4der_bakeview_table(bakeview_table_y, BAKEVIEW_CENTRE_Y, -BAKEVIEW_SCREEN_RADIUS_PX, 0u);
    return 1;
}

/* Sends one row quad under its key texture's header, through the store queues. */
static void bakeview_send_row(const pvr_poly_hdr_t *hdr, const sh4der_bakeview_row_t *q) {
    uint32_t sq = sh4der_sqsend_begin();

    sq = sh4der_sqsend_hdr(sq, hdr);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, q->x0, q->y0, BAKEVIEW_ROW_IW, q->u0, q->v,
                           BAKEVIEW_ROW_ARGB);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, q->x0, q->y1, BAKEVIEW_ROW_IW, q->u0, q->v,
                           BAKEVIEW_ROW_ARGB);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, q->x1, q->y0, BAKEVIEW_ROW_IW, q->u1, q->v,
                           BAKEVIEW_ROW_ARGB);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX_EOL, q->x1, q->y1, BAKEVIEW_ROW_IW, q->u1, q->v,
                           BAKEVIEW_ROW_ARGB);
    sh4der_sqsend_end(sq);
}

/* The render-to-texture pass: both row quads into the target. Returns 1 when it was submitted. */
static int bakeview_target_pass(void) {
    unsigned k;

    if (sh4der_pvrx_scene_begin_rtt(bakeview_target, BAKEVIEW_TARGET_SIDE, BAKEVIEW_TARGET_SIDE,
                                    BAKEVIEW_TARGET_SIDE) < 0) {
        report_failure(BAKEVIEW_NAME, "scene_begin_rtt");
        return 0;
    }
    if (open_list(BAKEVIEW_NAME, PVR_LIST_OP_POLY)) {
        for (k = 0u; k < BAKEVIEW_KEYS; k++)
            bakeview_send_row(&bakeview_key_hdr[k], &bakeview_row[k]);
        close_list(BAKEVIEW_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

/* Brings the target back to RAM by PVR DMA, after its render is done. Returns 1 when it is read.
   Whether or not the copy worked, the copy has stopped when this returns. */
static int bakeview_read_back(void) {
    if (sh4der_pvrx_wait_idle() < 0) {
        report_failure(BAKEVIEW_NAME, "wait_idle");
        return 0;
    }
    if (sh4der_pvrx_vram_download(bakeview_read, bakeview_target, BAKEVIEW_TARGET_BYTES,
                                  SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL,
                                  SH4DER_PVRX_DMA_US) < 0) {
        report_failure(BAKEVIEW_NAME, "vram_download");
        regress_wait_dma_idle(BAKEVIEW_NAME);
        return 0;
    }
    return regress_wait_dma_idle(BAKEVIEW_NAME);
}

/* Each corner's screen place: its x code from target row 0, its y code from row 1. */
static void bakeview_place_corners(void) {
    unsigned v;

    for (v = 0u; v < BAKEVIEW_VERTS; v++) {
        const unsigned cx = sh4der_bakeview_g6_565(bakeview_read[v]);
        const unsigned cy = sh4der_bakeview_g6_565(bakeview_read[BAKEVIEW_TARGET_SIDE + v]);

        bakeview_sx[v] = bakeview_table_x[cx];
        bakeview_sy[v] = bakeview_table_y[cy];
    }
}

/* A face turned toward the eye runs clockwise on the screen, where y points down. */
static int bakeview_face_visible(unsigned f) {
    const unsigned a = bakeview_face_corner[f][0];
    const unsigned b = bakeview_face_corner[f][1];
    const unsigned c = bakeview_face_corner[f][2];
    const float area = (bakeview_sx[b] - bakeview_sx[a]) * (bakeview_sy[c] - bakeview_sy[a]) -
                       (bakeview_sx[c] - bakeview_sx[a]) * (bakeview_sy[b] - bakeview_sy[a]);

    return area < 0.0f;
}

static uint32_t bakeview_send_face(uint32_t sq, unsigned f) {
    unsigned k;

    if (!bakeview_face_visible(f))
        return sq;
    for (k = 0u; k < BAKEVIEW_CORNERS; k++) {
        const unsigned v = bakeview_face_corner[f][bakeview_strip_order[k]];
        const uint32_t flags = (k + 1u == BAKEVIEW_CORNERS) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        sq = sh4der_sqsend_vtx(sq, flags, bakeview_sx[v], bakeview_sy[v], DRAW_Z, 0.0f, 0.0f,
                               bakeview_face_argb[f]);
    }
    return sq;
}

static void bakeview_send_faces(void) {
    uint32_t sq = sh4der_sqsend_begin();
    unsigned f;

    sq = sh4der_sqsend_hdr(sq, &bakeview_face_hdr);
    for (f = 0u; f < BAKEVIEW_FACES; f++)
        sq = bakeview_send_face(sq, f);
    sh4der_sqsend_end(sq);
}

static int bakeview_frame(unsigned frame) {
    (void)frame;
    if (!bakeview_target_pass())
        return 0;
    if (!bakeview_read_back())
        return 0;
    bakeview_place_corners();
    sh4der_pvrx_scene_begin();
    picture_draw(BAKEVIEW_NAME);
    if (open_list(BAKEVIEW_NAME, PVR_LIST_TR_POLY)) {
        bakeview_send_faces();
        close_list(BAKEVIEW_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

/* ---- Scene: bumplit ----
   Three blocks lit by the bump unit into a 64 x 64 target; each face reads its pixel of it. */

#define BUMPLIT_NAME              "bumplit"
#define BUMPLIT_TEX_SIDE          32u
#define BUMPLIT_TEX_BYTES         (BUMPLIT_TEX_SIDE * BUMPLIT_TEX_SIDE * 2u)
#define BUMPLIT_TARGET_SIDE       64u
#define BUMPLIT_TARGET_BYTES      (BUMPLIT_TARGET_SIDE * BUMPLIT_TARGET_SIDE * 2u)
#define BUMPLIT_TEX_INV           (1.0f / 32.0f)
#define BUMPLIT_TARGET_INV        (1.0f / 64.0f)
#define BUMPLIT_BLOCKS            3u
#define BUMPLIT_FACES             5u
#define BUMPLIT_FACE_PX           32.0f
#define BUMPLIT_BLOCK_Y           290.0f
#define BUMPLIT_BLOCK_X0          60.0f
#define BUMPLIT_BLOCK_X1          270.0f
#define BUMPLIT_BLOCK_X2          480.0f
#define BUMPLIT_BUMP_IW           1.0f
#define BUMPLIT_BUMP_ARGB         0xff000000u
#define BUMPLIT_PAINT_RED         0xffe05040u
#define BUMPLIT_PAINT_GREEN       0xff50d060u
#define BUMPLIT_PAINT_BLUE        0xff5080e8u

/* The unit vector of each face in the block's own frame (y up): top, +x, -x, +z, -z. */
static const float bumplit_normal[BUMPLIT_FACES][3] = {
    { 0.0f, 1.0f, 0.0f },
    { 1.0f, 0.0f, 0.0f },
    { -1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f },
    { 0.0f, 0.0f, -1.0f }
};
/* Where each face sits in the block's cross, in face squares: column, then row. */
static const uint8_t bumplit_cross[BUMPLIT_FACES][2] = {
    { 1u, 1u }, { 2u, 1u }, { 0u, 1u }, { 1u, 2u }, { 1u, 0u }
};
/* The light's direction in each block's frame. */
static const float bumplit_light[BUMPLIT_BLOCKS][3] = {
    { 0.5f, 0.8f, 0.3f },
    { -0.6f, 0.5f, 0.6f },
    { 0.1f, 0.3f, -0.9f }
};
static const float bumplit_origin_x[BUMPLIT_BLOCKS] = {
    BUMPLIT_BLOCK_X0, BUMPLIT_BLOCK_X1, BUMPLIT_BLOCK_X2
};
static const uint32_t bumplit_paint[BUMPLIT_BLOCKS] = {
    BUMPLIT_PAINT_RED, BUMPLIT_PAINT_GREEN, BUMPLIT_PAINT_BLUE
};

static uint16_t bumplit_texels[BUMPLIT_TEX_SIDE * BUMPLIT_TEX_SIDE] __attribute__((aligned(32)));
static uint32_t bumplit_word[BUMPLIT_BLOCKS];
static pvr_poly_hdr_t bumplit_bump_hdr;
static pvr_poly_hdr_t bumplit_face_hdr;
static pvr_ptr_t bumplit_bump;
static pvr_ptr_t bumplit_target;

static void bumplit_teardown(void) {
    if (bumplit_bump)
        pvr_mem_free(bumplit_bump);
    bumplit_bump = NULL;
    if (bumplit_target)
        pvr_mem_free(bumplit_target);
    bumplit_target = NULL;
}

/* Block b's row of texels holds its faces' normals; its light word is made from its light. */
static void bumplit_build(void) {
    unsigned b;
    unsigned f;

    for (b = 0u; b < BUMPLIT_BLOCKS; b++) {
        float elev;
        float dir;

        for (f = 0u; f < BUMPLIT_FACES; f++) {
            const unsigned at = sh4der_normalmap_twiddle(f, b);

            bumplit_texels[at] = sh4der_bumplit_texel(bumplit_normal[f]);
        }
        sh4der_bumplit_angles(bumplit_light[b], &elev, &dir);
        bumplit_word[b] = sh4der_bumplit_word(SH4DER_BUMPLIT_STRENGTH, SH4DER_BUMPLIT_LIFT, elev,
                                              dir);
    }
}

static int bumplit_setup(void) {
    pvr_poly_cxt_t cxt;

    bumplit_bump = NULL;
    bumplit_target = NULL;
    picture_setup();
    bumplit_build();
    bumplit_bump = pvr_mem_malloc(BUMPLIT_TEX_BYTES);
    bumplit_target = pvr_mem_malloc(BUMPLIT_TARGET_BYTES);
    if (!bumplit_bump || !bumplit_target) {
        report_failure(BUMPLIT_NAME, "video memory");
        bumplit_teardown();
        return 0;
    }
    /* bumplit_build wrote the texels twiddled, so they copy as they are. */
    if (sh4der_pvrx_txr_upload(bumplit_bump, bumplit_texels, BUMPLIT_TEX_BYTES) != 0) {
        report_failure(BUMPLIT_NAME, "texture upload refused");
        bumplit_teardown();
        return 0;
    }
    sh4der_bumplit_hdr(&bumplit_bump_hdr, bumplit_bump, BUMPLIT_TEX_SIDE, BUMPLIT_TEX_SIDE);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED,
                     BUMPLIT_TARGET_SIDE, BUMPLIT_TARGET_SIDE, bumplit_target, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&bumplit_face_hdr, &cxt);
    return 1;
}

/* One bump quad over a block's face texels: target pixels x0 .. x1 on row y, the light in the
   offset colour. The first call of a run follows the bump header. */
static uint32_t bumplit_send_bump_quad(uint32_t sq, float x0, float x1, float y, uint32_t word) {
    const float y1 = y + 1.0f;

    sq = ksma_sqsend_vtx_oargb(sq, PVR_CMD_VERTEX, x0, y, BUMPLIT_BUMP_IW, x0 * BUMPLIT_TEX_INV,
                               y * BUMPLIT_TEX_INV, BUMPLIT_BUMP_ARGB, word);
    sq = ksma_sqsend_vtx_oargb(sq, PVR_CMD_VERTEX, x1, y, BUMPLIT_BUMP_IW, x1 * BUMPLIT_TEX_INV,
                               y * BUMPLIT_TEX_INV, BUMPLIT_BUMP_ARGB, word);
    sq = ksma_sqsend_vtx_oargb(sq, PVR_CMD_VERTEX, x0, y1, BUMPLIT_BUMP_IW, x0 * BUMPLIT_TEX_INV,
                               y1 * BUMPLIT_TEX_INV, BUMPLIT_BUMP_ARGB, word);
    sq = ksma_sqsend_vtx_oargb(sq, PVR_CMD_VERTEX_EOL, x1, y1, BUMPLIT_BUMP_IW,
                               x1 * BUMPLIT_TEX_INV, y1 * BUMPLIT_TEX_INV, BUMPLIT_BUMP_ARGB, word);
    return sq;
}

static void bumplit_send_bump_run(void) {
    uint32_t sq = sh4der_sqsend_begin();
    unsigned b;

    sq = sh4der_sqsend_hdr(sq, &bumplit_bump_hdr);
    for (b = 0u; b < BUMPLIT_BLOCKS; b++)
        sq = bumplit_send_bump_quad(sq, 0.0f, (float)BUMPLIT_FACES, (float)b, bumplit_word[b]);
    sh4der_sqsend_end(sq);
}

/* The target pass: one bump quad a block. Returns 1 when it was submitted. */
static int bumplit_target_pass(void) {
    if (sh4der_pvrx_scene_begin_rtt(bumplit_target, BUMPLIT_TARGET_SIDE, BUMPLIT_TARGET_SIDE,
                                    BUMPLIT_TARGET_SIDE) < 0) {
        report_failure(BUMPLIT_NAME, "scene_begin_rtt");
        return 0;
    }
    if (open_list(BUMPLIT_NAME, PVR_LIST_OP_POLY)) {
        bumplit_send_bump_run();
        close_list(BUMPLIT_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

/* One face square, all four corners on the middle of its pixel of the target. */
static uint32_t bumplit_send_face(uint32_t sq, unsigned block, unsigned face) {
    const float x0 = bumplit_origin_x[block] + (float)bumplit_cross[face][0] * BUMPLIT_FACE_PX;
    const float y0 = BUMPLIT_BLOCK_Y + (float)bumplit_cross[face][1] * BUMPLIT_FACE_PX;
    const float x1 = x0 + BUMPLIT_FACE_PX;
    const float y1 = y0 + BUMPLIT_FACE_PX;
    const float u = ((float)face + 0.5f) * BUMPLIT_TARGET_INV;
    const float v = ((float)block + 0.5f) * BUMPLIT_TARGET_INV;
    const uint32_t argb = bumplit_paint[block];

    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, x0, y0, DRAW_Z, u, v, argb);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, x1, y0, DRAW_Z, u, v, argb);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, x0, y1, DRAW_Z, u, v, argb);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX_EOL, x1, y1, DRAW_Z, u, v, argb);
    return sq;
}

static void bumplit_send_faces(void) {
    uint32_t sq = sh4der_sqsend_begin();
    unsigned b;
    unsigned f;

    sq = sh4der_sqsend_hdr(sq, &bumplit_face_hdr);
    for (b = 0u; b < BUMPLIT_BLOCKS; b++) {
        for (f = 0u; f < BUMPLIT_FACES; f++)
            sq = bumplit_send_face(sq, b, f);
    }
    sh4der_sqsend_end(sq);
}

static int bumplit_frame(unsigned frame) {
    (void)frame;
    if (!bumplit_target_pass())
        return 0;
    sh4der_pvrx_scene_begin();
    picture_draw(BUMPLIT_NAME);
    if (open_list(BUMPLIT_NAME, PVR_LIST_TR_POLY)) {
        bumplit_send_faces();
        close_list(BUMPLIT_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

/* ---- Scene: ripple ----
   Rings that run out across a disc on the ground, drawn by the bump unit. */

#define RIPPLE_NAME               "ripple"
#define RIPPLE_TEX_BYTES          (SH4DER_RIPPLE_TEX * SH4DER_RIPPLE_TEX * 2u)
#define RIPPLE_FOCAL              400.0f
#define RIPPLE_CENTRE_X           0.0f
#define RIPPLE_CENTRE_Y           -1.0f
#define RIPPLE_CENTRE_Z           5.0f
#define RIPPLE_RADIUS             2.0f
#define RIPPLE_SPEED              3.0f      /* waves a second */
#define RIPPLE_FRONT_START        0.1f      /* the band's start, a share of the radius */
#define RIPPLE_FRONT_RATE         0.4f      /* shares of the radius a second */
#define RIPPLE_FADE_RATE          0.25f
#define RIPPLE_RGB                0xc0e8ffu
#define RIPPLE_STRIP_CORNERS      4u
#define RIPPLE_TRIANGLE_CORNERS   3u

static const float ripple_centre[3] = { RIPPLE_CENTRE_X, RIPPLE_CENTRE_Y, RIPPLE_CENTRE_Z };
static const float ripple_axis_u[3] = { RIPPLE_RADIUS, 0.0f, 0.0f };
static const float ripple_axis_v[3] = { 0.0f, 0.0f, RIPPLE_RADIUS };
/* The order of a quad cell's corners as a strip. */
static const uint8_t ripple_strip_order[RIPPLE_STRIP_CORNERS] = { 0u, 1u, 3u, 2u };

static uint16_t ripple_texels[SH4DER_RIPPLE_TEX * SH4DER_RIPPLE_TEX] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t ripple_world[SH4DER_RIPPLE_VERTS];
static sh4der_sqsend_rec_t ripple_screen[SH4DER_RIPPLE_VERTS];
static pvr_poly_hdr_t ripple_hdr;
static pvr_ptr_t ripple_tex;

static void ripple_teardown(void) {
    if (ripple_tex)
        pvr_mem_free(ripple_tex);
    ripple_tex = NULL;
}

static int ripple_setup(void) {
    ripple_tex = NULL;
    picture_setup();
    sh4der_ripple_texels(ripple_texels, SH4DER_RIPPLE_TEX, SH4DER_RIPPLE_CIRCLES,
                         SH4DER_RIPPLE_WAVE);
    ripple_tex = pvr_mem_malloc(RIPPLE_TEX_BYTES);
    if (!ripple_tex) {
        report_failure(RIPPLE_NAME, "video memory");
        return 0;
    }
    /* sh4der_ripple_texels wrote the texels twiddled, so they copy as they are. */
    if (sh4der_pvrx_txr_upload(ripple_tex, ripple_texels, RIPPLE_TEX_BYTES) != 0) {
        report_failure(RIPPLE_NAME, "texture upload refused");
        ripple_teardown();
        return 0;
    }
    sh4der_ripple_hdr(&ripple_hdr, ripple_tex, SH4DER_RIPPLE_TEX, PVR_FILTER_BILINEAR);
    return 1;
}

/* Projects every world record to the screen: x and y in pixels, z becomes 1 / depth. */
static void ripple_project(void) {
    unsigned i;

    for (i = 0u; i < SH4DER_RIPPLE_VERTS; i++) {
        const sh4der_sqsend_rec_t *w = &ripple_world[i];
        sh4der_sqsend_rec_t *s = &ripple_screen[i];
        const float inv = shz_invf(w->z);

        s->flags = w->flags;
        s->x = SCREEN_CX + RIPPLE_FOCAL * w->x * inv;
        s->y = SCREEN_CY - RIPPLE_FOCAL * w->y * inv;
        s->z = inv;
        s->u = w->u;
        s->v = w->v;
        s->argb = w->argb;
        s->oargb = w->oargb;
    }
}

static uint32_t ripple_send_vertex(uint32_t sq, const sh4der_sqsend_rec_t *r, uint32_t flags) {
    return ksma_sqsend_vtx_oargb(sq, flags, r->x, r->y, r->z, r->u, r->v, r->argb, r->oargb);
}

/* Sends one cell as a strip; its last vertex ends the strip. */
static uint32_t ripple_send_cell(uint32_t sq, unsigned j, unsigned k) {
    unsigned idx[RIPPLE_STRIP_CORNERS];
    unsigned c;
    const unsigned n = sh4der_ripple_cell(j, k, idx);

    for (c = 0u; c < n; c++) {
        const unsigned at = (n == RIPPLE_TRIANGLE_CORNERS) ? c : ripple_strip_order[c];
        const uint32_t flags = (c + 1u == n) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        sq = ripple_send_vertex(sq, &ripple_screen[idx[at]], flags);
    }
    return sq;
}

static void ripple_send_disc(void) {
    uint32_t sq = sh4der_sqsend_begin();
    unsigned j;
    unsigned k;

    sq = sh4der_sqsend_hdr(sq, &ripple_hdr);
    for (j = 0u; j < SH4DER_RIPPLE_BANDS; j++) {
        for (k = 0u; k < SH4DER_RIPPLE_SECTORS; k++)
            sq = ripple_send_cell(sq, j, k);
    }
    sh4der_sqsend_end(sq);
}

static int ripple_frame(unsigned frame) {
    const float age = (float)frame * FRAME_DT_S;
    const float front = RIPPLE_FRONT_START + age * RIPPLE_FRONT_RATE;
    const float fade = 1.0f - age * RIPPLE_FADE_RATE;
    const uint32_t word = sh4der_ripple_word(SH4DER_RIPPLE_CONTRAST,
                                             sh4der_ripple_q(age, RIPPLE_SPEED));

    sh4der_ripple_disc(ripple_world, ripple_centre, ripple_axis_u, ripple_axis_v, front,
                       SH4DER_RIPPLE_WIDTH, fade, RIPPLE_RGB, word);
    ripple_project();
    sh4der_pvrx_scene_begin();
    picture_draw(RIPPLE_NAME);
    if (open_list(RIPPLE_NAME, PVR_LIST_TR_POLY)) {
        ripple_send_disc();
        close_list(RIPPLE_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

/* ---- Scene: vhs ----
   The test picture goes into a frame texture, then comes out as old tape plays it. */

#define VHS_NAME                  "vhs"
#define VHS_CLOCK_START_S         13.5f     /* the tracking slip starts inside the run */
#define VHS_HALF_SIZE             0         /* full size frame texture */
#define VHS_TEXTURES              1u
#define VHS_TEXTURE               0u
#define VHS_STRIDE                640      /* the frame texture's row length, texels: full size */

static sh4der_ca_gpu_t vhs_gpu;
static sh4der_vhs_t vhs_tape;
static sh4der_vhs_hdr_t vhs_hdr;
static sh4der_vhs_frame_t vhs_out;

static void vhs_teardown(void) {
    sh4der_ca_shutdown(&vhs_gpu);
}

static int vhs_setup(void) {
    picture_setup();
    if (!sh4der_ca_setup(&vhs_gpu, VHS_HALF_SIZE, VHS_TEXTURES)) {
        report_failure(VHS_NAME, "ca_setup");
        return 0;
    }
    sh4der_vhs_init(&vhs_tape, SCREEN_W, SCREEN_H);
    sh4der_vhs_headers(&vhs_hdr);
    return 1;
}

/* The picture into the frame texture. Returns 1 when the pass was submitted. */
static int vhs_texture_pass(void) {
    if (sh4der_ca_begin(&vhs_gpu, VHS_TEXTURE) != 0) {
        report_failure(VHS_NAME, "ca_begin");
        return 0;
    }
    sh4der_pvrx_scene_begun();
    picture_draw(VHS_NAME);
    sh4der_pvrx_scene_finish();
    return 1;
}

static int vhs_frame(unsigned frame) {
    const float t = VHS_CLOCK_START_S + (float)frame * FRAME_DT_S;

    /* The frame texture is read with the stride register, so the scene sets it before any read. */
    pvr_txr_set_stride(VHS_STRIDE);
    (void)sh4der_vhs_frame(&vhs_tape, t, &vhs_out);
    if (!vhs_texture_pass())
        return 0;
    sh4der_pvrx_scene_begin();
    if (open_list(VHS_NAME, PVR_LIST_OP_POLY)) {
        (void)sh4der_vhs_draw_op(&vhs_gpu, VHS_TEXTURE, &vhs_tape, &vhs_out);
        close_list(VHS_NAME);
    }
    if (open_list(VHS_NAME, PVR_LIST_TR_POLY)) {
        (void)sh4der_vhs_draw_tr(&vhs_gpu, VHS_TEXTURE, &vhs_tape, &vhs_out, &vhs_hdr);
        close_list(VHS_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

/* ---- Scene: frame ----
   The frame on screen is read back on a grid, and every frame carries a stamp block. */

#define FRAME_NAME                "frame"
#define FRAMESTAMP_FB_W           640u
#define FRAMESTAMP_FB_H           480u
#define FRAMESTAMP_GAIN           1.0f
#define FRAMESTAMP_GAIN_LN        0.0f
#define FRAMESTAMP_GLOW           0.0f
#define FRAMESTAMP_QUAD_X0        40.0f
#define FRAMESTAMP_QUAD_STEP      4.0f      /* pixels the quad moves each frame */
#define FRAMESTAMP_QUAD_Y0        300.0f
#define FRAMESTAMP_QUAD_SIZE      60.0f
#define FRAMESTAMP_QUAD_ARGB      0xc0ff8040u

static sh4der_frame_hist_t framestamp_hist;
static uint16_t framestamp_grid[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y];
static pvr_poly_hdr_t framestamp_hdr;

static int framestamp_setup(void) {
    picture_setup();
    sh4der_frame_hist_reset(&framestamp_hist);
    compile_flat(&framestamp_hdr, PVR_LIST_TR_POLY);
    return 1;
}

static int framestamp_frame(unsigned frame) {
    const float x0 = FRAMESTAMP_QUAD_X0 + (float)frame * FRAMESTAMP_QUAD_STEP;
    unsigned stamp;

    if (frame > 0u)
        (void)sh4der_frame_read(framestamp_grid, NULL, FRAMESTAMP_FB_W, FRAMESTAMP_FB_H);
    stamp = sh4der_frame_next(&framestamp_hist, FRAMESTAMP_GAIN, FRAMESTAMP_GAIN_LN,
                              FRAMESTAMP_GLOW);
    sh4der_pvrx_scene_begin();
    picture_draw(FRAME_NAME);
    if (open_list(FRAME_NAME, PVR_LIST_TR_POLY)) {
        send_quad(&framestamp_hdr, x0, FRAMESTAMP_QUAD_Y0, x0 + FRAMESTAMP_QUAD_SIZE,
                  FRAMESTAMP_QUAD_Y0 + FRAMESTAMP_QUAD_SIZE, DRAW_Z, FRAMESTAMP_QUAD_ARGB);
        sh4der_frame_stamp_draw(stamp, DRAW_Z);
        close_list(FRAME_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}

static void framestamp_teardown(void) {
    /* Nothing is held in video memory. */
}

/* ---- Scene: depthfade ----
   A halo that fades where a wall stands close behind it, from a depth map drawn first. */

#define DEPTHFADE_NAME            "depthfade"
#define DEPTHFADE_HALO_SIDE       32u
#define DEPTHFADE_HALO_BYTES      (DEPTHFADE_HALO_SIDE * DEPTHFADE_HALO_SIDE * 2u)
#define DEPTHFADE_HALO_MIDDLE     16.0f
#define DEPTHFADE_HALO_LEVELS     31.0f     /* the largest 5-bit red or blue value */
#define DEPTHFADE_GREEN_SHIFT     6u
#define DEPTHFADE_RED_SHIFT       11u
#define DEPTHFADE_WALL_X0         40.0f
#define DEPTHFADE_WALL_X1         280.0f
#define DEPTHFADE_WALL_Y0         200.0f
#define DEPTHFADE_WALL_Y1         440.0f
#define DEPTHFADE_WALL_LEFT_M     3.15f     /* the wall's depth at its left edge, metres */
#define DEPTHFADE_WALL_RIGHT_M    3.45f
#define DEPTHFADE_HALO_DEPTH_M    3.0f
#define DEPTHFADE_HALO_X0         80.0f
#define DEPTHFADE_HALO_Y0         240.0f
#define DEPTHFADE_HALO_X1         240.0f
#define DEPTHFADE_HALO_Y1         400.0f
#define DEPTHFADE_HALO_ARGB       0xffffc060u
#define DEPTHFADE_WALL_CORNERS    4u

static sh4der_depthfade_t depthfade_state;
static sh4der_depthfade_halo_t depthfade_halo;
static uint16_t depthfade_halo_texels[DEPTHFADE_HALO_SIDE * DEPTHFADE_HALO_SIDE]
    __attribute__((aligned(32)));
static uint16_t depthfade_halo_twiddled[DEPTHFADE_HALO_SIDE * DEPTHFADE_HALO_SIDE]
    __attribute__((aligned(32)));
static pvr_poly_hdr_t depthfade_halo_hdr;
static pvr_ptr_t depthfade_halo_tex;
static float depthfade_wall_iw_left;
static float depthfade_wall_iw_right;

static void depthfade_teardown(void) {
    sh4der_depthfade_free(&depthfade_state);
    if (depthfade_halo_tex)
        pvr_mem_free(depthfade_halo_tex);
    depthfade_halo_tex = NULL;
}

/* A white disc that falls off to black at its rim, as RGB565. */
static void depthfade_build_halo(void) {
    unsigned x;
    unsigned y;

    for (y = 0u; y < DEPTHFADE_HALO_SIDE; y++) {
        for (x = 0u; x < DEPTHFADE_HALO_SIDE; x++) {
            const float dx = ((float)x + 0.5f) - DEPTHFADE_HALO_MIDDLE;
            const float dy = ((float)y + 0.5f) - DEPTHFADE_HALO_MIDDLE;
            const float r = shz_sqrtf(dx * dx + dy * dy) * (1.0f / DEPTHFADE_HALO_MIDDLE);
            const float lit = r < 1.0f ? 1.0f - r : 0.0f;
            const unsigned level = (unsigned)(lit * DEPTHFADE_HALO_LEVELS + 0.5f);

            depthfade_halo_texels[y * DEPTHFADE_HALO_SIDE + x] =
                (uint16_t)((level << DEPTHFADE_RED_SHIFT) | (level << DEPTHFADE_GREEN_SHIFT) |
                           level);
        }
    }
}

static int depthfade_setup(void) {
    pvr_poly_cxt_t cxt;

    depthfade_halo_tex = NULL;
    picture_setup();
    if (!sh4der_depthfade_init(&depthfade_state)) {
        report_failure(DEPTHFADE_NAME, "init");
        return 0;
    }
    depthfade_build_halo();
    depthfade_halo_tex = pvr_mem_malloc(DEPTHFADE_HALO_BYTES);
    if (!depthfade_halo_tex) {
        report_failure(DEPTHFADE_NAME, "video memory");
        depthfade_teardown();
        return 0;
    }
    regress_twiddle16(depthfade_halo_twiddled, depthfade_halo_texels, DEPTHFADE_HALO_SIDE);
    if (sh4der_pvrx_txr_upload(depthfade_halo_tex, depthfade_halo_twiddled,
                               DEPTHFADE_HALO_BYTES) != 0) {
        report_failure(DEPTHFADE_NAME, "texture upload refused");
        depthfade_teardown();
        return 0;
    }
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED,
                     DEPTHFADE_HALO_SIDE, DEPTHFADE_HALO_SIDE, depthfade_halo_tex,
                     PVR_FILTER_BILINEAR);
    sh4der_depthfade_halo_cxt(&cxt);
    pvr_poly_compile(&depthfade_halo_hdr, &cxt);
    if (!sh4der_depthfade_halo_prepare(&depthfade_halo, DEPTHFADE_HALO_DEPTH_M)) {
        report_failure(DEPTHFADE_NAME, "halo_prepare");
        depthfade_teardown();
        return 0;
    }
    depthfade_wall_iw_left = shz_invf(DEPTHFADE_WALL_LEFT_M);
    depthfade_wall_iw_right = shz_invf(DEPTHFADE_WALL_RIGHT_M);
    return 1;
}

/* Sends one map vertex of the wall through the store queues. */
static uint32_t depthfade_send_wall_vertex(uint32_t sq, unsigned corner) {
    const int last = corner + 1u == DEPTHFADE_WALL_CORNERS;
    const float x = (corner & 1u) ? DEPTHFADE_WALL_X1 : DEPTHFADE_WALL_X0;
    const float y = (corner & 2u) ? DEPTHFADE_WALL_Y1 : DEPTHFADE_WALL_Y0;
    const float iw = (corner & 1u) ? depthfade_wall_iw_right : depthfade_wall_iw_left;
    pvr_vertex_t v;

    sh4der_depthfade_map_vertex(&v, last, x, y, iw);
    return sh4der_sqsend_vtx(sq, v.flags, v.x, v.y, v.z, v.u, v.v, v.argb);
}

/* The depth map pass: one wall quad. It ends its own scene. Returns 1 when it was submitted. */
static int depthfade_map_pass(void) {
    uint32_t sq;
    unsigned c;

    if (!sh4der_depthfade_map_begin(&depthfade_state)) {
        report_failure(DEPTHFADE_NAME, "map_begin");
        return 0;
    }
    sq = sh4der_sqsend_begin();
    for (c = 0u; c < DEPTHFADE_WALL_CORNERS; c++)
        sq = depthfade_send_wall_vertex(sq, c);
    sh4der_sqsend_end(sq);
    sh4der_depthfade_map_end();
    return 1;
}

static int depthfade_frame(unsigned frame) {
    (void)frame;
    if (!depthfade_map_pass())
        return 0;
    sh4der_pvrx_scene_begin();
    picture_draw(DEPTHFADE_NAME);
    if (open_list(DEPTHFADE_NAME, PVR_LIST_TR_POLY)) {
        if (!sh4der_depthfade_halo(&depthfade_state, &depthfade_halo_hdr, &depthfade_halo,
                                   DEPTHFADE_HALO_X0, DEPTHFADE_HALO_Y0, DEPTHFADE_HALO_X1,
                                   DEPTHFADE_HALO_Y1, 0.0f, 0.0f, 1.0f, 1.0f,
                                   DEPTHFADE_HALO_ARGB, 1))
            report_failure(DEPTHFADE_NAME, "halo");
        close_list(DEPTHFADE_NAME);
    }
    sh4der_pvrx_scene_finish();
    return 1;
}
/* ---- The scene table, the PVR start and the program ---- */

/* One scene: its name, whether the PVR restarts with the translucent list in send order first,
   and the three functions its part provides. */
typedef struct regress_scene {
    const char *name;
    int restart_autosort_off;
    int (*setup)(void);
    int (*frame)(unsigned frame);
    void (*teardown)(void);
} regress_scene_t;

/* The scenes, in the order they run. The depth fade needs the translucent list in send order,
   so it runs last, after the PVR restarts. */
static const regress_scene_t scenes[] = {
    { GLOW_NAME, 0, glow_setup, glow_frame, glow_teardown },
    { SHAFTS_NAME, 0, shafts_setup, shafts_frame, shafts_teardown },
    { FOCUS_NAME, 0, focus_setup, focus_frame, focus_teardown },
    { CA_NAME, 0, ca_setup, ca_frame, ca_teardown },
    { LENS_NAME, 0, lens_setup, lens_frame, lens_teardown },
    { TORCH_NAME, 0, torch_setup, torch_frame, torch_teardown },
    { IMPACT_NAME, 0, impact_setup, impact_frame, impact_teardown },
    { SPARK_NAME, 0, spark_setup, spark_frame, spark_teardown },
    { EMIT_NAME, 0, emit_setup, emit_frame, emit_teardown },
    { SPLASH_NAME, 0, splash_setup, splash_frame, splash_teardown },
    { PUDDLE_NAME, 0, puddle_setup, puddle_frame, puddle_teardown },
    { TRAIL_NAME, 0, trail_setup, trail_frame, trail_teardown },
    { BOLT_NAME, 0, bolt_setup, bolt_frame, bolt_teardown },
    { MOTES_NAME, 0, motes_setup, motes_frame, motes_teardown },
    { WARP_NAME, 0, warp_setup, warp_frame, warp_teardown },
    { WARPBLUR_NAME, 0, warpblur_setup, warpblur_frame, warpblur_teardown },
    { WARPPIXEL_NAME, 0, warppixel_setup, warppixel_frame, warppixel_teardown },
    { PSMA_NAME, 0, psma_setup, psma_frame, psma_teardown },
    { PL4NAR_NAME, 0, pl4nar_setup, pl4nar_frame, pl4nar_teardown },
    { BAKEVIEW_NAME, 0, bakeview_setup, bakeview_frame, bakeview_teardown },
    { BUMPLIT_NAME, 0, bumplit_setup, bumplit_frame, bumplit_teardown },
    { RIPPLE_NAME, 0, ripple_setup, ripple_frame, ripple_teardown },
    { VHS_NAME, 0, vhs_setup, vhs_frame, vhs_teardown },
    { FRAME_NAME, 0, framestamp_setup, framestamp_frame, framestamp_teardown },
    { DEPTHFADE_NAME, 1, depthfade_setup, depthfade_frame, depthfade_teardown },
};

#define SCENE_COUNT ((unsigned)(sizeof scenes / sizeof scenes[0]))

/* 1 while this program has the PVR started. */
static int pvr_up;

/* Starts the PVR with the bins the scenes need: the punch-through bins are on. The translucent
   list is sorted by the PVR unless autosort_off is 1. Returns 1 on success. */
static int pvr_start(int autosort_off) {
    pvr_init_params_t init = {
        .opb_sizes = {
            OPB_OPAQUE_BINS,
            PVR_BINSIZE_0,
            OPB_TRANSLUCENT_BINS,
            PVR_BINSIZE_0,
            OPB_PUNCH_BINS,
        },
        .vertex_buf_size = VERTEX_BUF_BYTES,
        .autosort_disabled = autosort_off,
        .opb_overflow_count = OPB_SPARE_SETS,
    };

    if (pvr_init(&init) < 0)
        return 0;
    pvr_up = 1;
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    opb_diag_hook(1);
    vid_set_dithering(false);
    pvr_set_bg_color(BG_R, BG_G, BG_B);
    return 1;
}

/* Shuts the PVR down, then starts it again with the given autosort setting. */
static int pvr_restart(int autosort_off) {
    if (pvr_up) {
        sh4der_pvrx_wait_idle();
        opb_diag_hook(0);
        sh4der_pvrx_ta_errors_hook(0);
        sh4der_pvrx_wait_hook(0);
        pvr_shutdown();
        pvr_up = 0;
    }
    return pvr_start(autosort_off);
}

/* Runs one scene: its setup, its frames (a wait before each), one screenshot, one result line,
   and its teardown. The setup's own failures are counted in its part. */
static void run_scene(const regress_scene_t *s) {
    sh4der_pvrx_ta_t ta_start;
    sh4der_pvrx_ta_t ta_end;
    sh4der_pvrx_ta_t ta_used;
    uint32_t copied_start = 0u;
    uint32_t refused_start = 0u;
    uint32_t copied_end = 0u;
    uint32_t refused_end = 0u;
    unsigned long switches_start;
    unsigned long switches;
    unsigned drawn = 0u;
    unsigned f;
    int setup_ok;
    int shot;

    setup_ok = s->setup();
    if (!setup_ok)
        printf("regress test: %s setup did not finish, nothing is drawn\n", s->name);
    sh4der_pvrx_ta_errors(&ta_start);
    switches_start = sh4der_pvrx_ta_opb_switches();
    sh4der_pvrx_txr_counts(&copied_start, &refused_start);
    opb_diag_scene_start();
    if (setup_ok) {
        for (f = 0u; f < FRAMES_PER_SCENE; f++) {
            sh4der_pvrx_wait_idle();
            opb_diag_frame_start(f);
            if (s->frame(f))
                drawn++;
        }
    }
    sh4der_pvrx_wait_idle();
    opb_diag_scene_end(setup_ok ? FRAMES_PER_SCENE : 0u);
    sh4der_pvrx_ta_errors(&ta_end);
    switches = sh4der_pvrx_ta_opb_switches() - switches_start;
    sh4der_pvrx_txr_counts(&copied_end, &refused_end);
    sh4der_pvrx_ta_since(&ta_end, &ta_start, &ta_used);
    shot = sh4der_netshot(s->name);
    printf("regress test: %s, %u of %u frames drawn, TA errors %lu (overflow %d, OPB %lu, "
           "OPB at buffer switch %lu), texture copies %lu, refused %lu, shot %s\n",
           s->name, drawn, FRAMES_PER_SCENE, (unsigned long)ta_total(&ta_used),
           sh4der_pvrx_ta_overflow(&ta_used),
           (unsigned long)ta_used.n[SH4DER_PVRX_TA_OPB], switches,
           (unsigned long)(copied_end - copied_start),
           (unsigned long)(refused_end - refused_start),
           shot == 0 ? "written" : "FAILED");
    opb_diag_scene_print(s->name, setup_ok ? FRAMES_PER_SCENE : 0u,
                         ta_used.n[SH4DER_PVRX_TA_OPB]);
    s->teardown();
}

#ifdef REGRESS_ONLY
#define REGRESS_TEXT_(...)  #__VA_ARGS__
#define REGRESS_TEXT(...)   REGRESS_TEXT_(__VA_ARGS__)
#define REGRESS_SCENES      REGRESS_TEXT(REGRESS_ONLY)   /* torch:vhs gives "torch:vhs" */
#endif

/* 1 when the scene runs: always without REGRESS_ONLY, otherwise when its name is in the list. */
static int scene_selected(const char *name) {
#ifdef REGRESS_ONLY
    const char *p = REGRESS_SCENES;
    const size_t n = strlen(name);

    for (;;) {
        const char *end = strchr(p, ':');
        const size_t len = end ? (size_t)(end - p) : strlen(p);

        if (len == n && strncmp(p, name, n) == 0)
            return 1;
        if (!end)
            return 0;
        p = end + 1;
    }
#else
    (void)name;
    return 1;
#endif
}

/* The number of scenes that run. */
static unsigned scenes_selected(void) {
    unsigned n = 0u;
    unsigned s;

    for (s = 0u; s < SCENE_COUNT; s++)
        n += (unsigned)scene_selected(scenes[s].name);
    return n;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    sh4der_reset_install();
    unsigned s;

    if (!pvr_start(0)) {
        printf("regress test: pvr_init FAILED\n");
        return 1;
    }
    sh4der_netshot_files(SHOT_PREFIX);
    printf("regress test: pvr up, %u of %u scenes, %u frames per scene, %d spare bin sets\n",
           scenes_selected(), SCENE_COUNT, FRAMES_PER_SCENE, OPB_SPARE_SETS);
    for (s = 0u; s < SCENE_COUNT; s++) {
        if (!scene_selected(scenes[s].name))
            continue;
        if (scenes[s].restart_autosort_off && !pvr_restart(1)) {
            report_failure(scenes[s].name, "pvr_init after the restart");
            break;
        }
        run_scene(&scenes[s]);
    }
    printf("regress test: done, %d failures, shutting down\n", failures);
    if (pvr_up) {
        sh4der_pvrx_wait_idle();
        opb_diag_hook(0);
        sh4der_pvrx_ta_errors_hook(0);
        sh4der_pvrx_wait_hook(0);
        pvr_shutdown();
        pvr_up = 0;
    }
    return failures != 0 ? 1 : 0;
}
