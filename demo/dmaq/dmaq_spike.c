/* SH4DER-PVR: the PVR DMA queue spike. Real textures from this repository swapped in and out of
   video memory through the queue (include/sh4der_dmaq.h), once per mode: two rounds
   in one boot that end on a result page.

   demo/dmaq/dmaq_spike.c (build: demo/dmaq/build.py; textures: demo/dmaq/tools/dq_assets.py)
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS.

   What it does. Four places in video memory (slots) each hold one texture. A swap is what a
   game does when the player changes weapon: the old texture is copied back to RAM (a download)
   and the next one is copied into the same place (an upload), two jobs in the queue. Every
   download is compared word for word with the texture that was uploaded there before, so every
   copy in both directions is checked. A round is its number of copies: four uploads that fill
   the slots, swaps, and a last download of every slot. The queue copies on channel 3 of the
   SH-4's DMA controller, in both directions.

   Where in the frame. Half the swaps are pushed between scenes (the queue starts them at once),
   half inside the scene just before its finish (they start the moment the scene is handed off).
   Every frame also sends a heavy grid of vertices through the store queues, so the queue's gate
   is what keeps the copies away from the vertex sends. A slot is not drawn while its swap runs.
   The first QUIET_FRAMES frames of each round push no copies, so the frame times, render
   times and TA error counts of the load alone can be told from those while copies run.

   The modes. Each round starts the queue on a channel (sh4der_dmaq_init_on) and sets its
   budget (sh4der_dmaq_budget): the bytes it may start between a scene's hand-off and the
   next begin. Two rounds of 1500 copies each: PVR DMA with no budget, then channel 3 with
   32 KB per gap. Channel 3 moves at most 32 KB per frame, so its round runs for minutes.

   On screen: the four slots as they are in video memory, a square under each (green: its last
   check was right; red: wrong bytes; grey: swapping), the round's progress along the top, and
   three bars at the bottom: the SH-4's time, the PVR's render time and the DMA's busy time in
   the last frame (one pixel is 0.05 ms; the white tick is 16.7 ms). B hides the bars.
   The result page: A and B turn pages; Start runs the sweep again. */

#include <kos.h>
#include "sh4der_reset.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"
#include "sh4der_pvrx.h"
#if NETRUN
#include "sh4der_netload.h"
#endif
#include "sh4der_dmaq.h"
#include "sh4der_sqsend.h"

#ifndef NETRUN
#define NETRUN 0
#endif
#if NETRUN
KOS_INIT_FLAGS(INIT_DEFAULT);   /* the loader starts the network itself */
#define NET_POLL() sh4der_netload_poll()
#define NET_LOG(str) sh4der_netload_log(str)
#define NET_DMA_LOG(str) sh4der_netload_dma_log(str)
#define PG_OUT(str) sh4der_netload_log(str)
#define PG_OUT_PREFIXED(str) sh4der_netload_log(str)
#else
KOS_INIT_FLAGS(INIT_DEFAULT);
#define NET_POLL() ((void)0)
#define NET_LOG(str) ((void)0)
#define NET_DMA_LOG(str) ((void)0)
#endif

/* NETRUN=1 (build.py --netrun): the program carries the network loader
   (tools/netload/sh4der_netload.h): result lines go out over the network, and a new program
   sent by tools/netload.py starts at the next safe point. 0, the default, for a disc. */

#ifndef DQ_TAG
#define DQ_TAG dmaq
#endif
#define DQ_STR_(x) #x
#define DQ_STR(x)  DQ_STR_(x)

#define PG_PREFIX "dmaq"
#define PG_LINES_MAX 240u
#include "sh4der_page.h"
#include "sh4der_testmenu.h"

static uint32_t rows_asked;   /* bit k: row k is in the chosen menu entry */
static uint32_t rows_wanted;  /* how many rows that is */

#define say pg_say

/* ---- the textures: real pictures from the repository (dq_assets.py) ---- */

extern const uint16_t ph_title_art[640u * 480u];
extern const uint16_t pd_title_art[640u * 480u];
extern const uint16_t dq_tex_bio[640u * 480u];
extern const uint16_t dq_tex_box512[512u * 512u];
extern const uint16_t dq_tex_box256[256u * 256u];
extern const uint16_t dq_tex_icon128[128u * 128u];

enum {
    FMT_STRIDE,       /* 640 x 480 RGB565, rows of 640: the stride register */
    FMT_LINEAR,       /* square RGB565, row after row */
    FMT_TWIDDLED      /* square RGB565, twiddled */
};

typedef struct {
    const char *name;
    const uint16_t *texels;
    uint32_t bytes;
    uint32_t side;    /* the square's side, or 0 for a stride picture */
    uint32_t fmt;
} asset_t;

static const asset_t assets[] = {
    { "PVR HACKS TITLE", ph_title_art, 614400u, 0u, FMT_STRIDE },
    { "PAPER DANCERS TITLE", pd_title_art, 614400u, 0u, FMT_STRIDE },
    { "BIO INVADERS TITLE", dq_tex_bio, 614400u, 0u, FMT_STRIDE },
    { "BOX ART 512", dq_tex_box512, 524288u, 512u, FMT_LINEAR },
    { "BOX ART PVR 256", dq_tex_box256, 131072u, 256u, FMT_TWIDDLED },
    { "ICON 128", dq_tex_icon128, 32768u, 128u, FMT_LINEAR },
};
#define N_ASSETS (sizeof assets / sizeof assets[0])

