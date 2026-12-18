/* SH4DER-PVR: band rendering, a frame drawn as horizontal bands through a few parameter sets

   sh4der_band.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
*/

/** \file    sh4der_band.h
    \brief   Draws each frame as a few horizontal bands of the screen (for example three bands of
             160 lines), each band through one of a few parameter sets in video memory that are
             used again and again within the frame. The CPU fills one set with band b+1 while the
             PVR draws band b from the other, so the CPU, the tile accelerator (TA) and the
             PVR's pixel stages all work at once, and a frame needs room for only two bands'
             polygons, not two whole frames'.

    How a band is drawn. Each band is drawn as if it were a small screen of its own, as wide as
    the real one and a few tile rows high: the TA bins only that many tile rows, and the render
    writes the band's pixels at the band's line in the frame buffer. So every set holds one tile
    table (region array) written once at start-up, and the bands differ only in where their
    pixels go. The caller moves its geometry up by the band's top line (sh4der_band_top): for a
    projection that is one number, the screen centre's y, changed per band.

    What it takes from KallistiOS while it runs (sh4der_band_start to sh4der_band_stop): the
    TA's list-done events and the render-done event (KallistiOS's handlers are put back at
    stop), the TA's registers (KallistiOS's own set is written back at stop), and the display's
    start address (the frame buffers stay KallistiOS's two). KallistiOS's scenes may not be used
    in between. Every wait is a polled flag that the interrupt handlers set, with a timeout, so
    nothing sleeps to the scheduler's tick.

    Calls, in order:
      1. pvr_init with a small vertex buffer of its own; the band sets need the video memory.
         Then, before the textures, sh4der_band_init: it takes the sets from the PVR's memory
         pool, writes each set's tile table and background polygon, and works out each set's
         register values once.
      2. Between KallistiOS scenes, with the PVR idle (sh4der_pvrx_wait_idle):
         sh4der_band_start.
      3. Each frame, for each band b from 0: sh4der_band_begin(b) (it waits until the band's
         set is free and the TA has finished the band before), then send the band's lists
         through the store queues (ksma_sqsend, ksma_mesh_draw), ending each with
         sh4der_band_list_end, then sh4der_band_end. The PVR starts each band's render by
         itself as soon as it can, and shows the frame at the vertical blank after its last
         band.
      4. sh4der_band_stop, then KallistiOS's scenes work again. sh4der_band_free gives the
         memory back.

    Each enabled list must be ended once in every band, in any order; sh4der_band_end ends the
    ones the band left open with an empty list, as KallistiOS's pvr_scene_finish does.

    The inline part (the layout of a set, its register values, the tile table's words) is plain
    C with no KallistiOS in it: test/band_test.c checks it on a host. The rest is
    src/sh4der_band.c, Dreamcast only.

    Settings and measurements: wiki/effects/band.md
    Maturity: wiki/features.md
    The effect: nothing on screen by itself. More polygons a frame in the same video memory,
      and the CPU and the PVR working at the same time.
    Use it for: a scene with more polygons than two whole-frame parameter sets can hold.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_BAND_H
#define SH4DER_BAND_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** \name Limits and fixed sizes
    @{ */
#define SH4DER_BAND_MAX_BANDS   16u         /**< \brief The most bands a frame. */
#define SH4DER_BAND_MAX_SETS    4u          /**< \brief The most parameter sets. */
#define SH4DER_BAND_LISTS       5u          /**< \brief The TA's lists, in pvr_list_t order. */
#define SH4DER_BAND_TILE        32u         /**< \brief A tile's side in pixels. */
#define SH4DER_BAND_ALIGN       128u        /**< \brief Every part of a set starts on this. */
#define SH4DER_BAND_PARAM_ALIGN 0x100000u   /**< \brief A vertex buffer's start: PARAM_BASE
                                                 counts in 1 MB units. */
