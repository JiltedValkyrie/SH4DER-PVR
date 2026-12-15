/* SH4DER-PVR: the DMA channel spike. Real textures from this repository copied between RAM and
   video memory four ways, timed, and checked word for word: one boot round that ends on a
   result page.

   demo/dmach/dmach_spike.c (build: demo/dmach/build.py; textures: demo/dmaq/tools/dq_assets.py)
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS.

   The four ways:
     PVR-DMA   the graphics chip's own DMA (SH4DER-PVR's pvrx calls).
     CH1, CH3  the SH-4's own DMA controller (DMAC), channels 1 and 3, driven from its registers:
               auto request, 32-byte units, source and destination addresses counting up. Cycle
               steal (the channel gives the bus back after every 32 bytes) unless a row says burst
               (it keeps the bus until the piece ends).
     TAWIN     DMAC channel 2 into the tile accelerator's texture window (0x11000000, the 64-bit
               path), through KallistiOS's pvr_txr_load_dma. Uploads only: the window cannot be
               read, so these rows have no downloads.
   PVR-DMA and channels 1 and 3 reach video memory through the 64-bit area at physical
   0x04000000 plus the texture's offset: the window pvr_mem_malloc's pointers (0xa4000000 +
   offset) map to. Channel 2 is KallistiOS's TA DMA; the vertices here go through the store
   queues, so it is idle, and the TAWIN rows use it only between scenes. Its registers and its
   end-interrupt handler are put back after the round. Channel 0 is touched only through the
   pvrx calls. DMAOR is only read, unless a piece leaves an address error in it: then the value
   read at the start is written back, so the other channels run again.

   A row copies all six textures in one direction in pieces of one size, and times each piece
   from the moment it was started to its end. Its rate is the bytes over the sum of those
   times. Before an upload the video memory is filled with a marker pattern; after it, PVR-DMA
   reads the texture back and it is compared word for word. Before a download, PVR-DMA puts the
   texture in video memory and the RAM buffer is filled with the marker; after it, the buffer is
   compared. So a copy that did nothing is counted wrong.

   Loads, per row:
     none      no scenes, no vertices: the copies alone.
     12,288    a scene per frame with 12,288 vertices through the store queues; copies start only
               after the scene's finish (while the PVR renders it) and end before the next begin.
     OVERLAP   NOT THE RULE. Copies start inside the scene and run while the vertices are sent.
               This is the case the DMA queue exists to prevent: a row may hang the console,
               so these rows run last.
               The channel is read after every strip of vertices; a read that finds a copy
               running is counted, and the next piece starts there. The TA's error counts for the
               row are on the page.
   CH1+PVR runs channel 1 and PVR-DMA at the same time, each on its own texture place and
   buffer, to see whether two transfers add up.

   The result page: A and B turn pages; Start runs the round again. */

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
#define DQ_TAG dmach
#endif
#define DQ_STR_(x) #x
#define DQ_STR(x)  DQ_STR_(x)

#define PG_PREFIX "dmach"
#define PG_LINES_MAX 160u
#include "sh4der_page.h"
#include "sh4der_testmenu.h"

static uint32_t cases_asked;  /* bit c: case c is in the chosen menu entry */
static uint32_t cases_ran;    /* bit c: case c finished every row */

#define say pg_say

/* ---- the textures: real pictures from the repository (dq_assets.py) ---- */

extern const uint16_t ph_title_art[640u * 480u];
extern const uint16_t pd_title_art[640u * 480u];
extern const uint16_t dq_tex_bio[640u * 480u];
extern const uint16_t dq_tex_box512[512u * 512u];
extern const uint16_t dq_tex_box256[256u * 256u];
extern const uint16_t dq_tex_icon128[128u * 128u];

typedef struct {
    const char *name;
    const uint16_t *texels;
    uint32_t bytes;
} asset_t;

static const asset_t assets[] = {
    { "PVR HACKS TITLE", ph_title_art, 614400u },
    { "PAPER DANCERS TITLE", pd_title_art, 614400u },
    { "BIO INVADERS TITLE", dq_tex_bio, 614400u },
    { "BOX ART 512", dq_tex_box512, 524288u },
    { "BOX ART PVR 256", dq_tex_box256, 131072u },
    { "ICON 128", dq_tex_icon128, 32768u },
};
#define N_ASSETS (sizeof assets / sizeof assets[0])

/* ---- the SH-4's DMA controller ---- */

#define DMAC_BASE      0xffa00000u
#define DMAC_STEP      0x10u           /* one channel's registers */
#define DMAC_SAR       0x00u
#define DMAC_DAR       0x04u
#define DMAC_TCR       0x08u
#define DMAC_CHCR      0x0cu
#define DMAC_DMAOR     0xffa00040u
#define CHCR_DE        (1u << 0)       /* the channel is enabled */
#define CHCR_TE        (1u << 1)       /* the transfer ended */
#define CHCR_TM_BURST  (1u << 7)
#define CHCR_TS_32B    (4u << 4)       /* 32-byte units */
#define CHCR_RS_AUTO   (4u << 8)       /* auto request, memory to memory */
#define CHCR_SM_INC    (1u << 12)
#define CHCR_DM_INC    (1u << 14)
#define CHCR_COPY      (CHCR_DM_INC | CHCR_SM_INC | CHCR_RS_AUTO | CHCR_TS_32B | CHCR_DE)
#define DMAOR_DME      (1u << 0)       /* every channel on */
#define DMAOR_NMIF     (1u << 1)       /* an NMI stopped the channels */
#define DMAOR_AE       (1u << 2)       /* an address error stopped the channels */
#define DMAOR_STOPPED  (DMAOR_NMIF | DMAOR_AE)
#define DMAC_UNIT      32u
#define PHYS_MASK      0x1fffffffu
#define VRAM_WINDOW    0x04000000u     /* the 64-bit area, as SH4DER_PVRX_AREA_64 */
#define VRAM_OFFSET    0x00ffffffu

enum {
    CH_1,
    CH_2,
    CH_3,
    N_CH
};

static const uint32_t ch_number[N_CH] = { 1u, 2u, 3u };

typedef struct {
    uint32_t sar;
    uint32_t dar;
    uint32_t tcr;
    uint32_t chcr;
} chregs_t;

static volatile uint32_t *dmac_reg(uint32_t ch, uint32_t reg) {
    return (volatile uint32_t *)(uintptr_t)(DMAC_BASE + ch * DMAC_STEP + reg);
}

static uint32_t dmaor_read(void) {
    return *(volatile uint32_t *)(uintptr_t)DMAC_DMAOR;
}