/* ---- the round and the layout ---- */

#define N_BUDGETS    2u

/* The budgets swept, one row each (0: no limit), and each row's copies: fewer at a small
   budget, so every row moves its copies in about a minute. A row's count is even. */
static const uint32_t row_channel[N_BUDGETS] = { SH4DER_DMAQ_PVR, SH4DER_DMAQ_CH3 };
static const uint32_t budgets[N_BUDGETS] = { 0u, 32768u };
static const uint32_t row_tests[N_BUDGETS] = { 1500u, 1500u };

#define SLOTS        4u
#define SLOT_BYTES   614400u            /* the largest texture */
#define SLOT_W       280.0f
#define SLOT_H       200.0f
#define LOAD_ROWS    48u                /* the vertex grid every frame sends: 48 strips */
#define LOAD_COLS    128u               /* of 256 vertices: 12,288 vertices, 384 KB */
#define VERTEX_BUF   (1024u * 1024u)
#define BAR_PX_US    50u                /* one pixel of a timing bar */
#define FRAME_US     16667u
#define RELEASE_US   1000000u           /* a release slower than this fails the round */
#define RELEASE_CAP  10000000u          /* the round's end stops waiting for the channel here */
#define STALL_FRAMES 600u               /* a round stops when no job has finished for this long */
#define QUIET_FRAMES 120u               /* frames at the start that push no copies */
#define RND_NS_MAX   1000000000u        /* a render time past 1 s is KallistiOS's "none yet" */
#define Z_LOAD       0.01f
#define Z_SLOT       0.5f
#define Z_BAR        0.9f

static const float slot_x[SLOTS] = { 30.0f, 330.0f, 30.0f, 330.0f };
static const float slot_y[SLOTS] = { 32.0f, 32.0f, 248.0f, 248.0f };

enum {
    SQ_GREY,
    SQ_GREEN,
    SQ_RED
};

typedef struct {
    pvr_ptr_t vram;
    uint32_t cur;              /* the asset in the slot */
    uint32_t next;             /* the asset a running swap brings */
    int swapping;
    int last;                  /* the swap is the slot's last download, with no upload */
    uint32_t square;
    volatile int32_t done_down;
    volatile int32_t done_up;
    pvr_poly_hdr_t hdr[N_ASSETS];
} slot_t;

static uint8_t down_buf[SLOTS][SLOT_BYTES] __attribute__((aligned(32)));
static slot_t slot[SLOTS];
static ksma_sqsend_rec_t load_row[LOAD_ROWS + 1u][LOAD_COLS] __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr_col;
static sh4der_fault_crumbs_t crumbs;

/* ---- one round's figures ---- */

/* Frame times for one kind of frame. A frame's period runs from one return of the ready wait
   to the next; its SH-4 time from that return to the scene's finish. */
typedef struct {
    uint32_t periods;
    uint32_t period_max_us;
    uint64_t period_sum_us;
    uint32_t sh4_max_us;
    uint32_t renders;
    uint64_t render_ns_sum;
} frames_t;

typedef struct {
    uint32_t tests;
    uint32_t pushed;           /* jobs pushed */
    uint32_t pushed_in_scene;  /* of them, pushed inside the scene just before its finish */
    uint32_t checked;          /* downloads compared */
    uint32_t wrong_words;      /* 32-bit words that differed */
    uint32_t wrong_jobs;       /* downloads with any wrong word */
    uint32_t full;             /* pushes refused because the ring was full */
    uint32_t bad_push;         /* pushes refused as a wrong job or with the queue off */
    uint32_t init_ok;          /* 1: the queue started */
    uint32_t fill_ok;          /* 1: the first fill of the four slots finished */
    uint32_t busy_in_scene;    /* reads of the channel inside a scene that found a copy running */
    uint32_t pvr_frames;       /* frames with a render time */
    uint32_t stalled;          /* 1: the round stopped because no job finished for STALL_FRAMES */
    uint32_t frames;
    uint32_t frame_max_us;
    uint64_t pvr_ns_sum;
    uint64_t pvr_ns_max;
    uint64_t round_us;
    uint32_t ended;            /* 1: every job finished */
    uint32_t released;         /* 1: the queue gave the channel back within RELEASE_CAP */
    uint32_t release_us;       /* how long the round's end waited for the channel */
    uint32_t wait_timeouts;
    uint32_t copy_frames;      /* frames after the quiet ones */
    uint32_t budget;           /* bytes per gap between scenes; 0: no limit */
    uint32_t channel;          /* SH4DER_DMAQ_PVR or SH4DER_DMAQ_CH3 */
    frames_t quiet;            /* the quiet frames: no copies */
    frames_t copying;          /* the frames after them, while copies run */
    sh4der_pvrx_ta_t ta_quiet; /* TA error events in the quiet frames */
    sh4der_pvrx_ta_t ta_copy;  /* TA error events while copies ran */
    sh4der_dmaq_t q;           /* the queue's counts at the end */
} result_t;

static result_t res;
static result_t rows[N_BUDGETS];
static uint32_t rows_run;
static int rows_released;     /* 0: a row could not give the channel back */
static float progress_px;      /* progress bar pixels per copy, set once per round */
_Static_assert(sizeof(result_t) % 8u == 0u, "shz_memset8 clears whole 8-byte words");