#define SH4DER_BAND_BANK        0x400000u   /**< \brief The second bank's start, 32-bit area. */
#define SH4DER_BAND_TM_HEADER   0x48u       /**< \brief Zero bytes ahead of each tile table. */
#define SH4DER_BAND_TM_WORDS    6u          /**< \brief Words of one tile table entry. */
#define SH4DER_BAND_BG_BYTES    64u         /**< \brief The background polygon's slot. */
#define SH4DER_BAND_BG_GAP      64u         /**< \brief Room between the TA's end and it. */
#define SH4DER_BAND_EMPTY       0x80000000u /**< \brief A tile entry's pointer for no list. */
#define SH4DER_BAND_LAST_TILE   0x80000000u /**< \brief The last tile entry's control bit. */
#define SH4DER_BAND_DUMMY_TILE  0x10000000u /**< \brief The control word of the entry ahead
                                                 of the first tile. */
#define SH4DER_BAND_BG_SKIP1    0x01000000u /**< \brief ISP_BACKGND_T: one word per vertex
                                                 after x y z. */
#define SH4DER_BAND_WAIT_US     200000u     /**< \brief Every wait gives up after this. */
/** @} */

/** \name The register values written to start the TA on a set, in this order
    The OPB end goes out of the way first: until TA_LIST_INIT moves the TA's OPB position to
    the new set's start, the position is where the last band left it, and an end below it
    raises the OPB overflow event. The real end is written after the init.
    @{ */
enum {
    SH4DER_BAND_TA_OPB_END_FAR = 0,   /**< \brief TA_OL_LIMIT, out of the way. */
    SH4DER_BAND_TA_OPB_START,         /**< \brief TA_OL_BASE. */
    SH4DER_BAND_TA_OPB_INIT,          /**< \brief TA_NEXT_OPB_INIT. */
    SH4DER_BAND_TA_VTX_START,         /**< \brief TA_ISP_BASE. */
    SH4DER_BAND_TA_VTX_END,           /**< \brief TA_ISP_LIMIT. */
    SH4DER_BAND_TA_TILES,             /**< \brief TA_GLOB_TILE_CLIP. */
    SH4DER_BAND_TA_ALLOC,             /**< \brief TA_ALLOC_CTRL: each list's block size. */
    SH4DER_BAND_TA_OPB_END,           /**< \brief TA_OL_LIMIT, the real end. */
    SH4DER_BAND_TA_REGS
};
/** @} */

/** \brief What sh4der_band_init is given. */
typedef struct sh4der_band_params {
    uint32_t screen_w;                      /**< \brief Pixels, a multiple of 32. */
    uint32_t screen_h;                      /**< \brief Pixels. */
    uint32_t bytes_per_px;                  /**< \brief 2 (RGB565) or 4. */
    uint32_t bands;                         /**< \brief 1 to SH4DER_BAND_MAX_BANDS. */
    uint32_t sets;                          /**< \brief 2 to SH4DER_BAND_MAX_SETS. */
    uint32_t vertex_bytes;                  /**< \brief Each set's vertex buffer, a multiple of
                                                 SH4DER_BAND_ALIGN. */
    uint32_t opb_words[SH4DER_BAND_LISTS];  /**< \brief Each list's block per tile, in words:
                                                 0 (list off), 8, 16 or 32. */
    uint32_t opb_overflow;                  /**< \brief Extra blocks for tiles whose own block
                                                 fills, as a count of whole tables. */
    uint32_t bg_argb;                       /**< \brief The background's colour. */
    uint32_t vblanks_per_frame;             /**< \brief 1 shows a frame at the first vertical
                                                 blank after it is drawn; 2 holds 30 fps. */
} sh4der_band_params_t;