static void dmaor_write(uint32_t v) {
    *(volatile uint32_t *)(uintptr_t)DMAC_DMAOR = v;
}

static chregs_t ch_save(uint32_t ch) {
    chregs_t r;

    r.sar = *dmac_reg(ch, DMAC_SAR);
    r.dar = *dmac_reg(ch, DMAC_DAR);
    r.tcr = *dmac_reg(ch, DMAC_TCR);
    r.chcr = *dmac_reg(ch, DMAC_CHCR);
    return r;
}

/* Turns the channel off. The read first lets the write of 0 clear an end flag that is set. */
static void ch_stop(uint32_t ch) {
    (void)*dmac_reg(ch, DMAC_CHCR);
    *dmac_reg(ch, DMAC_CHCR) = 0u;
}

/* Writes the saved registers back. A saved enable bit is left off: with the end flag cleared, it
   would start a copy. Returns the value CHCR was given. */
static uint32_t ch_restore(uint32_t ch, const chregs_t *r) {
    const uint32_t chcr = r->chcr & ~(CHCR_DE | CHCR_TE);

    ch_stop(ch);
    *dmac_reg(ch, DMAC_SAR) = r->sar;
    *dmac_reg(ch, DMAC_DAR) = r->dar;
    *dmac_reg(ch, DMAC_TCR) = r->tcr;
    *dmac_reg(ch, DMAC_CHCR) = chcr;
    return chcr;
}

/* 1 while the channel holds a copy that has not ended. */
static int ch_running(uint32_t ch) {
    const uint32_t chcr = *dmac_reg(ch, DMAC_CHCR);

    return (chcr & (CHCR_DE | CHCR_TE)) == CHCR_DE;
}

static void ch_start(uint32_t ch, uint32_t dst_phys, uint32_t src_phys, uint32_t bytes,
                     int burst) {
    ch_stop(ch);
    *dmac_reg(ch, DMAC_SAR) = src_phys;
    *dmac_reg(ch, DMAC_DAR) = dst_phys;
    *dmac_reg(ch, DMAC_TCR) = bytes / DMAC_UNIT;
    *dmac_reg(ch, DMAC_CHCR) = CHCR_COPY | (burst ? CHCR_TM_BURST : 0u);
}

static int ch_ended(uint32_t ch) {
    return (*dmac_reg(ch, DMAC_CHCR) & CHCR_TE) != 0u;
}

static uint32_t vram_phys(pvr_ptr_t p) {
    return VRAM_WINDOW | ((uint32_t)(uintptr_t)p & VRAM_OFFSET);
}

static uint32_t ram_phys(const void *p) {
    return (uint32_t)(uintptr_t)p & PHYS_MASK;
}

/* ---- PVR-DMA's end, taken from its interrupt ---- */

#define EVT_PVR_DMA_END 0x000bu        /* ISTNRM bit 11; KallistiOS has no name for it */

static volatile uint32_t pvr_ended;
static volatile uint64_t pvr_end_at;

static void pvr_end_evt(uint32_t code, void *data) {
    (void)code;
    (void)data;
    if (pvr_ended)
        return;
    pvr_end_at = timer_us_gettime64();
    pvr_ended = 1u;
}

/* ---- the TA window copy's end, from pvr_dma's callback (in its interrupt) ---- */

#define TA_DONE_US     10000u          /* pvr_dma_ready read after the callback */

static volatile uint32_t ta_ended;
static volatile uint64_t ta_end_at;
static irq_cb_t dmte2_saved;           /* channel 2's end-interrupt handler before the round */

static void ta_end_cb(void *data) {
    (void)data;
    ta_end_at = timer_us_gettime64();
    ta_ended = 1u;
}

/* ---- the cases and the rows ---- */

#define CHECK_PIECE    32768u          /* the PVR-DMA copies that fill and read back */
#define PIECE_US       200000u         /* a piece slower than this has failed */
#define BUSY_AFTER_US  10000u          /* PVR-DMA's busy bit read after its end interrupt */
#define COPY_US        8000u           /* the copy time per frame after a scene's finish */
#define ROW_FRAMES_MAX 3000u           /* a row with vertices stops after this many frames */
#define QUIET_FRAMES   120u            /* frames with vertices and no copies, before the rows */
#define MARKER         0xdeadbeefdeadbeefull
#define SLOT_BYTES     614400u         /* the largest texture */
#define LOAD_ROWS      48u             /* the vertex grid every frame sends: 48 strips */
#define LOAD_COLS      128u            /* of 256 vertices: 12,288 vertices */
#define VERTEX_BUF     (1024u * 1024u)
#define Z_LOAD         0.01f
#define Z_SHOW         0.5f
#define Z_BAR          0.9f

enum {
    WAY_PVR,
    WAY_CH1,
    WAY_CH3,
    WAY_TA,                            /* channel 2 into the TA's texture window */
    WAY_BOTH                           /* CH1 and PVR-DMA at the same time */
};

enum {
    LOAD_NONE,
    LOAD_VERTS,
    LOAD_OVERLAP
};

enum {
    DIR_UP,                            /* RAM to video memory */
    DIR_DOWN,                          /* video memory to RAM */
    N_DIR
};

typedef struct {
    const char *name;                  /* the graph's group name: 11 characters at most */
    uint32_t way;
    uint32_t load;
    uint32_t burst;
} case_t;

static const case_t cases[] = {
    { "PVR none", WAY_PVR, LOAD_NONE, 0u },
    { "CH1 none", WAY_CH1, LOAD_NONE, 0u },
    { "CH3 none", WAY_CH3, LOAD_NONE, 0u },
    { "TAWIN none", WAY_TA, LOAD_NONE, 1u },
    { "CH1 burst", WAY_CH1, LOAD_NONE, 1u },
    { "CH1+PVR", WAY_BOTH, LOAD_NONE, 0u },
    { "PVR verts", WAY_PVR, LOAD_VERTS, 0u },
    { "CH1 verts", WAY_CH1, LOAD_VERTS, 0u },
    { "CH3 verts", WAY_CH3, LOAD_VERTS, 0u },
    { "TAWIN verts", WAY_TA, LOAD_VERTS, 1u },
    { "CH1 OVERLAP", WAY_CH1, LOAD_OVERLAP, 0u },
    { "CH3 OVERLAP", WAY_CH3, LOAD_OVERLAP, 0u },
    { "TA OVERLAP", WAY_TA, LOAD_OVERLAP, 1u },
};
#define N_CASES (sizeof cases / sizeof cases[0])