/* ---- drawing ---- */

static void rec(ksma_sqsend_rec_t *r, float x, float y, float z, float u, float v, uint32_t argb) {
    r->flags = PVR_CMD_VERTEX;
    r->x = x;
    r->y = y;
    r->z = z;
    r->u = u;
    r->v = v;
    r->argb = argb;
    r->oargb = 0u;
}

/* One quad as a two-column strip; the guard drops one with no screen area (both of its
   triangles have the same area, so one test does). */
static uint32_t quad(uint32_t sq, float x0, float y0, float x1, float y1, float z,
                     float u1, float v1, uint32_t argb) {
    ksma_sqsend_rec_t top[2] __attribute__((aligned(32)));
    ksma_sqsend_rec_t bot[2] __attribute__((aligned(32)));

    if (!sh4der_tri_area_px_ok(x0, y0, x0, y1, x1, y0, SH4DER_GUARD_MIN_AREA2_PX))
        return sq;
    rec(&top[0], x0, y0, z, 0.0f, 0.0f, argb);
    rec(&top[1], x1, y0, z, u1, 0.0f, argb);
    rec(&bot[0], x0, y1, z, 0.0f, v1, argb);
    rec(&bot[1], x1, y1, z, u1, v1, argb);
    return sh4der_sqsend_ground(sq, top, bot, 2u);
}

/* A flat bar from x0, w pixels wide. */
static uint32_t bar(uint32_t sq, float x0, float y0, float w, float y1, uint32_t argb) {
    return quad(sq, x0, y0, x0 + w, y1, Z_BAR, 0.0f, 0.0f, argb);
}

/* The vertex grid, built once: a dim floor of thin triangles over the whole screen. */
static void load_build(void) {
    unsigned r;
    unsigned c;

    for (r = 0u; r <= LOAD_ROWS; r++)
        for (c = 0u; c < LOAD_COLS; c++) {
            const uint32_t shade = 0x18u + ((r + c) & 7u);
            const uint32_t argb = 0xff000000u | (shade << 16) | (shade << 8) | (shade + 0x10u);

            rec(&load_row[r][c], (float)c * (640.0f / (float)(LOAD_COLS - 1u)),
                (float)r * (480.0f / (float)LOAD_ROWS), Z_LOAD, 0.0f, 0.0f, argb);
        }
}

static void hdr_compile_col(void) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_col, &cxt);
    assert(sh4der_poly_hdr_ok((const uint32_t *)(const void *)&hdr_col));
}

static void hdr_compile_slot(slot_t *s) {
    unsigned a;

    for (a = 0u; a < N_ASSETS; a++) {
        const asset_t *t = &assets[a];
        pvr_poly_cxt_t cxt;
        uint32_t fmt = PVR_TXRFMT_RGB565;
        int w = (int)t->side;
        int h = (int)t->side;

        if (t->fmt == FMT_STRIDE) {
            fmt |= PVR_TXRFMT_NONTWIDDLED | PVR_TXRFMT_X32_STRIDE;
            w = 1024;
            h = 512;
        } else if (t->fmt == FMT_LINEAR) {
            fmt |= PVR_TXRFMT_NONTWIDDLED;
        } else {
            fmt |= PVR_TXRFMT_TWIDDLED;
        }
        pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, (int)fmt, w, h, s->vram, PVR_FILTER_BILINEAR);
        cxt.gen.culling = PVR_CULLING_NONE;
        pvr_poly_compile(&s->hdr[a], &cxt);
        assert(sh4der_poly_hdr_ok((const uint32_t *)(const void *)&s->hdr[a]));
    }
}

static uint32_t square_argb(uint32_t sq) {
    if (sq == SQ_GREEN)
        return 0xff20d040u;
    if (sq == SQ_RED)
        return 0xffff2020u;
    return 0xff606060u;
}

static void draw(uint32_t done, uint32_t sh4_us, uint32_t pvr_us, uint32_t dma_us, int bars) {
    const float progress = progress_px * (float)done;
    uint32_t sq;
    unsigned r;
    unsigned i;

    pvr_list_begin(PVR_LIST_OP_POLY);
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, &hdr_col);
    for (r = 0u; r < LOAD_ROWS; r++)
        sq = sh4der_sqsend_ground(sq, load_row[r], load_row[r + 1u], LOAD_COLS);
    sq = bar(sq, 20.0f, 12.0f, progress, 22.0f, 0xff30a0ffu);
    for (i = 0u; i < SLOTS; i++) {
        const float x = slot_x[i];
        const float y = slot_y[i] + SLOT_H + 4.0f;

        sq = bar(sq, x, y, 24.0f, y + 8.0f, square_argb(slot[i].square));
    }
    if (bars) {
        const float tick = (float)(FRAME_US / BAR_PX_US);

        sq = bar(sq, 20.0f, 458.0f, (float)(sh4_us / BAR_PX_US), 462.0f, 0xffffffffu);
        sq = bar(sq, 20.0f, 464.0f, (float)(pvr_us / BAR_PX_US), 468.0f, 0xff00e0ffu);
        sq = bar(sq, 20.0f, 470.0f, (float)(dma_us / BAR_PX_US), 474.0f, 0xffffd000u);
        sq = bar(sq, 20.0f + tick, 456.0f, 2.0f, 476.0f, 0xffffffffu);
    }
    for (i = 0u; i < SLOTS; i++) {
        const slot_t *s = &slot[i];
        const asset_t *t = &assets[s->cur];
        const float u1 = t->fmt == FMT_STRIDE ? 640.0f / 1024.0f : 1.0f;
        const float v1 = t->fmt == FMT_STRIDE ? 480.0f / 512.0f : 1.0f;

        if (s->swapping)
            continue;
        sq = sh4der_sqsend_hdr(sq, &s->hdr[s->cur]);
        sq = quad(sq, slot_x[i], slot_y[i], slot_x[i] + SLOT_W, slot_y[i] + SLOT_H, Z_SLOT,
                  u1, v1, 0xffffffffu);
    }
    sh4der_sqsend_end(sq);
    pvr_list_finish();
}

