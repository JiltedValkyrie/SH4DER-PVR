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
 * The screen is split in two halves by a divider (include/sh4der_split.h): the left half is the skin alone (fur OFF), the right
 * half the skin with the fur (fur ON). The divider sweeps by itself, slowly, left to right and back, and pauses at the middle
 * so both halves read; a trigger moves it by hand and holds the sweep while it is down. The ball keeps turning. A held for
 * two seconds goes back to the suite's menu (include/sh4der_suite.h).
 *
 * One frame:
 *   1. Spin the light and gravity into the ball's own space (two vectors through one rotation).
 *   2. Light every vertex once (sh4der_fur_grey), not once a shell.
 *   3. The skin: shell 0 on the opaque list, untextured, in its grey, over the whole screen (both halves share it).
 *   4. The right half's user clip, then each further shell on the translucent list, clipped to that half:
 *        a. XMTRX = the frame's matrix, then this shell's gravity droop as a translation (the same for every vertex)
 *        b. every vertex's strand (position + normal x puff) and colour
 *        c. ksma_pvr_project: transform, divide and 1 / w for the whole shell
 *        d. the strips into the store queues
 *   5. The dividing line and a label under each half, with no clip.
 *
 * Status: PROTOTYPE, NOT RUN on a console. Every value below is ADVISED (a starting point from the prototype this was ported
 * from, not measured) unless it says otherwise; wiki/effects/fur.md.
 */

#include <kos.h>
#include "sh4der_reset.h"
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "sh4der_fur.h"
#include "sh4der_sqsend.h"
#include "sh4der_pvrx.h"
#include "sh4der_split.h"
#include "sh4der_page.h"                /* the page kit's glyphs, for the two labels */
#include "sh4der_suite.h"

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
    ksma_sqsend_rec_t shell [POINTS];
    ksma_sqsend_rec_t screen[POINTS];
} verts;

/* The labels: "FUR OFF" and "FUR ON" in the page kit's 8 x 16 glyphs, one texture of two 64-pixel cells side by side. */
#define LABEL_W       128u
#define LABEL_H       16u
#define LABEL_CELL    64u
#define LABEL_Y       424.0f          /* inside the title-safe area (the bottom is 432), under the ball */
#define LABEL_Z       10.0f           /* 1 / w: in front of everything the scene draws */
#define LINE_ARGB     0xffc0c0c0u

static const char *const label_text[2] = { "FUR OFF", "FUR ON" };

static sh4der_fur_params_t fur;
static pvr_ptr_t           fur_tex, label_tex;
static pvr_poly_hdr_t      skin_hdr, fur_hdr, dummy_hdr, line_hdr, label_hdr;
static shz_mat4x4_t        frame_mtx;   /* screen x perspective x camera x spin */
static shz_vec3_t          light_world, gravity_world, light_local, gravity_local;

static void build_skin(void) {
    for (int r = 0; r < ROWS; r++) {
        const shz_sincos_t ring = shz_sincosf((float)r * (SHZ_F_PI / RINGS));

        for (int c = 0; c < COLS; c++) {
            const shz_sincos_t slice = shz_sincosf((float)c * (2.0f * SHZ_F_PI / SLICES));
            const shz_vec3_t   n     = shz_vec3_init(ring.sin * slice.cos, ring.cos, ring.sin * slice.sin);
            skin_point_t         *s  = &skin[r * COLS + c];
            ksma_sqsend_rec_t *v  = &verts.shell[r * COLS + c];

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
    cxt.gen.culling   = PVR_CULLING_NONE;
    cxt.gen.clip_mode = PVR_USERCLIP_INSIDE;     /* the shells stay inside the right half's clip */
    cxt.txr.env       = PVR_TXRENV_MODULATEALPHA;
    pvr_poly_compile(&fur_hdr, &cxt);

    /* The polygon that goes before a change of clip (the core takes the new clip one polygon early), the dividing line,
       and the labels: translucent, no clip, drawn over everything. */
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&dummy_hdr, &cxt);
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    pvr_poly_compile(&line_hdr, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, LABEL_W, LABEL_H, label_tex, PVR_FILTER_NEAREST);
    cxt.gen.culling      = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write      = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&label_hdr, &cxt);
}

/* The two labels into one texture: white, the glyph's cover as alpha. */
static int build_label_texture(void) {
    static uint16_t texels[LABEL_W * LABEL_H];

    for (unsigned l = 0; l < 2; l++)
        for (unsigned i = 0; label_text[l][i]; i++) {
            const unsigned c = (unsigned char)label_text[l][i];
            const uint8_t (*gl)[PG_CW] = pg_glyph[c >= 32u && c < 127u ? c - 32u : 0u];

            for (unsigned y = 0; y < PG_CH; y++)
                for (unsigned x = 0; x < PG_CW; x++)
                    texels[y * LABEL_W + l * LABEL_CELL + i * PG_CW + x] = (uint16_t)(((gl[y][x] >> 4) << 12) | 0x0fffu);
        }
    label_tex = pvr_mem_malloc(sizeof texels);
    if (!label_tex) return 0;
    pvr_txr_load(texels, label_tex, sizeof texels);
    return 1;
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
        ksma_sqsend_rec_t *v = &verts.shell[i];

        v->x    = strand.x;
        v->y    = strand.y;
        v->z    = strand.z;
        v->argb = sh4der_fur_argb(shell, shade[i]);
    }
    ksma_pvr_project(verts.screen, verts.shell, POINTS);

    for (int r = 0; r < RINGS; r++)
        sq = sh4der_sqsend_ground(sq, &verts.screen[r * COLS], &verts.screen[(r + 1) * COLS], COLS);
    return sq;
}

