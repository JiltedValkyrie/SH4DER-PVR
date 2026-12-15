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
   copies that were refused. Three more scenes draw through the store queues without a copy: the
   rectangle clear (clear), the frame stamp block in the corner (stamp) and a full-screen quad
   cut to a tile rectangle by the user clip (clip). Six more scenes draw the effects whose send
   paths now go through the store queues: the normal map fan (normalmap), the ripple pattern
   (ripple), the bump light quad (bumplit), the key texture rows (bakeview), the video wear strip
   (vhs) and the modifier volume with its receiver (modbox). It prints a line after each start-up
   step. It then shuts down what it started and returns from main. No button is pressed.

   It does not call sh4der_netload_start: its network thread would still run at the end.

   Build: make build/upload_dc_test.elf SH4ZAM=<checkout>
   Run: start dc-tool-ip from D:\ with -t <console address> -x build\upload_dc_test.elf, and send its
   output to a log file on J:. The screenshots are J:\dev\kosmos-scratch\pvr-shots\upload-<scene>.raw
*/

#include <kos.h>
#include "sh4der_reset.h"
#include <stdint.h>
#include <stdio.h>
#include <ksma_sqsend.h>
#include "sh4der_frame.h"
#include "sh4der_glow.h"
#include "sh4der_shafts.h"
#include "sh4der_focus.h"
#include "sh4der_pvrx.h"
#include "sh4der_netload.h"
#include "sh4der_modbox.h"
#include "sh4der_vhs.h"
#include "sh4der_bumplit.h"
#include "sh4der_bakeview.h"
#include "sh4der_normalmap.h"
#include "sh4der_ripple.h"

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
#define CLEAR_X0          64.0f
#define CLEAR_Y0          64.0f
#define CLEAR_X1          576.0f
#define CLEAR_Y1          416.0f
#define CLEAR_ARGB        0xffb02080u
#define STAMP_ID          5u
#define CLIP_TX0          6u
#define CLIP_TY0          4u
#define CLIP_TX1          13u
#define CLIP_TY1          10u
#define CLIP_FULL_TX1     19u
#define CLIP_FULL_TY1     14u
#define CLIP_ARGB         0xffc03030u
#define NM_X0             64.0f
#define NM_Y0             40.0f
#define NM_X1             200.0f
#define NM_Y1             120.0f
#define NM_ARGB           0xff80ff80u
#define RIP_FILTER_POINT  0
#define RIP_PATTERN       0u
#define RIP_BYTES         (SH4DER_RIPPLE_TEX * SH4DER_RIPPLE_TEX * 2u)
#define BUMP_SIDE         32u
#define BUMP_BYTES        (BUMP_SIDE * BUMP_SIDE * 2u)
#define BUMP_X0           420.0f
#define BUMP_Y0           300.0f
#define BUMP_X1           540.0f
#define BUMP_Y1           420.0f
#define BUMP_LEVEL        0.5f
#define BAKE_BYTES        (SH4DER_BAKEVIEW_SIDE * SH4DER_BAKEVIEW_SIDE)
#define BAKE_X0           64.0f
#define BAKE_X1           200.0f
#define BAKE_Y0           300.0f
#define BAKE_ROWS         16u
#define BAKE_ROW_H        (100.0f / (float)BAKE_ROWS)
#define BAKE_ROW_INV      (1.0f / (float)BAKE_ROWS)
#define VHS_X0            420.0f
#define VHS_Y0            40.0f
#define VHS_W             180.0f
#define VHS_H             90.0f
#define VHS_ARGB          0x80d0e0ffu
#define RECV_ARGB         0xff909090u
#define MOD_EYE_Z         (-6.0f)
#define MOD_FOCAL         480.0f
#define MOD_CX            320.0f
#define MOD_CY            240.0f
#define MOD_NEAR          0.5f
#define SCENE_COUNT       12u

enum scene {
    SCENE_GLOW,
    SCENE_SHAFTS,
    SCENE_FOCUS,
    SCENE_CLEAR,
    SCENE_STAMP,
    SCENE_CLIP,
    SCENE_NORMALMAP,
    SCENE_RIPPLE,
    SCENE_BUMPLIT,
    SCENE_BAKEVIEW,
    SCENE_VHS,
    SCENE_MODBOX
};

static const char *const scene_name[SCENE_COUNT] = {
    "glow", "shafts", "focus", "clear", "stamp", "clip",
    "normalmap", "ripple", "bumplit", "bakeview", "vhs", "modbox"
};

