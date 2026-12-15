/* SH4DER-PVR: perspective shadow maps on the Dreamcast, two routes side by side

   demo/psm/psm_dc.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   One disc program, one scene, two ways to shadow it, switched live:

     ROUTE A  the PVR draws the map: the casters flat into a render target (pvr_scene_begin_rtt), the ground drawn a
              second time as a multiply layer that looks the target up per pixel (sh4der_psm_pvr.h). No depth compare,
              so a model does not shadow itself.
     ROUTE B  the SH-4 draws the map: a 16-bit depth map in RAM, compared per vertex, the answer in the vertex colour
              (sh4der_psm_raster.h). A model shadows itself; the edge is as fine as the ground's vertices.

   On each, the uniform map against the perspective shadow map at the same size. The scene, the pad's meaning, the
   map, the screen placement, the cells and the readout's text are demo/psm/psm_scene.h, which the host tests
   (test/psm_scene_test.c). This file is the KallistiOS part: PVR setup, the render target, the lists, the pad, the
   timers and the text textures.

   Pad, as the torch walk demo (demo/torchwalk_ab.c, single stick): the stick looks (INVERT Y on: up looks down), Y / A
   held walk forward / back, X / B strafe left / right. D-pad up steps the route (A, B, AB), down flips uniform / PSM,
   left / right the clock (the town) or the sun's azimuth (the field), the L / R triggers the sun's elevation. START opens
   the settings panel (three tabs: SHADOWS, SUN & TIME, VIEW; every row, the warp's near plane, the casters, the presets and
   FREEZE among them): in it nothing walks, L / R pick the tab, D-pad up / down the row, left / right and A change it, B or
   START close it. A value held repeats. The meaning is psm_input in psm_scene.h, the panel psm_panel_* there and
   psm_send_panel in psm_send.h; this file reads the pad.

   DRAW DISTANCE (a menu row): the ground cells and model triangles wholly past it in view depth are not sent (psm_place), and
   the PVR's table fog (pvr_fog_table_linear, the sky's colour) fades the last quarter of it, on the ground and the models only
   (not the route A layer, the text or the map pass). INFINITE sends everything through headers without fog, as before. The map's
   casters do not follow it.

   THE TOWN (the SCENE row; the image boots into it, 14:00, the first view): a market square of the Modular Village kit (CC0)
   with a church tower, people and hens as placeholder blocks, the sun on a clock (TIME, TIME SPEED; D-pad left / right a
   quarter of an hour). demo/psm/psm_town.h is its logic, demo/psm/tools/bake_town.py its mesh. The models go as strips; the
   casters are their own low meshes, culled an object at a time against the map's square. With the air on (state atmos: the
   town's default, the later LOOK row's slot) the sky is a textured band with a cap, hills and a treeline ring the town
   (demo/psm/psm_sky.h, the texture baked by demo/psm/tools/bake_sky.py from a CC0 Poly Haven sky), and the fog is quadratic
   from 0.43 to 1 x DRAW DISTANCE in the colour of the band's horizon. Off, the sky and fog come from psm_look_at as before.

   The cost label reads "--" until the console has measured a second. Nothing in it comes from a host.

   KallistiOS paths: pvr_init, pvr_mem_malloc / pvr_mem_free (the target, the textures), pvr_scene_begin_rtt (the
   map pass), pvr_prim + pvr_dr_target / pvr_dr_commit (store queue vertices), pvr_txr_load (text and inset uploads),
   pvr_get_stats after a wait (the PVR's render time, one sampled frame a second: see render_wait), timer_us_gettime64
   (the SH-4's), maple (the pad), minifont (the text). Build: make psm-dc (see the Makefile). Compiles to nothing off
   the Dreamcast. */

#ifdef _arch_dreamcast

#include <kos.h>
#include "sh4der_reset.h"
#include "../../include/sh4der_pvrx.h"
#include <malloc.h>
#include <dc/minifont.h>
#include "sh4der_guard.h"
#define PSM_CLOCK_US() timer_us_gettime64()   /* the parts' own timers (psm_frame_b_keep's restore and movers) */
#include "psm_scene.h"
#include "psm_mapsrc.h"
#include "psm_sky.h"
#include "sh4der_ground.h"
#include "psm_ao.h"
#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#ifdef PSM_VIEWCOST                 /* the view cost test (psm_viewcost.h): a script for the pad and a timer between the frame's steps */
#define PG_PREFIX "vc"
#include "../../include/sh4der_page.h"
#include "psm_viewcost.h"
#include "../../include/sh4der_suite.h"              /* on the suite disc: back to the menu from the last page (A held 2 s), or after it in a chained run */
static vc_run_t vc_run;
static vc_frame_t vc_f;
static uint64_t vc_w0[4];
static float vc_x0, vc_z0, vc_yaw0;
static volatile uint32_t vc_evt[VC_EVT_N];
static asic_evt_handler_entry_t vc_evt_prev[VC_EVT_N];
static uint64_t vc_split[2];          /* p0's inner marks: after psm_frame_setup, after psm_place_geo */
static unsigned vc_place0;            /* frame.place_count before this frame's placement */
static unsigned vc_pad_held = ~0u;    /* vc_pad_hit's buttons last frame: all held at a start, so nothing held then counts */
#ifdef PSM_FADESWEEP                /* the shadow fade test (psm_fade_sweep.h, build.py --fade): the library's sweep in place of the script */
#include "psm_fade_sweep.h"
#define PSM_VC_PAGE_TITLE "TOWN SHADOW FADE"
static sh4der_costsweep_t fade_run;
static sh4der_costsweep_view_t fade_view;
static uint32_t fade_evt0[VC_EVT_N];
#endif
#ifndef PSM_VC_PAGE_TITLE
#define PSM_VC_PAGE_TITLE "TOWN VIEW COST"
#endif
#define VC_T(k) (vc_f.m[k] = timer_us_gettime64())
#define VC_RDY1(us) (vc_f.rdy1_us = (us))
#define VC_SPLIT(k) (vc_split[k] = timer_us_gettime64())
#else
#define VC_T(k) ((void)0)
#define VC_RDY1(us) ((void)0)
#define VC_SPLIT(k) ((void)0)
#include "../../include/sh4der_suite.h"              /* on the suite disc: back to the menu with A held 2 s */
static inline void suite_pages_unused_(void) { (void)suite_tick; }   /* the live build has no result pages */
#endif
#ifndef PSM_VIEWCOST
#include "../../include/sh4der_waitrun.h"
static sh4der_waitrun_t wr_run;   /* the live build, run from the suite's menu: a timed run that ends on a results page */
#endif

KOS_INIT_FLAGS(INIT_DEFAULT);

#define MAP_MAX PSM_MAP_STATIC     /* the static maps' side: route B's RAM, route A's target (PSM_MAP_MAX_A); 512 is allocated */
#define TEXT_W PSM_TEXT_W          /* the text texture: sixteen lines of the 8 x 16 font (ten used), 256 KB */
#define TEXT_H PSM_TEXT_H
#define INSET 128u                 /* the map inset, texels and pixels */
#define HUD_EVERY 20u              /* frames between looks at the text and the inset */
#define STICK_DEAD 12

/* the scene, the frame and the occlusion bytes (ao, below) each start on 16 KB, the operand cache's size, so an array's
   set is its offset in its struct and psm_scene.h's pads (PSM_PAD_MV and the rest) place it whatever order the linker
   chose. 0: as it was. Up to 16 KB of RAM each. */
#ifndef PSM_ALIGN_16K
#define PSM_ALIGN_16K 0
#endif
#if PSM_ALIGN_16K
#define PSM_AL16K_ __attribute__((aligned(16384)))
#else
#define PSM_AL16K_
#endif
static psm_scene_t scene PSM_AL16K_;
static psm_state_t state;
static psm_frame_t frame PSM_AL16K_;
static psm_cost_t cost;
static psm_walk_limits_t walk_lim;

/* route B's map (128 KB of RAM at 256) and route AB's second slot, which PSM_KEEP_CAST keeps the static map in: one block with
   PSM_MAP_GAP bytes between them, so a row of one and the same row of the other are not 16 KB apart (the SH-4's operand
   cache is direct-mapped over 16 KB: the restore's copy from one to the other would throw each line out with the other;
   route B to-do 3 */
#ifndef PSM_MAP_GAP
#define PSM_MAP_GAP 8192u
#endif
static struct { uint16_t m[MAP_MAX * MAP_MAX]; uint8_t gap[PSM_MAP_GAP]; uint16_t m2[MAP_MAX * MAP_MAX]; } depth_maps_ __attribute__((aligned(32)));
#define depth_map  depth_maps_.m
#define depth_map2 depth_maps_.m2
static uint16_t text_px[TEXT_W * TEXT_H] __attribute__((aligned(32)));
static uint16_t inset_px[INSET * INSET] __attribute__((aligned(32)));
static uint16_t checker_px[PSM_GROUND_N * PSM_GROUND_N] __attribute__((aligned(32)));   /* the ground: 8 KB */
static psm_mapsrc_t mapsrc;               /* route AB (stub): the map source hook, the SH-4's raster standing in for the PVR, one frame late */
static psm_ab_stub_t ab_stub;
static psm_mapbuf_t mapbuf;               /* MAP SIZE 512 on routes B and AB: its buffers while it is chosen */
static int filter_a_hdr = -1;             /* the A FILTER the target headers were compiled with */
static char ln_now[PSM_HUD_LINES][PSM_HUD_COLS + 1u];     /* the lines this frame, and the lines on the texture */
static char ln_prev[PSM_HUD_LINES][PSM_HUD_COLS + 1u];

