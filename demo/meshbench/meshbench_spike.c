/* SH4DER-PVR: the mesh spike. Four questions about sending a real mesh to the PVR, one row
   each.

   demo/meshbench/meshbench_spike.c (build: demo/meshbench/build.py)
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS.

   The mesh. The first 170 triangles (510 vertices) of the wagon model in demo/models, scaled to
   fit and lit once by a fixed light. Sixteen copies are drawn each frame in a 4 x 4 grid of
   tiles, each turning at its own angle.

   Row 1, operand-cache RAM. Each frame every copy is turned to screen coordinates, packed into
   16-byte vertices (x, y, 1/w, colour) and sent as strips. The packed vertices go either into an
   ordinary cached RAM buffer or into the 8 KB of RAM the operand cache can give up
   (dcache_toggle_ocram). Same maths, same packing, same send. The time the SH-4 spends per
   frame is compared.

   Row 2, intensity vertices. Sixteen ready-made copies are sent each frame, once as packed ARGB
   vertices and once as intensity vertices (one float per vertex, the colour in the polygon
   header). Both are 32-byte records through the same sender. The send time, the time until the
   list is closed and the render time are compared.

   Row 3, large triangles. Twenty-four triangles that each cover most of the screen are sent
   whole, split 2 x 2 (4 pieces each) and split 4 x 4 (16 pieces each), twice each in turn
   (include/sh4der_tri_split.h). The send time, the list time, the render time, the events for
   a full bin pool and the vertex buffer used are compared.

   Row 4, torch beam. A torch beam over two big triangles, drawn six ways: lit per vertex,
   whole or split, and per pixel through a bump pass with the beam as an intensity layer, an
   additive layer, one screen quad, or one screen quad faded per surface in the secondary
   accumulation buffer. The render times are compared, and each way is held on screen with its
   name for a look.

   The list time is from the start of the scene to the return of pvr_list_finish: the store
   queues stall when the Tile Accelerator's input is full, so it follows the accelerator's time.
   It is not a timestamp taken inside the accelerator.

   The result is printed as text (NETRUN) or shown on pages; Start runs everything again. */

#include <kos.h>
#include "sh4der_reset.h"
#include <dc/cache.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"
#include "sh4der_pvrx.h"
#include "sh4der_sqsend.h"
#include "sh4der_tri_split.h"
#include "sh4der_torch.h"
#include "sh4der_bumplit.h"
#include <ksma_twiddle.h>
#include "meshbench_model.h"

/* NETRUN=1 (build.py --netrun): the program carries the network loader
   (tools/netload/sh4der_netload.h): result lines go out over the network, and a new program sent by
   tools/netload.py starts at the next safe point. 0, the default, for a disc. */
#ifndef NETRUN
#define NETRUN 0
#endif
#if NETRUN
KOS_INIT_FLAGS(INIT_DEFAULT);   /* the loader starts the network itself */
#include "sh4der_netload.h"
#define NET_POLL() sh4der_netload_poll()
#define NET_SHOT(name) ((void)sh4der_netshot(name))
/* build.py --shot-dir: screenshots go to files on the PC under dcload's /pc/; the folder comes
   in bare. */
#define SHOT_WORDS(x) #x
#define SHOT_TEXT(x) SHOT_WORDS(x)
#define PG_OUT(str) sh4der_netload_log(str)
#define PG_OUT_PREFIXED(str) sh4der_netload_log(str)
#else
KOS_INIT_FLAGS(INIT_DEFAULT);
#define NET_POLL() ((void)0)
#define NET_SHOT(name) ((void)0)
#endif

#define PG_PREFIX "mesh"
#define PG_LINES_MAX 120u
/* This test draws no graphs: the page header's plot calls stay unused. */
#pragma GCC diagnostic ignored "-Wunused-function"
#include "sh4der_page.h"
#include "sh4der_testmenu.h"
#define say pg_say

#define MB_TRIS        170u
#define MB_VERTS       (MB_TRIS * 3u)
#define MB_COPIES      16u
#define TILE_COLS      4u
#define TILE_W         160.0f
#define TILE_H         120.0f
#define MESH_RADIUS_PX 55.0f
#define CAM_DIST       3.0f
#define TURN_STEP      0.4f            /* radians between copies */
#define TURN_RATE      0.02f           /* radians per frame */
#define OCRAM_ADDR     0x7c001000u
#define OCRAM_BYTES    8192u
#define WARM_FRAMES    30u
#define MEAS_FRAMES    120u
#define BIG_TRIS       24u
#define BIG_MAX_SPLIT  4u
#define IDX_MAX        (BIG_TRIS * BIG_MAX_SPLIT * BIG_MAX_SPLIT * 3u)
#define VERTEX_BUF     (1024u * 1024u)
#define RND_NS_MAX     1000000000u
#define PASSES_MAX     16u
#define Z_BIG          0.01f
#define Z_BIG_STEP     0.003f

static const float light_dir[3] = { 0.4f, 0.8f, 0.45f };
static const float face_rgb[3] = { 120.0f, 150.0f, 120.0f };
static const float ambient = 0.30f;

/* ---- the mesh, built once ---- */

static float mesh_pos[MB_VERTS][3];
static float mesh_light[MB_VERTS];
static uint32_t mesh_argb[MB_VERTS] __attribute__((aligned(32)));
static float scr[MB_VERTS * 3u] __attribute__((aligned(32)));
static ksma_sqsend_mvtx_t ram_mesh[MB_VERTS] __attribute__((aligned(32)));
static uint16_t idx_seq[IDX_MAX] __attribute__((aligned(32)));
static ksma_sqsend_rec_t rec_argb[MB_COPIES][MB_VERTS];
static ksma_sqsend_rec_t rec_int[MB_COPIES][MB_VERTS];
static ksma_sqsend_rec_t big_rec[3][BIG_TRIS * BIG_MAX_SPLIT * BIG_MAX_SPLIT * 3u];
static uint32_t big_tris[3];
static pvr_poly_hdr_t hdr_argb;
static pvr_poly_hdr_t hdr_int;
static sh4der_fault_crumbs_t crumbs;
static float turn;
static int ocram_ok;