/** \brief Where one set's parts lie, as offsets in the 32-bit area of video memory. */
typedef struct sh4der_band_set {
    uint32_t vertex;                        /**< \brief The TA's vertex buffer, on 1 MB. */
    uint32_t vertex_end;                    /**< \brief Where the TA must stop. */
    uint32_t bg;                            /**< \brief The background polygon. */
    uint32_t opb;                           /**< \brief The tiles' own blocks, every list. */
    uint32_t opb_bytes;                     /**< \brief Their size. */
    uint32_t opb_end;                       /**< \brief The end of the overflow blocks. */
    uint32_t list_opb[SH4DER_BAND_LISTS];   /**< \brief Each list's first block, or
                                                 SH4DER_BAND_EMPTY for a list that is off. */
    uint32_t tile_table;                    /**< \brief The tile table, after its header. */
    uint32_t end;                           /**< \brief The first byte after the set. */
    uint32_t ta[SH4DER_BAND_TA_REGS];       /**< \brief The TA's register values. */
    uint32_t bg_cfg;                        /**< \brief ISP_BACKGND_T for this set. */
} sh4der_band_set_t;

/** \brief Tiles across the screen. */
static inline uint32_t sh4der_band_tiles_x(const sh4der_band_params_t *p) {
    return p->screen_w / SH4DER_BAND_TILE;
}

/** \brief Tile rows of one band: the screen's rows shared out, the last band maybe shorter
    (its render is clipped to the screen). */
static inline uint32_t sh4der_band_rows(const sh4der_band_params_t *p) {
    const uint32_t rows = (p->screen_h + SH4DER_BAND_TILE - 1u) / SH4DER_BAND_TILE;

    return (rows + p->bands - 1u) / p->bands;
}

/** \brief The first screen line of band `band`. */
static inline uint32_t sh4der_band_top_line(const sh4der_band_params_t *p, uint32_t band) {
    return band * sh4der_band_rows(p) * SH4DER_BAND_TILE;
}

/** \brief The lines band `band` draws: its rows, cut at the screen's bottom (0 past it). */
static inline uint32_t sh4der_band_lines(const sh4der_band_params_t *p, uint32_t band) {
    const uint32_t top = sh4der_band_top_line(p, band);
    const uint32_t lines = sh4der_band_rows(p) * SH4DER_BAND_TILE;

    if (top >= p->screen_h)
        return 0u;
    return top + lines > p->screen_h ? p->screen_h - top : lines;
}

static inline uint32_t sh4der_band_align(uint32_t v, uint32_t a) {
    return (v + a - 1u) & ~(a - 1u);
}

/** \brief TA_ALLOC_CTRL's code for a block of `words`: 0 off, 1 for 8, 2 for 16, 3 for 32;
    -1 for any other size. */
static inline int sh4der_band_size_code(uint32_t words) {
    switch (words) {
    case 0u:
        return 0;
    case 8u:
        return 1;
    case 16u:
        return 2;
    case 32u:
        return 3;
    default:
        return -1;
    }
}

/** \brief TA_ALLOC_CTRL for the params' lists (blocks grow up), or 0xffffffff for a bad size. */
static inline uint32_t sh4der_band_alloc_ctrl(const sh4der_band_params_t *p) {
    uint32_t v = 0u;
    uint32_t i;

    for (i = 0u; i < SH4DER_BAND_LISTS; i++) {
        const int c = sh4der_band_size_code(p->opb_words[i]);

        if (c < 0)
            return 0xffffffffu;
        v |= (uint32_t)c << (4u * i);
    }
    return v;
}

/** \brief The lists that are on, one bit per list in pvr_list_t order. */
static inline uint32_t sh4der_band_lists_on(const sh4der_band_params_t *p) {
    uint32_t m = 0u;
    uint32_t i;

    for (i = 0u; i < SH4DER_BAND_LISTS; i++)
        if (p->opb_words[i])
            m |= 1u << i;
    return m;
}