/* ---- the copies ---- */

static uint32_t wrong_words(const uint8_t *got, const uint16_t *want, uint32_t bytes) {
    const uint32_t *g = (const uint32_t *)(const void *)got;
    const uint32_t *w = (const uint32_t *)(const void *)want;
    const uint32_t n = bytes / 4u;
    uint32_t bad = 0u;
    uint32_t i;

    for (i = 0u; i < n; i++)
        bad += g[i] != w[i];
    return bad;
}

static sh4der_dmaq_job_t job(uint32_t dir, const slot_t *s, const void *ram, uint32_t bytes,
                             volatile int32_t *done) {
    sh4der_dmaq_job_t j;

    j.dir = dir;
    j.vram = (uint32_t)(uintptr_t)s->vram;
    j.ram = (void *)(uintptr_t)ram;
    j.bytes = bytes;
    j.area = SH4DER_PVRX_AREA_64;
    j.done = done;
    j.cb = NULL;
    j.arg = NULL;
    return j;
}

static int push(const sh4der_dmaq_job_t *j, int in_scene) {
    const int t = sh4der_dmaq_push(j);

    if (t == SH4DER_DMAQ_FULL) {
        res.full++;
        return 0;
    }
    if (t < 0) {
        res.bad_push++;
        return 0;
    }
    res.pushed++;
    res.pushed_in_scene += in_scene != 0;
    return 1;
}

/* Start slot i's next swap: the download, then (unless it is the slot's last) the upload. */
static void swap_push(uint32_t i, int in_scene) {
    slot_t *s = &slot[i];
    const asset_t *old = &assets[s->cur];
    const asset_t *neu = &assets[s->next];
    sh4der_dmaq_job_t dn = job(SH4DER_DMAQ_DOWN, s, down_buf[i], old->bytes, &s->done_down);
    sh4der_dmaq_job_t up = job(SH4DER_DMAQ_UP, s, neu->texels, neu->bytes, &s->done_up);

    s->done_down = 0;            /* a refused push leaves the slot waiting, never "finished" */
    s->done_up = 0;
    if (!push(&dn, in_scene))
        return;
    if (s->last)
        s->done_up = 1;
    else
        push(&up, in_scene);
}

static uint32_t next_asset(uint32_t i, uint32_t cur, uint32_t n) {
    return (cur + 1u + (i + n) % (N_ASSETS - 1u)) % N_ASSETS;
}

/* A slot whose swap has ended: check the download, take the new texture. */
static void swap_check(slot_t *s, uint32_t i) {
    const asset_t *old = &assets[s->cur];
    uint32_t bad = 0u;

    if (s->done_down == 1)
        bad = wrong_words(down_buf[i], old->texels, old->bytes);
    else
        bad = old->bytes / 4u;
    res.checked++;
    res.wrong_words += bad;
    res.wrong_jobs += bad != 0u;
    s->square = bad || s->done_up != 1 ? SQ_RED : SQ_GREEN;
    s->cur = s->next;
    s->swapping = 0;
}

/* ---- one round ---- */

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
    pvr_set_bg_color(0.05f, 0.05f, 0.08f);
    pvr_txr_set_stride(640);
    sh4der_pvrx_wait_hook(1);
}

/* Turns the queue off, asking again until the channel reads idle or RELEASE_CAP passes. Until
   then a copy may still run, so the PVR stays up and no video memory is freed or reused.
   Returns the wait in us; RELEASE_CAP or more means the channel was not given back. */
static uint32_t release_queue(void) {
    const uint64_t t0 = timer_us_gettime64();
    uint64_t waited = 0u;

    while (!sh4der_dmaq_shutdown()) {
        if (waited >= RELEASE_CAP)
            break;
        sh4der_fault_beat(&crumbs);
        thd_sleep(1);
        waited = timer_us_gettime64() - t0;
    }
    if (waited >= RELEASE_CAP)
        NET_DMA_LOG("the queue did not give the channel back");
    return waited > 0xffffffffu ? 0xffffffffu : (uint32_t)waited;
}

static void pvr_stop(void) {
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
}

/* Pushes this frame's swaps: the even swaps between scenes, the odd ones inside the scene. */
static uint32_t plan_swaps(uint32_t swaps_left, uint32_t *swap_n, uint8_t in_scene[SLOTS]) {
    uint32_t room = SH4DER_DMAQ_SLOTS - sh4der_dmaq_pending();
    uint32_t i;

    for (i = 0u; i < SLOTS; i++) {
        slot_t *s = &slot[i];

        in_scene[i] = 0u;
        if (s->swapping || room < 2u)
            continue;
        if (swaps_left == 0u && s->last)
            continue;
        s->last = swaps_left == 0u;
        s->next = s->last ? s->cur : next_asset(i, s->cur, *swap_n);
        s->swapping = 1;
        room -= 2u;
        in_scene[i] = (uint8_t)(1u + (*swap_n & 1u));
        if (swaps_left)
            swaps_left--;
        (*swap_n)++;
    }
    return swaps_left;
}