static pvr_ptr_t target_mem, text_mem, inset_mem, checker_mem, sky_mem;
static unsigned target_size;              /* 0: no target (never made, or no video memory) */
static pvr_poly_hdr_t hdr_sky, hdr_skycol, hdr_ground, hdr_model, hdr_ground_fog, hdr_model_fog, hdr_flat, hdr_layer, hdr_text, hdr_dim, hdr_inset_a, hdr_inset_b;
static pvr_poly_hdr_t hdr_layer_fade;     /* the layer faded by its vertices' alpha (sh4der_distfade_cxt), with frame.lf on */
#ifdef PSM_PLAYABLE                      /* the playable town (build with SQUARE=closed): the walk and the settings panel, no timed run and no result pages; the defaults below */
#define PSM_FADE_REACH_DEFAULT 20.0f      /* ADVISED (the owner's pick; the shadow fade sweep's figures are in the wiki, README "The shadow demo's shadow fade test (route A)") */
#ifndef PSM_PLACE_DEFAULT
#define PSM_PLACE_DEFAULT 7u              /* the square's build, all three placement options */
#endif
#define PSM_WORLD_DEFAULT PSM_WORLD_BOUND /* the small world: the ground ends at the walls, a little fog */
#endif
#ifndef PSM_FADE_REACH_DEFAULT
#define PSM_FADE_REACH_DEFAULT 0.0f       /* route A's layer faded to nothing at this distance from the eye (sh4der_distfade.h); 0: off. The playable town: 20 (ADVISED, the owner's pick) */
#endif
static float fade_reach = PSM_FADE_REACH_DEFAULT;
static int fade_layer = 1;                /* 0: route A's map pass with no layer (the shadow fade test's reference) */
static int hdr_target_ok;                 /* hdr_layer and hdr_inset_a are compiled for the current target */
static unsigned ta_v;                     /* vertices sent this frame (the map pass and the scene), counted where they are sent */
static unsigned map_tris, layer_v;        /* route A: triangles into the target, vertices of the ground layer */
static int rtt_refused_shown;
static float fog_dist;                    /* the distance the fog table was made for (0: none yet) */
static float sky_now[3] = { -1.0f, -1.0f, -1.0f }, fog_now[3];   /* the sky and fog colours set on the PVR */
static int fog_atmos = -1;                /* the fog table's shape on the PVR: 0 linear, 1 quadratic (-1: none yet) */
static psm_sky_out_t sky;                 /* this frame's sky band, cap and hills, in send order */

static unsigned frame_no;                 /* frames sent since boot: the heartbeat */
static sh4der_fault_crumbs_t fault_crumbs;   /* sh4der_fault.h: what the frame was doing, on the report if it faults or hangs */
static uint32_t vbuf_used, vbuf_max;      /* KallistiOS's vertex buffer bytes: the last frame registered, the largest */
static int look_pending;                  /* the fog colour or table changed: written once the PVR is idle (look_apply) */
static unsigned shed_now;                 /* SHED this frame (psm_send_plan): 0 everything sent */
static uint32_t est_now;                  /* this frame's parameter bytes, estimated (psm_send.h) */
#ifndef PSM_PLAN_LAZY
#define PSM_PLAN_LAZY 0                   /* the walled square's build: 1 */
#endif
#ifndef PSM_PLACE_DEFAULT
#define PSM_PLACE_DEFAULT 0u              /* the walled square's build: 7, all three (-3.6 ms still, -11.8 ms turning) */
#endif
#ifndef PSM_KEEP_DEFAULT
#define PSM_KEEP_DEFAULT 0u               /* PSM_KEEP_SUN (psm_scene.h; STATIC LIGHT: what depends on the sun alone, made once while it stands) and the sun's clock step with it: the turn plan's step 2, NOT RUN */
#endif
#ifndef PSM_COLOUR_DEFAULT
#define PSM_COLOUR_DEFAULT 0u             /* the colours' options at boot (psm_scene.h, PSM_COLOUR_*): 0 the per-vertex colours, NOT RUN otherwise */
#endif
#ifndef PSM_KEEP_RECV_CAST
#define PSM_KEEP_RECV_CAST PSM_KEEP_RECV  /* the short run's VC_CAST also keeps route B's static model compares (PSM_KEEP_RECV); 0u: VC_CAST without it */
#endif
#ifndef PSM_WORLD_DEFAULT
#define PSM_WORLD_DEFAULT 0u              /* PSM_WORLD_BOUND (psm_scene.h; the closed square only, SQUARE=closed) and its fog: the world step, NOT RUN */
#endif
#ifndef PSM_MAP_FAST_DEFAULT
#define PSM_MAP_FAST_DEFAULT 0            /* 1: route A's map pass in its fast form (psm_send_map_fast, the turn plan's p1), NOT RUN */
#endif
static int map_fast = PSM_MAP_FAST_DEFAULT;
#ifndef PSM_RS_FAST_DEFAULT
#define PSM_RS_FAST_DEFAULT 0             /* 1: the screen's ground and model strips straight to the store queue (sink.fast, the turn plan's direct SQ step), NOT RUN */
#endif
static int rs_fast = PSM_RS_FAST_DEFAULT;
#ifndef PSM_GROUND_CK_DEFAULT
#define PSM_GROUND_CK_DEFAULT 1u          /* the ground's size (psm_frame_t.g_ck, g_rk): every ck-th spoke, the rings by rk; 1, 1 the full lattice. */
#endif                                    /* at boot 424 triangles: 4u and 3.0f; 1,226: 2u, 2.0f; 2,386: 2u, 1.0f (4,612 full). NOT RUN */
#ifndef PSM_GROUND_RK_DEFAULT
#define PSM_GROUND_RK_DEFAULT 1.0f
#endif
#ifndef PSM_GTEX_DEFAULT
#define PSM_GTEX_DEFAULT 0u               /* PSM_GTEX_B: route B's ground shadow as a picture (psm_frame_b_gtex, two size x size RGB565 textures), NOT RUN */
#endif
static unsigned gtex_want = PSM_GTEX_DEFAULT;
static pvr_ptr_t bt_mem[2];               /* PSM_GTEX_B: the two pictures, one a frame in turn */
static unsigned bt_size, bt_refused;      /* their side (0: none); a side video memory refused (not asked again) */
static int filter_bt_hdr = -1;            /* the A FILTER their headers were compiled with */
static pvr_poly_hdr_t hdr_bt[2];          /* route A's layer header over each picture */
static int plan_lazy = PSM_PLAN_LAZY;    /* 1: no dry count: SHED from the frame before's own send (psm_send_plan_next). 0, the default: psm_send_plan */
static uint32_t est_last;                 /* plan_lazy: the last frame's own bytes */

/* ---- what is sent (psm_send.h walks it; the host test walks the same) ------- */

/* TA SEND (a menu row). Runs: each header and vertex is one 32-byte record in ta_run, its cache line taken with MOVCA (no
   read of RAM), and a full run (or the list's end, ta_flush) goes to the TA as one store-queue copy (pvr_prim: sq_fast_cpy
   to the TA input). The lines are then invalidated, so the written records are never written back to RAM. Off: one
   pvr_dr store-queue write a vertex, as before. The measured rates: 144 ns a vertex in one
   store-queue run, about 258 ns a vertex one at a time. */
#define TA_RUN 256u                        /* records a run: 8 KB, half the operand cache */
static uint32_t ta_run[TA_RUN][8] __attribute__((aligned(32)));
static unsigned ta_run_n;
static int ta_runs;                        /* state.send_runs for this frame's lists */

static void ta_flush(void) {
    if (!ta_run_n) return;
    pvr_prim(ta_run, ta_run_n * 32u);
    dcache_inval_range((uintptr_t)ta_run, ta_run_n * 32u);   /* sent: drop the dirty lines, no write-back */
    ta_run_n = 0;
}

static inline uint32_t *ta_record(void) {
    uint32_t *o;

    if (ta_run_n == TA_RUN) ta_flush();
    o = ta_run[ta_run_n++];
    shz_dcache_alloc_line(o);              /* MOVCA: the line is ours, nothing read from RAM */
    return o;
}

static void send_hdr_(int kind);
#define PSM_SINK_HDR(kind) send_hdr_(kind)
#define PSM_SINK_VTX(eol, X, Y, Z, U, V, ARGB, OARGB) do {         \
        pvr_vertex_t *o_ = ta_runs ? (pvr_vertex_t *)ta_record() : (pvr_vertex_t *)pvr_dr_target(); \
        o_->flags = (eol) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;    \
        o_->x = (X); o_->y = (Y); o_->z = (Z);                     \
        o_->u = (U); o_->v = (V);                                  \
        o_->argb = (ARGB); o_->oargb = (OARGB);                    \
        if (!ta_runs) pvr_dr_commit(o_);                           \
    } while (0)

/* The map pass's fast form (psm_send_map_fast): each vertex written straight into a store queue, 32 bytes, and sent with
   one PREF, the queue's address kept in a register and turned between the two queues (the first rule: KallistiOS's
   pvr_dr_target reads and writes its global a vertex). The queues point at the TA since pvr_list_begin (sq_lock); the
   global is read once at the run's start and given back at its end, so pvr_dr_target goes on from there. A record still
   in ta_run (the header) goes first. While one queue is sent the other is filled. PROTOTYPE, NOT RUN on a console. */
/* The writer is sh4der_sqsend.h's (sh4der_sqsend_vtx and _vtx_col: one 32-byte vertex into SQ0 or SQ1 and its burst, the
   address turned between them), the run's address from sh4der_sqsend_begin and given back with sh4der_sqsend_end. The
   screen's ground rings and model strips (sink.fast, psm_send_ground and psm_send_models' runs) go the same way, the
   models' strips from the packed 16-byte records (psm_frame_pack_models) through psm_sq_mstrip_ (kosmaths has no form of
   its own for a strip given as triangles mt[i][0], mt[i][1], mt[i .. end][2]; this one is its writer, sh4der_sqsend_vtx_col,
   with the next two vertices prefetched and the end peeled out of the loop). */
static inline __attribute__((always_inline)) uint32_t psm_sq_mstrip_(uint32_t sq, const sh4der_sqsend_mvtx_t *v, const uint16_t (*mt)[3],
                                                                     unsigned i, unsigned end) {
    const sh4der_sqsend_mvtx_t *va = &v[mt[i][0]], *vb = &v[mt[i][1]], *ve;
    unsigned j;

    SHZ_PREFETCH(&v[mt[i][2]]);
    sq = sh4der_sqsend_vtx_col(sq, PVR_CMD_VERTEX, va->x, va->y, va->iw, va->argb);
    sq = sh4der_sqsend_vtx_col(sq, PVR_CMD_VERTEX, vb->x, vb->y, vb->iw, vb->argb);
    for (j = i; j < end; j++) {
        ve = &v[mt[j][2]];
        if (j + 2u <= end) SHZ_PREFETCH(&v[mt[j + 2u][2]]);
        sq = sh4der_sqsend_vtx_col(sq, PVR_CMD_VERTEX, ve->x, ve->y, ve->iw, ve->argb);
    }
    ve = &v[mt[end][2]];
    return sh4der_sqsend_vtx_col(sq, PVR_CMD_VERTEX_EOL, ve->x, ve->y, ve->iw, ve->argb);
}
/* A header waiting inside a run (a kind's first vertex): the run is ended first, so KallistiOS's pvr_prim (send_hdr_ and
   ta_flush) finds pvr_dr_addr where the run left it and the queues free (sh4der_sqsend.h's call order 3), and begun again
   after. At most once a kind a list. */
