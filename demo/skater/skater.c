/*
 *   ███████╗██╗  ██╗ █████╗ ████████╗███████╗██████╗
 *   ██╔════╝██║ ██╔╝██╔══██╗╚══██╔══╝██╔════╝██╔══██╗
 *   ███████╗█████╔╝ ███████║   ██║   █████╗  ██████╔╝
 *   ╚════██║██╔═██╗ ██╔══██║   ██║   ██╔══╝  ██╔══██╗
 *   ███████║██║  ██╗██║  ██║   ██║   ███████╗██║  ██║
 *   ╚══════╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚══════╝╚═╝  ╚═╝
 *
 * SH4DER-PVR demo: a cartoon skater with a fur mohawk, the Dreamcast program.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A skater built from boxes (include/sh4der_boxfig.h) rolls round a ring on a board (include/sh4der_skate.h), pushes, hops
 * and kickflips, over a clay floor. The sun is fixed. Route B's self-shadow (include/sh4der_psm_raster.h): the skater's boxes
 * are drawn into a small depth map on the SH-4 every frame, the map moving with him, and every vertex of the skater, the floor
 * under him and the mohawk's skin is compared against it, so his limbs and his board shadow each other and the floor. The
 * mohawk is shell fur (include/sh4der_fur.h) on an ellipsoid on his head. The scene is skater_scene.h (plain C, host tested);
 * this file projects and sends it. It runs by itself, no pad needed: A held for two seconds goes back to
 * the suite's menu (include/sh4der_suite.h).
 *
 * One frame:
 *   1. The pose from the clock, the camera, the shadow map and every compare (skater_pose, skater_camera, skater_light).
 *   2. The opaque list, untextured: the floor window, the skater's boxes (a grid on each face, a strip a row) and the
 *      mohawk's skin, each through the camera's matrix and ksma_pvr_project, into the store queues.
 *   3. The translucent list, textured: each further fur shell, the head's matrix and the shell's gravity droop folded into XMTRX.
 *
 * Status: PROTOTYPE, NOT RUN on a console. Every value is ADVISED (a starting point, not measured); wiki/effects/boxfig.md,
 * wiki/effects/skate.md, wiki/effects/fur.md.
 */

#include <kos.h>
#include "sh4der_reset.h"
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "skater_scene.h"
#include "sh4der_pvrx.h"
#include "sh4der_suite.h"

#define TEX_SIZE   64u
#define TEX_BYTES  (TEX_SIZE * TEX_SIZE * 2u)
#define TEX_SEED   7u
#define TEX_COVER  40u                  /* percent of texels that are hairs */

static pvr_ptr_t      fur_tex;
static pvr_poly_hdr_t op_hdr, fur_hdr;
static shz_mat4x4_t   cam_mtx;

static int build_fur_texture(void) {
    static uint16_t texels[TEX_SIZE * TEX_SIZE];

    sh4der_fur_texture(texels, TEX_SIZE * TEX_SIZE, TEX_SEED, TEX_COVER);
    fur_tex = pvr_mem_malloc(TEX_BYTES);
    if (!fur_tex) return 0;
    pvr_txr_load(texels, fur_tex, TEX_BYTES);
    return 1;
}

static void build_headers(void) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&op_hdr, &cxt);

    /* the shells: translucent, textured, the vertex colour (alpha too) x the texture; see-through, so both sides draw */
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_TWIDDLED, TEX_SIZE, TEX_SIZE, fur_tex, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env     = PVR_TXRENV_MODULATEALPHA;
    pvr_poly_compile(&fur_hdr, &cxt);
}

/* The mohawk through the head: XMTRX = the camera, the head's frame, then the shell's gravity droop as a translation (it is in the
   head's frame, the same for every vertex of the shell). */
static void mohawk_matrix(const sh4der_fur_shell_t *shell) {
    const shz_vec3_t droop = sh4der_fur_droop(shell, shz_vec3_init(sk_gravity_local[0], sk_gravity_local[1], sk_gravity_local[2]));

    shz_xmtrx_load_4x4(&cam_mtx);
    shz_xmtrx_apply_4x4(&sk_wr[SK_R_HEAD]);
    shz_xmtrx_translate(droop.x, droop.y, droop.z);
}