static void push_planned(const uint8_t in_scene[SLOTS], uint8_t which) {
    uint32_t i;

    for (i = 0u; i < SLOTS; i++)
        if (in_scene[i] == which)
            swap_push(i, which == 2u);
}

static int all_last_done(void) {
    uint32_t i;

    for (i = 0u; i < SLOTS; i++)
        if (!slot[i].last || slot[i].swapping)
            return 0;
    return 1;
}

/* The frame that ended before frame `f`: quiet or copying. */
static frames_t *frames_before(uint32_t f) {
    return f <= QUIET_FRAMES ? &res.quiet : &res.copying;
}

/* At the ready wait's return for frame `f`: the last frame's period and render. */
static void frame_times(uint32_t f, uint64_t t_frame, uint64_t t_prev, const pvr_stats_t *st) {
    frames_t *k = frames_before(f);
    const uint64_t period = t_frame - t_prev;

    if (f == 0u)
        return;
    k->periods++;
    k->period_sum_us += period;
    if (period > k->period_max_us)
        k->period_max_us = (uint32_t)period;
    if (st->rnd_last_time > 0u && st->rnd_last_time < RND_NS_MAX) {
        k->renders++;
        k->render_ns_sum += st->rnd_last_time;
    }
}

/* One round of `tests` copies with a budget of `budget` bytes per gap between scenes. */
static int round_live;       /* 1 while a round has the PVR and the queue up */

static void run_round(uint32_t tests, uint32_t budget, uint32_t channel) {
    uint32_t swaps_left = (tests - 2u * SLOTS) / 2u;
    uint32_t swap_n = 0u;
    uint32_t sh4_us = 0u;
    uint32_t pvr_us = 0u;
    uint32_t dma_us = 0u;
    uint32_t dma_mark = 0u;
    uint32_t finished_mark = 0u;
    uint32_t still = 0u;
    uint64_t t_round;
    uint64_t t_frame = 0u;
    uint64_t t_prev;
    int bars = 1;
    uint32_t prev_buttons = 0u;
    uint8_t in_scene[SLOTS];
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t taq;
    sh4der_pvrx_ta_t ta1;
    pvr_stats_t st;
    uint32_t i;

    sh4der_fault_stage(&crumbs, "round init");
    NET_LOG("netload: stage: round init");
    shz_memset8(&res, 0u, sizeof res);
    res.tests = tests;
    res.budget = budget;
    res.channel = channel;
    progress_px = shz_divf(600.0f, (float)tests);
    sh4der_dmaq_budget(budget);
    pvr_start();
    round_live = 1;
    hdr_compile_col();
    for (i = 0u; i < SLOTS; i++) {
        slot[i].vram = pvr_mem_malloc(SLOT_BYTES);
        slot[i].cur = i;
        slot[i].swapping = 1;
        slot[i].last = 0;
        slot[i].square = SQ_GREY;
        hdr_compile_slot(&slot[i]);
    }
    res.init_ok = (uint32_t)sh4der_dmaq_init_on(channel);
    for (i = 0u; i < SLOTS; i++) {
        sh4der_dmaq_job_t up = job(SH4DER_DMAQ_UP, &slot[i], assets[i].texels, assets[i].bytes,
                                   &slot[i].done_up);

        slot[i].done_up = 0;
        push(&up, 0);
    }
    NET_LOG("netload: first copies: the slots filled by the queue");
    res.fill_ok = sh4der_dmaq_wait(SH4DER_PVRX_DMA_US * 4u) == 0;
    NET_DMA_LOG(res.fill_ok ? "first copies ended" : "first copies ran past their time limit");
    for (i = 0u; i < SLOTS; i++) {
        slot[i].swapping = 0;
        slot[i].square = slot[i].done_up == 1 ? SQ_GREY : SQ_RED;
    }
    sh4der_pvrx_ta_errors_hook(1);           /* after the load, as sh4der_pvrx.h asks */
    sh4der_pvrx_ta_errors(&ta0);
    taq = ta0;
    sh4der_fault_stage(&crumbs, "round frames");
    NET_LOG("netload: stage: round frames");
    t_round = timer_us_gettime64();
    for (res.frames = 0u;; res.frames++) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *pad = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        const uint32_t buttons = pad ? pad->buttons : 0u;
        uint32_t us;

        if ((buttons & CONT_B) && !(prev_buttons & CONT_B))
            bars = !bars;
        prev_buttons = buttons;
        if (tm_chord(buttons)) {
            tm_stop = 1;           /* back to the menu: the round ends and cleans up */
            break;
        }
        sh4der_pvrx_wait_idle();
        NET_POLL();
        t_prev = t_frame;
        t_frame = timer_us_gettime64();
        pvr_get_stats(&st);
        frame_times(res.frames, t_frame, t_prev, &st);
        if (st.rnd_last_time > 0u && st.rnd_last_time < RND_NS_MAX) {
            pvr_us = (uint32_t)(st.rnd_last_time / 1000u);
            res.pvr_frames++;
            res.pvr_ns_sum += st.rnd_last_time;
            if (st.rnd_last_time > res.pvr_ns_max)
                res.pvr_ns_max = st.rnd_last_time;
        }
        if (res.frames == QUIET_FRAMES)
            sh4der_pvrx_ta_errors(&taq);
        {
            const sh4der_dmaq_t *q = sh4der_dmaq_state();
            const uint32_t busy = q->us_up + q->us_down;
            const uint32_t finished = q->copied + q->failed;

            dma_us = busy - dma_mark;
            dma_mark = busy;
            if (finished != finished_mark) {
                finished_mark = finished;
                still = 0u;
            } else if (++still >= STALL_FRAMES) {
                res.stalled = 1u;
                break;
            }
        }
        for (i = 0u; i < SLOTS; i++)
            if (slot[i].swapping && slot[i].done_down && slot[i].done_up)
                swap_check(&slot[i], i);
        if (all_last_done())
            break;
        for (i = 0u; i < SLOTS; i++)
            in_scene[i] = 0u;
        if (res.frames >= QUIET_FRAMES)
            swaps_left = plan_swaps(swaps_left, &swap_n, in_scene);
        push_planned(in_scene, 1u);
        sh4der_pvrx_scene_begin();
        res.busy_in_scene += (uint32_t)sh4der_dmaq_channel_busy();
        draw(res.pushed, sh4_us, pvr_us, dma_us, bars);
        res.busy_in_scene += (uint32_t)sh4der_dmaq_channel_busy();
        push_planned(in_scene, 2u);
        sh4der_pvrx_scene_finish();
        us = (uint32_t)(timer_us_gettime64() - t_frame);
        sh4_us = us;
        if (us > res.frame_max_us)
            res.frame_max_us = us;
        if (us > frames_before(res.frames + 1u)->sh4_max_us)
            frames_before(res.frames + 1u)->sh4_max_us = us;
        sh4der_fault_beat(&crumbs);
    }
    res.round_us = timer_us_gettime64() - t_round;
    res.ended = all_last_done();
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&taq, &ta0, &res.ta_quiet);
    sh4der_pvrx_ta_since(&ta1, &taq, &res.ta_copy);
    res.copy_frames = res.frames > QUIET_FRAMES ? res.frames - QUIET_FRAMES : 0u;
    res.wait_timeouts = (uint32_t)sh4der_pvrx_wait_timeouts();
    res.q = *sh4der_dmaq_state();
    sh4der_fault_stage(&crumbs, "round end");
    NET_LOG("netload: stage: round end");
    res.release_us = release_queue();
    res.released = res.release_us < RELEASE_CAP;
    if (!res.released)
        return;                       /* a copy may still run: the PVR stays up, the slots kept */
    for (i = 0u; i < SLOTS; i++)
        pvr_mem_free(slot[i].vram);
    pvr_stop();
    round_live = 0;
}