static uint32_t pack_argb(float r, float g, float b) {
    return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void mesh_build(void) {
    float lo[3] = { 1e9f, 1e9f, 1e9f };
    float hi[3] = { -1e9f, -1e9f, -1e9f };
    float lmag = shz_sqrtf(light_dir[0] * light_dir[0] + light_dir[1] * light_dir[1] +
                           light_dir[2] * light_dir[2]);
    const float linv = shz_invf(lmag);
    float centre[3];
    float radius = 0.0f;
    uint32_t i;
    uint32_t k;

    for (i = 0u; i < MB_VERTS; i++)
        for (k = 0u; k < 3u; k++) {
            const float p = wagon_v[i * 6u + k];

            lo[k] = p < lo[k] ? p : lo[k];
            hi[k] = p > hi[k] ? p : hi[k];
        }
    for (k = 0u; k < 3u; k++) {
        const float half = (hi[k] - lo[k]) * 0.5f;

        centre[k] = lo[k] + half;
        radius = half > radius ? half : radius;
    }
    radius = shz_invf(radius);
    for (i = 0u; i < MB_VERTS; i++) {
        const float *n = &wagon_v[i * 6u + 3u];
        const float lit = (n[0] * light_dir[0] + n[1] * light_dir[1] + n[2] * light_dir[2]) * linv;
        const float s = ambient + (1.0f - ambient) * (lit > 0.0f ? lit : 0.0f);

        for (k = 0u; k < 3u; k++)
            mesh_pos[i][k] = (wagon_v[i * 6u + k] - centre[k]) * radius;
        mesh_light[i] = s;
        mesh_argb[i] = pack_argb(face_rgb[0] * s, face_rgb[1] * s, face_rgb[2] * s);
    }
    for (i = 0u; i < IDX_MAX; i++)
        idx_seq[i] = (uint16_t)i;
}

/* Turns the mesh by ang and writes x, y and 1/w for every vertex into out (three floats each),
   with the centre of the copy at (ox, oy). */
static void place(float *out, float ang, float ox, float oy) {
    const float k0 = MESH_RADIUS_PX * CAM_DIST;
    uint32_t i;

    shz_xmtrx_init_rotation_y(ang);
    for (i = 0u; i < MB_VERTS; i++) {
        const shz_vec3_t r = shz_xmtrx_transform_vec3(
            shz_vec3_init(mesh_pos[i][0], mesh_pos[i][1], mesh_pos[i][2]));
        const float iw = shz_invf(r.z + CAM_DIST);
        const float k = k0 * iw;

        out[i * 3u] = ox + r.x * k;
        out[i * 3u + 1u] = oy - r.y * k;
        out[i * 3u + 2u] = iw;
    }
}

static void tile_centre(uint32_t c, float *ox, float *oy) {
    *ox = TILE_W * 0.5f + TILE_W * (float)(c % TILE_COLS);
    *oy = TILE_H * 0.5f + TILE_H * (float)(c / TILE_COLS);
}

static void set_rec(ksma_sqsend_rec_t *r, const float *xyi, float u, uint32_t argb) {
    r->flags = PVR_CMD_VERTEX;
    r->x = xyi[0];
    r->y = xyi[1];
    r->z = xyi[2];
    r->u = u;
    r->v = 0.0f;
    r->argb = argb;
    r->oargb = 0u;
}

/* Sixteen still copies as ARGB records and as intensity records. */
static void copies_build(void) {
    uint32_t c;
    uint32_t i;

    for (c = 0u; c < MB_COPIES; c++) {
        float ox;
        float oy;

        tile_centre(c, &ox, &oy);
        place(scr, (float)c * TURN_STEP, ox, oy);
        for (i = 0u; i < MB_VERTS; i++) {
            set_rec(&rec_argb[c][i], &scr[i * 3u], 0.0f, mesh_argb[i]);
            set_rec(&rec_int[c][i], &scr[i * 3u], mesh_light[i], 0u);
        }
    }
}

/* The big triangles, whole and split. Every one reaches past the screen's edges. */
static void big_build(void) {
    static const uint32_t split[3] = { 1u, 2u, 4u };
    uint32_t v;

    for (v = 0u; v < 3u; v++) {
        uint32_t out = 0u;
        uint32_t t;

        for (t = 0u; t < BIG_TRIS; t++) {
            const float f = (float)t;
            const float z = Z_BIG + Z_BIG_STEP * f;
            const float abc[9] = { -120.0f - 3.0f * f, -100.0f, z,
                                   760.0f, -60.0f + 2.0f * f, z,
                                   -80.0f, 600.0f + 3.0f * f, z };
            const uint32_t argb = pack_argb(60.0f + 7.0f * f, 200.0f - 5.0f * f,
                                            90.0f + 3.0f * f);
            float pieces[SH4DER_TRI_SPLIT_MAX * SH4DER_TRI_SPLIT_MAX * SH4DER_TRI_SPLIT_VALUES];
            const uint32_t n = sh4der_tri_split_xyz(pieces, abc, split[v]);
            uint32_t p;

            for (p = 0u; p < n * 3u; p++)
                set_rec(&big_rec[v][out++], &pieces[p * 3u], 0.0f, argb);
        }
        big_tris[v] = out / 3u;
    }
}

static void headers_build(void) {
    pvr_poly_cxt_t cxt;
    uint32_t *w;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_argb, &cxt);
    pvr_poly_compile(&hdr_int, &cxt);
    w = (uint32_t *)(void *)&hdr_int;
    w[0] = (w[0] & ~(3u << 4)) | ((uint32_t)PVR_CLRFMT_INTENSITY << 4);
    ((float *)(void *)w)[4] = 1.0f;
    ((float *)(void *)w)[5] = face_rgb[0] * (1.0f / 255.0f);
    ((float *)(void *)w)[6] = face_rgb[1] * (1.0f / 255.0f);
    ((float *)(void *)w)[7] = face_rgb[2] * (1.0f / 255.0f);
}

/* ---- the passes ---- */

typedef struct {
    uint64_t send_ns;
    uint64_t list_ns;
    uint64_t rnd_ns;
    uint64_t frame_ns;
    uint32_t frames;
    uint32_t ta[SH4DER_PVRX_TA_EVENTS];
    uint32_t vtx_bytes;
} pass_t;

typedef uint32_t (*draw_fn)(uint32_t sq, uint32_t arg);

static uint32_t draw_ocram(uint32_t sq, uint32_t ocram) {
    ksma_sqsend_mvtx_t *buf = ocram ? (ksma_sqsend_mvtx_t *)(uintptr_t)OCRAM_ADDR : ram_mesh;
    uint32_t c;

    for (c = 0u; c < MB_COPIES; c++) {
        float ox;
        float oy;

        tile_centre(c, &ox, &oy);
        place(scr, turn + (float)c * TURN_STEP, ox, oy);
        ksma_sqsend_pack_model(buf, scr, mesh_argb, MB_VERTS);
        sq = ksma_sqsend_model_batch_16b_swp(sq, buf, idx_seq, MB_TRIS, 3u);
    }
    return sq;
}

static uint32_t draw_colours(uint32_t sq, uint32_t intensity) {
    uint32_t c;

    for (c = 0u; c < MB_COPIES; c++)
        sq = ksma_sqsend_model_batch(sq, intensity ? rec_int[c] : rec_argb[c], idx_seq,
                                     MB_TRIS, 3u);
    return sq;
}

static uint32_t draw_split(uint32_t sq, uint32_t variant) {
    return ksma_sqsend_model_batch(sq, big_rec[variant], idx_seq, big_tris[variant], 3u);
}

static const char *pass_tag = "";

/* One raw line per finished pass, flushed, so a stop late in the run leaves the earlier ones. */
static void echo_pass(const pass_t *p) {
    char line[160];

    snprintf(line, sizeof line,
             "mesh %s: send %u us, list %u us, render %u us, frame %u us, pool %u, buffer %u",
             pass_tag, (unsigned)(p->send_ns / (MEAS_FRAMES * 1000u)),
             (unsigned)(p->list_ns / (MEAS_FRAMES * 1000u)),
             (unsigned)(p->frames ? p->rnd_ns / (p->frames * 1000u) : 0u),
             (unsigned)(p->frames ? p->frame_ns / (p->frames * 1000u) : 0u),
             (unsigned)p->ta[SH4DER_PVRX_TA_OPB], (unsigned)p->ta[SH4DER_PVRX_TA_PARAM]);
    PG_OUT(line);
    fflush(stdout);
}