static uint32_t send_mohawk(uint32_t sq, const sh4der_fur_shell_t *shell) {
    skater_fur_shell(shell);
    mohawk_matrix(shell);
    ksma_pvr_project(sk_m.scr, sk_m.src, SK_MO_V);
    for (unsigned r = 0; r < SK_MO_RINGS; r++)
        sq = sh4der_sqsend_ground(sq, &sk_m.scr[r * SK_MO_COLS], &sk_m.scr[(r + 1u) * SK_MO_COLS], SK_MO_COLS);
    return sq;
}

static void draw_frame(float t) {
    sh4der_fur_shell_t shell;
    uint32_t           sq;

    skater_pose(t);
    skater_camera(t, &cam_mtx, (float[3]){ 0.0f, 0.0f, 0.0f });
    skater_light();

    pvr_wait_ready();
    pvr_scene_begin();

    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&op_hdr, sizeof op_hdr);
    shz_xmtrx_load_4x4(&cam_mtx);                           /* the shadow compares left the map's matrix in XMTRX */
    ksma_pvr_project(sk_v.scr, sk_v.src, SK_FLOOR_V + sk_fig_v);
    sq = sh4der_sqsend_begin();
    for (unsigned p = 0; p < sk_patches; p++)
        for (unsigned r = 0; r + 1u < sk_patch[p].rows; r++)
            sq = sh4der_sqsend_ground(sq, &sk_v.scr[sk_patch[p].off + r * sk_patch[p].cols], &sk_v.scr[sk_patch[p].off + (r + 1u) * sk_patch[p].cols], sk_patch[p].cols);
    sh4der_fur_shell(&shell, &sk_fur, 0);                   /* the mohawk's skin, opaque */
    sq = send_mohawk(sq, &shell);
    sh4der_sqsend_end(sq);
    pvr_list_finish();

    pvr_list_begin(PVR_LIST_TR_POLY);
    pvr_prim(&fur_hdr, sizeof fur_hdr);
    sq = sh4der_sqsend_begin();
    for (uint32_t i = 1; i < sk_fur.shells; i++) {
        sh4der_fur_shell(&shell, &sk_fur, i);
        sq = send_mohawk(sq, &shell);
    }
    sh4der_sqsend_end(sq);
    pvr_list_finish();

    sh4der_pvrx_scene_finish();
}

/* the menu's start shuts the PVR down: the render-done hook goes off first */
static void leave_pvrx_(void) { sh4der_pvrx_wait_hook(0); }

int main(int argc, char **argv) {
    uint64_t t0;

    (void)argc;
    (void)argv;

    suite_init();                       /* on the suite disc: the menu's binary into RAM, before anything else */
    sh4der_reset_install();
    pvr_init_defaults();                /* direct lists, no vertex DMA: the store-queue sender needs that */
    sh4der_pvrx_wait_hook(1);
    suite_leave_hook(leave_pvrx_);

    if (!skater_init() || !build_fur_texture()) {
        printf("skater: the tables do not fit or there is no video memory for the hair\n");
        sh4der_pvrx_wait_hook(0);
        pvr_shutdown();
        return 1;
    }
    build_headers();
    {   /* the background is the floor's colour where it fades out */
        const uint32_t c = sk_shade_rgb(SK_C_FLOOR, SK_AMBIENT + SK_SUN * sk_light[1]);

        pvr_set_bg_color((float)((c >> 16) & 255u) * (1.0f / 255.0f), (float)((c >> 8) & 255u) * (1.0f / 255.0f), (float)(c & 255u) * (1.0f / 255.0f));
    }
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
    pvr_mem_free(fur_tex);
    sh4der_pvrx_wait_hook(0);
    suite_exit(SUITE_KEYS);             /* the menu (shuts the PVR down itself); comes back only on a disc with no menu */
    pvr_shutdown();
    return 0;
}