static sh4der_glow_t glow;
static sh4der_shafts_gpu_t shafts;
static sh4der_focus_gpu_t focus;
static sh4der_focus_mask_t focus_mask;
static pvr_poly_hdr_t sun_hdr;
static pvr_poly_hdr_t block_hdr;
static pvr_poly_hdr_t clear_hdr;
static uint16_t glow_grid[SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y];
static uint16_t raw_grid[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y];
static uint16_t shade_map[SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H] __attribute__((aligned(32)));
static uint16_t blurred[SH4DER_FOCUS_TEX_W * SH4DER_FOCUS_TEX_H] __attribute__((aligned(32)));
static int shafts_drawn;

static pvr_poly_hdr_t nm_hdr;
static sh4der_normalmap_vert_t nm_verts[4];
static pvr_ptr_t rip_tex;
static pvr_poly_hdr_t rip_hdr;
static uint32_t rip_word;
static float rip_inv_side;
static float bump_inv;
static uint16_t rip_texels[SH4DER_RIPPLE_TEX * SH4DER_RIPPLE_TEX] __attribute__((aligned(32)));
static pvr_ptr_t bump_tex;
static pvr_poly_hdr_t bump_hdr;
static uint16_t bump_texels[BUMP_SIDE * BUMP_SIDE] __attribute__((aligned(32)));
static pvr_ptr_t bake_tex;
static pvr_poly_hdr_t bake_hdr;
static uint8_t bake_bytes[BAKE_BYTES] __attribute__((aligned(32)));
static sh4der_vhs_hdr_t vhs_hdr;
static pvr_poly_hdr_t recv_hdr;
static pvr_poly_hdr_t clip_hdr;
static int list_errors;
static sh4der_modbox_t mb;
static sh4der_modbox_view_t mb_view;
static float mb_scr[SH4DER_MODBOX_CORNERS_MAX][3];
static float mb_vw[SH4DER_MODBOX_CORNERS_MAX][3];
static pvr_mod_hdr_t mb_first;
static pvr_mod_hdr_t mb_last;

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
    uint32_t sq = ksma_sqsend_begin();
    int i;

    sq = ksma_sqsend_hdr(sq, hdr);
    for (i = 0; i < 4; i++) {
        const uint32_t flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        sq = ksma_sqsend_vtx(sq, flags, i & 1 ? x1 : x0, i & 2 ? y1 : y0, z, 0.0f, 0.0f, argb);
    }
    ksma_sqsend_end(sq);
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

/* Sends a compiled header in its own store-queue run. */
static void send_hdr(const pvr_poly_hdr_t *hdr) {
    uint32_t sq = ksma_sqsend_begin();

    sq = ksma_sqsend_hdr(sq, hdr);
    ksma_sqsend_end(sq);
}

/* The bake rows: one quad a row over the key texture, each row's v at its middle. */
static void draw_bake_rows(void) {
    unsigned r;

    for (r = 0u; r < BAKE_ROWS; r++) {
        sh4der_bakeview_row_t q;

        q.x0 = BAKE_X0;
        q.x1 = BAKE_X1;
        q.y0 = BAKE_Y0 + (float)r * BAKE_ROW_H;
        q.y1 = q.y0 + BAKE_ROW_H;
        q.u0 = 0.0f;
        q.u1 = 1.0f;
        q.v = ((float)r + 0.5f) * BAKE_ROW_INV;
        sh4der_bakeview_send_row(&q);
    }
}

/* The ripple pattern: one row a pixel high at each target row, after the header. */
static void draw_ripple_rows(void) {
    unsigned row;

    send_hdr(&rip_hdr);
    for (row = 0u; row < SH4DER_RIPPLE_TEX; row++)
        sh4der_ripple_check_row((float)row, row, SH4DER_RIPPLE_TEX, rip_inv_side, rip_word);
}

/* The first list's extra work of a scene, before the picture (the clear) or after it (the clip). */
static void picture_extras(enum scene s, int after) {
    if (s == SCENE_CLEAR && !after) {
        sh4der_pvrx_clear(&clear_hdr, CLEAR_X0, CLEAR_Y0, CLEAR_X1, CLEAR_Y1, CLEAR_ARGB);
    } else if (s == SCENE_CLIP && after) {
        sh4der_pvrx_clip_set(&sun_hdr, CLIP_TX0, CLIP_TY0, CLIP_TX1, CLIP_TY1);
        quad(&clip_hdr, 0.0f, 0.0f, SCREEN_W, SCREEN_H, DRAW_Z, CLIP_ARGB);
        sh4der_pvrx_clip_set(&sun_hdr, 0u, 0u, CLIP_FULL_TX1, CLIP_FULL_TY1);
    } else if (s == SCENE_BUMPLIT && after) {
        send_hdr(&bump_hdr);
        sh4der_bumplit_quad(BUMP_X0, BUMP_Y0, BUMP_X1, BUMP_Y1, bump_inv, bump_inv,
                            sh4der_bumplit_flat(BUMP_LEVEL));
    } else if (s == SCENE_BAKEVIEW && after) {
        send_hdr(&bake_hdr);
        draw_bake_rows();
    } else if (s == SCENE_MODBOX && after) {
        quad(&recv_hdr, 0.0f, 0.0f, SCREEN_W, SCREEN_H, DRAW_Z, RECV_ARGB);
    }
}