#if NETRUN
/* What the network loader runs before it starts a new program: the queue and the PVR down. */
static void net_cleanup(void) {
    if (!round_live)
        return;
    release_queue();
    pvr_stop();
    round_live = 0;
}
#endif


/* ---- the result page ---- */

static uint32_t rate_kb_ms(uint32_t bytes, uint32_t us) {
    return us ? (uint32_t)((uint64_t)bytes * 1000u / 1024u / us) : 0u;
}

/* 1 when the TA really ran out of room in `scenes` scenes: the vertex buffer or the input
   queue, or more bin pool events than the one per two scenes that KallistiOS's buffer switch
   raises with nothing lost (wiki/effects/pvrx.md, pitfalls). */
static int ta_ran_out(const sh4der_pvrx_ta_t *t, uint32_t scenes) {
    const uint32_t switch_events = scenes / 2u + scenes / 16u + 2u;

    if (t->n[SH4DER_PVRX_TA_PARAM] != 0u || t->n[SH4DER_PVRX_TA_INPUT_OVERFLOW] != 0u)
        return 1;
    return t->n[SH4DER_PVRX_TA_OPB] > switch_events;
}

static void say_ta(const char *when, const sh4der_pvrx_ta_t *t, uint32_t scenes) {
    say("TA %s, %u scenes: ran out of room %s", when, scenes, ta_ran_out(t, scenes) ? "YES" : "no");
    say("  vertex buffer %u, bin pool %u, input queue %u, input error %u, sort cache %u",
        t->n[SH4DER_PVRX_TA_PARAM], t->n[SH4DER_PVRX_TA_OPB],
        t->n[SH4DER_PVRX_TA_INPUT_OVERFLOW], t->n[SH4DER_PVRX_TA_INPUT_ERR],
        t->n[SH4DER_PVRX_TA_ISP]);
}

/* The release line's verdict: in time, late, or never. */
static const char *release_word(const result_t *r) {
    if (r->release_us < RELEASE_US)
        return "yes";
    if (r->released)
        return "TOO LATE";
    return "NO: the run stops";
}

/* 1 when the row's checks all held, as the one-round page has always judged them. */
static int row_pass(const result_t *r) {
    const sh4der_dmaq_t *q = &r->q;
    const int all_done = r->ended && r->init_ok && r->fill_ok && r->bad_push == 0u
                         && r->pushed == r->tests && q->copied == r->tests;
    const int gate_held = r->busy_in_scene == 0u && q->overdue == 0u && q->halted == 0u;

    return all_done && gate_held && r->release_us < RELEASE_US && r->wrong_words == 0u
           && q->failed == 0u;
}