#define PSM_SQ_HDR_(k) (sh4der_sqsend_end(sq_), psm_sink_hdr_now(k), ta_flush(), sq_ = sh4der_sqsend_begin())
#define PSM_SINK_V(k, eol, x, y, z, u, v, argb) do {                            \
        if (sqd_) {                                                             \
            if ((k)->pend >= 0) PSM_SQ_HDR_(k);                                 \
            sq_ = sh4der_sqsend_vtx(sq_, (eol) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, (x), (y), (z), (u), (v), (argb)); \
            psm_sink_vcount_((k), (eol));                                       \
        } else psm_sink_vtx((k), (eol), (x), (y), (z), (u), (v), (argb), 0u);   \
    } while (0)
/* sqn_: the run's PSM_SINK_TRI3 triangles, counted in a register and given to the sink at the run's end */
#define PSM_SINK_RUN_BEGIN(k) uint32_t sq_ = (ta_flush(), sh4der_sqsend_begin()); unsigned sqn_ = 0; const int sqd_ = (k)->live && !(k)->chk
#define PSM_SINK_RUN_END(k)   ((sqd_ ? sh4der_sqsend_end(sq_) : (void)0), psm_sink_tri3_count_n_((k), sqn_))   /* hand back only a run that wrote */
#define PSM_SINK_MSTRIP(k, verts, mt, i, end) do {                              \
        if (sqd_) {                                                             \
            if ((k)->pend >= 0) PSM_SQ_HDR_(k);                                 \
            sq_ = psm_sq_mstrip_(sq_, (verts), (mt), (i), (end));               \
            psm_sink_vcount_n_((k), (end) - (i) + 3u);                          \
        } else psm_mstrip_vtx_((k), (verts), (mt), (i), (end));                 \
    } while (0)
#define PSM_SINK_TRI3(k, x0, y0, x1, y1, x2, y2, argb) do {                     \
        if (sqd_) {                                                             \
            if ((k)->pend >= 0) PSM_SQ_HDR_(k);                                 \
            sq_ = sh4der_sqsend_vtx_col(sq_, PVR_CMD_VERTEX, (x0), (y0), 1.0f, (argb));     \
            sq_ = sh4der_sqsend_vtx_col(sq_, PVR_CMD_VERTEX, (x1), (y1), 1.0f, (argb));     \
            sq_ = sh4der_sqsend_vtx_col(sq_, PVR_CMD_VERTEX_EOL, (x2), (y2), 1.0f, (argb)); \
            sqn_++;                                                             \
        } else {                                                                \
            psm_sink_vtx((k), 0, (x0), (y0), 1.0f, 0.0f, 0.0f, (argb), 0u);     \
            psm_sink_vtx((k), 0, (x1), (y1), 1.0f, 0.0f, 0.0f, (argb), 0u);     \
            psm_sink_vtx((k), 1, (x2), (y2), 1.0f, 0.0f, 0.0f, (argb), 0u);     \
        }                                                                       \
    } while (0)
#include "psm_send.h"

static const pvr_poly_hdr_t *hdr_tab[PSM_HK_N] = {   /* the layer's entry: route A's target, or route B's picture this frame */
    &hdr_sky, &hdr_skycol, &hdr_ground, &hdr_ground_fog, &hdr_layer, &hdr_model, &hdr_model_fog, &hdr_flat,
    &hdr_text, &hdr_dim, &hdr_inset_a, &hdr_inset_b
};
static psm_lazy_t lazy;                   /* plan_lazy: the level the last frame's send asked for */
static psm_sink_t sink;

static void send_hdr_(int kind) {
    if (ta_runs) {
        const uint32_t *h = (const uint32_t *)hdr_tab[kind];
        uint32_t *o = ta_record();

        o[0] = h[0]; o[1] = h[1]; o[2] = h[2]; o[3] = h[3]; o[4] = h[4]; o[5] = h[5]; o[6] = h[6]; o[7] = h[7];
    } else pvr_prim((void *)hdr_tab[kind], sizeof(pvr_poly_hdr_t));
}

/* The headers the lists can take this frame: a header that was never compiled is "end of list" to the tile accelerator, so
   its part is not sent (psm_sink_hdr). */
static void hdr_ok_fill(uint8_t ok[PSM_HK_N]) {
    unsigned k;

    for (k = 0; k < PSM_HK_N; k++) ok[k] = (uint8_t)sh4der_poly_hdr_ok((const uint32_t *)hdr_tab[k]);
    if (!sky_mem) ok[PSM_HK_SKY] = 0;
}

/* ---- load ------------------------------------------------------------------ */

static void make_headers(void) {
    pvr_poly_cxt_t c;

    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PSM_GROUND_N, PSM_GROUND_N, checker_mem, PVR_FILTER_NEAREST);
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.shading = PVR_SHADE_GOURAUD;
    c.txr.env = PVR_TXRENV_MODULATE;
    pvr_poly_compile(&hdr_ground, &c);
    c.gen.fog_type = PVR_FOG_TABLE;                          /* DRAW DISTANCE: the same, faded by the fog table */
    pvr_poly_compile(&hdr_ground_fog, &c);

    pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY);
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.shading = PVR_SHADE_GOURAUD;
    pvr_poly_compile(&hdr_model, &c);
    c.gen.fog_type = PVR_FOG_TABLE;
    pvr_poly_compile(&hdr_model_fog, &c);

    if (sky_mem) {                                          /* the sky band: its texture times the vertex colour (the warm side), */
        pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, PSM_SKY_W, PSM_SKY_H, sky_mem, PVR_FILTER_BILINEAR);
        c.gen.culling = PVR_CULLING_NONE;                    /* its foot in vertex fog (the offset colour's alpha) */
        c.gen.shading = PVR_SHADE_GOURAUD;
        c.gen.fog_type = PVR_FOG_VERTEX;
        c.gen.specular = 1;
        c.txr.env = PVR_TXRENV_MODULATE;
        c.txr.uv_clamp = PVR_UVCLAMP_V;                     /* u goes round, v stops at the band's edges */
        pvr_poly_compile(&hdr_sky, &c);
    }
    pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY);                 /* the cap and the hills: vertex colour, no fog */
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.shading = PVR_SHADE_GOURAUD;
    pvr_poly_compile(&hdr_skycol, &c);

    pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY);                 /* the map pass: flat, no culling (a caster is seen from either side) */
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.shading = PVR_SHADE_FLAT;
    pvr_poly_compile(&hdr_flat, &c);

    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED, TEXT_W, TEXT_H, text_mem, PVR_FILTER_NEAREST);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_text, &c);

    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);                 /* the dark strip under the text */
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_dim, &c);

    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, INSET, INSET, inset_mem, PVR_FILTER_NEAREST);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_ONE; c.blend.dst = PVR_BLEND_ZERO;
    pvr_poly_compile(&hdr_inset_b, &c);
}

/* The target's two headers: the ground layer (target x what is on screen) and the inset (the target as it is). */
static void make_target_headers(void) {
    pvr_poly_cxt_t c;

    hdr_target_ok = 0;
    memset(&hdr_layer, 0, sizeof hdr_layer);
    memset(&hdr_layer_fade, 0, sizeof hdr_layer_fade);
    memset(&hdr_inset_a, 0, sizeof hdr_inset_a);
    if (!target_mem) return;
    filter_a_hdr = state.filter_a;                          /* A FILTER: the PVR's bilinear or point on the lookup and the inset */
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, (int)target_size, (int)target_size, target_mem,
                     state.filter_a ? PVR_FILTER_BILINEAR : PVR_FILTER_NEAREST);
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.shading = PVR_SHADE_GOURAUD;
    c.txr.env = PVR_TXRENV_MODULATE;
    c.txr.uv_clamp = PVR_UVCLAMP_UV;                        /* outside the map is its white border: lit */
    c.blend.src = PVR_BLEND_DESTCOLOR; c.blend.dst = PVR_BLEND_ZERO;   /* the screen times the target */
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;               /* the layer has the ground's own depth */
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_layer, &c);
    {
        pvr_poly_cxt_t cf = c;

        sh4der_distfade_cxt(&cf);
        pvr_poly_compile(&hdr_layer_fade, &cf);
    }
    c.blend.src = PVR_BLEND_ONE; c.blend.dst = PVR_BLEND_ZERO;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    pvr_poly_compile(&hdr_inset_a, &c);
    hdr_target_ok = 1;
}

/* The render target at `size`: made once a size, after the PVR has finished with the old one. */
static void target_fit(unsigned size) {
    if (target_mem && target_size == size) return;
    sh4der_pvrx_wait_idle();   /* polled when the hook is on (main), KallistiOS's two waits with -DWAIT_SLEEP */
    if (target_mem) pvr_mem_free(target_mem);
    target_mem = pvr_mem_malloc(size * size * 2u);
    target_size = target_mem ? size : 0u;
    if (!target_mem) printf("psm: no video memory for a %u x %u target\n", size, size);
    make_target_headers();
}

/* PSM_GTEX_B: route B's two ground pictures at `size` and their layer headers (route A's layer over them). Made on a size
   change after the PVR has finished with the old ones; the headers again on an A FILTER change. 0: no pictures. */
static int bt_fit(unsigned size) {
    pvr_poly_cxt_t c;
    unsigned b;

    if (!(bt_mem[0] && bt_size == size)) {
        if (bt_refused == size) return 0;
        sh4der_pvrx_wait_idle();
        for (b = 0; b < 2u; b++) { if (bt_mem[b]) pvr_mem_free(bt_mem[b]); bt_mem[b] = NULL; }
        bt_size = 0; filter_bt_hdr = -1;
        frame.bt_valid[0] = frame.bt_valid[1] = 0;
        for (b = 0; b < 2u; b++) bt_mem[b] = pvr_mem_malloc(size * size * 2u);
        if (!bt_mem[0] || !bt_mem[1]) {
            for (b = 0; b < 2u; b++) { if (bt_mem[b]) pvr_mem_free(bt_mem[b]); bt_mem[b] = NULL; }
            bt_refused = size;
            printf("psm: no video memory for two %u x %u ground pictures (route B)\n", size, size);
            return 0;
        }
        bt_size = size;
    }
    if (filter_bt_hdr == state.filter_a) return 1;
    for (b = 0; b < 2u; b++) {
        pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, (int)size, (int)size, bt_mem[b],
                         state.filter_a ? PVR_FILTER_BILINEAR : PVR_FILTER_NEAREST);
        c.gen.culling = PVR_CULLING_NONE;
        c.gen.shading = PVR_SHADE_GOURAUD;
        c.txr.env = PVR_TXRENV_MODULATE;
        c.txr.uv_clamp = PVR_UVCLAMP_UV;
        c.blend.src = PVR_BLEND_DESTCOLOR; c.blend.dst = PVR_BLEND_ZERO;
        c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&hdr_bt[b], &c);
    }
    filter_bt_hdr = state.filter_a;
    return 1;
}

