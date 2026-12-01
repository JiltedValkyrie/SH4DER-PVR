/*
 *   ███████╗██╗   ██╗██████╗
 *   ██╔════╝██║   ██║██╔══██╗
 *   █████╗  ██║   ██║██████╔╝
 *   ██╔══╝  ██║   ██║██╔══██╗
 *   ██║     ╚██████╔╝██║  ██║
 *   ╚═╝      ╚═════╝ ╚═╝  ╚═╝
 *
 * SH4DER-PVR demo: shell fur on a spinning ball (sh4der_fur.h), the Dreamcast program.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * The ball is a UV sphere. It is drawn once as an opaque skin, then SHELLS - 1 more times on the translucent list, each copy
 * pushed further out along its normals, fainter, and pulled by gravity. The fur texture is noise full of holes, so the stacked
 * copies read as hairs. The routines (a shell's offset, droop and alpha, the lighting, the texture) are include/sh4der_fur.h;
 * this file is the scene: the ball, the camera, the draw order. Credits and licences: CREDITS.md next to this file.
 *
 * One frame:
 *   1. Spin the light and gravity into the ball's own space (two vectors through one rotation).
 *   2. Light every vertex once (sh4der_fur_grey), not once a shell.
 *   3. The skin: shell 0 on the opaque list, untextured, in its grey.
 *   4. Each further shell on the translucent list:
 *        a. XMTRX = the frame's matrix, then this shell's gravity droop as a translation (the same for every vertex)
 *        b. every vertex's strand (position + normal x puff) and colour
 *        c. shz_dce_pvr_project: transform, divide and 1 / w for the whole shell
 *        d. the strips into the store queues
 *
 * Status: PROTOTYPE, NOT RUN on a console. Every value below is ADVISED (a starting point from the prototype this was ported
 * from, not measured) unless it says otherwise; wiki/effects/fur.md.
 */

#include <kos.h>

#include <sh4zam/shz_sh4zam.h>
#include <sh4zam_dce/shz_dce_pvr.h>
#include "sh4der_fur.h"
#include "sh4der_sqsend.h"
#include "sh4der_pvrx.h"

/* The fur. SHELLS counts the skin; the last shell sits at (SHELLS - 1) / SHELLS of FUR_LENGTH. ADVISED. */
#define SHELLS        16u
#define FUR_LENGTH    0.25f
#define SWAY          0.05f
#define AMBIENT       0.3f
#define FUR_ROOT      0.6f          /* the skin's brightness against the tips: hair shades itself (1 is flat). ADVISED, NOT RUN */
#define UV_SCALE      4.0f          /* texture tiles round the ball; bigger is thinner, denser hair */
#define SPIN_SPEED    0.01f         /* radians a frame */

#define TEX_SIZE      64u
#define TEX_BYTES     (TEX_SIZE * TEX_SIZE * 2u)
#define TEX_SEED      1u
#define TEX_COVER     35u           /* percent of texels that are hairs */

#define FOV_DEGREES   60.0f
#define CAMERA_DIST   4.0f          /* the ball sits this far down -Z */
#define SCREEN_W      640.0f
#define SCREEN_H      480.0f

/* The ball: RINGS rings of SLICES points, the last slice repeating the first so the texture wraps without a seam. */
#define RINGS         12
#define SLICES        24
#define ROWS          (RINGS + 1)
#define COLS          (SLICES + 1)
#define POINTS        (ROWS * COLS)

typedef struct {
    shz_vec3_t pos;
    shz_vec3_t normal;
} skin_point_t;

static skin_point_t skin[POINTS];       /* in the ball's space; a unit sphere, so the normal is the position */
static uint8_t      shade[POINTS];      /* the frame's grey a vertex */

/* One shell's vertices before and after the projector, in one struct so the two arrays sit 10,400 bytes apart and not a
   multiple of the operand cache's 16 KB (they would evict each other record for record). `shell` keeps its flags, texture
   coordinates and offset colour from startup; a shell rewrites x, y, z and the colour. `screen` goes to the TA as it is.
   The pair is 20,800 bytes, more than the cache: the loops stream, they do not stay resident. */
static struct {
    shz_dce_sqsend_rec_t shell [POINTS];
    shz_dce_sqsend_rec_t screen[POINTS];
} verts;

static sh4der_fur_params_t fur;
static pvr_ptr_t           fur_tex;
static pvr_poly_hdr_t      skin_hdr, fur_hdr;
static shz_mat4x4_t        frame_mtx;   /* screen x perspective x camera x spin */
static shz_vec3_t          light_world, gravity_world, light_local, gravity_local;