/* The mode's name: the channel, and its budget per gap when it has one. */
static void mode_word(char *out, size_t n, uint32_t channel, uint32_t budget) {
    const char *name = channel == SH4DER_DMAQ_CH3 ? "CH3" : "PVR";

    if (budget == 0u)
        snprintf(out, n, "%s", name);
    else
        snprintf(out, n, "%s %uK", name, (unsigned)((budget / 1024u) & 0xfffu));
}

/* Tenths of a ms in a mean of microseconds. */
static uint32_t mean10(uint64_t sum_us, uint32_t n) {
    return n ? (uint32_t)(sum_us / 100u / n) : 0u;
}

static void say_ms10(const char *what, uint32_t x) {
    say("%s %u.%u ms", what, x / 10u, x % 10u);
}

/* The two summary lines of one row. */
static void say_summary(const result_t *r) {
    const sh4der_dmaq_t *q = &r->q;
    const uint32_t cm = mean10(r->copying.period_sum_us, r->copying.periods);
    const uint32_t cx = r->copying.period_max_us / 100u;
    const uint32_t qm = mean10(r->quiet.period_sum_us, r->quiet.periods);
    const uint32_t qx = r->quiet.period_max_us / 100u;
    const uint32_t rc = mean10(r->copying.render_ns_sum / 1000u, r->copying.renders);
    const uint32_t rq = mean10(r->quiet.render_ns_sum / 1000u, r->quiet.renders);
    char b[16];

    mode_word(b, sizeof b, r->channel, r->budget);
    say("%-8s %4u copies %s: up %u, down %u KB/ms", b, r->tests, row_pass(r) ? "PASS" : "FAIL",
        rate_kb_ms(q->bytes_up, q->us_up), rate_kb_ms(q->bytes_down, q->us_down));
    say("  frame %u.%u/%u.%u ms, quiet %u.%u/%u.%u; render %u.%u, quiet %u.%u", cm / 10u,
        cm % 10u, cx / 10u, cx % 10u, qm / 10u, qm % 10u, qx / 10u, qx % 10u, rc / 10u,
        rc % 10u, rq / 10u, rq % 10u);
}

/* Every check of one row. */
static void say_row(const result_t *r) {
    const sh4der_dmaq_t *q = &r->q;
    char b[16];
    char when[40];

    mode_word(b, sizeof b, r->channel, r->budget);
    say("MODE %s: %u COPIES, %s", b, r->tests, row_pass(r) ? "PASS" : "FAIL");
    say("%u copies checked wrong, %u wrong words, %u jobs failed", r->wrong_jobs,
        r->wrong_words, q->failed);
    say("every copy done: %s (pushed %u, copied %u)", r->ended ? "yes" : "NO", r->pushed,
        q->copied);
    say("queue started %s; first fill %s; pushes refused as wrong %u",
        r->init_ok ? "yes" : "NO", r->fill_ok ? "finished" : "DID NOT FINISH", r->bad_push);
    say("round %s; pushed inside the scene, before its finish: %u",
        r->ended ? "ended" : r->stalled ? "STOPPED: no job finished for 10 s" : "STOPPED",
        r->pushed_in_scene);
    say("gate: channel busy inside a scene %u reads; pieces overdue %u (queue %s)",
        r->busy_in_scene, q->overdue, q->halted ? "HALTED" : "ran");
    say("gaps that used the whole budget %u; address errors %u", q->gaps_full,
        q->addr_errors);
    say("channel given back after %u ms: %s", r->release_us / 1000u, release_word(r));
    say("ring full %u times; pieces %u; refused %u", r->full, q->pieces, q->refused);
    say("scene begins that waited for a piece: %u, longest %u us", q->begin_waits,
        q->begin_wait_max);
    say("copying: %u frames, longest SH-4 frame %u us", r->copying.periods,
        r->copying.sh4_max_us);
    say_ms10("  frame period mean", mean10(r->copying.period_sum_us, r->copying.periods));
    say_ms10("  frame period longest", r->copying.period_max_us / 100u);
    say_ms10("  PVR render mean", mean10(r->copying.render_ns_sum / 1000u, r->copying.renders));
    say("quiet: %u frames, longest SH-4 frame %u us", r->quiet.periods, r->quiet.sh4_max_us);
    say_ms10("  frame period mean", mean10(r->quiet.period_sum_us, r->quiet.periods));
    say_ms10("  frame period longest", r->quiet.period_max_us / 100u);
    say_ms10("  PVR render mean", mean10(r->quiet.render_ns_sum / 1000u, r->quiet.renders));
    snprintf(when, sizeof when, "%s, while copying", b);
    say_ta(when, &r->ta_copy, r->copy_frames);
    say("PVR waits that failed or timed out: %u", r->wait_timeouts);
}