/* The ground's 64 x 64 texture: the field's checker (squares of 32 texels, 1 m squares, u and v are metres / 2), or the
   square's paving slabs (sh4der_ground.h; a repeat 3 m, a third of a repeat a metre). Call when the PVR is not reading it. */
PSM_COLD_ static void ground_texture(void) {
    unsigned i;

    if (scene.ground_tex) psm_ground_slabs(checker_px, 158, 152, 142, 1u);
    else for (i = 0; i < PSM_GROUND_N * PSM_GROUND_N; i++) checker_px[i] = (((i >> 5) ^ (i >> 11)) & 1u) ? 0xffffu : 0xc618u;
    pvr_txr_load(checker_px, checker_mem, sizeof checker_px);
}

/* The background colour, set when it changes (KallistiOS keeps it and puts it in the background polygon when a render
   starts: safe at any time). The fog colour and the fog table's ramp are PVR registers the render reads, so a change is only
   noted here (look_pending) and written by look_apply once the PVR is idle. With the air on, both colours are the band's
   horizon fog (psm_sky_build ran this frame) and the ramp is quadratic from 0.43 D; off, the scene's table (psm_look_at)
   and the linear ramp from 0.75 D. The vertex fog of the band's foot takes the same colour. */
static float fog_want[3];

static void look_update(void) {
    float bg[3], fog[3];
    const int atmos = state.atmos && sky_mem;

    psm_look_at(&scene, state.clock, bg, fog);
    if (atmos) { memcpy(bg, sky.fog, sizeof bg); memcpy(fog, sky.fog, sizeof fog); }
    if (sh4der_abs_(bg[0] - sky_now[0]) + sh4der_abs_(bg[1] - sky_now[1]) + sh4der_abs_(bg[2] - sky_now[2]) > 1.0f / 512.0f) {
        pvr_set_bg_color(bg[0], bg[1], bg[2]);
        memcpy(sky_now, bg, sizeof sky_now);
    }
    memcpy(fog_want, fog, sizeof fog_want);
    if (sh4der_abs_(fog[0] - fog_now[0]) + sh4der_abs_(fog[1] - fog_now[1]) + sh4der_abs_(fog[2] - fog_now[2]) > 1.0f / 512.0f) look_pending = 1;
    if (frame.dist > 0.0f && (frame.dist != fog_dist || atmos != fog_atmos)) look_pending = 1;
}

/* The fog registers, written with no render running: call straight after pvr_wait_render_done. */
PSM_COLD_ static void look_apply(void) {
    const int atmos = state.atmos && sky_mem;

    if (!look_pending) return;
    pvr_fog_table_color(1.0f, fog_want[0], fog_want[1], fog_want[2]);
    pvr_fog_vertex_color(fog_want[0], fog_want[1], fog_want[2]);
    memcpy(fog_now, fog_want, sizeof fog_now);
    if (frame.dist > 0.0f && (frame.dist != fog_dist || atmos != fog_atmos)) {   /* DRAW DISTANCE: the ramp, made again on a change */
        if (atmos) {
            float tbl[129];

            psm_fog_table(frame.dist, tbl);
            pvr_fog_far_depth(frame.dist);
            pvr_fog_table_custom(tbl);
        } else
            pvr_fog_table_linear(frame.dist * PSM_DIST_FADE, frame.dist);
        fog_dist = frame.dist; fog_atmos = atmos;
    }
    look_pending = 0;
}

/* The baked occlusion (psm_ao.h): once a scene, at load, on the SH-4; timed for the AO row. The beat keeps the fault
   catcher's watchdog quiet over the seconds it takes. */
static psm_ao_t ao PSM_AL16K_;
static void ao_tick(void) { sh4der_fault_beat(&fault_crumbs); }
PSM_COLD_ static void ao_bake(void) {
    const uint64_t t0 = timer_us_gettime64();
    const int ok = psm_ao_bake(&ao, &scene, ao_tick);

    state.ao_ms = (unsigned)((timer_us_gettime64() - t0) / 1000u);
    state.ao_none = !ok;
    printf("psm: AO bake %s, %u ms, %u rays, %u ray-triangle tests, ground grid %u x %u\n", ok ? "ran" : "DID NOT RUN", state.ao_ms, (unsigned)ao.rays, (unsigned)ao.tests, ao.gw, ao.gh);
}

/* The SCENE row changed: the other scene, its walk, its ground; the frame's cached positions and placement are old. */
PSM_COLD_ static void scene_switch(void) {
    sh4der_pvrx_wait_idle();   /* polled when the hook is on (main), KallistiOS's two waits with -DWAIT_SLEEP */
    if (state.scene) psm_scene_init_town(&scene);
    else psm_scene_init(&scene);
    psm_scene_limits(&scene, &walk_lim);
    frame.gpos_ok = 0; frame.place_ok = 0;
    ao_bake();
    ground_texture();
    psm_mapsrc_reset(&mapsrc);
    fog_dist = 0.0f;
}

PSM_COLD_ static int load(void) {
    text_mem = pvr_mem_malloc(sizeof text_px);
    inset_mem = pvr_mem_malloc(sizeof inset_px);
    checker_mem = pvr_mem_malloc(sizeof checker_px);
    if (!text_mem || !inset_mem || !checker_mem) return 0;
    sky_mem = pvr_mem_malloc(PSM_SKY_W * PSM_SKY_H * 2u);  /* 256 KB; none: the town draws without the air */
    if (sky_mem) pvr_txr_load_ex(psm_sky_px, sky_mem, PSM_SKY_W, PSM_SKY_H, PVR_TXRLOAD_16BPP);   /* twiddled on the way */
    else printf("psm: no video memory for the sky band (%u KB)\n", PSM_SKY_W * PSM_SKY_H * 2u / 1024u);
    memset(inset_px, 0, sizeof inset_px);
    pvr_txr_load(inset_px, inset_mem, sizeof inset_px);
    memset(text_px, 0, sizeof text_px);
    pvr_txr_load(text_px, text_mem, sizeof text_px);
    make_headers();
    psm_scene_init_town(&scene);                            /* the image boots into the town, 14:00, the first view */
    psm_scene_limits(&scene, &walk_lim);
    psm_state_town(&state);
    ao_bake();
    frame.place_opt = PSM_PLACE_DEFAULT;                    /* the placement's options (psm_scene.h, PSM_PLACE_*): the square's build 7 */
    frame.keep_opt = PSM_KEEP_DEFAULT;                      /* and what the frame keeps (PSM_KEEP_*) */
    frame.colour_opt = PSM_COLOUR_DEFAULT;                  /* and how the colours are made (PSM_COLOUR_*) */
#if !PSM_SUN_FIXED
    state.sun_step = (PSM_KEEP_DEFAULT & PSM_KEEP_SUN) ? PSM_SUN_STEP_H : 0.0f;   /* the sun stepped with it (PSM_SUN_FIXED: it stands) */
#endif
    frame.world_opt = PSM_WORLD_DEFAULT;                    /* and the world's size (PSM_WORLD_*): with the bound, a little fog */
    if ((PSM_WORLD_DEFAULT & PSM_WORLD_BOUND) && scene.bound_ok) state.dist_i = PSM_BOUND_DIST_I;
    frame.g_ck = PSM_GROUND_CK_DEFAULT; frame.g_rk = PSM_GROUND_RK_DEFAULT;   /* the ground's size */
    ground_texture();
    ab_stub.f = &frame; ab_stub.s = &scene;
    psm_mapsrc_init(&mapsrc, psm_ab_stub_fill, &ab_stub, 1u, depth_map, depth_map2);
    memset(&cost, 0, sizeof cost);
    return 1;
}

/* 32-byte aligned RAM for a 512 map (psm_mapbuf_fit) */
static void *map_alloc(size_t bytes) { return memalign(32, bytes); }

/* MAP SIZE 512 on route B or AB: its buffers taken or given back after the pad; route AB's slots pointed at them (its maps
   start again). A refused allocation steps the size back and the readout says so (psm_mapbuf_fit). */
static void map_buffers(void) {
    if (!psm_mapbuf_fit(&mapbuf, &state, map_alloc, free)) return;
    if (mapbuf.n == 0u && state.size_refused_kb) printf("psm: no RAM for a %u x %u map (%u KB), size stepped back\n", PSM_MAP_MAX_B, PSM_MAP_MAX_B, state.size_refused_kb);
    psm_mapsrc_init(&mapsrc, psm_ab_stub_fill, &ab_stub, 1u, psm_mapbuf_depth(&mapbuf, 0u, depth_map), psm_mapbuf_depth(&mapbuf, 1u, depth_map2));
}

/* ---- the pad ---------------------------------------------------------------- */

/* Returns 1 when a button went down or up this frame (the text is looked at then, so the menu answers at once). */
static int pad(float dt) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
    psm_pad_t in = { 0u, 0.0f, 0.0f, 0.0f, 0.0f };
    unsigned held = 0;
    const unsigned before = state.last;
    int moved = 0;

    if (st) {
        const uint32_t b = st->buttons;

#ifndef PSM_PLAYABLE
        suite_hold_quit(b);                  /* A held 2 s: the menu */
#else
        suite_hold_quit((b & CONT_START) ? CONT_A : 0u);   /* the playable town walks and sets values with A: Start held 2 s is the menu */
#endif
        if (b & CONT_A) held |= PSM_BTN_A;
        if (b & CONT_X) held |= PSM_BTN_X;
        if (b & CONT_Y) held |= PSM_BTN_Y;
        if (b & CONT_B) held |= PSM_BTN_B;
        if (b & CONT_START) held |= PSM_BTN_START;
        if (b & CONT_DPAD_UP) held |= PSM_BTN_UP;
        if (b & CONT_DPAD_DOWN) held |= PSM_BTN_DOWN;
        if (b & CONT_DPAD_LEFT) held |= PSM_BTN_LEFT;
        if (b & CONT_DPAD_RIGHT) held |= PSM_BTN_RIGHT;
        if (st->ltrig > 160) held |= PSM_BTN_L;
        if (st->rtrig > 160) held |= PSM_BTN_R;
        if (st->joyx > STICK_DEAD || st->joyx < -STICK_DEAD) in.sx = (float)st->joyx * (1.0f / 128.0f);
        if (st->joyy > STICK_DEAD || st->joyy < -STICK_DEAD) in.sy = (float)st->joyy * (1.0f / 128.0f);
        in.lt = (float)st->ltrig * (1.0f / 255.0f);
        in.rt = (float)st->rtrig * (1.0f / 255.0f);
    }
    in.held = held;
    sh4der_fault_frame(&fault_crumbs, frame_no, held, (unsigned)state.scene, (unsigned)state.route);
    sh4der_fault_stage(&fault_crumbs, "input");
    {
        const int route_before = state.route, grp_before = state.grp, row_before = state.row, menu_before = state.menu;
        const int32_t value_before = psm_row_int(&state, state.row);

        psm_input(&state, &walk_lim, &in, dt);                                   /* the route goes A, B, AB itself */
        if (state.route != route_before) psm_mapsrc_reset(&mapsrc);          /* a route change: route AB starts with no map */
        moved = state.menu != menu_before || state.grp != grp_before || state.row != row_before
                      || psm_row_int(&state, state.row) != value_before;      /* a held repeat changes it with no new button */
    }
    sh4der_fault_menu(&fault_crumbs, state.menu, (unsigned)state.row, psm_row_int(&state, state.row));
    sh4der_fault_camera(&fault_crumbs, state.x, PSM_EYE_H, state.z, state.yaw * 57.29578f, -state.pitch * 57.29578f);
    return held != before || moved;
}