/** \brief 1 when the params can be used. */
static inline int sh4der_band_params_ok(const sh4der_band_params_t *p) {
    return p->screen_w != 0u && p->screen_w % SH4DER_BAND_TILE == 0u && p->screen_h != 0u
           && (p->bytes_per_px == 2u || p->bytes_per_px == 4u) && p->bands >= 1u
           && p->bands <= SH4DER_BAND_MAX_BANDS && p->sets >= 2u
           && p->sets <= SH4DER_BAND_MAX_SETS && p->vertex_bytes >= SH4DER_BAND_ALIGN
           && p->vertex_bytes % SH4DER_BAND_ALIGN == 0u
           && sh4der_band_alloc_ctrl(p) != 0xffffffffu && sh4der_band_lists_on(p) != 0u
           && p->vblanks_per_frame >= 1u
           && sh4der_band_lines(p, p->bands - 1u) != 0u;
}

/** \brief Bytes of one tile table: its header, the entry ahead of the first tile, the tiles. */
static inline uint32_t sh4der_band_table_bytes(const sh4der_band_params_t *p) {
    const uint32_t tiles = sh4der_band_tiles_x(p) * sh4der_band_rows(p);

    return SH4DER_BAND_TM_HEADER + 4u * SH4DER_BAND_TM_WORDS * (1u + tiles);
}

/** \brief Bytes of every list's own blocks for one band's tiles. */
static inline uint32_t sh4der_band_opb_bytes(const sh4der_band_params_t *p) {
    const uint32_t tiles = sh4der_band_tiles_x(p) * sh4der_band_rows(p);
    uint32_t words = 0u;
    uint32_t i;

    for (i = 0u; i < SH4DER_BAND_LISTS; i++)
        words += p->opb_words[i];
    return 4u * words * tiles;
}

/** \brief Bytes of one set from its vertex buffer's start to its end. */
static inline uint32_t sh4der_band_set_bytes(const sh4der_band_params_t *p) {
    uint32_t a = p->vertex_bytes;

    a = sh4der_band_align(a, SH4DER_BAND_ALIGN);
    a += sh4der_band_opb_bytes(p) * (1u + p->opb_overflow);
    a = sh4der_band_align(a, SH4DER_BAND_ALIGN);
    a += sh4der_band_table_bytes(p);
    return sh4der_band_align(a, SH4DER_BAND_ALIGN);
}

/** \brief Set `s`'s place: sets go in pairs, one in each bank of video memory at the same
    offset, the pairs one after another on 1 MB steps from `first` (a 32-bit area offset in the
    first bank, on 1 MB). */
static inline uint32_t sh4der_band_set_base(const sh4der_band_params_t *p, uint32_t first,
                                            uint32_t s) {
    const uint32_t step = sh4der_band_align(sh4der_band_set_bytes(p), SH4DER_BAND_PARAM_ALIGN);

    return first + (s / 2u) * step + (s % 2u) * SH4DER_BAND_BANK;
}

/** \brief The span of the 64-bit area, from 2 first, that every set lies in. */
static inline uint32_t sh4der_band_span64(const sh4der_band_params_t *p) {
    const uint32_t step = sh4der_band_align(sh4der_band_set_bytes(p), SH4DER_BAND_PARAM_ALIGN);
    const uint32_t pairs = (p->sets + 1u) / 2u;

    return 2u * ((pairs - 1u) * step + sh4der_band_set_bytes(p));
}

/** \brief Fills set `s` (layout and register values) for a set whose vertex buffer starts at
    `base` (a 32-bit area offset on 1 MB). */