static void run_pass(pass_t *p, draw_fn fn, uint32_t arg, const pvr_poly_hdr_t *hdr) {
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    sh4der_pvrx_ta_t d;
    pvr_stats_t st;
    uint64_t t_prev = 0u;
    uint32_t f;
    uint32_t i;

    shz_memset8(p, 0u, sizeof *p);
    sh4der_pvrx_ta_errors(&ta0);
    ta1 = ta0;
    for (f = 0u; f < WARM_FRAMES + MEAS_FRAMES && !tm_poll(); f++) {
        const int measured = f >= WARM_FRAMES;
        uint64_t t_scene;
        uint64_t t0;
        uint64_t t1;
        uint64_t t2;
        uint32_t sq;
        const uint64_t t_frame = timer_ns_gettime64();

        sh4der_pvrx_wait_idle();
        pvr_get_stats(&st);
        if (f == WARM_FRAMES)
            sh4der_pvrx_ta_errors(&ta0);
        if (measured && st.rnd_last_time > 0u && st.rnd_last_time < RND_NS_MAX) {
            p->rnd_ns += st.rnd_last_time;
            p->frame_ns += t_frame - t_prev;
            p->vtx_bytes = (uint32_t)st.vtx_buffer_used;
            p->frames++;
        }
        t_prev = t_frame;
        turn += TURN_RATE;
        NET_POLL();
        sh4der_pvrx_scene_begin();
        t_scene = timer_ns_gettime64();
        pvr_list_begin(PVR_LIST_OP_POLY);
        sq = sh4der_sqsend_begin();
        sq = sh4der_sqsend_hdr(sq, hdr);
        t0 = timer_ns_gettime64();
        sq = fn(sq, arg);
        sh4der_sqsend_end(sq);
        t1 = timer_ns_gettime64();
        pvr_list_finish();
        t2 = timer_ns_gettime64();
        sh4der_pvrx_scene_finish();
        if (measured) {
            p->send_ns += t1 - t0;
            p->list_ns += t2 - t_scene;
        }
        sh4der_fault_beat(&crumbs);
    }
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &d);
    for (i = 0u; i < SH4DER_PVRX_TA_EVENTS; i++)
        p->ta[i] = d.n[i];
    echo_pass(p);
}

static int pvr_up;

static void pvr_start(void) {
    pvr_init_params_t p = pvr_default_params;

    p.opb_sizes[PVR_LIST_OP_POLY] = PVR_BINSIZE_32;
    p.opb_sizes[PVR_LIST_OP_MOD] = PVR_BINSIZE_0;
    p.opb_sizes[PVR_LIST_TR_POLY] = PVR_BINSIZE_0;
    p.opb_sizes[PVR_LIST_TR_MOD] = PVR_BINSIZE_0;
    p.opb_sizes[PVR_LIST_PT_POLY] = PVR_BINSIZE_0;
    p.vertex_buf_size = VERTEX_BUF;
    p.dma_enabled = 0;
    pvr_init(&p);
    pvr_up = 1;
    pvr_set_bg_color(0.05f, 0.05f, 0.08f);
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
}

static void pvr_stop(void) {
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    pvr_up = 0;
}

/* What the network loader runs before it starts a new program: the PVR down. */
static void net_cleanup(void) {
    if (pvr_up)
        pvr_stop();
}

/* ---- the OCRAM switch ---- */

static void ocram_on(void) {
    arch_dcache_purge_all();
    dcache_toggle_ocram(true);
}

static void ocram_off(void) {
    dcache_toggle_ocram(false);
    arch_dcache_purge_all();
}

/* Writes a pattern through the whole 8 KB and reads it back: 1 when every word came back. */
static int ocram_check(void) {
    volatile uint32_t *m = (volatile uint32_t *)(uintptr_t)OCRAM_ADDR;
    uint32_t i;
    int ok = 1;

    ocram_on();
    for (i = 0u; i < OCRAM_BYTES / 4u; i++)
        m[i] = 0x9e3779b9u * (i + 1u);
    for (i = 0u; i < OCRAM_BYTES / 4u; i++)
        if (m[i] != 0x9e3779b9u * (i + 1u))
            ok = 0;
    ocram_off();
    return ok;
}

/* ---- the rows ---- */

#define OCRAM_PASSES 4u
#define COLOUR_PASSES 4u
#define SPLIT_PASSES 6u

static pass_t ocram_runs[OCRAM_PASSES];
static pass_t colour_runs[COLOUR_PASSES];
static pass_t split_runs[SPLIT_PASSES];
#define ROW_BIT(n)   (1u << ((n) - 1u))
#define ROWS_ALL     0xfu

static uint32_t rows_asked;   /* the rows the chosen menu entry runs */
static uint32_t rows_ran;     /* the rows that finished; a stopped row is left out */

static void run_ocram(void) {
    uint32_t i;

    ocram_ok = ocram_check();
    if (!ocram_ok) {
        rows_ran |= ROW_BIT(1u);
        return;
    }
    for (i = 0u; i < OCRAM_PASSES && !tm_stop; i++) {
        const uint32_t use = i & 1u;

        if (use)
            ocram_on();
        pass_tag = use ? "OPERAND-CACHE RAM" : "CACHED RAM";
        run_pass(&ocram_runs[i], draw_ocram, use, &hdr_argb);
        if (use)
            ocram_off();
    }
    if (!tm_stop)
        rows_ran |= ROW_BIT(1u);
}

static void run_colours(void) {
    uint32_t i;

    for (i = 0u; i < COLOUR_PASSES && !tm_stop; i++) {
        pass_tag = (i & 1u) ? "INTENSITY VERTICES" : "ARGB VERTICES";
        run_pass(&colour_runs[i], draw_colours, i & 1u, (i & 1u) ? &hdr_int : &hdr_argb);
    }
    if (!tm_stop)
        rows_ran |= ROW_BIT(2u);
}

static void run_split(void) {
    static const char *const tags3[3] = { "WHOLE TRIANGLES", "SPLIT 2x2", "SPLIT 4x4" };
    uint32_t i;

    for (i = 0u; i < SPLIT_PASSES && !tm_stop; i++) {
        pass_tag = tags3[i % 3u];
        run_pass(&split_runs[i], draw_split, i % 3u, &hdr_argb);
    }
    if (!tm_stop)
        rows_ran |= ROW_BIT(3u);
}

/* Rows 1 to 3 share one PVR start. */
static void run_rows(void) {
    if ((rows_asked & (ROW_BIT(1u) | ROW_BIT(2u) | ROW_BIT(3u))) == 0u)
        return;
    pvr_start();
    headers_build();
    if ((rows_asked & ROW_BIT(1u)) && !tm_stop)
        run_ocram();
    if ((rows_asked & ROW_BIT(2u)) && !tm_stop)
        run_colours();
    if ((rows_asked & ROW_BIT(3u)) && !tm_stop)
        run_split();
    pvr_stop();
}