/* ---- route A's map pass -------------------------------------------------------- */

/* The casters into the target (psm_send_map: white, the casters in the shadow's colour, a white frame one texel wide), its own
   scene. Returns 1 when the pass ran. */
static int map_pass(void) {
    static sh4der_psm_pvr_vtx_t out[SH4DER_PSM_PVR_MAX_TRIS][3];
    uint8_t ok[PSM_HK_N];

    map_tris = 0;
    if (!target_mem || !hdr_target_ok) return 0;
    psm_frame_a_casters(&frame, &scene);     /* the casters' map transform, before the scene opens (XMTRX, not the store queue) */
    if (pvr_scene_begin_rtt(target_mem, target_size, target_size, target_size) < 0) {
        if (!rtt_refused_shown) { rtt_refused_shown = 1; printf("psm: pvr_scene_begin_rtt refused a %u target\n", target_size); }
        return 0;
    }
    hdr_ok_fill(ok);
    psm_sink_reset(&sink, 1, 0, 0u, NULL);
    memcpy(sink.hdr_ok, ok, sizeof ok);
    ta_runs = state.send_runs;
    pvr_list_begin(PVR_LIST_OP_POLY);
    map_tris = map_fast ? psm_send_map_fast(&sink, &frame, &scene, &state, target_size, out)
                        : psm_send_map(&sink, &frame, &scene, &state, target_size, out);
    ta_flush();
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    ta_v += sink.verts;
    return 1;
}

/* ---- text and inset ------------------------------------------------------------ */

/* The lines into ln_now (psm_hud, the panel when open). 1 when they differ from the lines on the texture: only then is a wait for the PVR
   and an upload worth it. */
PSM_COLD_ static int text_pending(void) {
    if (state.route == PSM_ROUTE_AB) psm_ab_hud(&state, &frame, &cost, &mapsrc, ln_now);
    else psm_hud(&state, &frame, &cost, ln_now);
    if (state.menu) {                                       /* the settings panel's lines over the readout's */
        psm_panel_t p;

        psm_panel_layout(&state, &p);
        psm_panel_lines(&state, &p, ln_now);
    }
    {
        const psm_diag_t d = { frame_no, est_now, vbuf_used, vbuf_max, PSM_TA_VBUF, shed_now, (unsigned)plan_lazy };

        psm_diag_line(&d, ln_now);
    }
#ifdef PSM_VIEWCOST
    vc_status_line(&vc_run, ln_now[11], sizeof ln_now[11]);   /* the frame line, always drawn: the stage and its frame, so a still stage is seen to run */
#endif
    return memcmp(ln_prev, ln_now, sizeof ln_prev) != 0;
}

/* The lines that changed into the text texture, a line's 16 rows (16 KB) at a time. Call after the PVR's last render is done. */
static void text_upload(void) {
    unsigned i, k;

    for (i = 0; i < PSM_HUD_LINES; i++) {
        uint16_t *row = text_px + i * 16u * TEXT_W;

        if (!memcmp(ln_prev[i], ln_now[i], sizeof ln_now[i])) continue;
        memset(row, 0, 16u * TEXT_W * sizeof *row);
        minifont_draw_str(row, TEXT_W, ln_now[i]);
        for (k = 0; k < 16u * TEXT_W; k++) if (row[k]) row[k] = 0xffffu;   /* ARGB1555: opaque white */
        pvr_txr_load(row, (uint8_t *)text_mem + i * 16u * TEXT_W * sizeof *row, 16u * TEXT_W * sizeof *row);
    }
    memcpy(ln_prev, ln_now, sizeof ln_prev);
}

/* Route B's inset (and route AB's): the depth map the compare read, as a grey ramp, 128 x 128. Call after the PVR's last
   render is done. */
static void inset_update(void) {
    const unsigned n = frame.raster.size;      /* the map compared against: at route AB the one of a frame ago */
    unsigned cx[INSET], ry[INSET], x, y;

    for (x = 0; x < INSET; x++) cx[x] = x * n / INSET;          /* the map's column of each inset column */
    for (y = 0; y < INSET; y++) ry[y] = (y * n / INSET) * n;    /* and its row, as an offset into the depth map */
    for (y = 0; y < INSET; y++)
        for (x = 0; x < INSET; x++) {
            const unsigned d = frame.raster.depth[ry[y] + cx[x]];
            const unsigned g = d ? 48u + (d >> 9) + (d >> 10) : 0u;           /* empty is black, a caster 48 .. 143 .. */
            const unsigned c = g > 255u ? 255u : g;

            inset_px[y * INSET + x] = (uint16_t)(((c >> 3) << 11) | ((c >> 2) << 5) | (c >> 3));
        }
    pvr_txr_load(inset_px, inset_mem, sizeof inset_px);
}

/* ---- the PVR's time ------------------------------------------------------------ */

/* The PVR's render time of the scene just finished. pvr_get_stats reports the last render to finish, and a render is
   queued behind the one before it, so a read straight after pvr_scene_finish is some earlier render. The sampled frame
   waits for the TA (its render has started) and then for the render, and reads its own. */
static uint64_t render_wait(void) {
    pvr_stats_t stats;

    sh4der_pvrx_wait_idle();   /* polled when the hook is on (main), KallistiOS's two waits with -DWAIT_SLEEP */
    if (pvr_get_stats(&stats) < 0) return 0;
    return stats.rnd_last_time;
}

#ifdef PSM_VIEWCOST
/* ---- the view cost test (psm_viewcost.h): the pad only ends it; then the result pages ------------------------------- */

/* The TA's error events counted (KallistiOS hooks none in a normal build): the handler counts, then calls what was there.
   The form the town's autorun images ran with (patches/auto.diff). */
static void vc_evt_hnd(uint32_t code, void *data) {
    const unsigned i = (unsigned)(code - ASIC_EVT_PVR_ISP_OUTOFMEM);

    (void)data;
    if (i < VC_EVT_N) {
        vc_evt[i]++;
        if (vc_evt_prev[i].hdl) vc_evt_prev[i].hdl(code, vc_evt_prev[i].data);
    }
}

static void vc_hook(int on) {
    unsigned i;

    for (i = 0; i < VC_EVT_N; i++) {
        const uint16_t code = (uint16_t)(ASIC_EVT_PVR_ISP_OUTOFMEM + i);

        if (on) { vc_evt_prev[i] = asic_evt_set_handler(code, vc_evt_hnd, NULL); asic_evt_enable(code, ASIC_IRQ_DEFAULT); }
        else asic_evt_set_handler(code, vc_evt_prev[i].hdl, vc_evt_prev[i].data);
    }
}

/* 1 when Start went down (no other button: an A pressed to see if the run is alive must not end it; Start held at the
   start does not count either) */
static int vc_pad_hit(void) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
    const unsigned now = st ? (st->buttons & CONT_START) : 0u;
    const unsigned hit = now & ~vc_pad_held;

    vc_pad_held = now;
    return hit != 0u;
}

/* The pages: the numbers, then a graph a route (VC_PART 8: and p0's three steps a route). A / B turn the page; with no
   controller the pages turn every 20 s. Returns 1 when Start was pressed on the last page: the caller runs the script again. */
