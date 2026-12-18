/* SH4DER-PVR: band rendering, the Dreamcast side

   sh4der_band.c
   Maturity: wiki/features.md
   The effect: nothing on screen by itself. More polygons a frame in the same video memory, and
     the CPU and the PVR working at the same time.
   Use it for: a scene with more polygons than two whole-frame parameter sets can hold.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
*/

/* How the work is shared. The CPU starts the TA on a set (sh4der_band_begin) and sends the
   band's lists. The interrupt handlers do the rest: the TA's list-done events mark the band
   listed; the render of the oldest listed band starts as soon as the PVR is idle (and, for a
   frame's first band, as soon as its frame buffer is off the screen); the render-done event
   frees the band's set; the vertical blank shows a finished frame. No handler sleeps or waits.
   The CPU's only waits are for a free set and for the TA to finish the band before, each a
   polled flag with a timeout. No maths in this file: register writes, counts and KallistiOS
   calls. Compiles to nothing off the Dreamcast. */

#ifdef _arch_dreamcast

#include <kos.h>
#include <dc/asic.h>
#include <dc/sq.h>
#include <dc/vblank.h>
#include <dc/video.h>
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_band.h"

/* KallistiOS's own (pvr_misc.c), declared in its internal header only: writes the TA
   registers of the set KallistiOS fills next. Called once at stop, so its next scene finds
   the TA where it left it. */
void pvr_sync_reg_buffer(void);

#define VRAM32(off) ((volatile uint32_t *)(uintptr_t)(PVR_RAM_BASE + (off)))

#define BG_ISP_WORD   0x90800000u   /* background polygon: ISP/TSP word */
#define BG_TSP_WORD   0x20800440u   /* its TSP word */
#define BG_VERTEX_Z   1.1920929e-07f
#define BG_PLANE_Z    0.0001f       /* ISP_BACKGND_D, KallistiOS's default */
#define BLANK_HDR_CMD 0x80840012u   /* an empty polygon header; the list type goes in 24..26 */
#define LIST_DONE_EVENTS 5u
#define NO_FRAME_BUFFER  0xffffffffu

/* The TA registers sh4der_band_begin writes, in the order of the SH4DER_BAND_TA_ values. */
static const uint32_t ta_reg[SH4DER_BAND_TA_REGS] = {
    PVR_TA_OPB_END,
    PVR_TA_OPB_START,
    PVR_TA_OPB_INIT,
    PVR_TA_VERTBUF_START,
    PVR_TA_VERTBUF_END,
    PVR_TILEMAT_CFG,
    PVR_OPB_CFG,
    PVR_TA_OPB_END
};

static const uint16_t list_done_code[LIST_DONE_EVENTS] = {
    ASIC_EVT_PVR_OPAQUEDONE,
    ASIC_EVT_PVR_OPAQUEMODDONE,
    ASIC_EVT_PVR_TRANSDONE,
    ASIC_EVT_PVR_TRANSMODDONE,
    ASIC_EVT_PVR_PTDONE
};

static sh4der_band_params_t prm;
static sh4der_band_set_t sets[SH4DER_BAND_MAX_SETS];
static pvr_ptr_t pool_block;
static uint32_t lists_on;
static uint32_t lists_needed;
static uint32_t render_regs_pclip_x;
static uint32_t render_modulo;
static uint32_t bg_plane_z;
static int ready;
static int running;

static uint32_t frame_buffer[2];   /* frame f draws into frame_buffer[f & 1] */
static uint32_t kos_front;         /* KallistiOS's view at start, given back at stop */
static asic_evt_handler_entry_t prev_list[LIST_DONE_EVENTS];
static asic_evt_handler_entry_t prev_render;
/* A vertical blank handler's handle: an int on older KallistiOS, a pointer on newer. */
static __typeof__(vblank_handler_add(NULL, NULL)) vbl_handle;
static int vbl_added;

static int __attribute__((unused)) vbl_ok_int(int h) {
    return h >= 0;
}

static int __attribute__((unused)) vbl_ok_ptr(const void *h) {
    return h != NULL;
}