static const uint32_t piece_sizes[] = { 8192u, 32768u };
#define N_SIZES (sizeof piece_sizes / sizeof piece_sizes[0])
#define N_ROWS  (N_CASES * N_SIZES * N_DIR)

typedef struct {
    uint32_t ran;                      /* 1: the row ran to its end */
    uint32_t skipped;                  /* 1: its channel was in use or stopped earlier */
    uint32_t no_read;                  /* 1: a TAWIN download: the window cannot be read */
    uint32_t block_us;                 /* TAWIN: the SH-4's time inside the start calls */
    uint32_t pad;                      /* keeps the struct whole 8-byte words */
    uint32_t bytes;                    /* both ways together in a CH1+PVR row */
    uint32_t us;                       /* the pieces' times, start to end, added up */
    uint32_t us_ch;                    /* CH1+PVR: channel 1's own times */
    uint32_t us_pvr;                   /* CH1+PVR: PVR-DMA's own times */
    uint32_t pieces;
    uint32_t checked;                  /* textures compared */
    uint32_t wrong_words;
    uint32_t timeouts;
    uint32_t addr_errors;              /* pieces after which DMAOR showed a stop flag */
    uint32_t end_busy;                 /* PVR-DMA end interrupts taken while it read busy */
    uint32_t busy_in_scene;            /* reads inside a scene that found a copy running */
    uint32_t frames;
    sh4der_pvrx_ta_t ta;               /* the TA's error events during the row */
} row_t;

typedef struct {
    row_t row[N_ROWS];
    chregs_t saved[N_CH];
    chregs_t after[N_CH];
    uint32_t written_chcr[N_CH];
    uint32_t in_use[N_CH];             /* 1: the channel held a copy at the start: not used */
    uint32_t dmaor_start;
    uint32_t dmaor_end;
    uint32_t dmaor_rewrites;
    uint32_t stuck;                    /* 1: a PVR-DMA copy never ended: the run stopped */
    uint32_t quiet_frames;
    uint32_t dmte2_back;               /* 1: channel 2's end-interrupt handler put back */
    sh4der_pvrx_ta_t ta_quiet;
} result_t;

static result_t res __attribute__((aligned(32)));
_Static_assert(sizeof(result_t) % 8u == 0u, "shz_memset8 clears whole 8-byte words");

static uint8_t buf_a[SLOT_BYTES] __attribute__((aligned(32)));
static uint8_t buf_b[SLOT_BYTES] __attribute__((aligned(32)));
static uint8_t buf_check[SLOT_BYTES] __attribute__((aligned(32)));
static pvr_ptr_t slot_a;
static pvr_ptr_t slot_b;
static pvr_ptr_t slot_show;            /* the picture drawn every frame, never a copy's target */
static ksma_sqsend_rec_t load_row[LOAD_ROWS + 1u][LOAD_COLS] __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr_col;
static pvr_poly_hdr_t hdr_show;
static sh4der_fault_crumbs_t crumbs;
static uint32_t ch_bad[N_CH];          /* 1: the channel left a stop flag: its later rows skip */
static row_t fill_counts;              /* the counts of the filling and reading-back copies */

static uint32_t row_index(uint32_t c, uint32_t s, uint32_t d) {
    return (c * N_SIZES + s) * N_DIR + d;
}

/* ---- one way of copying: a lane ---- */

enum {
    LANE_PVR,
    LANE_CH1,
    LANE_CH3,
    LANE_TA
};

typedef struct {
    uint32_t kind;
    uint32_t burst;
    pvr_ptr_t slot;                    /* its place in video memory */
    uint8_t *buf;                      /* its RAM buffer for downloads */
    int ended;
    uint64_t start_us;                 /* read as the start call returns */
    uint64_t end_us;
    uint64_t call_us;                  /* TAWIN: read as the start call returns */
} lane_t;

/* The lane's channel, as an index into ch_number. */
static uint32_t lane_chi(const lane_t *ln) {
    if (ln->kind == LANE_CH1)
        return CH_1;
    if (ln->kind == LANE_TA)
        return CH_2;
    return CH_3;
}

static uint32_t lane_ch(const lane_t *ln) {
    return ch_number[lane_chi(ln)];
}

static int lane_start(lane_t *ln, uint32_t dir, uint32_t off, const void *src, uint32_t n) {
    pvr_ptr_t vram = (pvr_ptr_t)((uintptr_t)ln->slot + off);
    uint8_t *dst = ln->buf + off;
    int rc;

    ln->ended = 0;
    if (ln->kind == LANE_PVR) {
        pvr_ended = 0u;
        if (dir == DIR_UP)
            rc = sh4der_pvrx_vram_upload_start(vram, src, n, SH4DER_PVRX_AREA_64);
        else
            rc = sh4der_pvrx_vram_download_start(dst, vram, n, SH4DER_PVRX_AREA_64);
        ln->start_us = timer_us_gettime64();
        return rc;
    }
    if (ln->kind == LANE_TA) {
        /* pvr_dma writes the range back again inside the call: lines already clean. The
           clock is read before the call, as for a channel, since the copy runs in burst. */
        dcache_wback_range((uintptr_t)src, n);
        ta_ended = 0u;
        ln->start_us = timer_us_gettime64();
        rc = pvr_txr_load_dma(src, vram, n, false, ta_end_cb, NULL);
        ln->call_us = timer_us_gettime64();
        return rc;
    }
    /* A channel's time starts before its start: a burst holds the SH-4 until the copy is all
       but done (hardware ledger BUS-031), so a clock read after the start would miss it. */
    if (dir == DIR_UP) {
        dcache_wback_range((uintptr_t)src, n);   /* as pvrx's upload start does */
        ln->start_us = timer_us_gettime64();
        ch_start(lane_ch(ln), vram_phys(vram), ram_phys(src), n, (int)ln->burst);
    } else {
        ln->start_us = timer_us_gettime64();
        ch_start(lane_ch(ln), ram_phys(dst), vram_phys(vram), n, (int)ln->burst);
    }
    return 0;
}

/* 1 once the piece has ended; its end time is then in end_us. */
static int lane_poll(lane_t *ln) {
    if (ln->ended)
        return 1;
    if (ln->kind == LANE_PVR) {
        if (!pvr_ended)
            return 0;
        ln->end_us = pvr_end_at;
    } else if (ln->kind == LANE_TA) {
        if (!ta_ended)
            return 0;
        ln->end_us = ta_end_at;
    } else {
        if (!ch_ended(lane_ch(ln)))
            return 0;
        ln->end_us = timer_us_gettime64();
    }
    ln->ended = 1;
    return 1;
}