PSM_COLD_ static int vc_pages(void) {
    unsigned page = 0, pages, r, g, k, prev_buttons = ~0u;
    uint64_t turned;
#if VC_PART != 8
    char nm[12];
#endif

    sh4der_pvrx_wait_idle();   /* polled when the hook is on (main), KallistiOS's two waits with -DWAIT_SLEEP */
    vc_hook(0);
    sh4der_pvrx_wait_hook(0);               /* before pvr_shutdown (Call order: pvrx step 7) */
    pvr_shutdown();
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
    pg_nlines = 0; pg_nplots = 0;            /* a run again: its own pages only */
#ifdef PSM_FADESWEEP
    sh4der_costsweep_report(&fade_run, PSM_FADE_TITLE, psm_fade_lines, PSM_FADE_LINES, SH4DER_COSTSWEEP_LO_US, SH4DER_COSTSWEEP_HI_US, pg_say, pg_break);
    (void)r; (void)g; (void)k;
#if VC_PART != 8
    (void)nm;
#endif
#else
    vc_report(&vc_run, pg_say, pg_break, psm_map_size(&state), state.warp, state.movers_only, (unsigned)psm_time_speed[state.tspeed], state.readout,
              VC_VBUF / 1024u);
#endif
#if defined PSM_FADESWEEP
#elif VC_PART == 8
    {                                        /* a graph a route and view, route B first as the script: its six stages, labelled st / fp / tn f0 / f7 */
        static const char *const view[3] = { "sky", "boot", "down" };
        static const unsigned part[3] = { VC_P0_SET, VC_P0_PLACE, VC_P0_SKY };
        static const char *const pname[3] = { "p0 setup", "placement", "sky" };
        char title[PG_COLS + 1u];
        unsigned v, j;

        for (r = 2u; r-- > 0u;)
            for (v = 0; v < 3u; v++) {
                pg_plot_t *p;

                snprintf(title, sizeof title, "route %c, %s: mean ms a stage", r ? 'B' : 'A', view[v]);
                p = pg_plot(title, "stage", "ms", 1);
                for (g = 0; g < VC_STAGES; g++) if (vc_stage_at(g, (int)r, view[v])) pg_cat(p, vc_short_name(g));
                pg_series(p, "frame");
                for (g = 0, k = 0; g < VC_STAGES; g++) if (vc_stage_at(g, (int)r, view[v])) pg_point(p, (float)k++, vc_mean(&vc_run.st[g][VC_FRAME]) * 1.0e-3f);
                for (j = 0; j < 3u; j++) {
                    pg_series(p, pname[j]);
                    for (g = 0, k = 0; g < VC_STAGES; g++) if (vc_stage_at(g, (int)r, view[v])) pg_point(p, (float)k++, vc_mean(&vc_run.st[g][part[j]]) * 1.0e-3f);
                }
            }
    }
#else
    for (r = 0; r < 2u; r++) {
        pg_plot_t *p;

        for (g = 0, k = 0; g < VC_STAGES; g++) k += vc_script[g].route == (int)r;
        if (!k) continue;                    /* no stage of this route in this part of the script */
        p = pg_plot(r ? "route B: mean ms a stage" : "route A: mean ms a stage", "stage", "ms", 1);
        for (g = 0; g < VC_STAGES; g++)
            if (vc_script[g].route == (int)r) { snprintf(nm, sizeof nm, "%.11s", vc_script[g].name + 2); pg_cat(p, nm); }
        pg_series(p, "frame");
        for (g = 0, k = 0; g < VC_STAGES; g++) if (vc_script[g].route == (int)r) pg_point(p, (float)k++, vc_mean(&vc_run.st[g][VC_FRAME]) * 1.0e-3f);
        pg_series(p, "p0..p3");
        for (g = 0, k = 0; g < VC_STAGES; g++)
            if (vc_script[g].route == (int)r)
                pg_point(p, (float)k++, (vc_mean(&vc_run.st[g][VC_P0]) + vc_mean(&vc_run.st[g][VC_P1]) + vc_mean(&vc_run.st[g][VC_P2]) + vc_mean(&vc_run.st[g][VC_P3])) * 1.0e-3f);
        pg_series(p, "col+plan+sends");
        for (g = 0, k = 0; g < VC_STAGES; g++)
            if (vc_script[g].route == (int)r)
                pg_point(p, (float)k++, (vc_mean(&vc_run.st[g][VC_COLOUR]) + vc_mean(&vc_run.st[g][VC_PLAN]) + vc_mean(&vc_run.st[g][VC_OP]) + vc_mean(&vc_run.st[g][VC_TR])) * 1.0e-3f);
        pg_series(p, "rdy+fin");
        for (g = 0, k = 0; g < VC_STAGES; g++)
            if (vc_script[g].route == (int)r)
                pg_point(p, (float)k++, (vc_mean(&vc_run.st[g][VC_RDY1]) + vc_mean(&vc_run.st[g][VC_RDY2]) + vc_mean(&vc_run.st[g][VC_FIN])) * 1.0e-3f);
    }
#endif
    turned = timer_ms_gettime64();
    pg_draw(page, PSM_VC_PAGE_TITLE, suite_keys_text("A B turn, Start on last: rerun"));
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        const unsigned now = st ? st->buttons : 0u;
        int redraw = 0;

        sh4der_fault_beat(&fault_crumbs);
        pages = pg_pages();
        if ((now & CONT_START) && !(prev_buttons & CONT_START) && page % pages == pages - 1u) return 1;   /* Start on the last page: the run again */
        prev_buttons = now;
        if (suite_page(now, &page, pages)) redraw = 1;   /* A next, B before; on the last page hold A 2 s: the menu */
        else if (!suite_present() && !st && timer_ms_gettime64() - turned >= 20000u) { page = (page + 1u) % pages; redraw = 1; }
        if (redraw) { pg_draw(page, PSM_VC_PAGE_TITLE, suite_keys_text("A B turn, Start on last: rerun")); turned = timer_ms_gettime64(); }
        thd_sleep(20);
    }
}

/* Start on the last page: what a fresh boot would have, so the second run starts as the first did. The video memory went
   with pvr_shutdown; the pointers into it are dropped here and load() takes them again after pvr_init. */
static void vc_again(void) {
    memset(&frame, 0, sizeof frame);
    target_mem = text_mem = inset_mem = checker_mem = sky_mem = NULL;
    target_size = 0; hdr_target_ok = 0; filter_a_hdr = -1; rtt_refused_shown = 0;
    bt_mem[0] = bt_mem[1] = NULL; bt_size = bt_refused = 0; filter_bt_hdr = -1;
    fog_dist = 0.0f; fog_atmos = -1; look_pending = 0;
    sky_now[0] = sky_now[1] = sky_now[2] = -1.0f;
    memset(ln_now, 0, sizeof ln_now); memset(ln_prev, 0, sizeof ln_prev);
    ta_run_n = 0; shed_now = 0; est_now = est_last = 0; memset(&lazy, 0, sizeof lazy);
    vbuf_used = vbuf_max = 0; plan_lazy = PSM_PLAN_LAZY;
    vc_pad_held = ~0u;                      /* Start is still down: it must not end the new run */
}
#endif /* PSM_VIEWCOST */

/* ---- main ---------------------------------------------------------------------- */

/* the menu's start shuts the PVR down: the render-done hook goes off first */
static void leave_pvrx_(void) { sh4der_pvrx_wait_hook(0); }

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    pvr_init_params_t init = pvr_default_params;
    uint64_t previous, win_t0, win_us[4] = { 0, 0, 0, 0 }, win_rnd_ns = 0;
    unsigned win_frames = 0, hud_tick = HUD_EVERY;
    size_t vram0;

    /* PSM_TA_VBUF bytes of the TA's parameters a frame: psm_send_plan counts each frame against it before sending and sheds
       far parts past PSM_TA_SHARE (psm_send.h); the host test holds the worst view under it. KallistiOS makes two of them
       (one a frame, pvr_buffers.c) and puts the background polygon after the last vertex. The tile bins: KallistiOS's
       default 16-word blocks for the two lists, PSM_OPB_EXTRA times that again as the overflow pool */
    init.vertex_buf_size = PSM_TA_VBUF;
    suite_init();                            /* the suite disc: the menu's binary into RAM, before anything else */
    sh4der_reset_install();
#ifdef PSM_VIEWCOST
vc_rerun:                                    /* Start on the last result page comes back here (vc_pages, vc_again) */
    hud_tick = HUD_EVERY; win_frames = 0; win_rnd_ns = 0; win_us[0] = win_us[1] = win_us[2] = win_us[3] = 0;
#endif
#ifndef PSM_VIEWCOST
    if (suite_present()) sh4der_waitrun_init(&wr_run, SH4DER_WAITRUN_SECONDS);
#endif
#ifdef PSM_VIEWCOST
    init.vertex_buf_size = VC_VBUF;          /* this test only: room for route A's boot view, so no frame is measured short of its last vertices */
#endif
    init.opb_overflow_count = PSM_OPB_EXTRA;
    init.autosort_disabled = 1;              /* the translucent list is drawn in the order it is sent: layer, then text */
    if (pvr_init(&init) < 0) { printf("psm: pvr_init FAIL\n"); return 1; }
#ifndef WAIT_SLEEP
    sh4der_pvrx_wait_hook(1);                /* polled render-done wait: every scene ends through sh4der_pvrx_scene_finish; -DWAIT_SLEEP keeps KallistiOS's sleeping wait for an A/B */
    suite_leave_hook(leave_pvrx_);
#endif
    {
        static int fault_on;                 /* once: a second init would add a second vblank watchdog and exit hook (a rerun) */

        if (!fault_on) { fault_on = 1; sh4der_fault_init(&fault_crumbs); }   /* an exception, a hang or an exit puts a report on the screen (sh4der_fault.h) */
    }
    vram0 = pvr_mem_available();
    if (!load()) { printf("psm: texture allocation FAIL\n"); return 1; }
#ifdef PSM_VIEWCOST
    vc_start(&vc_run);
#ifdef PSM_FADESWEEP
    (void)sh4der_costsweep_init(&fade_run, psm_fade_set, PSM_FADE_SETS, PSM_FADE_REF, psm_fade_move, PSM_FADE_MOVES);   /* refused: done at once, the pages say so */
    { unsigned e; for (e = 0; e < VC_EVT_N; e++) fade_evt0[e] = vc_evt[e]; }   /* the TA's counts go on over a rerun */
#endif
    vc_hook(1);
    vc_x0 = state.x; vc_z0 = state.z; vc_yaw0 = state.yaw;      /* every stage starts from the boot pose */
#endif
    /* the rings' vertices are the whole ground lattice; a frame sends the window the view covers (psm_window_half) */
    printf("psm: %u rings, %u ground vertices in the rings (a frame sends its view's window), %u model vertices, %u model triangles,"
           " %u caster triangles in %u objects\n", scene.rows, scene.rows * (PSM_COLS + 1u), scene.mvn, scene.mtn, scene.ctn, scene.con);
    printf("psm: VRAM free %lu KB (after load; %lu after pvr_init), vertex buffers 2 x %u KB, textures %u KB (text %u, inset %u, ground %u,"
           " sky %u%s); route A's target %u KB at %u from the free\n", (unsigned long)(pvr_mem_available() / 1024u), (unsigned long)(vram0 / 1024u),
           (unsigned)(PSM_TA_VBUF / 1024u),
           (unsigned)((sizeof text_px + sizeof inset_px + sizeof checker_px + (sky_mem ? PSM_SKY_W * PSM_SKY_H * 2u : 0u) + 1023u) / 1024u),
           (unsigned)(sizeof text_px / 1024u), (unsigned)(sizeof inset_px / 1024u), (unsigned)((sizeof checker_px + 1023u) / 1024u),
           sky_mem ? PSM_SKY_W * PSM_SKY_H * 2u / 1024u : 0u, PSM_SKY_HAVE ? "" : " stand-in", PSM_MAP_MAX_A * PSM_MAP_MAX_A * 2u / 1024u, PSM_MAP_MAX_A);
    printf("psm: RAM maps %u KB static (route B %u, route AB's second slot %u); MAP SIZE %u takes %u KB a slot from the heap while chosen\n",
           (unsigned)((sizeof depth_map + sizeof depth_map2) / 1024u), (unsigned)(sizeof depth_map / 1024u), (unsigned)(sizeof depth_map2 / 1024u),
           PSM_MAP_MAX_B, PSM_MAP_MAX_B * PSM_MAP_MAX_B * 2u / 1024u);
#ifdef PSM_PLAYABLE
    suite_music_keep();                      /* the walk is a live view: the menu's music carries on (the timed runs stay silent) */