#define VBL_OK(h) _Generic((h), int: vbl_ok_int, default: vbl_ok_ptr)(h)

/* CPU side. */
static uint32_t g_begun;           /* bands begun */
static uint32_t lists_closed;      /* lists ended in the band being sent */
static int band_failed;            /* the band's begin timed out: it sends nothing */
static int sq_held;

/* Written in the handlers (and, before the TA starts on it, by the CPU). */
static volatile uint32_t g_listed;
static volatile uint32_t g_started;
static volatile uint32_t g_rendered;
static volatile uint32_t ta_busy;
static volatile uint32_t isp_busy;
static volatile uint32_t lists_seen;
static volatile uint32_t fill_set;
static volatile uint32_t set_busy[SH4DER_BAND_MAX_SETS];
static volatile uint32_t flip_pending;
static volatile uint32_t flip_fb;
static volatile uint32_t shown_fb;
static volatile uint32_t vbl_count;
static volatile uint32_t last_flip_vbl;
static uint64_t render_start_ns;
static uint64_t ta_start_ns;
static sh4der_band_stats_t st;

static uint32_t float_bits(float f) {
    union {
        float f;
        uint32_t u;
    } v;

    v.f = f;
    return v.u;
}

/* ---- the handlers ---- */

/* Starts the oldest listed band's render if the PVR is idle and, for a frame's first band, its
   frame buffer is off the screen. Interrupt context only. */
static void render_next(void) {
    uint32_t g;
    uint32_t band;
    uint32_t fb;
    const sh4der_band_set_t *s;

    if (isp_busy || g_started == g_listed)
        return;
    g = g_started;
    band = g % prm.bands;
    fb = frame_buffer[(g / prm.bands) & 1u];
    if (band == 0u && fb == shown_fb)
        return;
    s = &sets[sh4der_band_set_of(&prm, g)];
    PVR_SET(PVR_ISP_TILEMAT_ADDR, s->tile_table);
    PVR_SET(PVR_ISP_VERTBUF_ADDR, s->vertex);
    PVR_SET(PVR_RENDER_ADDR, sh4der_band_render_addr(&prm, fb, band));
    PVR_SET(PVR_BGPLANE_CFG, s->bg_cfg);
    PVR_SET(PVR_BGPLANE_Z, bg_plane_z);
    PVR_SET(PVR_PCLIP_X, render_regs_pclip_x);
    PVR_SET(PVR_PCLIP_Y, (sh4der_band_lines(&prm, band) - 1u) << 16);
    PVR_SET(PVR_RENDER_MODULO, render_modulo);
    PVR_SET(PVR_ISP_START, PVR_ISP_START_GO);
    isp_busy = 1u;
    g_started = g + 1u;
    render_start_ns = timer_ns_gettime64();
}

/* The band's last list is in: note what it used of its set, mark it listed. */
static void band_listed(void) {
    const sh4der_band_set_t *s = &sets[fill_set];
    const uint32_t vtx_used = PVR_GET(PVR_TA_VERTBUF_POS) - s->vertex;
    const uint32_t opb_pos = PVR_GET(PVR_TA_OPB_POS) << 2;
    const uint32_t opb_first = s->opb + s->opb_bytes;
    const uint32_t opb_used = opb_pos > opb_first ? opb_pos - opb_first : 0u;

    if (vtx_used > st.vertex_used_max)
        st.vertex_used_max = vtx_used;
    if (opb_used > st.opb_overflow_max)
        st.opb_overflow_max = opb_used;
    ta_busy = 0u;
    g_listed = g_listed + 1u;
    st.bands_listed++;
    st.ta_ns += timer_ns_gettime64() - ta_start_ns;
    render_next();
}

static void list_done_evt(uint32_t code, void *data) {
    (void)code;
    (void)data;
    if (!ta_busy) {
        st.stray_events++;
        return;
    }
    lists_seen = lists_seen + 1u;
    if (lists_seen == lists_needed)
        band_listed();
}