/* One textured or plain rectangle on the translucent list. */
static void rect(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t argb) {
    static pvr_vertex_t q[4] __attribute__((aligned(32)));
    const float xs[4] = { x0, x1, x0, x1 }, ys[4] = { y0, y0, y1, y1 };
    const float us[4] = { u0, u1, u0, u1 }, vs[4] = { v0, v0, v1, v1 };

    for (int i = 0; i < 4; i++) {
        q[i].flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        q[i].x = xs[i]; q[i].y = ys[i]; q[i].z = LABEL_Z;
        q[i].u = us[i]; q[i].v = vs[i];
        q[i].argb = argb; q[i].oargb = 0;
    }
    pvr_prim(q, sizeof q);
}

/* The dividing line, and a label centred under each half. */
static void draw_overlay(unsigned d, const sh4der_split_half_t half[2]) {
    if (!sh4der_split_at_end(d, SH4DER_SPLIT_COLS)) {
        pvr_prim(&line_hdr, sizeof line_hdr);
        rect(sh4der_split_x(d) - 1.0f, 0.0f, sh4der_split_x(d) + 1.0f, SCREEN_H, 0.0f, 0.0f, 0.0f, 0.0f, LINE_ARGB);
    }
    pvr_prim(&label_hdr, sizeof label_hdr);
    for (unsigned l = 0; l < 2; l++) {
        const unsigned w = (unsigned)strlen(label_text[l]) * PG_CW;
        const int      x = sh4der_split_label_x(&half[l], w);

        if (x < 0) continue;
        rect((float)x, LABEL_Y, (float)(x + (int)w), LABEL_Y + (float)LABEL_H,
             (float)(l * LABEL_CELL) * (1.0f / LABEL_W), 0.0f, (float)(l * LABEL_CELL + w) * (1.0f / LABEL_W), 1.0f, 0xffffffffu);
    }
}

static void draw_frame(float spin, unsigned d) {
    sh4der_split_half_t half[2];
    sh4der_fur_shell_t  shell;
    uint32_t            sq;

    sh4der_split_halves(d, SH4DER_SPLIT_COLS, SH4DER_SPLIT_ROWS, &half[0], &half[1]);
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
    if (!half[1].hidden && sh4der_pvrx_clip_set(&dummy_hdr, half[1].tx0, half[1].ty0, half[1].tx1, half[1].ty1)) {
        pvr_prim(&fur_hdr, sizeof fur_hdr);
        sq = sh4der_sqsend_begin();
        for (uint32_t i = 1; i < fur.shells; i++) {
            sh4der_fur_shell(&shell, &fur, i);
            sq = draw_shell(sq, &shell);
        }
        sh4der_sqsend_end(sq);
    }
    draw_overlay(d, half);
    pvr_list_finish();

    sh4der_pvrx_scene_finish();
}

/* the menu's start shuts the PVR down: the render-done hook goes off first */
static void leave_pvrx_(void) { sh4der_pvrx_wait_hook(0); }

int main(int argc, char **argv) {
    sh4der_split_sweep_t sweep;
    sh4der_split_step_t  step = { 0, 0u };
    unsigned             d = sh4der_split_middle(SH4DER_SPLIT_COLS);
    float                spin = 0.0f;

    (void)argc;
    (void)argv;

    suite_init();                       /* on the suite disc: the menu's binary into RAM, before anything else */
    sh4der_reset_install();
    pg_init();
    pvr_init_defaults();                /* direct lists, no vertex DMA: the store-queue sender needs that */
    sh4der_pvrx_wait_hook(1);
    suite_leave_hook(leave_pvrx_);

    sh4der_fur_init(&fur);
    fur.shells = SHELLS;
    fur.length = FUR_LENGTH;
    fur.sway   = SWAY;
    fur.ambient = AMBIENT;
    fur.root   = FUR_ROOT;

    light_world   = shz_vec3_normalize(shz_vec3_init(0.8f, 0.8f, 1.0f));
    gravity_world = shz_vec3_init(0.0f, -2.0f, 0.0f);

    build_skin();
    if (!build_fur_texture() || !build_label_texture()) {
        printf("fur: no video memory for the textures\n");
        sh4der_pvrx_wait_hook(0);
        pvr_shutdown();
        return 1;
    }
    build_headers();
    sh4der_split_sweep_init(&sweep, (uint32_t)timer_ms_gettime64());
    suite_music_keep();                 /* the menu's music carries on in this live view */

    for (;;) {
        maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t   *st  = pad ? maple_dev_status(pad) : NULL;
        const int       lt  = st && st->ltrig > 128, rt = st && st->rtrig > 128;

        if (st) suite_hold_quit(st->buttons);                                   /* A held 2 s: the menu */
        if (st && (st->buttons & CONT_START) && !suite_present()) break;     /* no menu to go back to: START ends it */

        d = sh4der_split_step(&step, d, SH4DER_SPLIT_COLS, lt, rt);          /* a trigger moves the divider ... */
        d = sh4der_split_sweep(&sweep, d, SH4DER_SPLIT_COLS, (uint32_t)timer_ms_gettime64(), lt || rt);   /* ... and holds the sweep */
        draw_frame(spin, d);
        spin += SPIN_SPEED;
    }

    sh4der_pvrx_wait_idle();
    pvr_mem_free(label_tex);
    pvr_mem_free(fur_tex);
    sh4der_pvrx_wait_hook(0);
    suite_exit(SUITE_KEYS);             /* the menu (shuts the PVR down itself); comes back only on a disc with no menu */
    pvr_shutdown();
    return 0;
}