/* ---- the report ---- */

static uint32_t mean_cs(uint64_t ns, uint32_t n) {
    return n ? (uint32_t)(ns / (uint64_t)n / 10000u) : 0u;
}

static void say_pass(const char *name, const pass_t *p) {
    const uint32_t c = p->frames;

    say("%s: send %u.%02u ms, list %u.%02u ms, render %u.%02u ms, frame %u.%02u ms",
        name, mean_cs(p->send_ns, MEAS_FRAMES) / 100u, mean_cs(p->send_ns, MEAS_FRAMES) % 100u,
        mean_cs(p->list_ns, MEAS_FRAMES) / 100u, mean_cs(p->list_ns, MEAS_FRAMES) % 100u,
        mean_cs(p->rnd_ns, c) / 100u, mean_cs(p->rnd_ns, c) % 100u,
        mean_cs(p->frame_ns, c) / 100u, mean_cs(p->frame_ns, c) % 100u);
    say("  events: pool full %u, buffer full %u, input overflow %u; vertex bytes %u",
        (unsigned)p->ta[SH4DER_PVRX_TA_OPB], (unsigned)p->ta[SH4DER_PVRX_TA_PARAM],
        (unsigned)p->ta[SH4DER_PVRX_TA_INPUT_OVERFLOW], (unsigned)p->vtx_bytes);
}

/* ---- row 4: a torch beam on big triangles ---- */

#define BEAM_CX        320.0f
#define BEAM_CY        240.0f
#define BEAM_FOCAL     320.0f
#define BEAM_COS2      0.8597f
#define BEAM_TEX       64u
#define BUMP_TEX       64u
#define BUMP_REPEAT_PX 256.0f
#define BUMP_PANEL     32u
#define BUMP_GROOVE    2u
#define BUMP_STRENGTH  0.5f
#define BUMP_ELEV      1.0f
#define BUMP_DIR       0.8f
#define LABEL_W        256u
#define LABEL_H        32u
#define LABEL_X        8.0f
#define LABEL_Y        8.0f
#define LABEL_Z        1.0f
#define LABEL_SCALE    2.0f            /* each label texel covers 2 x 2 screen pixels */
#define TORCH_VARIANTS    6u
#define TORCH_TRIS        2u
#define TORCH_SPLIT       4u
#define TORCH_HOLD_FRAMES 180u            /* three seconds at 60 Hz */
#define TORCH_SAMPLES     21u
#define QUAD_X0        (-60.0f)
#define QUAD_X1        700.0f
#define QUAD_Y0        (-50.0f)
#define QUAD_Y1        530.0f
#define IW_FAR         0.08f
#define IW_NEAR        0.60f
#define FADE_GAIN      2.0f
#define BEAM_QUAD_Z    1.0f            /* the screen beam's one depth: no perspective bend */
#define TORCH_SCREEN_BEAM 4u              /* the variant drawn with one screen quad */
#define TORCH_FADED_BEAM  5u              /* the screen quad, dimmed per surface by distance */
#define TEX_TIMEOUT    500000u         /* microseconds a texture upload may take */
/* How much the screen beam's own texture squeezes the profile toward its core: each level l
   becomes l (1 - k + k l), so full light stays full and the edge falls sooner. */
#define BEAM_TIGHT     0.35f

enum {
    K_LIT,          /* colour from the beam at each vertex */
    K_FLAT,         /* the unlit surface colour */
    K_BUMP,         /* bump pass: texture coordinates and the light in the offset colour */
    K_BEAM_I,       /* beam texture, intensity vertices */
    K_BEAM_A,       /* beam texture, packed ARGB vertices */
    K_FADE          /* the distance fade as a grey colour, for the secondary buffer */
};

static const float quad_xy[4][2] = {
    { QUAD_X0, QUAD_Y0 }, { QUAD_X1, QUAD_Y0 }, { QUAD_X1, QUAD_Y1 }, { QUAD_X0, QUAD_Y1 }
};
static const uint8_t quad_tri[TORCH_TRIS][3] = { { 0u, 1u, 2u }, { 0u, 2u, 3u } };
static const float torch_base_rgb[3] = { 40.0f, 48.0f, 40.0f };
static const float torch_lit_rgb[3] = { 230.0f, 215.0f, 170.0f };
static const char *const torch_names[TORCH_VARIANTS] = {
    "4A WHOLE, PER VERTEX",
    "4B SPLIT 4x4, PER VERTEX",
    "4C WHOLE, INTENSITY BEAM",
    "4D WHOLE, ARGB BEAM",
    "4E WHOLE, SCREEN QUAD BEAM",
    "4F WHOLE, SCREEN BEAM, FADED"
};

static ksma_sqsend_rec_t torch_whole[TORCH_TRIS * 3u];
static ksma_sqsend_rec_t torch_split[TORCH_TRIS * TORCH_SPLIT * TORCH_SPLIT * 3u];
static ksma_sqsend_rec_t torch_flat[TORCH_TRIS * 3u];
static ksma_sqsend_rec_t torch_bump[TORCH_TRIS * 3u];
static ksma_sqsend_rec_t torch_beam_i[TORCH_TRIS * 3u];
static ksma_sqsend_rec_t torch_beam_a[TORCH_TRIS * 3u];
static ksma_sqsend_rec_t torch_beam_q[4];
static ksma_sqsend_rec_t torch_fade[TORCH_TRIS * 3u];
static ksma_sqsend_rec_t torch_black_q[4];
static ksma_sqsend_rec_t torch_label[TORCH_VARIANTS][4];
static pvr_poly_hdr_t hdr_bump;
static pvr_poly_hdr_t hdr_beam_i;
static pvr_poly_hdr_t hdr_beam_a;
static pvr_poly_hdr_t hdr_beam_q;
static pvr_poly_hdr_t hdr_sec_clear;    /* black into the secondary buffer */
static pvr_poly_hdr_t hdr_sec_fade;     /* each surface's fade into the secondary buffer */
static pvr_poly_hdr_t hdr_sec_beam;     /* the secondary buffer times the beam texture */
static pvr_poly_hdr_t hdr_sec_add;      /* the secondary buffer added onto the picture */
static pvr_poly_hdr_t hdr_label[TORCH_VARIANTS];
static pvr_ptr_t tex_beam;
static pvr_ptr_t tex_beam_tight;        /* the screen beam's texture, with a smaller core */
static pvr_ptr_t tex_bump;
static pvr_ptr_t tex_label[TORCH_VARIANTS];
static float beam_rx;
static float beam_ry;
static float bend_max_texels;
static float bend_mean_texels;
static uint64_t torch_send_ns;
static pass_t torch_runs[TORCH_VARIANTS];

static uint32_t float_bits(float f) {
    union {
        float f;
        uint32_t u;
    } c;

    c.f = f;
    return c.u;
}