static int lane_busy(const lane_t *ln) {
    if (ln->kind == LANE_PVR)
        return sh4der_pvrx_vram_download_busy();
    if (ln->kind == LANE_TA)
        return !pvr_dma_ready();
    return ch_running(lane_ch(ln));
}

/* Puts DMAOR back when a piece left a stop flag in it. Returns 1 when it did. */
static int dmaor_settle(void) {
    if (!(dmaor_read() & DMAOR_STOPPED))
        return 0;
    dmaor_write(res.dmaor_start);
    res.dmaor_rewrites++;
    return 1;
}

/* A copy that may still be running: the round stops, and a network build says where and
   prints the DMA registers. */
static void mark_stuck(const char *where) {
    res.stuck = 1u;
    NET_DMA_LOG(where);
    (void)where;
}

/* After a TA window piece's callback: pvr_dma must read ready again, and DMAOR is checked.
   Channel 2 is left as pvr_dma leaves it; its registers go back after the round. */
static void ta_finish(row_t *r) {
    const uint64_t t0 = timer_us_gettime64();

    while (!pvr_dma_ready()) {
        if (timer_us_gettime64() - t0 > TA_DONE_US)
            break;
    }
    if (!pvr_dma_ready()) {
        mark_stuck(__func__);
        return;
    }
    if (dmaor_settle()) {
        r->addr_errors++;
        ch_bad[CH_2] = 1u;
    }
}

/* After an ended piece: PVR-DMA switched off once its busy bit clears; a channel turned off and
   DMAOR checked. */
static void lane_finish(lane_t *ln, row_t *r) {
    if (ln->kind == LANE_PVR) {
        const uint64_t t0 = timer_us_gettime64();

        if (sh4der_pvrx_vram_download_busy())
            r->end_busy++;
        while (sh4der_pvrx_vram_download_busy()) {
            if (timer_us_gettime64() - t0 > BUSY_AFTER_US)
                break;
        }
        if (sh4der_pvrx_vram_download_busy()) {
            mark_stuck(__func__);
            return;
        }
        sh4der_pvrx_vram_download_end();
        return;
    }
    if (ln->kind == LANE_TA) {
        ta_finish(r);
        return;
    }
    ch_stop(lane_ch(ln));
    if (dmaor_settle()) {
        r->addr_errors++;
        ch_bad[lane_chi(ln)] = 1u;
    }
}

/* A piece past PIECE_US: a channel is turned off; PVR-DMA is never stopped, so a copy that
   still runs stops the whole run. */
static void lane_abort(lane_t *ln, row_t *r) {
    r->timeouts++;
    NET_DMA_LOG("a copy ran past its time limit");
    if (ln->kind == LANE_PVR) {
        if (sh4der_pvrx_vram_download_busy())
            mark_stuck(__func__);
        else
            sh4der_pvrx_vram_download_end();
        return;
    }
    if (ln->kind == LANE_TA) {
        if (!pvr_dma_ready())
            mark_stuck(__func__);            /* the TA window copy is never stopped either */
        ch_bad[CH_2] = 1u;
        if (dmaor_settle())
            r->addr_errors++;
        return;
    }
    ch_stop(lane_ch(ln));
    ch_bad[lane_chi(ln)] = 1u;
    if (dmaor_settle())
        r->addr_errors++;
}

/* ---- the PVR-DMA copies that fill and read back (not timed) ---- */

/* One whole copy by PVR-DMA in CHECK_PIECE pieces. 0 done, -1 failed (res.stuck when a copy
   still runs). */
static int pvr_copy(uint32_t dir, pvr_ptr_t slot, uint8_t *ram, uint32_t bytes) {
    lane_t ln;
    uint32_t off;

    ln.kind = LANE_PVR;
    ln.burst = 0u;
    ln.slot = slot;
    ln.buf = ram;
    for (off = 0u; off < bytes; off += CHECK_PIECE) {
        const uint32_t n = bytes - off < CHECK_PIECE ? bytes - off : CHECK_PIECE;
        const uint64_t t0 = timer_us_gettime64();

        if (lane_start(&ln, dir, off, ram + off, n) != 0)
            return -1;
        while (!lane_poll(&ln)) {
            if (timer_us_gettime64() - t0 > PIECE_US) {
                lane_abort(&ln, &fill_counts);
                return -1;
            }
        }
        lane_finish(&ln, &fill_counts);
        if (res.stuck)
            return -1;
    }
    return 0;
}

/* Fills a RAM buffer with the marker and writes it out of the cache, then drops its lines, so
   neither a write-back nor a stale line can hide a copy that did nothing. */
static void ram_mark(uint8_t *buf, uint32_t bytes) {
    shz_memset8(buf, MARKER, bytes);
    dcache_wback_range((uintptr_t)buf, bytes);
    dcache_inval_range((uintptr_t)buf, bytes);
}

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

/* ---- one row ---- */

typedef struct {
    const case_t *c;
    uint32_t dir;
    uint32_t piece;
    row_t *r;
    lane_t lane[2];
    uint32_t lanes;
    uint32_t asset;
    uint32_t off;
    int running;                       /* a piece is running */
    int turn;                          /* the texture is copied: check it, between scenes */
    int done;
    uint64_t t0;
} run_t;
_Static_assert(sizeof(run_t) % 8u == 0u, "shz_memset8 clears whole 8-byte words");

/* Gets a texture's places ready: before an upload the video memory holds the marker, before a
   download the texture, and the RAM buffer the marker. 0 ready, -1 failed. */
static int asset_prepare(run_t *u) {
    const asset_t *t = &assets[u->asset];
    uint32_t i;

    for (i = 0u; i < u->lanes; i++) {
        lane_t *ln = &u->lane[i];

        if (u->dir == DIR_UP) {
            shz_memset8(buf_check, MARKER, t->bytes);
            if (pvr_copy(DIR_UP, ln->slot, buf_check, t->bytes) != 0)
                return -1;
            dcache_wback_range((uintptr_t)t->texels, t->bytes);
        } else {
            if (pvr_copy(DIR_UP, ln->slot, (uint8_t *)(uintptr_t)t->texels, t->bytes) != 0)
                return -1;
            ram_mark(ln->buf, t->bytes);
        }
    }
    return 0;
}