static void render_done_evt(uint32_t code, void *data) {
    uint32_t g;

    (void)code;
    (void)data;
    if (!isp_busy) {
        st.stray_events++;
        return;
    }
    isp_busy = 0u;
    g = g_rendered;
    st.render_ns += timer_ns_gettime64() - render_start_ns;
    st.bands_rendered++;
    set_busy[sh4der_band_set_of(&prm, g)] = 0u;
    if (g % prm.bands == prm.bands - 1u) {
        flip_fb = frame_buffer[(g / prm.bands) & 1u];
        flip_pending = 1u;
    }
    g_rendered = g + 1u;
    render_next();
}

static void vblank_evt(uint32_t code, void *data) {
    (void)code;
    (void)data;
    vbl_count = vbl_count + 1u;
    if (flip_pending && vbl_count - last_flip_vbl >= prm.vblanks_per_frame) {
        const uint64_t now = timer_ns_gettime64();

        vid_set_start(flip_fb);
        shown_fb = flip_fb;
        flip_pending = 0u;
        last_flip_vbl = vbl_count;
        if (!st.frames_shown)
            st.flip_first_ns = now;
        else if (now - st.flip_last_ns > st.flip_gap_max_ns)
            st.flip_gap_max_ns = now - st.flip_last_ns;
        st.flip_last_ns = now;
        st.frames_shown++;
    }
    render_next();
}

/* ---- set-up ---- */

/* The 32-bit area offset of a frame buffer pointer from pvr_get_front_buffer and
   pvr_get_back_buffer, which give twice the offset past PVR_RAM_BASE. */
static uint32_t fb_offset(pvr_ptr_t p) {
    return (uint32_t)(((uintptr_t)p - PVR_RAM_BASE) / 2u);
}

static void write_bg_vertex(volatile uint32_t *w, float x, float y) {
    w[0] = float_bits(x);
    w[1] = float_bits(y);
    w[2] = float_bits(BG_VERTEX_Z);
    w[3] = prm.bg_argb;
}

/* The background polygon: three corners of the band's rectangle, the fourth implied. */
static void write_bg(const sh4der_band_set_t *s) {
    volatile uint32_t *w = VRAM32(s->bg);
    const float right = (float)prm.screen_w;
    const float bottom = (float)(sh4der_band_rows(&prm) * SH4DER_BAND_TILE);

    w[0] = BG_ISP_WORD;
    w[1] = BG_TSP_WORD;
    w[2] = 0u;
    write_bg_vertex(&w[3], 0.0f, bottom);
    write_bg_vertex(&w[7], 0.0f, 0.0f);
    write_bg_vertex(&w[11], right, bottom);
}

static void write_tile_table(const sh4der_band_set_t *s) {
    const uint32_t entries = 1u + sh4der_band_tiles_x(&prm) * sh4der_band_rows(&prm);
    volatile uint32_t *head = VRAM32(s->tile_table - SH4DER_BAND_TM_HEADER);
    volatile uint32_t *w = VRAM32(s->tile_table);
    uint32_t k;
    uint32_t i;

    for (i = 0u; i < SH4DER_BAND_TM_HEADER / 4u; i++)
        head[i] = 0u;
    for (k = 0u; k < entries; k++)
        for (i = 0u; i < SH4DER_BAND_TM_WORDS; i++)
            w[k * SH4DER_BAND_TM_WORDS + i] = sh4der_band_table_word(&prm, s, k, i);
}

static uint32_t bit_count(uint32_t m) {
    uint32_t n = 0u;

    while (m) {
        n += m & 1u;
        m >>= 1;
    }
    return n;
}