static float sat01(float x) {
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

static float iw_at(float y) {
    return IW_FAR + (y - QUAD_Y0) * (IW_NEAR - IW_FAR) * shz_invf(QUAD_Y1 - QUAD_Y0);
}

static float fade_at(float iw) {
    return sat01(iw * FADE_GAIN);
}

/* The torch's beam at a screen point: the repository's torch boost profile, 0 outside the edge. */
static float spot_at(float x, float y) {
    const float dx = (x - BEAM_CX) * shz_invf(beam_rx);
    const float dy = (y - BEAM_CY) * shz_invf(beam_ry);

    return sh4der_torch_boost_at(shz_sqrtf(dx * dx + dy * dy), 1.0f);
}

static uint32_t lit_argb(float s) {
    float c[3];
    uint32_t k;

    for (k = 0u; k < 3u; k++) {
        c[k] = torch_base_rgb[k] + s * torch_lit_rgb[k];
        c[k] = c[k] > 255.0f ? 255.0f : c[k];
    }
    return pack_argb(c[0], c[1], c[2]);
}

static void beam_uv(float x, float y, float *u, float *v) {
    *u = (x - BEAM_CX) * shz_invf(2.0f * beam_rx) + 0.5f;
    *v = (y - BEAM_CY) * shz_invf(2.0f * beam_ry) + 0.5f;
}

static void corners(float abc[9], uint32_t t) {
    uint32_t k;

    for (k = 0u; k < 3u; k++) {
        const float x = quad_xy[quad_tri[t][k]][0];
        const float y = quad_xy[quad_tri[t][k]][1];

        abc[k * 3u] = x;
        abc[k * 3u + 1u] = y;
        abc[k * 3u + 2u] = iw_at(y);
    }
}

static void torch_vertex(ksma_sqsend_rec_t *r, uint32_t kind, float x, float y, float iw) {
    const float xyi[3] = { x, y, iw };
    float u;
    float v;

    set_rec(r, xyi, 0.0f, 0xffffffffu);
    if (kind == K_LIT)
        r->argb = lit_argb(spot_at(x, y));
    else if (kind == K_FLAT)
        r->argb = pack_argb(torch_base_rgb[0], torch_base_rgb[1], torch_base_rgb[2]);
    else if (kind == K_BUMP) {
        r->u = x * (1.0f / BUMP_REPEAT_PX);
        r->v = y * (1.0f / BUMP_REPEAT_PX);
        r->oargb = sh4der_bumplit_word(BUMP_STRENGTH, 0.0f, BUMP_ELEV, BUMP_DIR);
    } else {
        beam_uv(x, y, &u, &v);
        r->u = u;
        r->v = v;
        if (kind == K_BEAM_I)
            r->argb = float_bits(fade_at(iw));
        else
            r->argb = ((uint32_t)(fade_at(iw) * 255.0f) << 24) | 0x00ffffffu;
    }
    if (kind == K_FADE) {
        const float g = fade_at(iw) * 255.0f;

        r->argb = pack_argb(g, g, g);
    }
}

/* Every record set comes from the same two triangles, split n x n. */
static void torch_fill(ksma_sqsend_rec_t *out, uint32_t n, uint32_t kind) {
    uint32_t t;
    uint32_t o = 0u;

    for (t = 0u; t < TORCH_TRIS; t++) {
        float abc[9];
        float pieces[SH4DER_TRI_SPLIT_MAX * SH4DER_TRI_SPLIT_MAX * SH4DER_TRI_SPLIT_VALUES];
        uint32_t count;
        uint32_t p;

        corners(abc, t);
        count = sh4der_tri_split_xyz(pieces, abc, n);
        for (p = 0u; p < count * 3u; p++)
            torch_vertex(&out[o++], kind, pieces[p * 3u], pieces[p * 3u + 1u], pieces[p * 3u + 2u]);
    }
}

/* The beam as one quad over its circle on screen, corners in strip order, the whole beam texture
   across it: one depth, so the texture is not bent, and no fade with distance. */
static void beam_quad_fill(void) {
    uint32_t k;

    for (k = 0u; k < 4u; k++) {
        const float xyi[3] = {
            BEAM_CX + ((k & 1u) ? beam_rx : -beam_rx),
            BEAM_CY + ((k & 2u) ? beam_ry : -beam_ry),
            BEAM_QUAD_Z
        };

        set_rec(&torch_beam_q[k], xyi, (k & 1u) ? 1.0f : 0.0f, 0xffffffffu);
        torch_beam_q[k].v = (k & 2u) ? 1.0f : 0.0f;
        set_rec(&torch_black_q[k], xyi, 0.0f, 0xff000000u);
    }
}

/* How far the PVR's perspective correction moves the beam texture from where a torch at the eye
   puts it. A torch's beam is linear in screen position. The PVR interpolates u / w and 1 / w
   linearly on the screen and divides, so with 1 / w changing across a triangle it returns u in
   a different shape. Measured at samples across each triangle, inside the beam, in texels of
   the beam texture. */
static void bend_sample(const float abc[9], float b1, float b2, double *sum, uint32_t *count) {
    const float b0 = 1.0f - b1 - b2;
    const float x = b0 * abc[0] + b1 * abc[3] + b2 * abc[6];
    const float y = b0 * abc[1] + b1 * abc[4] + b2 * abc[7];
    const float w = b0 * abc[2] + b1 * abc[5] + b2 * abc[8];
    float u[3];
    float v[3];
    float ut;
    float vt;
    float du;
    float dv;
    float err;

    beam_uv(abc[0], abc[1], &u[0], &v[0]);
    beam_uv(abc[3], abc[4], &u[1], &v[1]);
    beam_uv(abc[6], abc[7], &u[2], &v[2]);
    beam_uv(x, y, &ut, &vt);
    if (ut < 0.0f || ut > 1.0f || vt < 0.0f || vt > 1.0f)
        return;
    du = ((b0 * u[0] * abc[2] + b1 * u[1] * abc[5] + b2 * u[2] * abc[8]) * shz_invf(w) - ut);
    dv = ((b0 * v[0] * abc[2] + b1 * v[1] * abc[5] + b2 * v[2] * abc[8]) * shz_invf(w) - vt);
    du *= (float)BEAM_TEX;
    dv *= (float)BEAM_TEX;
    err = shz_sqrtf(du * du + dv * dv);
    bend_max_texels = err > bend_max_texels ? err : bend_max_texels;
    *sum += (double)err;
    (*count)++;
}

static void bend_measure(void) {
    const float step = shz_invf((float)(TORCH_SAMPLES - 1u));
    double sum = 0.0;
    uint32_t count = 0u;
    uint32_t t;
    uint32_t i;
    uint32_t j;

    bend_max_texels = 0.0f;
    for (t = 0u; t < TORCH_TRIS; t++) {
        float abc[9];

        corners(abc, t);
        for (i = 0u; i < TORCH_SAMPLES; i++)
            for (j = 0u; i + j < TORCH_SAMPLES; j++)
                bend_sample(abc, (float)i * step, (float)j * step, &sum, &count);
    }
    bend_mean_texels = count ? (float)(sum / (double)count) : 0.0f;
}

/* Where texel (x, y) of a square texture sits in the PVR's twiddled order: y on the even bits,
   x on the odd ones. */
static uint32_t twiddled(uint32_t x, uint32_t y) {
    return ksma_twiddle_spread(y) | (ksma_twiddle_spread(x) << 1);
}

/* A texture onto video memory by PVR DMA: 32-byte aligned, a multiple of 32 bytes. */
static void tex_upload(pvr_ptr_t dst, const void *src, uint32_t bytes) {
    if (sh4der_pvrx_vram_upload(dst, src, bytes, SH4DER_PVRX_AREA_64, TEX_TIMEOUT) != 0)
        say("ROW 4: a texture upload did not finish");
}

static uint16_t grey565(float level) {
    const uint32_t g = (uint32_t)(sat01(level) * 255.0f);

    return (uint16_t)(((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3));
}

static void tex_make(void) {
    static uint16_t beam[BEAM_TEX * BEAM_TEX] __attribute__((aligned(32)));
    static uint16_t tight[BEAM_TEX * BEAM_TEX] __attribute__((aligned(32)));
    static uint16_t bump[BUMP_TEX * BUMP_TEX] __attribute__((aligned(32)));
    uint32_t i;
    uint32_t j;

    for (j = 0u; j < BEAM_TEX; j++)
        for (i = 0u; i < BEAM_TEX; i++) {
            const float dx = ((float)i + 0.5f) * (2.0f / (float)BEAM_TEX) - 1.0f;
            const float dy = ((float)j + 0.5f) * (2.0f / (float)BEAM_TEX) - 1.0f;
            const float level = sh4der_torch_boost_at(shz_sqrtf(dx * dx + dy * dy), 1.0f);
            const float l = sat01(level);

            beam[twiddled(i, j)] = grey565(l);
            tight[twiddled(i, j)] = grey565(l * (1.0f - BEAM_TIGHT + BEAM_TIGHT * l));
        }
    for (j = 0u; j < BUMP_TEX; j++)
        for (i = 0u; i < BUMP_TEX; i++) {
            const uint32_t px = i % BUMP_PANEL;
            const uint32_t py = j % BUMP_PANEL;
            float n[3] = { 0.0f, 1.0f, 0.0f };

            if (px < BUMP_GROOVE || px >= BUMP_PANEL - BUMP_GROOVE) {
                n[0] = px < BUMP_GROOVE ? 0.6f : -0.6f;
                n[1] = 0.8f;
            } else if (py < BUMP_GROOVE || py >= BUMP_PANEL - BUMP_GROOVE) {
                n[2] = py < BUMP_GROOVE ? 0.6f : -0.6f;
                n[1] = 0.8f;
            }
            bump[twiddled(i, j)] = sh4der_bumplit_texel(n);
        }
    tex_beam = pvr_mem_malloc(sizeof beam);
    tex_bump = pvr_mem_malloc(sizeof bump);
    tex_upload(tex_beam, beam, sizeof beam);
    tex_beam_tight = pvr_mem_malloc(sizeof tight);
    tex_upload(tex_beam_tight, tight, sizeof tight);
    tex_upload(tex_bump, bump, sizeof bump);
}

static void label_make(uint32_t v) {
    static uint16_t px[LABEL_W * LABEL_H] __attribute__((aligned(32)));
    const char *s = torch_names[v];
    uint32_t k;

    shz_memset8(px, 0u, sizeof px);
    for (k = 0u; s[k] && (k + 1u) * PG_CW <= LABEL_W; k++) {
        const unsigned c = (unsigned char)s[k];
        const uint8_t (*gl)[PG_CW] = pg_glyph[c >= 32u && c < 127u ? c - 32u : 0u];
        uint32_t j;
        uint32_t i;

        for (j = 0u; j < PG_CH && j < LABEL_H; j++)
            for (i = 0u; i < PG_CW; i++)
                px[j * LABEL_W + k * PG_CW + i] = (uint16_t)(((gl[j][i] >> 4) << 12) | 0x0fffu);
    }
    tex_label[v] = pvr_mem_malloc(sizeof px);
    tex_upload(tex_label[v], px, sizeof px);
}

static void label_build(uint32_t v) {
    pvr_poly_cxt_t cxt;
    const float x0 = LABEL_X;
    const float x1 = LABEL_X + LABEL_SCALE * (float)LABEL_W;
    const float y0 = LABEL_Y;
    const float y1 = LABEL_Y + LABEL_SCALE * (float)LABEL_H;
    uint32_t k;

    for (k = 0u; k < 4u; k++) {
        const float xyi[3] = { (k & 1u) ? x1 : x0, (k & 2u) ? y1 : y0, LABEL_Z };

        set_rec(&torch_label[v][k], xyi, (k & 1u) ? 1.0f : 0.0f, 0xffffffffu);
        torch_label[v][k].v = (k & 2u) ? 1.0f : 0.0f;
    }
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED,
                     LABEL_W, LABEL_H, tex_label[v], PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_label[v], &cxt);
}

/* The faded screen beam, in the secondary accumulation buffer (a second colour buffer per tile):
   black under the beam's circle, each surface's distance fade written over it at that surface's
   depth, times the beam texture, then the whole added onto the picture. The background inside
   the circle keeps black, so the beam lights only surfaces, dimmer the farther they are. */
static void sec_headers(void) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.alpha = PVR_ALPHA_DISABLE;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.blend.src = PVR_BLEND_ONE;
    cxt.blend.dst = PVR_BLEND_ZERO;
    cxt.blend.dst_enable = true;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    pvr_poly_compile(&hdr_sec_clear, &cxt);
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    pvr_poly_compile(&hdr_sec_fade, &cxt);

    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.blend.dst_enable = false;
    cxt.blend.src_enable = true;
    cxt.blend.dst = PVR_BLEND_ONE;
    pvr_poly_compile(&hdr_sec_add, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, BEAM_TEX,
                     BEAM_TEX, tex_beam, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.blend.src = PVR_BLEND_DESTCOLOR;
    cxt.blend.dst = PVR_BLEND_ZERO;
    cxt.blend.dst_enable = true;
    pvr_poly_compile(&hdr_sec_beam, &cxt);
}

static void torch_headers(void) {
    pvr_poly_cxt_t cxt;
    uint32_t *w;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_BUMP | PVR_TXRFMT_TWIDDLED, BUMP_TEX,
                     BUMP_TEX, tex_bump, PVR_FILTER_NONE);
    cxt.gen.specular = 1;
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_DECAL;
    cxt.blend.src = PVR_BLEND_DESTCOLOR;
    cxt.blend.dst = PVR_BLEND_ZERO;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_bump, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, BEAM_TEX,
                     BEAM_TEX, tex_beam, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.blend.src = PVR_BLEND_ONE;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_beam_i, &cxt);
    w = (uint32_t *)(void *)&hdr_beam_i;
    w[0] = (w[0] & ~(3u << 4)) | ((uint32_t)PVR_CLRFMT_INTENSITY << 4);
    w[4] = float_bits(1.0f);
    w[5] = float_bits(1.0f);
    w[6] = float_bits(1.0f);
    w[7] = float_bits(1.0f);

    cxt.gen.alpha = PVR_ALPHA_ENABLE;
    cxt.txr.alpha = PVR_TXRALPHA_DISABLE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    pvr_poly_compile(&hdr_beam_a, &cxt);

    /* the screen beam: added over everything, in front of everything */
    cxt.gen.alpha = PVR_ALPHA_DISABLE;
    cxt.blend.src = PVR_BLEND_ONE;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.txr.base = tex_beam_tight;
    pvr_poly_compile(&hdr_beam_q, &cxt);
    sec_headers();
}