/* Checks the copied texture, then gets the next one ready. Between scenes only. */
static void asset_turn(run_t *u) {
    const asset_t *t = &assets[u->asset];
    uint32_t i;

    for (i = 0u; i < u->lanes; i++) {
        const uint8_t *got = u->lane[i].buf;
        uint32_t bad;

        if (u->dir == DIR_UP) {
            got = buf_check;
            if (pvr_copy(DIR_DOWN, u->lane[i].slot, buf_check, t->bytes) != 0) {
                u->done = 1;
                return;
            }
        }
        bad = wrong_words(got, t->texels, t->bytes);
        u->r->checked++;
        u->r->wrong_words += bad;
    }
    u->turn = 0;
    u->off = 0u;
    u->asset++;
    if (u->asset >= N_ASSETS) {
        u->done = 1;
        u->r->ran = 1u;
        return;
    }
    if (asset_prepare(u) != 0)
        u->done = 1;
}

static void piece_start(run_t *u) {
    const asset_t *t = &assets[u->asset];
    const uint32_t n = t->bytes - u->off < u->piece ? t->bytes - u->off : u->piece;
    const uint8_t *src = (const uint8_t *)(const void *)t->texels + u->off;
    uint32_t i;

    for (i = 0u; i < u->lanes; i++) {
        if (lane_start(&u->lane[i], u->dir, u->off, src, n) != 0) {
            u->r->timeouts++;
            u->done = 1;
            return;
        }
    }
    u->t0 = u->lane[0].start_us;
    u->running = 1;
}

/* Reads the running piece. 1 once every lane has ended (the piece is then counted) or it
   failed (the row then ends). */
static int piece_poll(run_t *u) {
    const asset_t *t = &assets[u->asset];
    const uint32_t n = t->bytes - u->off < u->piece ? t->bytes - u->off : u->piece;
    const uint32_t addr_errors = u->r->addr_errors;
    uint64_t last = u->t0;
    uint32_t i;
    int all = 1;

    for (i = 0u; i < u->lanes; i++)
        all &= lane_poll(&u->lane[i]);
    if (!all) {
        if (timer_us_gettime64() - u->t0 <= PIECE_US)
            return 0;
        for (i = 0u; i < u->lanes; i++)
            if (!u->lane[i].ended)
                lane_abort(&u->lane[i], u->r);
        u->running = 0;
        u->done = 1;
        return 1;
    }
    for (i = 0u; i < u->lanes; i++)
        lane_finish(&u->lane[i], u->r);
    u->running = 0;
    if (res.stuck || u->r->addr_errors != addr_errors) {
        u->done = 1;                   /* a copy that may still run, or stopped: not counted */
        return 1;
    }
    for (i = 0u; i < u->lanes; i++) {
        const lane_t *ln = &u->lane[i];

        if (ln->end_us > last)
            last = ln->end_us;
        if (u->c->way == WAY_BOTH && ln->kind == LANE_PVR)
            u->r->us_pvr += (uint32_t)(ln->end_us - ln->start_us);
        else if (u->c->way == WAY_BOTH)
            u->r->us_ch += (uint32_t)(ln->end_us - ln->start_us);
    }
    u->r->us += (uint32_t)(last - u->t0);
    if (u->lane[0].kind == LANE_TA)
        u->r->block_us += (uint32_t)(u->lane[0].call_us - u->lane[0].start_us);
    u->r->bytes += n * u->lanes;
    u->r->pieces++;
    u->off += n;
    if (u->off >= t->bytes)
        u->turn = 1;
    return 1;
}

static void piece_wait(run_t *u) {
    while (!piece_poll(u)) {
    }
}

/* One step outside a scene: the texture's turn, or a whole piece. */
static void step_between(run_t *u) {
    if (u->turn) {
        asset_turn(u);
        return;
    }
    piece_start(u);
    if (u->running)
        piece_wait(u);
}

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

/* One quad as a two-column strip; the guard drops one with no screen area. */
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

static void hdr_compile(void) {
    pvr_poly_cxt_t cxt;
    const int fmt = PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED | PVR_TXRFMT_X32_STRIDE;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_col, &cxt);
    assert(sh4der_poly_hdr_ok((const uint32_t *)(const void *)&hdr_col));
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, fmt, 1024, 512, slot_show, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_show, &cxt);
    assert(sh4der_poly_hdr_ok((const uint32_t *)(const void *)&hdr_show));
}

/* The overlap rows' read after a strip: counts a running copy, starts the next piece. */
static void overlap_step(run_t *u) {
    if (u->running) {
        if (!piece_poll(u)) {
            u->r->busy_in_scene++;
            return;
        }
    }
    if (!u->done && !u->turn)
        piece_start(u);
}

/* The frame: the vertex grid, the row's progress along the top, the picture. u is the overlap
   row being run, or NULL. */
static void draw(float progress, run_t *u) {
    uint32_t sq;
    unsigned r;

    pvr_list_begin(PVR_LIST_OP_POLY);
    sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, &hdr_col);
    for (r = 0u; r < LOAD_ROWS; r++) {
        sq = sh4der_sqsend_ground(sq, load_row[r], load_row[r + 1u], LOAD_COLS);
        if (u)
            overlap_step(u);
    }
    sq = quad(sq, 20.0f, 12.0f, 20.0f + 600.0f * progress, 22.0f, Z_BAR, 0.0f, 0.0f,
              0xff30a0ffu);
    sq = sh4der_sqsend_hdr(sq, &hdr_show);
    sq = quad(sq, 160.0f, 120.0f, 480.0f, 360.0f, Z_SHOW, 640.0f / 1024.0f, 480.0f / 512.0f,
              0xffffffffu);
    sh4der_sqsend_end(sq);
    pvr_list_finish();
}

/* ---- the round ---- */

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

static void pvr_stop(void) {
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
}

/* One frame with its vertices; u: the overlap row, or NULL. */
static void frame(float progress, run_t *u) {
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_scene_begin();
    if (u && !u->done && !u->turn)
        piece_start(u);
    draw(progress, u);
    sh4der_pvrx_scene_finish();
    sh4der_fault_beat(&crumbs);
}

/* A row with vertices: copies only after the finish, up to COPY_US a frame. */
static void run_verts(run_t *u, float progress) {
    while (!u->done && u->r->frames < ROW_FRAMES_MAX) {
        uint64_t t_fin;

        sh4der_pvrx_wait_idle();
        sh4der_pvrx_scene_begin();
        u->r->busy_in_scene += (uint32_t)lane_busy(&u->lane[0]);
        draw(progress, NULL);
        u->r->busy_in_scene += (uint32_t)lane_busy(&u->lane[0]);
        sh4der_pvrx_scene_finish();
        u->r->frames++;
        t_fin = timer_us_gettime64();
        while (!u->done && timer_us_gettime64() - t_fin < COPY_US)
            step_between(u);
        sh4der_fault_beat(&crumbs);
    }
}