int sh4der_band_init(const sh4der_band_params_t *p) {
    pvr_ptr_t probe;
    uint32_t x0;
    uint32_t first;
    uint32_t span;
    uint32_t s;

    if (ready || !sh4der_band_params_ok(p))
        return -1;
    shz_memcpy(&prm, p, sizeof prm);
    probe = pvr_mem_malloc(32u);
    if (!probe)
        return -1;
    x0 = (uint32_t)((uintptr_t)probe - PVR_RAM_INT_BASE);
    pvr_mem_free(probe);
    first = sh4der_band_align(sh4der_band_bank0_offset(x0), SH4DER_BAND_PARAM_ALIGN);
    span = sh4der_band_span64(&prm);
    if (2u * first + span > PVR_RAM_SIZE)
        return -1;
    pool_block = pvr_mem_malloc(2u * first - x0 + span);
    if (!pool_block)
        return -1;
    if ((uint32_t)((uintptr_t)pool_block - PVR_RAM_INT_BASE) != x0) {
        pvr_mem_free(pool_block);
        pool_block = NULL;
        return -1;
    }
    for (s = 0u; s < prm.sets; s++) {
        sh4der_band_set_layout(&prm, sh4der_band_set_base(&prm, first, s), &sets[s]);
        write_tile_table(&sets[s]);
        write_bg(&sets[s]);
    }
    lists_on = sh4der_band_lists_on(&prm);
    lists_needed = bit_count(lists_on);
    render_regs_pclip_x = (prm.screen_w - 1u) << 16;
    render_modulo = prm.screen_w * prm.bytes_per_px / 8u;
    bg_plane_z = float_bits(BG_PLANE_Z);
    ready = 1;
    return 0;
}

void sh4der_band_free(void) {
    if (!ready || running)
        return;
    pvr_mem_free(pool_block);
    pool_block = NULL;
    ready = 0;
}

int sh4der_band_start(void) {
    uint32_t back;
    uint32_t i;
    int old;

    if (!ready || running)
        return -1;
    vid_waitvbl();
    kos_front = PVR_GET(PVR_FB_ADDR) & (PVR_RAM_SIZE - 1u);
    back = fb_offset(pvr_get_back_buffer());
    if (back == kos_front)
        back = kos_front ^ SH4DER_BAND_BANK;
    frame_buffer[0] = back;
    frame_buffer[1] = kos_front;
    g_begun = 0u;
    g_listed = 0u;
    g_started = 0u;
    g_rendered = 0u;
    ta_busy = 0u;
    isp_busy = 0u;
    flip_pending = 0u;
    shown_fb = kos_front;
    for (i = 0u; i < SH4DER_BAND_MAX_SETS; i++)
        set_busy[i] = 0u;
    band_failed = 0;
    old = irq_disable();
    for (i = 0u; i < LIST_DONE_EVENTS; i++)
        prev_list[i] = asic_evt_set_handler(list_done_code[i], list_done_evt, NULL);
    prev_render = asic_evt_set_handler(ASIC_EVT_PVR_RENDERDONE_TSP, render_done_evt, NULL);
    last_flip_vbl = vbl_count;
    irq_restore(old);
    vbl_handle = vblank_handler_add(vblank_evt, NULL);
    vbl_added = VBL_OK(vbl_handle);
    running = 1;
    return vbl_added ? 0 : -1;
}

/* Polls `flag` until it reads 0; 0 done, -1 after SH4DER_BAND_WAIT_US (counted). */
static int wait_clear(const volatile uint32_t *flag) {
    const uint64_t t0 = timer_us_gettime64();

    while (*flag)
        if (timer_us_gettime64() - t0 > SH4DER_BAND_WAIT_US) {
            st.timeouts++;
            return -1;
        }
    return 0;
}

/* 1 while a band begun has not rendered or a finished frame is not yet on screen. */
static uint32_t pvr_busy(void) {
    return g_rendered != g_begun || flip_pending;
}

int sh4der_band_wait_idle(void) {
    const uint64_t t0 = timer_us_gettime64();

    while (pvr_busy())
        if (timer_us_gettime64() - t0 > SH4DER_BAND_WAIT_US) {
            st.timeouts++;
            return -1;
        }
    return 0;
}