/* One header and its triangles inside the open list. Adds the time of the send. */
static void send_part(const pvr_poly_hdr_t *hdr, const ksma_sqsend_rec_t *rec, uint32_t tris) {
    uint32_t sq = sh4der_sqsend_begin();
    uint64_t t0;

    sq = sh4der_sqsend_hdr(sq, hdr);
    t0 = timer_ns_gettime64();
    sq = ksma_sqsend_model_batch(sq, rec, idx_seq, tris, 3u);
    torch_send_ns += timer_ns_gettime64() - t0;
    sh4der_sqsend_end(sq);
}

/* One header and a four-corner strip inside the open list. Adds the time of the send. */
static void send_strip(const pvr_poly_hdr_t *hdr, const ksma_sqsend_rec_t *rec) {
    uint32_t sq = sh4der_sqsend_begin();
    uint64_t t0;

    sq = sh4der_sqsend_hdr(sq, hdr);
    t0 = timer_ns_gettime64();
    sq = ksma_sqsend_model_batch(sq, rec, idx_seq, 1u, 4u);
    torch_send_ns += timer_ns_gettime64() - t0;
    sh4der_sqsend_end(sq);
}

static void scene4(uint32_t v, int label) {
    const int per_pixel = v >= 2u;

    sh4der_pvrx_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    if (v == 0u)
        send_part(&hdr_argb, torch_whole, TORCH_TRIS);
    else if (v == 1u)
        send_part(&hdr_argb, torch_split, TORCH_TRIS * TORCH_SPLIT * TORCH_SPLIT);
    else
        send_part(&hdr_argb, torch_flat, TORCH_TRIS);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (per_pixel)
        send_part(&hdr_bump, torch_bump, TORCH_TRIS);
    if (v == TORCH_FADED_BEAM) {
        send_strip(&hdr_sec_clear, torch_black_q);
        send_part(&hdr_sec_fade, torch_fade, TORCH_TRIS);
        send_strip(&hdr_sec_beam, torch_beam_q);
        send_strip(&hdr_sec_add, torch_beam_q);
    } else if (v == TORCH_SCREEN_BEAM)
        send_strip(&hdr_beam_q, torch_beam_q);
    else if (per_pixel)
        send_part(v == 2u ? &hdr_beam_i : &hdr_beam_a, v == 2u ? torch_beam_i : torch_beam_a,
                  TORCH_TRIS);
    if (label) {
        uint32_t sq = sh4der_sqsend_begin();

        sq = sh4der_sqsend_hdr(sq, &hdr_label[v]);
        sq = ksma_sqsend_model_batch(sq, torch_label[v], idx_seq, 1u, 4u);
        sh4der_sqsend_end(sq);
    }
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
}