static inline void sh4der_band_set_layout(const sh4der_band_params_t *p, uint32_t base,
                                          sh4der_band_set_t *s) {
    const uint32_t tiles = sh4der_band_tiles_x(p) * sh4der_band_rows(p);
    uint32_t a = base + p->vertex_bytes;
    uint32_t i;

    s->vertex = base;
    s->bg = a - SH4DER_BAND_BG_BYTES;
    s->vertex_end = s->bg - SH4DER_BAND_BG_GAP;
    a = sh4der_band_align(a, SH4DER_BAND_ALIGN);
    s->opb = a;
    s->opb_bytes = sh4der_band_opb_bytes(p);
    s->opb_end = a + s->opb_bytes * (1u + p->opb_overflow);
    for (i = 0u; i < SH4DER_BAND_LISTS; i++) {
        s->list_opb[i] = p->opb_words[i] ? a : SH4DER_BAND_EMPTY;
        a += 4u * p->opb_words[i] * tiles;
    }
    a = sh4der_band_align(s->opb_end, SH4DER_BAND_ALIGN);
    s->tile_table = a + SH4DER_BAND_TM_HEADER;
    s->end = sh4der_band_align(a + sh4der_band_table_bytes(p), SH4DER_BAND_ALIGN);
    s->ta[SH4DER_BAND_TA_OPB_END_FAR] = 0x800000u - 4u;
    s->ta[SH4DER_BAND_TA_OPB_START] = s->opb;
    s->ta[SH4DER_BAND_TA_OPB_INIT] = s->opb + s->opb_bytes;
    s->ta[SH4DER_BAND_TA_VTX_START] = s->vertex;
    s->ta[SH4DER_BAND_TA_VTX_END] = s->vertex_end;
    s->ta[SH4DER_BAND_TA_TILES] = ((sh4der_band_rows(p) - 1u) << 16)
                                  | (sh4der_band_tiles_x(p) - 1u);
    s->ta[SH4DER_BAND_TA_ALLOC] = sh4der_band_alloc_ctrl(p);
    s->ta[SH4DER_BAND_TA_OPB_END] = s->opb_end;
    s->bg_cfg = SH4DER_BAND_BG_SKIP1 | ((s->bg - s->vertex) << 1);
}

/** \brief Tile entry `k` of a set's tile table (k = 0 is the entry ahead of the first tile),
    word `w` (0 the control word, 1 to 5 the lists). Tiles go row after row. */
static inline uint32_t sh4der_band_table_word(const sh4der_band_params_t *p,
                                              const sh4der_band_set_t *s, uint32_t k,
                                              uint32_t w) {
    const uint32_t tw = sh4der_band_tiles_x(p);
    const uint32_t tiles = tw * sh4der_band_rows(p);
    uint32_t tn;
    uint32_t list;

    if (k == 0u)
        return w == 0u ? SH4DER_BAND_DUMMY_TILE : SH4DER_BAND_EMPTY;
    tn = k - 1u;
    if (w == 0u) {
        const uint32_t x = tn % tw;
        const uint32_t y = tn / tw;
        const uint32_t last = tn + 1u == tiles ? SH4DER_BAND_LAST_TILE : 0u;

        return last | (y << 8) | (x << 2);
    }
    list = w - 1u;
    if (s->list_opb[list] == SH4DER_BAND_EMPTY)
        return SH4DER_BAND_EMPTY;
    return s->list_opb[list] + 4u * p->opb_words[list] * tn;
}

/** \brief Where band `band`'s pixels start in a frame buffer at `fb` (32-bit area offset). */
static inline uint32_t sh4der_band_render_addr(const sh4der_band_params_t *p, uint32_t fb,
                                               uint32_t band) {
    return fb + sh4der_band_top_line(p, band) * p->screen_w * p->bytes_per_px;
}

/** \brief The 32-bit area offset of the first bank's byte at 64-bit area offset `x64` (x64 on
    8 bytes): the 64-bit area takes 4 bytes from each bank in turn. */
static inline uint32_t sh4der_band_bank0_offset(uint32_t x64) {
    return x64 / 2u;
}

/** \brief The global band count g's set, band and frame. Sets are used in turn across frames,
    so with 2 sets and 3 bands frame 0 uses A B A and frame 1 B A B. */
static inline uint32_t sh4der_band_set_of(const sh4der_band_params_t *p, uint32_t g) {
    return g % p->sets;
}