/* An overlap row: pieces start inside the scene; after the finish the running one is waited
   for and a copied texture is checked. */
static void run_overlap(run_t *u, float progress) {
    while (!u->done && u->r->frames < ROW_FRAMES_MAX) {
        frame(progress, u);
        u->r->frames++;
        if (u->running)
            piece_wait(u);
        if (u->turn)
            asset_turn(u);
    }
}

static void run_none(run_t *u) {
    while (!u->done) {
        step_between(u);
        sh4der_fault_beat(&crumbs);
    }
}

static int case_skipped(const case_t *c) {
    if (c->way == WAY_PVR)
        return 0;
    if (c->way == WAY_CH3)
        return (int)(res.in_use[CH_3] | ch_bad[CH_3]);
    if (c->way == WAY_TA)
        return (int)(res.in_use[CH_2] | ch_bad[CH_2]);
    return (int)(res.in_use[CH_1] | ch_bad[CH_1]);
}

static void lane_set(lane_t *ln, uint32_t kind, uint32_t burst, pvr_ptr_t slot, uint8_t *buf) {
    ln->kind = kind;
    ln->burst = burst;
    ln->slot = slot;
    ln->buf = buf;
    ln->ended = 0;
    ln->start_us = 0u;
    ln->end_us = 0u;
    ln->call_us = 0u;
}

static void run_row(uint32_t c, uint32_t s, uint32_t d, float progress) {
    const case_t *k = &cases[c];
    row_t *r = &res.row[row_index(c, s, d)];
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    run_t u __attribute__((aligned(8)));

    NET_LOG(d == DIR_UP ? "netload: row starts, up:" : "netload: row starts, down:");
    NET_LOG(k->name);

    NET_POLL();

    if (k->way == WAY_TA && d == DIR_DOWN) {
        r->no_read = 1u;
        return;
    }
    if (case_skipped(k)) {
        r->skipped = 1u;
        return;
    }
    shz_memset8(&u, 0u, sizeof u);
    u.c = k;
    u.dir = d;
    u.piece = piece_sizes[s];
    u.r = r;
    u.lanes = 1u;
    if (k->way == WAY_PVR)
        lane_set(&u.lane[0], LANE_PVR, 0u, slot_a, buf_a);
    else if (k->way == WAY_CH3)
        lane_set(&u.lane[0], LANE_CH3, k->burst, slot_a, buf_a);
    else if (k->way == WAY_TA)
        lane_set(&u.lane[0], LANE_TA, k->burst, slot_a, buf_a);
    else
        lane_set(&u.lane[0], LANE_CH1, k->burst, slot_a, buf_a);
    if (k->way == WAY_BOTH) {
        lane_set(&u.lane[1], LANE_PVR, 0u, slot_b, buf_b);
        u.lanes = 2u;
    }
    sh4der_pvrx_ta_errors(&ta0);
    if (asset_prepare(&u) != 0)
        u.done = 1;
    if (k->load == LOAD_NONE)
        run_none(&u);
    else if (k->load == LOAD_VERTS)
        run_verts(&u, progress);
    else
        run_overlap(&u, progress);
    if (k->load != LOAD_NONE)
        sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &r->ta);
}

/* The channels as they were: saved, and 1 in in_use for one that holds a copy. */
static void dmac_save(void) {
    uint32_t i;

    res.dmaor_start = dmaor_read();
    for (i = 0u; i < N_CH; i++) {
        const uint32_t ch = ch_number[i];

        res.saved[i] = ch_save(ch);
        res.in_use[i] = (uint32_t)ch_running(ch);
        ch_bad[i] = 0u;
    }
    if (!(res.dmaor_start & DMAOR_DME) || (res.dmaor_start & DMAOR_STOPPED)) {
        res.in_use[CH_1] = 1u;
        res.in_use[CH_2] = 1u;
        res.in_use[CH_3] = 1u;
    }
    dmte2_saved = irq_get_handler(EXC_DMAC_DMTE2);
}

/* The channels and channel 2's end-interrupt handler put back. Channel 2 is left alone while a
   TA window copy may still run: its line on the page then reads not restored. */
static void dmac_restore(void) {
    const int ta_running = !pvr_dma_ready();
    uint32_t i;

    for (i = 0u; i < N_CH; i++) {
        const uint32_t ch = ch_number[i];

        if (res.in_use[i])
            continue;
        if (i == CH_2 && ta_running)
            continue;
        res.written_chcr[i] = ch_restore(ch, &res.saved[i]);
        res.after[i] = ch_save(ch);
    }
    if (!res.in_use[CH_2] && !ta_running) {
        irq_set_handler(EXC_DMAC_DMTE2, dmte2_saved.hdl, dmte2_saved.data);
        res.dmte2_back = 1u;
    }
    res.dmaor_end = dmaor_read();
}

static void quiet_frames(void) {
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    uint32_t f;

    sh4der_pvrx_ta_errors(&ta0);
    for (f = 0u; f < QUIET_FRAMES; f++)
        frame(0.0f, NULL);
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &res.ta_quiet);
    res.quiet_frames = QUIET_FRAMES;
}

static int round_live;       /* 1 while a round has the PVR up */

static void run_round(void) {
    uint32_t c;
    uint32_t s;
    uint32_t d;
    uint32_t n = 0u;

    sh4der_fault_stage(&crumbs, "round init");
    shz_memset8(&res, 0u, sizeof res);
    dmac_save();
    pvr_start();
    round_live = 1;
    slot_a = pvr_mem_malloc(SLOT_BYTES);
    slot_b = pvr_mem_malloc(SLOT_BYTES);
    slot_show = pvr_mem_malloc(SLOT_BYTES);
    hdr_compile();
    pvr_ended = 0u;
    asic_evt_set_handler(EVT_PVR_DMA_END, pvr_end_evt, NULL);
    asic_evt_enable(EVT_PVR_DMA_END, ASIC_IRQ_DEFAULT);
    NET_LOG("netload: first copy: the title picture into its slot");
    if (pvr_copy(DIR_UP, slot_show, (uint8_t *)(uintptr_t)dq_tex_bio, SLOT_BYTES) != 0)
        mark_stuck(__func__);
    NET_DMA_LOG("first copy ended");
    sh4der_pvrx_ta_errors_hook(1);
    sh4der_fault_stage(&crumbs, "quiet frames");
    NET_LOG("netload: stage: quiet frames");
    if (!res.stuck)
        quiet_frames();
    sh4der_fault_stage(&crumbs, "rows");
    NET_LOG("netload: stage: rows");
    for (c = 0u; c < N_CASES && !res.stuck && !tm_stop; c++) {
        if (!((cases_asked >> c) & 1u))
            continue;
        for (s = 0u; s < N_SIZES && !res.stuck && !tm_poll(); s++)
            for (d = 0u; d < N_DIR && !res.stuck && !tm_poll(); d++) {
                run_row(c, s, d, shz_divf((float)n, (float)N_ROWS));
                n++;
            }
        if (!tm_stop && !res.stuck)
            cases_ran |= 1u << c;
    }
    sh4der_fault_stage(&crumbs, "round end");
    dmac_restore();
    if (res.stuck)
        return;                        /* a PVR-DMA copy may still run: the PVR stays up */
    asic_evt_disable(EVT_PVR_DMA_END, ASIC_IRQ_DEFAULT);
    asic_evt_remove_handler(EVT_PVR_DMA_END);
    pvr_mem_free(slot_show);
    pvr_mem_free(slot_b);
    pvr_mem_free(slot_a);
    pvr_stop();
    round_live = 0;
}