static void run_variant(uint32_t v) {
    pass_t *p = &torch_runs[v];
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    sh4der_pvrx_ta_t d;
    pvr_stats_t st;
    uint64_t t_prev = 0u;
    char hold_name[3] = "4A";       /* the hold's name: on its line and its screenshot */
    uint32_t f;
    uint32_t i;

    shz_memset8(p, 0u, sizeof *p);
    sh4der_pvrx_ta_errors(&ta0);
    for (f = 0u; f < WARM_FRAMES + MEAS_FRAMES && !tm_poll(); f++) {
        const int measured = f >= WARM_FRAMES;
        const uint64_t t_frame = timer_ns_gettime64();
        uint64_t t_scene;

        sh4der_pvrx_wait_idle();
        pvr_get_stats(&st);
        if (f == WARM_FRAMES)
            sh4der_pvrx_ta_errors(&ta0);
        if (measured && st.rnd_last_time > 0u && st.rnd_last_time < RND_NS_MAX) {
            p->rnd_ns += st.rnd_last_time;
            p->frame_ns += t_frame - t_prev;
            p->vtx_bytes = (uint32_t)st.vtx_buffer_used;
            p->frames++;
        }
        t_prev = t_frame;
        t_scene = timer_ns_gettime64();
        torch_send_ns = 0u;
        NET_POLL();
        scene4(v, 0);
        if (measured) {
            p->send_ns += torch_send_ns;
            p->list_ns += timer_ns_gettime64() - t_scene;
        }
        sh4der_fault_beat(&crumbs);
    }
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &d);
    for (i = 0u; i < SH4DER_PVRX_TA_EVENTS; i++)
        p->ta[i] = d.n[i];
    pass_tag = torch_names[v];
    echo_pass(p);
    hold_name[1] = (char)('A' + v);
    say("hold: %s", hold_name);
    for (f = 0u; f < TORCH_HOLD_FRAMES && !tm_poll(); f++) {
        sh4der_pvrx_wait_idle();
        NET_POLL();
        if (f == TORCH_HOLD_FRAMES / 2u)
            NET_SHOT(hold_name);
        scene4(v, 1);
        sh4der_fault_beat(&crumbs);
    }
}

static void run_torch(void) {
    pvr_init_params_t p = pvr_default_params;
    float tan_r;
    uint32_t v;

    p.opb_sizes[PVR_LIST_OP_POLY] = PVR_BINSIZE_32;
    p.opb_sizes[PVR_LIST_OP_MOD] = PVR_BINSIZE_0;
    p.opb_sizes[PVR_LIST_TR_POLY] = PVR_BINSIZE_32;
    p.opb_sizes[PVR_LIST_TR_MOD] = PVR_BINSIZE_0;
    p.opb_sizes[PVR_LIST_PT_POLY] = PVR_BINSIZE_0;
    p.vertex_buf_size = VERTEX_BUF;
    p.dma_enabled = 0;
    p.autosort_disabled = 1;
    pvr_init(&p);
    pvr_up = 1;
    pvr_set_bg_color(0.05f, 0.05f, 0.08f);
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    tan_r = sh4der_torch_tan_of_cos2(BEAM_COS2);
    sh4der_torch_radii(BEAM_FOCAL, BEAM_FOCAL, tan_r, &beam_rx, &beam_ry);
    torch_fill(torch_whole, 1u, K_LIT);
    torch_fill(torch_split, TORCH_SPLIT, K_LIT);
    torch_fill(torch_flat, 1u, K_FLAT);
    torch_fill(torch_bump, 1u, K_BUMP);
    torch_fill(torch_beam_i, 1u, K_BEAM_I);
    torch_fill(torch_beam_a, 1u, K_BEAM_A);
    torch_fill(torch_fade, 1u, K_FADE);
    beam_quad_fill();
    bend_measure();
    headers_build();
    tex_make();
    torch_headers();
    for (v = 0u; v < TORCH_VARIANTS; v++) {
        label_make(v);
        label_build(v);
    }
    for (v = 0u; v < TORCH_VARIANTS && !tm_stop; v++)
        run_variant(v);
    if (!tm_stop)
        rows_ran |= ROW_BIT(4u);
    sh4der_pvrx_wait_idle();
    for (v = 0u; v < TORCH_VARIANTS; v++)
        pvr_mem_free(tex_label[v]);
    pvr_mem_free(tex_beam);
    pvr_mem_free(tex_beam_tight);
    pvr_mem_free(tex_bump);
    pvr_stop();
}