/* Opens a list. A refusal is counted and printed, so a scene that drew nothing says why. */
static int begin_list(pvr_list_t list) {
    if (pvr_list_begin(list) == 0)
        return 0;
    list_errors++;
    printf("upload test: pvr_list_begin refused list %d\n", (int)list);
    return -1;
}

/* The modifier volumes of the modbox scene: their own list, after the opaque list. */
static void frame_volumes(enum scene s) {
    if (s != SCENE_MODBOX)
        return;
    if (begin_list(PVR_LIST_OP_MOD) != 0)
        return;
    (void)sh4der_modbox_send(&mb, mb_scr, mb_vw, mb_view.near, &mb_first, &mb_last);
    pvr_list_finish();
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
    case SCENE_STAMP:
        sh4der_frame_stamp_draw(STAMP_ID, DRAW_Z);
        break;
    case SCENE_NORMALMAP:
        sh4der_normalmap_submit_fan(&nm_hdr, nm_verts, 4u);
        break;
    case SCENE_RIPPLE:
        draw_ripple_rows();
        break;
    case SCENE_VHS:
        sh4der_vhs_rect_(&vhs_hdr.blend, VHS_X0, VHS_Y0, VHS_W, VHS_H, DRAW_Z, VHS_ARGB);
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
        if (begin_list(PVR_LIST_OP_POLY) == 0) {
            picture_extras(s, 0);
            draw_picture();
            picture_extras(s, 1);
            pvr_list_finish();
        }
        frame_volumes(s);
        if (begin_list(PVR_LIST_TR_POLY) == 0) {
            frame_draw(s);
            pvr_list_finish();
        }
        sh4der_pvrx_scene_finish();
    }
    sh4der_pvrx_wait_idle();
    counts(&copied1, &refused1);
    shot = sh4der_netshot(scene_name[s]);
    printf("upload test: %s, %u frames, copies ended %lu, refused %lu, shot %s\n",
           scene_name[s], FRAMES_PER_SCENE, (unsigned long)(copied1 - copied0),
           (unsigned long)(refused1 - refused0), shot == 0 ? "written" : "FAILED");
}

/* An untextured translucent header: source alpha over the frame, depth always, no culling. */
static void compile_tr_col(pvr_poly_hdr_t *hdr) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_INVSRCALPHA;
    pvr_poly_compile(hdr, &cxt);
}

/* The receiver of the modifier volume: an opaque untextured header marked as a receiver. */
static void compile_receiver(pvr_poly_hdr_t *hdr) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    sh4der_modbox_receiver(&cxt);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    pvr_poly_compile(hdr, &cxt);
}

/* An opaque untextured header that the user clip cuts. The clip mode is what makes it cut: a header
   compiled without one is not cut at all. */
static void compile_clip(pvr_poly_hdr_t *hdr) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.clip_mode = PVR_USERCLIP_INSIDE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    pvr_poly_compile(hdr, &cxt);
}

/* One corner of the normal map fan: its position, depth and colour (the weight of the pass). */
static void nm_corner(sh4der_normalmap_vert_t *v, float x, float y) {
    v->x = x;
    v->y = y;
    v->z = DRAW_Z;
    v->u = 0.0f;
    v->v = 0.0f;
    v->argb = NM_ARGB;
}

/* Uploads one texture by PVR DMA into new video memory. 0 when the copy ended. */
static int upload_texture(pvr_ptr_t *tex, const void *src, uint32_t bytes) {
    *tex = pvr_mem_malloc(bytes);
    if (!*tex)
        return -1;
    return sh4der_pvrx_txr_upload(*tex, src, bytes);
}

/* The headers and textures of the six effect scenes, made once before the first frame.
   Returns 1 when all of them are ready. */