static void build_skin(void) {
    for (int r = 0; r < ROWS; r++) {
        const shz_sincos_t ring = shz_sincosf((float)r * (SHZ_F_PI / RINGS));

        for (int c = 0; c < COLS; c++) {
            const shz_sincos_t slice = shz_sincosf((float)c * (2.0f * SHZ_F_PI / SLICES));
            const shz_vec3_t   n     = shz_vec3_init(ring.sin * slice.cos, ring.cos, ring.sin * slice.sin);
            skin_point_t         *s  = &skin[r * COLS + c];
            shz_dce_sqsend_rec_t *v  = &verts.shell[r * COLS + c];

            s->pos    = n;
            s->normal = n;

            /* Every record says plain vertex: a row belongs to two strips and the sender stamps each strip's last. A
               zeroed flags word would end the whole list. */
            v->flags = PVR_CMD_VERTEX;
            v->u     = (float)c * (UV_SCALE / SLICES);
            v->v     = (float)r * (UV_SCALE / RINGS);
            v->oargb = 0;
        }
    }
}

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
    pvr_poly_compile(&skin_hdr, &cxt);

    /* Translucent, textured, vertex colour (alpha too) x the texture: that is what fades the outer shells. Fur is
       see-through, so both sides draw. The opaque skin writes depth, so shells behind it are cut. */
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_TWIDDLED, TEX_SIZE, TEX_SIZE, fur_tex, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env     = PVR_TXRENV_MODULATEALPHA;
    pvr_poly_compile(&fur_hdr, &cxt);
}

/* The ball only spins round Y, so the world's light and gravity reach its space by spinning back the other way. */
static void frame_begin(float spin) {
    shz_xmtrx_init_rotation_y(-spin);
    light_local   = shz_xmtrx_transform_vec3(light_world);
    gravity_local = shz_xmtrx_transform_vec3(gravity_world);

    /* SH4ZAM stacks like OpenGL, each call multiplying on the right: read it bottom to top, the order a vertex goes
       through. */
    shz_xmtrx_init_identity();
    shz_xmtrx_screen(SCREEN_W, SCREEN_H);
    shz_xmtrx_perspective(SHZ_DEG_TO_RAD(FOV_DEGREES), SCREEN_W / SCREEN_H, 0.0f);
    shz_xmtrx_translate(0.0f, 0.0f, -CAMERA_DIST);
    shz_xmtrx_rotate_y(spin);
    shz_xmtrx_store_4x4(&frame_mtx);

    for (int i = 0; i < POINTS; i++)
        shade[i] = (uint8_t)sh4der_fur_grey(light_local, skin[i].normal, fur.ambient);
}

/* One shell to the TA. The projector and the sender both leave XMTRX as they found it, so it is loaded once a shell: the
   frame's matrix, then the shell's gravity droop as a translation. */
static uint32_t draw_shell(uint32_t sq, const sh4der_fur_shell_t *shell) {
    const shz_vec3_t droop = sh4der_fur_droop(shell, gravity_local);

    shz_xmtrx_load_4x4(&frame_mtx);
    shz_xmtrx_translate(droop.x, droop.y, droop.z);

    for (int i = 0; i < POINTS; i++) {
        const shz_vec3_t strand = sh4der_fur_strand(skin[i].pos, skin[i].normal, shell->puff);
        shz_dce_sqsend_rec_t *v = &verts.shell[i];

        v->x    = strand.x;
        v->y    = strand.y;
        v->z    = strand.z;
        v->argb = sh4der_fur_argb(shell, shade[i]);
    }
    shz_dce_pvr_project(verts.screen, verts.shell, POINTS);

    for (int r = 0; r < RINGS; r++)
        sq = sh4der_sqsend_ground(sq, &verts.screen[r * COLS], &verts.screen[(r + 1) * COLS], COLS);
    return sq;
}

static void draw_frame(float spin) {
    sh4der_fur_shell_t shell;
    uint32_t           sq;

    frame_begin(spin);

    pvr_wait_ready();
    pvr_scene_begin();

    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&skin_hdr, sizeof skin_hdr);
    sq = sh4der_sqsend_begin();
    sh4der_fur_shell(&shell, &fur, 0);
    sq = draw_shell(sq, &shell);
    sh4der_sqsend_end(sq);
    pvr_list_finish();

    pvr_list_begin(PVR_LIST_TR_POLY);
    pvr_prim(&fur_hdr, sizeof fur_hdr);
    sq = sh4der_sqsend_begin();
    for (uint32_t i = 1; i < fur.shells; i++) {
        sh4der_fur_shell(&shell, &fur, i);
        sq = draw_shell(sq, &shell);
    }
    sh4der_sqsend_end(sq);
    pvr_list_finish();

    sh4der_pvrx_scene_finish();
}

static int start_pressed(void) {
    maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t   *st  = pad ? maple_dev_status(pad) : NULL;

    return st && (st->buttons & CONT_START);
}

int main(int argc, char **argv) {
    float spin = 0.0f;

    (void)argc;
    (void)argv;

    pvr_init_defaults();                /* direct lists, no vertex DMA: the store-queue sender needs that */
    sh4der_pvrx_wait_hook(1);

    sh4der_fur_init(&fur);
    fur.shells = SHELLS;
    fur.length = FUR_LENGTH;
    fur.sway   = SWAY;
    fur.ambient = AMBIENT;
    fur.root   = FUR_ROOT;

    light_world   = shz_vec3_normalize(shz_vec3_init(0.8f, 0.8f, 1.0f));
    gravity_world = shz_vec3_init(0.0f, -2.0f, 0.0f);

    build_skin();
    if (!build_fur_texture()) {
        printf("fur: no video memory for the texture\n");
        sh4der_pvrx_wait_hook(0);
        pvr_shutdown();
        return 1;
    }
    build_headers();

    while (!start_pressed()) {
        draw_frame(spin);
        spin += SPIN_SPEED;
    }

    sh4der_pvrx_wait_idle();
    pvr_mem_free(fur_tex);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    return 0;
}