static void report_torch(void) {
    uint32_t v;

    say("ROW 4 TORCH: beam bends the texture by %u.%02u texels at most, %u.%02u on average,"
        " of 64 across the beam",
        (unsigned)bend_max_texels, (unsigned)(bend_max_texels * 100.0f) % 100u,
        (unsigned)bend_mean_texels, (unsigned)(bend_mean_texels * 100.0f) % 100u);
    for (v = 0u; v < TORCH_VARIANTS; v++)
        say_pass(torch_names[v], &torch_runs[v]);
}

static uint64_t two(const pass_t *a, const pass_t *b, int field) {
    return field ? a->send_ns + b->send_ns : a->list_ns + b->list_ns;
}

static void report(void) {
    static const char *const names3[3] = { "WHOLE", "SPLIT 2x2", "SPLIT 4x4" };
    uint32_t i;

    pg_nlines = 0u;
    say("MESH SPIKE: %u triangles x %u copies, 4 ROWS", (unsigned)MB_TRIS, (unsigned)MB_COPIES);
    if (rows_ran == 0u)
        say("No row finished: stopped by the hold of A.");
    if ((rows_ran & ROW_BIT(1u)) && ocram_ok) {
        const uint64_t ram = two(&ocram_runs[0], &ocram_runs[2], 1);
        const uint64_t oc = two(&ocram_runs[1], &ocram_runs[3], 1);

        say("ROW 1 OCRAM: cached RAM %u.%02u ms, operand-cache RAM %u.%02u ms per frame",
            mean_cs(ram, 2u * MEAS_FRAMES) / 100u, mean_cs(ram, 2u * MEAS_FRAMES) % 100u,
            mean_cs(oc, 2u * MEAS_FRAMES) / 100u, mean_cs(oc, 2u * MEAS_FRAMES) % 100u);
    } else if (rows_ran & ROW_BIT(1u)) {
        say("ROW 1 OCRAM: the 8 KB did not read back what was written; row skipped");
    }
    if (rows_ran & ROW_BIT(2u)) {
        const uint64_t a = two(&colour_runs[0], &colour_runs[2], 1);
        const uint64_t n = two(&colour_runs[1], &colour_runs[3], 1);

        say("ROW 2 INTENSITY: ARGB send %u.%02u ms, intensity send %u.%02u ms per frame",
            mean_cs(a, 2u * MEAS_FRAMES) / 100u, mean_cs(a, 2u * MEAS_FRAMES) % 100u,
            mean_cs(n, 2u * MEAS_FRAMES) / 100u, mean_cs(n, 2u * MEAS_FRAMES) % 100u);
    }
    if (rows_ran & ROW_BIT(3u)) {
        uint32_t v;

        for (v = 0u; v < 3u; v++) {
            const uint64_t s = two(&split_runs[v], &split_runs[v + 3u], 1);
            const uint64_t l = two(&split_runs[v], &split_runs[v + 3u], 0);

            say("ROW 3 %s: send %u.%02u ms, list %u.%02u ms per frame, %u triangles",
                names3[v], mean_cs(s, 2u * MEAS_FRAMES) / 100u,
                mean_cs(s, 2u * MEAS_FRAMES) % 100u, mean_cs(l, 2u * MEAS_FRAMES) / 100u,
                mean_cs(l, 2u * MEAS_FRAMES) % 100u, (unsigned)big_tris[v]);
        }
    }
    if (rows_ran & ROW_BIT(4u))
        report_torch();
    say("DETAIL, every pass:");
    if ((rows_ran & ROW_BIT(1u)) && ocram_ok)
        for (i = 0u; i < OCRAM_PASSES; i++)
            say_pass(i & 1u ? "OPERAND-CACHE RAM" : "CACHED RAM", &ocram_runs[i]);
    for (i = 0u; i < COLOUR_PASSES && (rows_ran & ROW_BIT(2u)); i++)
        say_pass(i & 1u ? "INTENSITY VERTICES" : "ARGB VERTICES", &colour_runs[i]);
    for (i = 0u; i < SPLIT_PASSES && (rows_ran & ROW_BIT(3u)); i++)
        say_pass(names3[i % 3u], &split_runs[i]);
}

static const char *const menu_names[] = {
    "ALL ROWS",
    "ROW 1: OPERAND-CACHE RAM",
    "ROW 2: INTENSITY VERTICES",
    "ROW 3: LARGE-TRIANGLE SPLIT",
    "ROW 4: TORCH BEAM"
};
#define MENU_ENTRIES (sizeof menu_names / sizeof menu_names[0])

#if NETRUN
static void menu_poll(void) {
    sh4der_netload_poll();
}
#define MENU_POLL menu_poll
#else
#define MENU_POLL NULL
#endif

/* The rows of a menu entry: 0 runs them all. */
static uint32_t entry_rows(unsigned entry) {
    return entry == 0u ? ROWS_ALL : ROW_BIT(entry);
}

/* Shows the result until Start (1: run the same entry again) or a hold of A (0: the menu). */
static int result_page(void) {
    unsigned page = 0u;
    uint32_t prev = tm_buttons();
    int redraw = 1;
    int shot = 0;

    sh4der_fault_stage(&crumbs, "result page");
    for (;;) {
        const uint32_t now = tm_buttons();
        const unsigned pages = pg_pages();

        sh4der_fault_beat(&crumbs);
        NET_POLL();
        if (tm_chord(now))
            return 0;
        if ((now & CONT_START) && !(prev & CONT_START))
            return 1;
        if (suite_page(now, &page, pages))
            redraw = 1;
        if (redraw) {
            pg_draw(page % pages, "MESH SPIKE",
                    suite_keys_text("A/B pages, Start: again, hold A: menu"));
            redraw = 0;
        }
        if (!shot) {
            NET_SHOT("result");
            shot = 1;
        }
        prev = now;
        thd_sleep(16);
    }
}

static void show_video(void) {
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    unsigned entry = 0u;

#if NETRUN
    sh4der_netload_mark("main started");
#endif
    suite_init();
    sh4der_reset_install();
    sh4der_fault_init(&crumbs);
#if NETRUN
    sh4der_netload_start(net_cleanup);
#ifdef SHOT_PREFIX
    sh4der_netshot_files("/pc/" SHOT_TEXT(SHOT_PREFIX));
#endif
#endif
    mesh_build();
    copies_build();
    big_build();
    for (;;) {
        int again;

        rows_asked = entry_rows(entry);
        rows_ran = 0u;
        run_rows();
        if ((rows_asked & ROW_BIT(4u)) && !tm_stop)
            run_torch();
        show_video();
        report();
#if NETRUN
        pg_print();
#endif
        again = !tm_stop && result_page();
        if (!again) {
            show_video();
            entry = tm_menu("MESH SPIKE: TESTS", menu_names, MENU_ENTRIES, MENU_POLL);
        }
        tm_stop = 0;
    }
    return 0;
}