static int scene_init(void) {
    static const float eye[3] = { 0.0f, 0.0f, MOD_EYE_Z };
    static const float target[3] = { 0.0f, 0.0f, 0.0f };
    static const float box_lo[3] = { -1.0f, -1.0f, -1.0f };
    static const float box_hi[3] = { 1.0f, 1.0f, 1.0f };
    static const float flat_normal[3] = { 0.0f, 0.0f, 1.0f };
    int ok = 1;
    unsigned i, x, y;

    compile_tr_col(&nm_hdr);
    nm_corner(&nm_verts[0], NM_X0, NM_Y0);
    nm_corner(&nm_verts[1], NM_X1, NM_Y0);
    nm_corner(&nm_verts[2], NM_X1, NM_Y1);
    nm_corner(&nm_verts[3], NM_X0, NM_Y1);

    rip_inv_side = shz_invf((float)SH4DER_RIPPLE_TEX);
    bump_inv = shz_invf((float)BUMP_SIDE);
    sh4der_ripple_texels(rip_texels, SH4DER_RIPPLE_TEX, RIP_PATTERN, SH4DER_RIPPLE_WAVE);
    if (upload_texture(&rip_tex, rip_texels, RIP_BYTES) != 0)
        ok = 0;
    else
        sh4der_ripple_hdr(&rip_hdr, rip_tex, SH4DER_RIPPLE_TEX, RIP_FILTER_POINT);
    rip_word = sh4der_ripple_word(SH4DER_RIPPLE_CONTRAST, 0u);

    for (i = 0u; i < BUMP_SIDE * BUMP_SIDE; i++)
        bump_texels[i] = sh4der_bumplit_texel(flat_normal);
    if (upload_texture(&bump_tex, bump_texels, BUMP_BYTES) != 0)
        ok = 0;
    else
        sh4der_bumplit_hdr(&bump_hdr, bump_tex, BUMP_SIDE, BUMP_SIDE);

    sh4der_bakeview_palette(0u);
    for (y = 0u; y < SH4DER_BAKEVIEW_SIDE; y++)
        for (x = 0u; x < SH4DER_BAKEVIEW_SIDE; x++)
            bake_bytes[sh4der_normalmap_twiddle(x, y)] = (uint8_t)(x ^ y);
    if (upload_texture(&bake_tex, bake_bytes, BAKE_BYTES) != 0)
        ok = 0;
    else
        sh4der_bakeview_hdr(&bake_hdr, bake_tex, 0u);

    sh4der_vhs_headers(&vhs_hdr);
    compile_receiver(&recv_hdr);
    compile_clip(&clip_hdr);

    ok &= sh4der_modbox_box(&mb, box_lo, box_hi);
    ok &= sh4der_modbox_view(&mb_view, eye, target, MOD_FOCAL, MOD_CX, MOD_CY, MOD_NEAR);
    ok &= sh4der_modbox_project(&mb_view, &mb, mb_scr, mb_vw);
    sh4der_modbox_hdrs(&mb_first, &mb_last, SH4DER_MODBOX_INCLUDE);
    return ok;
}

/* Frees the three textures of the effect scenes. Call it after the last frame has ended. */
static void scene_free(void) {
    if (rip_tex)
        pvr_mem_free(rip_tex);
    if (bump_tex)
        pvr_mem_free(bump_tex);
    if (bake_tex)
        pvr_mem_free(bake_tex);
    rip_tex = NULL;
    bump_tex = NULL;
    bake_tex = NULL;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    sh4der_reset_install();
    int ok = 1;
    unsigned s;
    unsigned i;
    sh4der_pvrx_ta_t ta_now;
    pvr_init_params_t init_params = pvr_default_params;

    /* pvr_default_params gives the opaque modifier list (bin 1) no bins; the volumes need them. */
    init_params.opb_sizes[1] = PVR_BINSIZE_16;
    if (pvr_init(&init_params) != 0) {
        printf("upload test: pvr_init FAILED\n");
        return 1;
    }
    sh4der_pvrx_ta_errors_hook(1);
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
    sh4der_pvrx_clear_hdr(&clear_hdr, PVR_LIST_OP_POLY);
    fill_inputs();
    sh4der_shafts_clear(shade_map, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);
    sh4der_focus_mask_default(&focus_mask, SH4DER_FOCUS_DISC);
    sh4der_netshot_files(SHOT_PREFIX);
    if (!scene_init()) {
        printf("upload test: effect scenes FAILED to start\n");
        ok = 0;
    } else {
        printf("upload test: effect scenes ready\n");
    }
    printf("upload test: inputs ready, %u frames per scene\n", FRAMES_PER_SCENE);

    for (s = 0u; ok && s < SCENE_COUNT; s++)
        run_scene((enum scene)s);

    printf("upload test: done, shutting down\n");
    sh4der_pvrx_wait_idle();
    sh4der_shafts_shutdown(&shafts);
    scene_free();
    sh4der_glow_free(&glow);
    if (focus.tex) {
        pvr_mem_free(focus.tex);
        focus.tex = NULL;
    }
    sh4der_pvrx_ta_errors(&ta_now);
    printf("upload test: TA error events");
    for (i = 0u; i < SH4DER_PVRX_TA_EVENTS; i++)
        printf(" %lu", (unsigned long)ta_now.n[i]);
    printf("\nupload test: list refusals %d\n", list_errors);
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    if (list_errors != 0)
        ok = 0;
    return ok ? 0 : 1;
}