#endif
    previous = win_t0 = timer_us_gettime64();
    for (;;) {
#ifndef PSM_VIEWCOST
#ifndef PSM_PLAYABLE
        if (suite_present() && sh4der_waitrun_frame(&wr_run, timer_us_gettime64())) sh4der_waitrun_show(&wr_run, "TOWN SHADOWS");
#endif
#endif
        const uint64_t now = timer_us_gettime64();
        float dt = (float)(now - previous) * 1.0e-6f;
        uint64_t t0, t1, t2, t3, rnd_rtt = 0, rnd_scr = 0;
        int a_drawn = 0, b_ok = 0, want_text = 0, want_inset = 0, pad_edge;
#ifdef PSM_FADESWEEP
        const int sample = sh4der_costsweep_waits(&fade_run);   /* the sweep's pass P: every render waited for and read */
#else
        const int sample = win_frames == 0u;     /* the window's first frame: its render times are read, after a wait */
#endif

        previous = now;
        if (dt > 0.1f) dt = 0.1f;
        frame_no++;
        sh4der_fault_beat(&fault_crumbs);
#ifdef PSM_VIEWCOST
        {                                    /* the script, not the pad: a button only ends the run */
            const int route_before = state.route;
            vc_view_t v;

            if (vc_pad_hit()) { vc_stop(&vc_run); break; }
#ifdef PSM_FADESWEEP
            if (!sh4der_costsweep_step(&fade_run, &fade_view)) break;
            v = psm_fade_vc_view;
            fade_reach = psm_fade_set[fade_view.set].value;
            fade_layer = !(psm_fade_set[fade_view.set].flags & PSM_FADE_NO_LAYER);
#else
            vc_apply(&vc_run, &v);
#endif
            state.route = v.route; state.inset = v.inset; state.pitch = v.pitch; state.yaw = vc_yaw0 + v.yaw;
            frame.place_opt = (v.opt & 7u) | ((v.opt & VC_GROUND) ? PSM_PLACE_GROUND : 0u) | ((v.opt & VC_VIS) ? PSM_PLACE_VIS : 0u) | ((v.opt & VC_SPHERE) ? PSM_PLACE_SPHERE : 0u);   /* the placement's options this stage (psm_scene.h): the placement is made again on a change */
            if (v.opt & VC_FORCE) frame.place_ok = 0;   /* step 0's fp stages: a still camera placed again in full, as a turn is */
            frame.keep_opt = ((v.opt & VC_KEEP) ? PSM_KEEP_SUN : 0u) | ((v.opt & VC_CAST) ? PSM_KEEP_CAST | PSM_KEEP_RECV_CAST : 0u) | ((v.opt & VC_CKEEP) ? PSM_KEEP_COLOUR : 0u);   /* step 2: the light's tables kept; and route B's static map and its model compares */
#if !PSM_SUN_FIXED
            state.sun_step = (v.opt & VC_KEEP) ? PSM_SUN_STEP_H : 0.0f;   /* the sun stepped a clock minute (PSM_SUN_FIXED: the sun stands, no step) */
#endif
            frame.world_opt = (v.opt & VC_BOUND) ? PSM_WORLD_BOUND : 0u;   /* the world step: the ground cut to the walls, the fit the square, */
            state.dist_i = (v.opt & VC_BOUND) && scene.bound_ok ? PSM_BOUND_DIST_I : PSM_DIST_INF;   /* and a little fog */
            plan_lazy = (v.opt & 8u) != 0u;  /* and the send's dry count left out */
            map_fast = (v.opt & VC_FAST) != 0u;   /* and route A's map pass in its fast form, straight to the store queue */
            rs_fast = (v.opt & VC_SQ) != 0u;      /* and the screen's ground and model strips the same way */
            frame.g_rk = vc_ground_rk(v.opt); frame.g_ck = vc_ground_ck(v.opt);   /* and the ground's size (the positions are made again on a change) */
            frame.colour_opt = ((v.opt >> 4) & 3u) | ((v.opt & VC_CGROUND) ? PSM_COLOUR_GROUND : 0u);   /* and the colours' options (PSM_COLOUR_*; the ground's through sh4der_colour_ground) */
            gtex_want = (v.opt & VC_GTEX) ? PSM_GTEX_B : 0u;   /* and route B's ground shadow as a picture */
            state.x = vc_x0; state.z = vc_z0; state.menu = 0;
#ifdef PSM_FADESWEEP
            state.x = fade_view.pose.x; state.z = fade_view.pose.z; state.yaw = fade_view.pose.yaw; state.freeze = 1;
#endif
            if (state.route != route_before) psm_mapsrc_reset(&mapsrc);
            dt = VC_DT;
            pad_edge = 0;
            (void)pad;
            sh4der_fault_frame(&fault_crumbs, frame_no, 0u, (unsigned)state.scene, (unsigned)state.route);
            memcpy(vc_w0, win_us, sizeof vc_w0);
            vc_f.rdy1_us = 0; vc_f.rtt_waited = 0;
            vc_f.b_hit = 0; vc_f.b_rst_us = vc_f.b_mov_us = vc_f.b_gt_us = 0; vc_f.b_gtx = 0;
            vc_f.flags = 0u;
        }
#else
        pad_edge = pad(dt);
#endif
        if (state.scene != scene.town) scene_switch();     /* the SCENE row */
        map_buffers();                                     /* MAP SIZE 512 on B / AB: its RAM while chosen */
        psm_town_update(&scene, &state, dt);               /* the town's clock, sun, people and hens (nothing in the field) */
        ta_v = 0; layer_v = 0;
        VC_T(VC_M_TOP);

        /* the SH-4's work, in the label's parts. B: build, clear, casters, receivers. A: build, clip (the map pass), uv.
           A wait for the PVR is the PVR's time: it is taken between two parts, in none of them. */
        t0 = timer_us_gettime64();
        sh4der_fault_stage(&fault_crumbs, "setup");
        psm_frame_setup(&frame, &scene, &state);
        VC_SPLIT(0);
#ifdef PSM_VIEWCOST
        vc_place0 = frame.place_count;
#endif
        psm_place_geo(&frame, &scene);       /* the screen placement first: route B compares only the model vertices it sends */
        VC_SPLIT(1);
        if (state.atmos && sky_mem) psm_sky_build(&sky, &frame, &state);   /* the band, the cap, the hills and the fog colour */
        t1 = timer_us_gettime64();
#ifdef PSM_VIEWCOST
        vc_f.p0_set = vc_split[0] - t0; vc_f.p0_place = vc_split[1] - vc_split[0]; vc_f.p0_sky = t1 - vc_split[1];
        vc_f.redo = frame.place_count != vc_place0;
#endif
        win_us[0] += t1 - t0;
        memset(&frame.lf, 0, sizeof frame.lf);   /* the layer's fade is made on route A only (below) */
        sh4der_fault_stage(&fault_crumbs, "map");
        frame.gtex_opt = (gtex_want & PSM_GTEX_B) && state.route == PSM_ROUTE_B && frame.size <= MAP_MAX && bt_fit(frame.size) ? PSM_GTEX_B : 0u;
        if (state.route == PSM_ROUTE_B && (frame.keep_opt & PSM_KEEP_CAST) && frame.gbound && !state.warp && !state.movers_only) {
            /* PSM_KEEP_CAST: the static casters' map kept in route AB's second buffer (free on route B) at the static
               sizes; at 512 there is none, so everything is drawn. Its clear and its casters are one part, the casters' */
            b_ok = psm_frame_b_keep(&frame, &scene, psm_mapbuf_depth(&mapbuf, 0u, depth_map), frame.size <= MAP_MAX ? depth_map2 : NULL);
#ifdef PSM_VIEWCOST
            vc_f.b_hit = frame.ck_hit_now; vc_f.b_rst_us = frame.ck_us_rst; vc_f.b_mov_us = frame.ck_us_mov;
#endif
            t2 = t1;
            t3 = timer_us_gettime64();
            sh4der_fault_stage(&fault_crumbs, "compare");
            if (b_ok) psm_frame_b_receivers(&frame, &scene, &state);
            else psm_frame_unshadowed(&frame, &scene);
            win_us[1] += t2 - t1; win_us[2] += t3 - t2; win_us[3] += timer_us_gettime64() - t3;
        } else if (state.route == PSM_ROUTE_B) {
            b_ok = psm_frame_b_begin(&frame, &scene, psm_mapbuf_depth(&mapbuf, 0u, depth_map));
            t2 = timer_us_gettime64();
            if (b_ok) psm_frame_b_casters(&frame, &scene, state.movers_only);
            t3 = timer_us_gettime64();
            sh4der_fault_stage(&fault_crumbs, "compare");
            if (b_ok) psm_frame_b_receivers(&frame, &scene, &state);
            else psm_frame_unshadowed(&frame, &scene);
            win_us[1] += t2 - t1; win_us[2] += t3 - t2; win_us[3] += timer_us_gettime64() - t3;
        } else if (state.route == PSM_ROUTE_AB) {
            /* the hook: this frame's fill goes into the slot that is not read, the compare reads the last complete map.
               The fill here is the SH-4's raster (the stand-in), so its time is the casters' part, clear included */
            const sh4der_psm_raster_t *map;

            ab_stub.movers_only = state.movers_only;
            map = psm_frame_ab_fill(&frame, &scene, &mapsrc);
            t3 = timer_us_gettime64();
            b_ok = map != NULL;
            sh4der_fault_stage(&fault_crumbs, "compare");
            if (b_ok) psm_frame_ab_compare(&frame, &scene, &state, map);
            else psm_frame_unshadowed(&frame, &scene);
            win_us[2] += t3 - t1; win_us[3] += timer_us_gettime64() - t3;
        } else {
            target_fit(frame.size);          /* waits for the PVR, on a size change only */
            if (state.filter_a != filter_a_hdr) make_target_headers();   /* A FILTER changed: the two headers again */
            pvr_wait_ready();
            t2 = timer_us_gettime64();
            VC_RDY1(t2 - t1);
            a_drawn = map_pass();
            if (sample && a_drawn) {         /* the map's own render, once it is done */
                VC_T(VC_M_RTT0);
                rnd_rtt = render_wait();
                VC_T(VC_M_RTT1);
#ifdef PSM_VIEWCOST
                vc_f.rtt_waited = 1;
#endif
            }
            t3 = timer_us_gettime64();
            psm_frame_unshadowed(&frame, &scene);
            psm_frame_a_ground(&frame);
            if (sh4der_distfade_make(&frame.lf, frame.cam.eye, fade_reach, SH4DER_DISTFADE_FEATHER))   /* the layer's fade by distance */
                sh4der_distfade_bytes(&frame.lf, &frame.gpos[0][0], 3u * sizeof(float), frame.gvn, frame.gfade, 1u);
            win_us[1] += t3 - t2; win_us[2] += timer_us_gettime64() - t3;
        }
        VC_T(VC_M_PARTS);
        hdr_tab[PSM_HK_LAYER] = frame.bt_ok ? &hdr_bt[frame.bt_buf & 1u] : sh4der_distfade_on(&frame.lf) ? &hdr_layer_fade : &hdr_layer;   /* PSM_GTEX_B: the layer over this frame's picture */
        if (frame.bt_ok) a_drawn = 1;        /* the layer is sent as route A's (psm_send_tr) */
        frame.ao_look = state.ao ? state.ao - 1u : 0u;
        psm_ao_frame(&frame, state.ao ? &ao : NULL);   /* AO: the bytes for the colours, or none (the row) */
        psm_colour(&frame, &scene);          /* the colours: this frame's, after the lit and the lookup */
        if (rs_fast) psm_frame_pack_models(&frame, &scene);   /* the models' 16-byte records for the store queue's strips */
        else frame.maos_ok = 0;
        VC_T(VC_M_COLOUR);
        look_update();
        {                                    /* SHED: the frame counted before it is sent; far parts dropped past 90 % */
            uint8_t ok[PSM_HK_N];

            hdr_ok_fill(ok);
            if (plan_lazy) {                 /* the level the last frame's own send asked for; its bytes on the readout */
                shed_now = lazy.shed; est_now = est_last;
                psm_sink_reset(&sink, 0, 0, shed_now, NULL);
                memcpy(sink.hdr_ok, ok, sizeof ok);
            } else {
                shed_now = psm_send_plan(&sink, &frame, &scene, &state, state.atmos && sky_mem ? &sky : NULL, a_drawn && fade_layer, ok, PSM_TA_VBUF);
                est_now = sink.bytes + PSM_TA_BKG;
                memset(&lazy, 0, sizeof lazy); lazy.shed = shed_now; est_last = est_now;
            }
        }

        VC_T(VC_M_PLAN);
        sh4der_fault_stage(&fault_crumbs, "text");
        pvr_wait_ready();
        VC_T(VC_M_RDY);
        if (frame.bt_ok) {                   /* PSM_GTEX_B: the picture two frames ago's render read is free now (that render is done) */
            uint16_t *const pic[2] = { (uint16_t *)bt_mem[0], (uint16_t *)bt_mem[1] };
            const uint64_t tb = timer_us_gettime64();

            sh4der_fault_stage(&fault_crumbs, "ground picture");
            psm_frame_b_gtex(&frame, &scene, &state, pic, bt_size);
            win_us[3] += timer_us_gettime64() - tb;
#ifdef PSM_VIEWCOST
            vc_f.b_gt_us = timer_us_gettime64() - tb; vc_f.b_gtx = frame.bt_texels;
#endif
        }
        VC_T(VC_M_BTEX);
        if (++hud_tick >= HUD_EVERY || pad_edge) {   /* the text, the inset and the fog registers: written when they changed, after the last render */
            hud_tick = 0;
            want_text = text_pending();
            want_inset = state.inset && state.route != PSM_ROUTE_A && b_ok;
            if (want_text || want_inset || look_pending) {
                sh4der_pvrx_wait_idle();   /* one frame in HUD_EVERY: no gain expected */
                look_apply();
                if (want_text) text_upload();
                if (want_inset) inset_update();
#ifdef PSM_VIEWCOST
                vc_f.flags |= VC_FL_HUD;
#endif
            }
        }
        VC_T(VC_M_HUD);
        sh4der_fault_stage(&fault_crumbs, "world");
        {
            const unsigned shed = shed_now;
            uint8_t ok[PSM_HK_N];

            memcpy(ok, sink.hdr_ok, sizeof ok);
            psm_sink_reset(&sink, 1, 0, shed, NULL);
            memcpy(sink.hdr_ok, ok, sizeof ok);
            sink.fast = rs_fast;             /* the ground's and the models' strips straight to the store queue */
        }
        ta_runs = state.send_runs;
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        psm_send_op(&sink, &frame, &scene, state.atmos && sky_mem ? &sky : NULL);
        ta_flush();
        pvr_list_finish();
        VC_T(VC_M_OP);
        pvr_list_begin(PVR_LIST_TR_POLY);
        layer_v = psm_send_tr(&sink, &frame, &scene, &state, a_drawn && fade_layer, frame_no);
        ta_flush();
        pvr_list_finish();
        VC_T(VC_M_TR);
        sh4der_fault_stage(&fault_crumbs, "finish");
        sh4der_pvrx_scene_finish();
        VC_T(VC_M_FIN);
        if (plan_lazy) { est_last = sink.bytes + PSM_TA_BKG; psm_send_plan_next(&lazy, sink.bytes, PSM_TA_VBUF); }
        ta_v += sink.verts;
        sh4der_fault_counts(&fault_crumbs, sink.kv[PSM_HK_GROUND] + sink.kv[PSM_HK_GROUND_FOG] + sink.kv[PSM_HK_LAYER],
                         sink.kv[PSM_HK_MODEL] + sink.kv[PSM_HK_MODEL_FOG], sink.verts - sink.kv[PSM_HK_GROUND] - sink.kv[PSM_HK_GROUND_FOG]
                         - sink.kv[PSM_HK_LAYER] - sink.kv[PSM_HK_MODEL] - sink.kv[PSM_HK_MODEL_FOG], sink.verts - 2u * sink.strips);
        {
            pvr_stats_t vs;                  /* KallistiOS's own reading of the buffer: the last frame registered, the largest */

            if (pvr_get_stats(&vs) == 0) { vbuf_used = (uint32_t)vs.vtx_buffer_used; vbuf_max = (uint32_t)vs.vtx_buffer_used_max; }
        }
        VC_T(VC_M_SCR0);
        if (sample) rnd_scr = render_wait();
        VC_T(VC_M_SCR1);
        win_frames++;
        win_rnd_ns += rnd_rtt + rnd_scr;
#ifdef PSM_VIEWCOST
        {                                    /* this frame's numbers into the script (the counts of marked vertices on sampled frames only) */
            static uint64_t last_end;
            unsigned i;

            for (i = 0; i < 4u; i++) vc_f.part[i] = win_us[i] - vc_w0[i];
            vc_f.sampled = sample;
            vc_f.rnd_rtt_ns = rnd_rtt; vc_f.rnd_scr_ns = rnd_scr;
            vc_f.v_all = ta_v; vc_f.v_map = ta_v - sink.verts;
            vc_f.v_ground = sink.kv[PSM_HK_GROUND] + sink.kv[PSM_HK_GROUND_FOG];
            vc_f.v_layer = sink.kv[PSM_HK_LAYER];
            vc_f.v_model = sink.kv[PSM_HK_MODEL] + sink.kv[PSM_HK_MODEL_FOG];
            vc_f.t_ground = sink.kt[PSM_HK_GROUND] + sink.kt[PSM_HK_GROUND_FOG];
            vc_f.t_layer = sink.kt[PSM_HK_LAYER];
            vc_f.t_model = sink.kt[PSM_HK_MODEL] + sink.kt[PSM_HK_MODEL_FOG];
            vc_f.t_cast = state.route == PSM_ROUTE_A ? map_tris : frame.tris;   /* A: into the target; B: given to the SH-4's map */
            vc_f.t_drawn = state.route == PSM_ROUTE_A ? map_tris : frame.drawn;
            vc_f.vbuf_bytes = vbuf_used;
            vc_f.gvn = frame.gvn; vc_f.mvis = 0u; vc_f.blk = frame.mb_culled;
            {                                /* the worst frames' flags (VC_FL_*; H is set at the HUD's wait) */
                static float sun_was[3];

                if (vc_f.redo) vc_f.flags |= VC_FL_REDO;
                if (memcmp(sun_was, frame.sun, sizeof sun_was)) { vc_f.flags |= VC_FL_SUN; memcpy(sun_was, frame.sun, sizeof sun_was); }
                if (state.route == PSM_ROUTE_B && (frame.keep_opt & PSM_KEEP_CAST) && b_ok && !frame.ck_hit_now) vc_f.flags |= VC_FL_KMISS;
                if (frame.bt_ok && frame.bt_texels >= frame.size * frame.size) vc_f.flags |= VC_FL_GFULL;
                if (state.route == PSM_ROUTE_B && frame.recv_ok && frame.recv_full) vc_f.flags |= VC_FL_RECV;
                if ((frame.keep_opt & PSM_KEEP_COLOUR) && (frame.colour_opt & PSM_COLOUR_TABLE) && !frame.mcol_static) vc_f.flags |= VC_FL_COL;
            }
            if (sample) for (i = 0; i < scene.mvn; i++) vc_f.mvis += frame.mvis[i];
            for (i = 0; i < VC_EVT_N; i++) vc_f.evt[i] = vc_evt[i];
            vc_f.last_end = last_end;
            vc_f.end = last_end = timer_us_gettime64();
#ifdef PSM_FADESWEEP
            {                                /* the frame into the sweep: its time, its renders (pass P), the layer's vertices, the TA's events */
                sh4der_costsweep_frame_t fr;

                fr.frame_us = vc_f.last_end ? (uint32_t)(vc_f.end - vc_f.last_end) : 0u;
                fr.pvr_a_us = (uint32_t)(rnd_rtt / 1000u); fr.pvr_b_us = (uint32_t)(rnd_scr / 1000u);
                fr.verts = vc_f.v_layer;
                for (fr.ta_events = 0u, i = 0; i < VC_EVT_N; i++) { fr.ta_events += vc_f.evt[i] - fade_evt0[i]; fade_evt0[i] = vc_f.evt[i]; }
                fr.skip = (vc_f.flags & VC_FL_HUD) != 0u;
                sh4der_costsweep_record(&fade_run, &fr);
            }
#else
            vc_record(&vc_run, &vc_f);
#endif
        }
#endif

        if (timer_us_gettime64() - win_t0 >= 1000000u) {      /* one second: the label's numbers */
            const float fr = (float)win_frames, secs = (float)(timer_us_gettime64() - win_t0) * 1.0e-6f;
            unsigned i;

            for (i = 0; i < 4u; i++) cost.part_ms[i] = (float)win_us[i] * 1.0e-3f / fr;
            cost.sh4_ms = cost.part_ms[0] + cost.part_ms[1] + cost.part_ms[2] + cost.part_ms[3];
            cost.pvr_ms = (float)win_rnd_ns * 1.0e-6f;   /* the window's one sampled frame: its render time(s), in ms */
            cost.fps = fr / secs;
            cost.ta_v = ta_v;                /* this frame's: the map pass, the scene, the layer and the text */
            cost.vram_kb = ((state.route == PSM_ROUTE_A ? target_size * target_size * 2u : 0u) + (frame.bt_ok ? 2u * bt_size * bt_size * 2u : 0u)
                          + (state.inset && state.route != PSM_ROUTE_A ? (unsigned)sizeof inset_px : 0u) + 1023u) / 1024u;
            cost.map_tris = map_tris; cost.layer_v = layer_v;
            cost.have = 1;
            win_us[0] = win_us[1] = win_us[2] = win_us[3] = 0; win_rnd_ns = 0; win_frames = 0;
            win_t0 = timer_us_gettime64();
        }
#ifdef PSM_VIEWCOST
        if (vc_run.done) break;
#endif
    }
#ifdef PSM_VIEWCOST
    if (vc_pages()) { vc_again(); goto vc_rerun; }
#endif
    return 0;
}

#endif /* _arch_dreamcast */