/** \brief Counters the program reads (sh4der_band_stats). Times in nanoseconds. */
typedef struct sh4der_band_stats {
    uint32_t bands_begun;          /**< \brief Bands the CPU began. */
    uint32_t bands_listed;         /**< \brief Bands whose lists the TA finished. */
    uint32_t bands_rendered;       /**< \brief Bands the PVR drew. */
    uint32_t frames_shown;         /**< \brief Frames put on the screen. */
    uint32_t timeouts;             /**< \brief Waits that gave up. */
    uint32_t stray_events;         /**< \brief List-done or render-done with nothing waiting. */
    uint32_t vertex_used_max;      /**< \brief The most vertex buffer bytes one band used. */
    uint32_t opb_overflow_max;     /**< \brief The most overflow block bytes one band used. */
    uint64_t render_ns;            /**< \brief Every band's render, added up. */
    uint64_t set_wait_ns;          /**< \brief The CPU's time in sh4der_band_begin waiting. */
    uint64_t flip_first_ns;        /**< \brief When the first counted frame was shown. */
    uint64_t flip_last_ns;         /**< \brief When the last one was shown. */
    uint64_t render_wait_ns;       /**< \brief A listed band waited for the PVR, added up. */
    uint64_t ta_ns;                /**< \brief Each band's TA time, begin to last list done. */
    uint64_t flip_gap_max_ns;      /**< \brief The longest time between two frames shown. */
} sh4der_band_stats_t;

#ifdef _arch_dreamcast

#include <dc/pvr.h>

/** \brief Takes the sets from the PVR's memory pool and writes each set's tile table and
    background polygon. Call it after pvr_init, before the textures, with the PVR idle. 0 done;
    -1 for bad params, no room, or a pool block that does not reach the 1 MB step the vertex
    buffers need (pvr_init's own buffers are too big: give it a smaller vertex buffer). */
int sh4der_band_init(const sh4der_band_params_t *p);

/** \brief Gives the sets back to the pool. Call it after sh4der_band_stop. */
void sh4der_band_free(void);

/** \brief Takes the TA's events, its registers and the display from KallistiOS. Call it between
    scenes with the PVR idle (sh4der_pvrx_wait_idle). It waits for one vertical blank, so a flip
    KallistiOS had pending is done. 0 done, -1 when not initialised. */
int sh4der_band_start(void);

/** \brief Waits until every band begun has rendered and the last frame is on screen, then gives
    KallistiOS back its events, its TA set and its display. 0 done, -1 when a wait timed out (the
    events are given back all the same). */
int sh4der_band_stop(void);

/** \brief Band `band` of the frame (0 begins a new frame): waits until its set is free and the
    TA has finished the band before, starts the TA on the set, and points the store queues at
    the TA. Returns the store-queue address for ksma_sqsend_begin's place (pvr_dr_addr is
    set too). -1 cast to uint32_t when a wait timed out: send nothing, call sh4der_band_end. */
uint32_t sh4der_band_begin(uint32_t band);

/** \brief Ends list `list` of the band: an empty polygon header of the list's type, then the
    TA's end-of-list. Returns the store-queue address to go on with. */
uint32_t sh4der_band_list_end(uint32_t sq, pvr_list_t list);

/** \brief Ends the lists the band left open and hands the band to the PVR. */
void sh4der_band_end(uint32_t sq);

/** \brief The number to take off every screen y in band `band`: its first line. */
float sh4der_band_top(uint32_t band);

/** \brief Waits until every band begun has rendered. 0 done, -1 timed out. */
int sh4der_band_wait_idle(void);

/** \brief Copies the counters. */
void sh4der_band_stats(sh4der_band_stats_t *out);

/** \brief Zeroes the counters (the band count and frame count keep running). */
void sh4der_band_stats_reset(void);

/** \brief The two frame buffers (32-bit area offsets) the bands draw into, for a log line. */
void sh4der_band_frame_buffers(uint32_t fb[2]);

/** \brief The sets' layout, for a log line. NULL before sh4der_band_init. */
const sh4der_band_set_t *sh4der_band_set_info(uint32_t s);

#endif /* _arch_dreamcast */

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_BAND_H */