#if NETRUN
/* What the network loader runs before it starts a new program: the channels as they were
   and the PVR down. It runs between rows, when no copy is going. */
static void net_cleanup(void) {
    if (!round_live)
        return;
    dmac_restore();
    asic_evt_disable(EVT_PVR_DMA_END, ASIC_IRQ_DEFAULT);
    asic_evt_remove_handler(EVT_PVR_DMA_END);
    pvr_stop();
    round_live = 0;
}
#endif


/* ---- the result page ---- */

/* The rate in tenths of a KB per ms. */
static uint32_t rate10(uint32_t bytes, uint32_t us) {
    return us ? (uint32_t)((uint64_t)bytes * 10000u / 1024u / us) : 0u;
}

/* The rate in tenths of a MB (1,000,000 bytes) per s: bytes per us. */
static uint32_t mbs10(uint32_t bytes, uint32_t us) {
    return us ? (uint32_t)((uint64_t)bytes * 10u / us) : 0u;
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

static const char *ta_word(const case_t *k, const row_t *r) {
    if (k->load == LOAD_NONE)
        return "-";
    return ta_ran_out(&r->ta, r->frames) ? "OUT" : "ok";
}

static const char *size_word(uint32_t s) {
    return piece_sizes[s] == 8192u ? " 8K" : "32K";
}

static int case_ran(uint32_t c) {
    return (int)((cases_ran >> c) & 1u);
}

static void say_row(uint32_t c, uint32_t s, uint32_t d) {
    const case_t *k = &cases[c];
    const row_t *r = &res.row[row_index(c, s, d)];
    const uint32_t x = rate10(r->bytes, r->us);
    const uint32_t m = mbs10(r->bytes, r->us);
    const char *dir = d == DIR_UP ? "up" : "dn";

    if (!case_ran(c))
        return;
    if (r->no_read) {
        say("%-11s %s %s  none: the TA window cannot be read", k->name, dir, size_word(s));
        return;
    }
    if (r->skipped) {
        say("%-11s %s %s  skipped", k->name, dir, size_word(s));
        return;
    }
    say("%-11s %s %s %4u.%u %4u.%u %6u %4u %3s%s", k->name, dir, size_word(s), x / 10u,
        x % 10u, m / 10u, m % 10u, r->wrong_words, r->busy_in_scene, ta_word(k, r),
        r->ran ? "" : r->timeouts ? " TIMEOUT" : r->addr_errors ? " ADDR ERR" : " CUT");
    if (k->way == WAY_TA)
        say("  SH-4 held inside the start calls: %u us of the pieces' %u us", r->block_us,
            r->us);
}

static void say_ta(const char *when, const sh4der_pvrx_ta_t *t, uint32_t scenes) {
    say("TA %s, %u scenes: ran out of room %s", when, scenes, ta_ran_out(t, scenes) ? "YES" : "no");
    say("  vertex buffer %u, bin pool %u, input queue %u, input error %u, sort cache %u",
        t->n[SH4DER_PVRX_TA_PARAM], t->n[SH4DER_PVRX_TA_OPB],
        t->n[SH4DER_PVRX_TA_INPUT_OVERFLOW], t->n[SH4DER_PVRX_TA_INPUT_ERR],
        t->n[SH4DER_PVRX_TA_ISP]);
}

static void say_channel(uint32_t i) {
    const chregs_t *a = &res.saved[i];
    const chregs_t *b = &res.after[i];
    const uint32_t chcr_kept = a->chcr & ~(CHCR_DE | CHCR_TE);
    const int same = a->sar == b->sar && a->dar == b->dar && a->tcr == b->tcr
                     && b->chcr == res.written_chcr[i] && b->chcr == chcr_kept;

    if (res.in_use[i]) {
        say("ch%u held a copy at the start (CHCR %08x): not used, not touched", ch_number[i],
            a->chcr);
        return;
    }
    say("ch%u at start: SAR %08x DAR %08x TCR %08x CHCR %08x", ch_number[i], a->sar, a->dar,
        a->tcr, a->chcr);
    say("ch%u restored: %s%s", ch_number[i], same ? "yes" : "NO",
        a->chcr & CHCR_DE ? " (its enable bit left off)" : "");
}

static uint32_t total_wrong(void) {
    uint32_t bad = 0u;
    uint32_t i;

    for (i = 0u; i < N_ROWS; i++)
        bad += res.row[i].wrong_words;
    return bad;
}

static uint32_t total_checked(void) {
    uint32_t n = 0u;
    uint32_t i;

    for (i = 0u; i < N_ROWS; i++)
        n += res.row[i].checked;
    return n;
}

/* The together rows again, with each way's own rate beside the two together. */
static void say_both(uint32_t c) {
    uint32_t s;
    uint32_t d;

    for (s = 0u; s < N_SIZES; s++)
        for (d = 0u; d < N_DIR; d++) {
            const row_t *r = &res.row[row_index(c, s, d)];
            const uint32_t half = r->bytes / 2u;
            const uint32_t both = rate10(r->bytes, r->us);
            const uint32_t ch = rate10(half, r->us_ch);
            const uint32_t pvr = rate10(half, r->us_pvr);

            say("CH1+PVR %s %s: %u.%u together; CH1 %u.%u, PVR %u.%u", d == DIR_UP ? "up" : "dn",
                size_word(s), both / 10u, both % 10u, ch / 10u, ch % 10u, pvr / 10u, pvr % 10u);
        }
}

static void plot_size(uint32_t s) {
    char title[PG_COLS + 1u];
    pg_plot_t *p;
    uint32_t c;
    uint32_t d;

    snprintf(title, sizeof title, "KB per ms, %u KB pieces",
             (unsigned)(piece_sizes[s] / 1024u));
    p = pg_plot(title, "way and load", "KB per ms", 1);
    for (c = 0u; c < N_CASES; c++)
        pg_cat(p, cases[c].name);
    for (d = 0u; d < N_DIR; d++) {
        pg_series(p, d == DIR_UP ? "up" : "down");
        for (c = 0u; c < N_CASES; c++) {
            const row_t *r = &res.row[row_index(c, s, d)];

            pg_point(p, (float)c, (float)rate10(r->bytes, r->us) * 0.1f);
        }
    }
}

/* The rows of the cases asked for. */
static uint32_t rows_asked_count(void) {
    uint32_t c;
    uint32_t n = 0u;

    for (c = 0u; c < N_CASES; c++)
        n += (cases_asked >> c) & 1u;
    return n * N_SIZES * N_DIR;
}

static void report(void) {
    const uint32_t bad = total_wrong();
    uint32_t ran = 0u;
    uint32_t skipped = 0u;
    uint32_t i;
    uint32_t c;
    uint32_t s;
    uint32_t d;

    int pass;

    for (i = 0u; i < N_ROWS; i++) {
        ran += res.row[i].ran;
        skipped += res.row[i].skipped + res.row[i].no_read;
    }
    pass = bad == 0u && ran + skipped == rows_asked_count() && !res.stuck && !tm_stop;
    pg_nlines = 0u;
    pg_nplots = 0u;
    say("DMA CHANNELS 1, 2 AND 3 AGAINST PVR-DMA");
    say("build %s   SH4DER-PVR by Jilted Valkyrie (2026)", DQ_STR(DQ_TAG));
    say("%s: %u wrong words in %u textures checked", pass ? "PASS" : "FAIL", bad,
        total_checked());
    say("rows ran %u, skipped %u, of %u%s", ran, skipped, (unsigned)rows_asked_count(),
        res.stuck ? "; STOPPED: a copy never ended" : "");
    say("video memory: 64-bit area, physical 0x04000000 + offset, for PVR, CH1, CH3");
    say("TAWIN: ch2 by pvr_txr_load_dma into the TA window 0x11000000 + offset,");
    say("  64-bit path, burst, between scenes only; uploads only, read back by PVR-DMA");
    say("CH1, CH3: auto request, 32-byte units, cycle steal unless burst");
    say("DMAOR %08x at start, %08x at end, written back %u times", res.dmaor_start,
        res.dmaor_end, res.dmaor_rewrites);
    say_channel(CH_1);
    say_channel(CH_2);
    say_channel(CH_3);
    say("ch2 end-interrupt handler put back: %s", res.in_use[CH_2] ? "not touched"
        : res.dmte2_back ? "yes" : "NO: a TA window copy may still run");
    say("rate: bytes over the pieces' start-to-end times;");
    say("  KB per ms (1024 bytes) and MB per s (1,000,000 bytes): 1 KB/ms = 1.024 MB/s");
    say("busy: reads inside a scene that found a copy running");
    say("OVERLAP rows are NOT the rule: copies run while vertices are sent;");
    say("  they may hang the console, so they run last");
    say("way        dir pce  KB/ms   MB/s  wrong busy  TA");
    for (c = 0u; c < N_CASES; c++)
        for (s = 0u; s < N_SIZES; s++)
            for (d = 0u; d < N_DIR; d++)
                say_row(c, s, d);
    for (c = 0u; c < N_CASES; c++)
        if (cases[c].way == WAY_BOTH && case_ran(c))
            say_both(c);
    say_ta("vertices alone, before the rows", &res.ta_quiet, res.quiet_frames);
    for (c = 0u; c < N_CASES; c++) {
        if (cases[c].load != LOAD_OVERLAP || !case_ran(c))
            continue;
        for (s = 0u; s < N_SIZES; s++)
            for (d = 0u; d < N_DIR; d++) {
                const row_t *r = &res.row[row_index(c, s, d)];
                char when[40];

                snprintf(when, sizeof when, "%s %s %s", cases[c].name, d == DIR_UP ? "up" : "dn",
                         size_word(s));
                say_ta(when, &r->ta, r->frames);
            }
    }
    for (c = 0u; c < N_CASES; c++)
        for (s = 0u; s < N_SIZES; s++)
            for (d = 0u; d < N_DIR; d++) {
                const row_t *r = &res.row[row_index(c, s, d)];

                if (r->end_busy && case_ran(c))
                    say("%s %s %s: %u PVR-DMA end interrupts came while it read busy",
                        cases[c].name, d == DIR_UP ? "up" : "dn", size_word(s), r->end_busy);
            }
    say("vertices per frame %u (store queues); copy time after a finish %u us",
        LOAD_ROWS * LOAD_COLS * 2u, COPY_US);
    say("textures (real, from the repository):");
    for (i = 0u; i < N_ASSETS; i++)
        say("  %-20s %7u bytes", assets[i].name, assets[i].bytes);
    say(res.stuck ? "Start is off: a copy may still be running" : "Start: run the round again");
    if (tm_stop)
        say("Stopped by the hold of A.");
    for (s = 0u; s < N_SIZES; s++)
        plot_size(s);
}

#define MENU_ENTRIES (N_CASES + 1u)

static const char *menu_names[MENU_ENTRIES];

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
        if (!res.stuck && tm_chord(now))
            return 0;
        if (!res.stuck && (now & CONT_START) && !(prev & CONT_START))
            return 1;
        if (suite_page(now, &page, pages))
            redraw = 1;
        if (redraw) {
            pg_draw(page % pages, "DMA CHANNELS",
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
    uint32_t c;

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
    menu_names[0] = "ALL CASES";
    for (c = 0u; c < N_CASES; c++)
        menu_names[c + 1u] = cases[c].name;
    for (;;) {
        int again;

        cases_asked = entry == 0u ? (1u << N_CASES) - 1u : 1u << (entry - 1u);
        cases_ran = 0u;
        run_round();
        show_video();
        report();
#if NETRUN
        pg_print();
#endif
        again = (!tm_stop || res.stuck) ? result_page() : 0;
        if (!again) {
            show_video();
            entry = tm_menu("DMA CHANNELS: TESTS", menu_names, MENU_ENTRIES, MENU_POLL);
        }
        tm_stop = 0;
    }
    return 0;
}