static void plot_rows(void) {
    pg_plot_t *rate = pg_plot("Copy rate per mode", "mode", "KB per ms", 1);
    pg_plot_t *frame = pg_plot("Frame period mean per mode", "mode", "ms", 1);
    uint32_t k;

    pg_series(rate, "up");
    for (k = 0u; k < N_BUDGETS; k++) {
        char b[12];

        mode_word(b, sizeof b, rows[k].channel, rows[k].budget);
        pg_cat(rate, b);
        pg_cat(frame, b);
        pg_point(rate, (float)k, (float)rate_kb_ms(rows[k].q.bytes_up, rows[k].q.us_up));
    }
    pg_series(rate, "down");
    for (k = 0u; k < N_BUDGETS; k++)
        pg_point(rate, (float)k, (float)rate_kb_ms(rows[k].q.bytes_down, rows[k].q.us_down));
    pg_series(frame, "copying");
    for (k = 0u; k < N_BUDGETS; k++)
        pg_point(frame, (float)k, (float)mean10(rows[k].copying.period_sum_us,
                                                rows[k].copying.periods) * 0.1f);
    pg_series(frame, "quiet");
    for (k = 0u; k < N_BUDGETS; k++)
        pg_point(frame, (float)k, (float)mean10(rows[k].quiet.period_sum_us,
                                                rows[k].quiet.periods) * 0.1f);
}

static void report(void) {
    uint32_t k;
    int pass = 1;

    for (k = 0u; k < rows_run; k++)
        pass &= row_pass(&rows[k]);
    pass &= rows_run == rows_wanted;
    pg_nlines = 0u;
    pg_nplots = 0u;
    say("DMA QUEUE: PVR DMA AND CHANNEL 3, %u ROWS", (unsigned)N_BUDGETS);
    say("build %s   SH4DER-PVR by Jilted Valkyrie (2026)", DQ_STR(DQ_TAG));
    say("%s: %u of %u rows ran", pass ? "PASS" : "FAIL", rows_run, (unsigned)rows_wanted);
    say("modes: PVR DMA with no budget; DMAC channel 3 at 32 KB per gap;");
    say("  both ways, pieces up to %u KB", (unsigned)(SH4DER_DMAQ_CHUNK / 1024u));
    say("gap: from a scene's hand-off to the next begin; the budget caps the");
    say("  bytes started in it. Each row: %u quiet frames, then the copies;", QUIET_FRAMES);
    say("  1500 copies in each row");
    say("frame: period mean/longest; render: PVR render mean (copying, quiet)");
    say("vertices per frame %u (store queues)", LOAD_ROWS * LOAD_COLS * 2u);
    for (k = 0u; k < rows_run; k++)
        say_summary(&rows[k]);
    for (k = 0u; k < rows_run; k++)
        say_row(&rows[k]);
    if (rows_run)
        say_ta("before any copy, first row", &rows[0].ta_quiet, QUIET_FRAMES);
    say("textures (real, from the repository):");
    for (k = 0u; k < N_ASSETS; k++)
        say("  %-20s %7u bytes", assets[k].name, assets[k].bytes);
    say(rows_released ? "Start: run the sweep again" : "Start is off: a copy may still be running");
    if (rows_run == N_BUDGETS)
        plot_rows();
    if (tm_stop)
        say("Stopped by the hold of A.");
}

/* The sweep: every mode in turn. It stops after a row that could not give the channel
   back, since a copy may still run. */
static void run_sweep(void) {
    uint32_t k;

    rows_run = 0u;
    rows_released = 1;
    for (k = 0u; k < N_BUDGETS && !tm_stop; k++) {
        if (!(rows_asked & (1u << k)))
            continue;
        run_round(row_tests[k], budgets[k], row_channel[k]);
        if (!tm_stop) {
            shz_memcpy(&rows[rows_run], &res, sizeof res);
            rows_run++;
        }
        if (!res.released) {
            rows_released = 0;
            return;
        }
    }
}

static const char *const menu_names[] = {
    "ALL ROWS",
    "PVR DMA, NO BUDGET",
    "CHANNEL 3, 32 KB PER GAP"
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

static void show_video(void) {
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
}

/* Shows the result until Start (1: run the same entry again) or a hold of A (0: the menu). */
static int result_page(void) {
    unsigned page = 0u;
    uint32_t prev = tm_buttons();
    int redraw = 1;

    sh4der_fault_stage(&crumbs, "result page");
    for (;;) {
        const uint32_t now = tm_buttons();
        const unsigned pages = pg_pages();

        sh4der_fault_beat(&crumbs);
        NET_POLL();
        if (rows_released && tm_chord(now))
            return 0;
        if (rows_released && (now & CONT_START) && !(prev & CONT_START))
            return 1;
        if (suite_page(now, &page, pages))
            redraw = 1;
        if (redraw) {
            pg_draw(page % pages, "DMA QUEUE, BUDGET SWEEP",
                    suite_keys_text("A/B pages, Start: again, hold A: menu"));
            redraw = 0;
        }
        prev = now;
        thd_sleep(16);
    }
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
#endif
    load_build();
    for (;;) {
        int again;

        rows_asked = entry == 0u ? (1u << N_BUDGETS) - 1u : 1u << (entry - 1u);
        rows_wanted = entry == 0u ? N_BUDGETS : 1u;
        run_sweep();
        show_video();
        report();
#if NETRUN
        pg_print();
#endif
        again = (!tm_stop || !rows_released) ? result_page() : 0;
        if (!again) {
            show_video();
            entry = tm_menu("DMA QUEUE: TESTS", menu_names, MENU_ENTRIES, MENU_POLL);
        }
        tm_stop = 0;
    }
    return 0;
}