int sh4der_band_stop(void) {
    const int r = running ? sh4der_band_wait_idle() : -1;
    uint32_t i;
    int old;

    if (!running)
        return -1;
    if (vbl_added)
        vblank_handler_remove(vbl_handle);
    vbl_added = 0;
    old = irq_disable();
    for (i = 0u; i < LIST_DONE_EVENTS; i++)
        asic_evt_set_handler(list_done_code[i], prev_list[i].hdl, prev_list[i].data);
    asic_evt_set_handler(ASIC_EVT_PVR_RENDERDONE_TSP, prev_render.hdl, prev_render.data);
    pvr_sync_reg_buffer();
    vid_set_start(kos_front);
    irq_restore(old);
    running = 0;
    return r;
}

/* ---- the bands ---- */

static void ta_start(const sh4der_band_set_t *s) {
    uint32_t i;

    for (i = 0u; i < SH4DER_BAND_TA_REGS; i++) {
        PVR_SET(ta_reg[i], s->ta[i]);
        if (i == SH4DER_BAND_TA_ALLOC) {
            PVR_SET(PVR_TA_INIT, PVR_TA_INIT_GO);
            (void)PVR_GET(PVR_TA_INIT);
        }
    }
}

uint32_t sh4der_band_begin(uint32_t band) {
    const uint32_t s = sh4der_band_set_of(&prm, g_begun);
    const uint64_t t0 = timer_ns_gettime64();

    (void)band;
    band_failed = !running || wait_clear(&set_busy[s]) || wait_clear(&ta_busy);
    st.set_wait_ns += timer_ns_gettime64() - t0;
    if (band_failed)
        return 0xffffffffu;
    lists_closed = 0u;
    lists_seen = 0u;
    fill_set = s;
    set_busy[s] = 1u;
    ta_busy = 1u;
    ta_start_ns = timer_ns_gettime64();
    ta_start(&sets[s]);
    g_begun++;
    st.bands_begun++;
    pvr_dr_addr = (uint32_t)(uintptr_t)sq_lock((void *)PVR_TA_INPUT);
    sq_held = 1;
    return pvr_dr_addr;
}

/* One 32-byte block of eight words out through the store queue at sq. */
static uint32_t sq_put(uint32_t sq, uint32_t w0) {
    volatile uint32_t *d;
    uint32_t i;

    sq ^= 32u;
    d = (volatile uint32_t *)(uintptr_t)sq;
    d[0] = w0;
    for (i = 1u; i < 8u; i++)
        d[i] = 0u;
    pvr_dr_commit((void *)(uintptr_t)sq);
    return sq;
}

uint32_t sh4der_band_list_end(uint32_t sq, pvr_list_t list) {
    const uint32_t bit = 1u << (uint32_t)list;

    if (band_failed || !(lists_on & bit) || (lists_closed & bit))
        return sq;
    sq = sq_put(sq, ((uint32_t)list << 24) | BLANK_HDR_CMD);
    sq = sq_put(sq, 0u);
    lists_closed |= bit;
    return sq;
}

void sh4der_band_end(uint32_t sq) {
    uint32_t i;

    if (band_failed)
        return;
    for (i = 0u; i < SH4DER_BAND_LISTS; i++)
        sq = sh4der_band_list_end(sq, (pvr_list_t)i);
    pvr_dr_addr = sq;
    if (sq_held)
        sq_unlock();
    sq_held = 0;
}

float sh4der_band_top(uint32_t band) {
    return (float)sh4der_band_top_line(&prm, band);
}

void sh4der_band_stats(sh4der_band_stats_t *out) {
    const int old = irq_disable();

    shz_memcpy(out, &st, sizeof st);
    irq_restore(old);
}

void sh4der_band_stats_reset(void) {
    static const sh4der_band_stats_t zero;
    const int old = irq_disable();

    shz_memcpy(&st, &zero, sizeof st);
    irq_restore(old);
}

void sh4der_band_frame_buffers(uint32_t fb[2]) {
    fb[0] = frame_buffer[0];
    fb[1] = frame_buffer[1];
}

const sh4der_band_set_t *sh4der_band_set_info(uint32_t s) {
    return ready && s < prm.sets ? &sets[s] : NULL;
}

#endif /* _arch_dreamcast */
