/* SH4DER-PVR: the network loader. See tools/netload/sh4der_netload.h.
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
   Wiki: wiki/methods/network-test-kit.md */

#ifdef _arch_dreamcast

#include <kos.h>
#include <dc/biosfont.h>
#include <dc/dcload.h>
#include <dc/video.h>
#include <dc/fs_dcload.h>
#include <arch/exec.h>
#include <arch/timer.h>
#include <kos/mutex.h>
#include <kos/net.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sh4zam/shz_sh4zam.h>

#include "sh4der_netload.h"
#include "sh4der_pvrx.h"

#define HEADER_BYTES   24u
#define POLL_MS        2
#define IMAGE_MAX      (12u * 1024u * 1024u)
#define GUARD_BYTES    32u
#define GUARD_WORD     0x5d5aa5d5u
#define CRC_POLY       0xedb88320u
#define CRC_TABLE_SIZE 256u
#define LOG_MAX        96u
#define STEP_X         16u   /* where the start-up steps are drawn on screen, in pixels */
#define STEP_Y0        48u
#define SCREEN_W       640u
#define STATE_MAX      160u
#define SHOT_NAME_MAX  64u
#define SHOT_PATH_MAX  192u
#define SHOT_LINE_MAX  (SHOT_PATH_MAX + 64u)   /* a line about one shot file */
#define SHOT_TIMEOUT_US 200000u   /* the framebuffer copy may take this long */
#define SHOT_BURST     32u        /* screenshot packets sent before the loader rests */
#define SHOT_REST_MS   1
#define SHOT_PIECE     4096u      /* bytes of a shot file written by one dcload call */

/* The display's framebuffer: where it starts, its size and its pixel format. */
#define FB_R_CTRL      REG(0xa05f8044u)
#define FB_R_SOF1      REG(0xa05f8050u)
#define FB_R_SIZE      REG(0xa05f805cu)
#define FB_DEPTH(c)    (((c) >> 2) & 3u)
#define FB_DEPTH_565   1u
#define FB_DEPTH_0888  3u
#define PIXEL_565      2u            /* bytes per pixel of each display mode a shot accepts */
#define PIXEL_0888     4u
#define FB_FIELD(s, n) (((s) >> (10u * (n))) & 0x3ffu)
#define VRAM_32        0xa5000000u   /* video memory through its 32-bit (linear) area */

/* The DMA state a program can leave behind across a jump. */
#define REG(a)         (*(volatile uint32_t *)(uintptr_t)(a))
#define DMAC_CHCR(n)   REG(0xffa0000cu + 0x10u * (n))
#define DMAC_TCR(n)    REG(0xffa00008u + 0x10u * (n))
#define DMAC_DMAOR     REG(0xffa00040u)
#define SB_C2DST       REG(0xa05f6808u)   /* channel 2's TA-side start */
#define SB_ISTNRM      REG(0xa05f6900u)
#define SB_IML2NRM     REG(0xa05f6910u)
#define SB_IML4NRM     REG(0xa05f6920u)
#define SB_IML6NRM     REG(0xa05f6930u)
#define SB_PDEN        REG(0xa05f7c14u)   /* PVR DMA */
#define SB_PDST        REG(0xa05f7c18u)
#define CHCR_TE        (1u << 1)
/* DMAOR as the BIOS leaves it, which KallistiOS takes for granted on a Dreamcast: DDT on,
   priority channel 2 first, every channel on, no stop flag. */
#define DMAOR_BIOS     0x8201u
/* The ends a copy raises: PVR DMA (bit 11), G2 DMA 0 to 3 (bits 15 to 18), channel 2 (bit 19). */
#define ISTNRM_DMA_ENDS ((1u << 11) | (0xfu << 15) | (1u << 19))

/* The network drivers' start and stop. KallistiOS runs them itself only with INIT_NET, which
   a loader build leaves out so that each step can be marked. */
extern void eth_init(void);
extern void eth_shutdown(void);

typedef struct {
    uint32_t magic;
    uint32_t type;
    uint32_t id;
    uint32_t a;
    uint32_t b;
    uint32_t pad;
    uint8_t payload[SH4DER_NETLOAD_CHUNK];
} __attribute__((aligned(32))) packet_t;

static uint32_t crc_table[CRC_TABLE_SIZE];
static int sock = -1;
static struct sockaddr_in pc __attribute__((aligned(8)));   /* cleared 8 bytes at a time */
static int pc_known;
static int pc_said_hello;      /* the PC named its address and port: dcload's is not used again */
static packet_t rx;            /* one received packet; only the listening thread uses it */
static mutex_t lock = MUTEX_INITIALIZER;   /* guards the image and its state */
static mutex_t pc_lock = MUTEX_INITIALIZER;   /* guards pc, pc_known and pc_said_hello */
static uint8_t *image;
static uint8_t *got;           /* one byte per chunk: 1 once received */
static uint32_t send_id;
static uint32_t total;
static uint32_t want_crc;
static uint32_t chunks;
static uint32_t chunks_got;
static uint64_t last_ms;       /* when the current send last sent a packet */
static volatile int ready;
static volatile int stopping;  /* the network is going down: the thread leaves it alone */
static uint32_t step_row;
static sh4der_netload_cleanup_t cleanup_fn;
static packet_t shot_tx;       /* one screenshot packet; only the program's own thread uses it */
static uint16_t *shot_buf;     /* the framebuffer copy, taken on the first shot and kept */
static uint32_t shot_cap;
static uint32_t shot_count;
static const char *shot_prefix;  /* set: shots go to files with this path prefix, not UDP */
static uint32_t shot_pixel;      /* bytes per pixel of the last shot: PIXEL_565 or PIXEL_0888 */

static void crc_init(void) {
    uint32_t i;
    uint32_t k;

    for (i = 0u; i < CRC_TABLE_SIZE; i++) {
        uint32_t c = i;

        for (k = 0u; k < 8u; k++)
            c = (c & 1u) ? (c >> 1) ^ CRC_POLY : c >> 1;
        crc_table[i] = c;
    }
}

static uint32_t crc32(const uint8_t *p, uint32_t n) {
    uint32_t c = 0xffffffffu;
    uint32_t i;

    for (i = 0u; i < n; i++)
        c = crc_table[(c ^ p[i]) & 0xffu] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

/* The PC to send to, copied under its lock: the listening thread may change it at any time.
   1 when there is one. */
static int pc_get(struct sockaddr_in *to) {
    int known;

    mutex_lock(&pc_lock);
    *to = pc;
    known = pc_known;
    mutex_unlock(&pc_lock);
    return known;
}

/* Where lines and shots go from now on: `from` at `port`. `hello`: the PC tool named it. */
static void pc_set(const struct sockaddr_in *from, uint16_t port, int hello) {
    mutex_lock(&pc_lock);
    if (hello || !pc_said_hello) {
        pc = *from;
        pc.sin_port = htons(port);
        pc_known = 1;
        pc_said_hello |= hello;
    }
    mutex_unlock(&pc_lock);
}

static void log_line(const char *line) {
    struct sockaddr_in to __attribute__((aligned(8)));

    if (sock >= 0 && pc_get(&to))
        sendto(sock, line, strlen(line), 0, (const struct sockaddr *)&to, sizeof to);
}

static void reply(const struct sockaddr_in *to, uint32_t type, uint32_t a, uint32_t b) {
    uint32_t r[HEADER_BYTES / 4u] __attribute__((aligned(8)));

    r[0] = SH4DER_NETLOAD_MAGIC;
    r[1] = type;
    r[2] = send_id;
    r[3] = a;
    r[4] = b;
    r[5] = 0u;
    sendto(sock, r, HEADER_BYTES, 0, (const struct sockaddr *)to, sizeof *to);
}

static uint32_t *guard_at(void) {
    return (uint32_t *)(void *)(image + ((total + 3u) & ~3u));
}

static int guard_ok(void) {
    return *guard_at() == GUARD_WORD;
}

/* Throws the image away; the loader keeps listening for the next send. */
static void image_free(void) {
    free(image);
    free(got);
    image = NULL;
    got = NULL;
    ready = 0;
    send_id = 0u;
}

static void on_begin(const packet_t *p, const struct sockaddr_in *from) {
    char line[LOG_MAX];
    uint32_t n;

    if (image && p->id == send_id) {
        reply(from, SH4DER_NETLOAD_ACK_BEGIN, total, want_crc);
        return;
    }
    image_free();
    if (p->id == 0u || p->a == 0u || p->a > IMAGE_MAX)
        return;
    n = (p->a + SH4DER_NETLOAD_CHUNK - 1u) / SH4DER_NETLOAD_CHUNK;
    image = memalign(32, ((p->a + 3u) & ~3u) + GUARD_BYTES);
    got = calloc(n, 1u);
    if (!image || !got) {
        image_free();
        log_line("netload: no room for the image");
        return;
    }
    send_id = p->id;
    total = p->a;
    want_crc = p->b;
    chunks = n;
    chunks_got = 0u;
    *guard_at() = GUARD_WORD;
    snprintf(line, sizeof line, "netload: image %u bytes at %08x..%08x",
             (unsigned)total, (unsigned)(uintptr_t)image, (unsigned)(uintptr_t)guard_at());
    log_line(line);
    reply(from, SH4DER_NETLOAD_ACK_BEGIN, total, want_crc);
}

static void on_data(const packet_t *p, uint32_t len, const struct sockaddr_in *from) {
    const uint32_t n = len > HEADER_BYTES ? len - HEADER_BYTES : 0u;
    const uint32_t at = p->a * SH4DER_NETLOAD_CHUNK;

    if (!image || ready || p->id != send_id || p->a >= chunks)
        return;
    if (n > SH4DER_NETLOAD_CHUNK || at + n > total)
        return;
    if (!got[p->a]) {
        if (n == SH4DER_NETLOAD_CHUNK) {
            shz_memcpy1(image + at, p->payload, n);   /* any alignment; never calls libc */
        } else {
            uint32_t i;

            for (i = 0u; i < n; i++)
                image[at + i] = p->payload[i];
        }
        got[p->a] = 1u;
        chunks_got++;
    }
    if (!guard_ok()) {
        log_line("netload: the word after the image was overwritten; image dropped");
        image_free();
        return;
    }
    reply(from, SH4DER_NETLOAD_ACK_DATA, p->a, chunks_got);
}

static void on_end(const packet_t *p, const struct sockaddr_in *from) {
    uint32_t state = SH4DER_NETLOAD_NOT_WHOLE;

    if (ready && p->id == send_id) {
        state = SH4DER_NETLOAD_WHOLE;
    } else if (image && p->id == send_id && chunks_got == chunks) {
        if (guard_ok() && crc32(image, total) == want_crc) {
            state = SH4DER_NETLOAD_WHOLE;
            ready = 1;
        } else {
            state = SH4DER_NETLOAD_BAD_CRC;
            image_free();
        }
    }
    reply(from, SH4DER_NETLOAD_STATUS, state, chunks_got);
}

static void handle(const packet_t *p, uint32_t len, const struct sockaddr_in *from) {
    if (len < HEADER_BYTES || p->magic != SH4DER_NETLOAD_MAGIC)
        return;
    if (p->type == SH4DER_NETLOAD_HELLO) {
        pc_set(from, p->a ? (uint16_t)p->a : (uint16_t)SH4DER_NETLOAD_LOG_PORT, 1);
        return;
    }
    pc_set(from, (uint16_t)SH4DER_NETLOAD_LOG_PORT, 0);
    mutex_lock(&lock);
    if (p->type == SH4DER_NETLOAD_BEGIN)
        on_begin(p, from);
    else if (p->type == SH4DER_NETLOAD_DATA)
        on_data(p, len, from);
    else if (p->type == SH4DER_NETLOAD_END)
        on_end(p, from);
    if (send_id != 0u && p->id == send_id)
        last_ms = timer_ms_gettime64();
    mutex_unlock(&lock);
}

/* A send that went quiet part-way is thrown away, so the next send starts clean. */
static void drop_stale(void) {
    mutex_lock(&lock);
    if (image && !ready && timer_ms_gettime64() - last_ms > SH4DER_NETLOAD_TIMEOUT_MS) {
        image_free();
        log_line("netload: send stopped part-way; partial image dropped");
    }
    mutex_unlock(&lock);
}

static void *listen_thread(void *unused) {
    (void)unused;
    for (;;) {
        struct sockaddr_in from __attribute__((aligned(8)));
        socklen_t flen = sizeof from;
        ssize_t n = 0;

        if (!stopping)
            n = recvfrom(sock, &rx, sizeof rx, 0, (struct sockaddr *)&from, &flen);

        if (n > 0) {
            handle(&rx, (uint32_t)n, &from);
        } else {
            if (!stopping)
                drop_stale();
            thd_sleep(POLL_MS);
        }
    }
    return NULL;
}

/* The DMA registers in two lines of text. */
static void dma_state(char *a, char *b, size_t n) {
    snprintf(a, n, "DMAOR %04x CHCR1 %08x CHCR2 %08x CHCR3 %08x TCR2 %x",
             (unsigned)DMAC_DMAOR, (unsigned)DMAC_CHCR(1u), (unsigned)DMAC_CHCR(2u),
             (unsigned)DMAC_CHCR(3u), (unsigned)DMAC_TCR(2u));
    snprintf(b, n, "C2DST %x PDEN %x PDST %x ISTNRM %08x IML2 %08x IML4 %08x IML6 %08x",
             (unsigned)SB_C2DST, (unsigned)SB_PDEN, (unsigned)SB_PDST, (unsigned)SB_ISTNRM,
             (unsigned)SB_IML2NRM, (unsigned)SB_IML4NRM, (unsigned)SB_IML6NRM);
}

/* Every copy stopped and the DMA controller as the BIOS leaves it: channels 1 and 3 off,
   channel 2 off and marked ended (KallistiOS waits with no time limit on a channel that reads
   enabled and not ended), its TA side and PVR DMA stopped, their pending ends cleared. Run with
   interrupts off. */
static void dma_reset(void) {
    DMAC_CHCR(1u) = 0u;
    DMAC_CHCR(3u) = 0u;
    DMAC_CHCR(2u) = CHCR_TE;
    SB_C2DST = 0u;
    SB_PDST = 0u;
    SB_PDEN = 0u;
    /* The SH-4 clears DMAOR's address-error and NMI flags only when they were read as 1 before
       the write, so the register is read first. */
    (void)DMAC_DMAOR;
    DMAC_DMAOR = DMAOR_BIOS;
    SB_ISTNRM = ISTNRM_DMA_ENDS;
}

/* One start-up step, on screen and, while dcload still owns the network adapter, on its
   console. The screen works when no network does. */
static void step(const char *what, int console) {
    char line[LOG_MAX];

    snprintf(line, sizeof line, "netload: %s", what);
    bfont_draw_str(vram_s + (STEP_Y0 + step_row * BFONT_HEIGHT) * SCREEN_W + STEP_X,
                   SCREEN_W, true, line);
    step_row++;
    if (console) {
        printf("%s\n", line);
        fflush(stdout);
    }
}

void sh4der_netload_mark(const char *what) {
    step(what, 1);
}

void sh4der_netload_dma_log(const char *what) {
    char line[STATE_MAX];
    char a[STATE_MAX];
    char b[STATE_MAX];

    dma_state(a, b, sizeof a);
    snprintf(line, sizeof line, "netload: %s", what);
    sh4der_netload_log(line);
    sh4der_netload_log(a);
    sh4der_netload_log(b);
}

/* What the program before this one left, then the reset; on screen and on dcload's console. */
static void dma_start_clean(void) {
    char a[STATE_MAX];
    char b[STATE_MAX];
    int old;

    dma_state(a, b, sizeof a);
    step("DMA as found:", 1);
    step(a, 1);
    step(b, 1);
    old = irq_disable();
    dma_reset();
    irq_restore(old);
    dma_state(a, b, sizeof a);
    step("DMA after the reset:", 1);
    step(a, 1);
    step(b, 1);
}

/* Brings the network up the way KallistiOS's INIT_NET does, marking each step. */
static int net_bring_up(void) {
    uint32_t my_ip = 0u;

    if (dcload_type == DCLOAD_TYPE_IP) {
        uint32_t ip;
        uint32_t port;

        my_ip = dcload_gethostinfo(&ip, &port);
        /* The listening thread has not started yet, so pc needs no lock here. */
        shz_memset8(&pc, 0u, 16u);
        pc.sin_family = AF_INET;
        pc.sin_port = htons(SH4DER_NETLOAD_LOG_PORT);
        pc.sin_addr.s_addr = htonl(ip);
        pc_known = 1;
        step("dcload gave the addresses; starting the network adapter", 1);
        dbgio_disable();     /* dcload's console shares the adapter: off until KallistiOS has it */
    }
    eth_init();
    step("adapter driver started; starting the network (waits for the link)", 0);
    if (net_init(my_ip) < 0) {
        step("network start failed; dcload console only, no loader", 0);
        if (dcload_type == DCLOAD_TYPE_IP)
            dbgio_enable();
        return 0;
    }
    step("network up; moving the dcload console onto it", 0);
    if (dcload_type == DCLOAD_TYPE_IP && dcload_syscall_net_init() == 0)
        dbgio_enable();
    step("console moved; loader listening", 1);
    return 1;
}

/* Hands the network adapter back to dcload, before a new program starts. */
static void net_take_down(void) {
    stopping = 1;
    thd_sleep(4 * POLL_MS);
    dcload_syscall_net_shutdown();
    if (sock >= 0)
        close(sock);
    sock = -1;
    net_shutdown();
    eth_shutdown();
}

int sh4der_netload_start(sh4der_netload_cleanup_t cleanup) {
    struct sockaddr_in me __attribute__((aligned(8)));
    int flags;

    cleanup_fn = cleanup;
    crc_init();
    dma_start_clean();
    if (!net_bring_up())
        return 0;
    sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0)
        return 0;
    shz_memset8(&me, 0u, 16u);
    me.sin_family = AF_INET;
    me.sin_port = htons(SH4DER_NETLOAD_PORT);
    me.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (struct sockaddr *)&me, sizeof me) < 0)
        return 0;
    flags = fcntl(sock, F_GETFL, 0);
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);
    return thd_create(1, listen_thread, NULL) != NULL;
}

int sh4der_netload_ready(void) {
    return ready;
}

void sh4der_netload_poll(void) {
    if (!ready)
        return;
    mutex_lock(&lock);
    if (!ready || !image || !guard_ok() || crc32(image, total) != want_crc) {
        if (ready)
            image_free();
        mutex_unlock(&lock);
        return;
    }
    if (cleanup_fn)
        cleanup_fn();
    net_take_down();
    irq_disable();
    dma_reset();
    arch_exec(image, total);
}

static void shot_send(const struct sockaddr_in *to, uint32_t type, uint32_t a, uint32_t b,
                      const void *payload, uint32_t n) {
    shot_tx.magic = SH4DER_NETLOAD_MAGIC;
    shot_tx.type = type;
    shot_tx.id = shot_count;
    shot_tx.a = a;
    shot_tx.b = b;
    shot_tx.pad = shot_pixel;
    if (n)
        shz_memcpy1(shot_tx.payload, payload, n);   /* any alignment; never calls libc */
    sendto(sock, &shot_tx, HEADER_BYTES + n, 0, (const struct sockaddr *)to, sizeof *to);
}

/* Room for `bytes` of framebuffer, 32-byte aligned; kept for the next shot. */
static int shot_room(uint32_t bytes) {
    if (bytes <= shot_cap)
        return 1;
    free(shot_buf);
    shot_buf = memalign(32, bytes);
    shot_cap = shot_buf ? bytes : 0u;
    return shot_buf != NULL;
}

void sh4der_netshot_files(const char *prefix) {
    shot_prefix = prefix;
}

/* Bytes per pixel of the display mode, 0 when a shot does not accept it. */
static uint32_t shot_pixel_bytes(void) {
    const uint32_t depth = FB_DEPTH(FB_R_CTRL);

    if (depth == FB_DEPTH_565)
        return PIXEL_565;
    if (depth == FB_DEPTH_0888)
        return PIXEL_0888;
    return 0u;
}

/* The picture on screen into shot_buf, rows packed: its size in bytes, or 0. Sets its width
   and height in pixels and shot_pixel. */
static uint32_t shot_grab(uint32_t *w, uint32_t *h) {
    const uint32_t size = FB_R_SIZE;
    const uint32_t row_words = FB_FIELD(size, 0u) + 1u;
    const uint32_t rows = FB_FIELD(size, 1u) + 1u;
    const uint32_t stride = row_words + FB_FIELD(size, 2u) - 1u;
    const uint32_t row_bytes = row_words * 4u;
    const uint32_t copy = (stride * 4u * rows + 31u) & ~31u;
    const pvr_ptr_t fb = (pvr_ptr_t)(uintptr_t)(VRAM_32 | FB_R_SOF1);
    uint8_t *px;
    uint32_t y;

    shot_pixel = shot_pixel_bytes();
    if (!shot_pixel) {
        sh4der_netload_log("netshot: the screen is neither RGB565 nor 32-bit; no shot");
        return 0u;
    }
    if (!shot_room(copy)) {
        sh4der_netload_log("netshot: no room for the framebuffer copy");
        return 0u;
    }
    if (sh4der_pvrx_vram_download(shot_buf, fb, copy, SH4DER_PVRX_AREA_32,
                                  SH4DER_PVRX_END_POLL, SHOT_TIMEOUT_US) != 0) {
        sh4der_netload_log("netshot: the framebuffer copy failed");
        return 0u;
    }
    px = (uint8_t *)shot_buf;
    /* Rows packed down in place. shz_memcpy1 copies forward one byte at a time, so it is safe
       with the destination below the source, and it never calls the C library. */
    for (y = 1u; y < rows && stride != row_words; y++)
        shz_memcpy1(px + y * row_bytes, px + y * stride * 4u, row_bytes);
    *w = row_bytes / shot_pixel;
    *h = rows;
    return row_bytes * rows;
}

/* The shot to an open file, SHOT_PIECE bytes in each dcload call. dcload keeps interrupts off
   for the whole of a call, so small pieces let the program's interrupts run between them.
   Returns the bytes written. */
static size_t shot_write(FILE *f, uint32_t bytes) {
    const uint8_t *px = (const uint8_t *)shot_buf;
    size_t put = 0u;

    setvbuf(f, NULL, _IONBF, 0u);
    while (put < bytes) {
        const size_t left = bytes - put;
        const size_t piece = left < SHOT_PIECE ? left : SHOT_PIECE;
        const size_t done = fwrite(px + put, 1u, piece, f);

        put += done;
        if (done != piece) {
            break;
        }
    }
    return put;
}

/* The shot as <prefix><name>.raw (RGB565) or .raw32 (32-bit) on the PC, through dcload's
   file calls. */
static int shot_file(const char *name, uint32_t bytes) {
    char path[SHOT_PATH_MAX];
    char text[SHOT_LINE_MAX];
    const char *ext = shot_pixel == PIXEL_0888 ? "raw32" : "raw";
    FILE *f;
    size_t put;

    snprintf(path, sizeof path, "%s%s.%s", shot_prefix, name, ext);
    f = fopen(path, "wb");
    if (!f) {
        snprintf(text, sizeof text, "netshot: cannot open %s", path);
        sh4der_netload_log(text);
        return -1;
    }
    put = shot_write(f, bytes);
    fclose(f);
    snprintf(text, sizeof text, "netshot: %s, %u of %u bytes", path, (unsigned)put,
             (unsigned)bytes);
    sh4der_netload_log(text);
    return put == bytes ? 0 : -1;
}

int sh4der_netshot(const char *name) {
    char text[SHOT_NAME_MAX];
    uint32_t w = 0u;
    uint32_t h = 0u;
    const uint32_t bytes = shot_grab(&w, &h);
    const uint32_t chunks = (bytes + SH4DER_NETLOAD_CHUNK - 1u) / SH4DER_NETLOAD_CHUNK;
    const uint8_t *px = (const uint8_t *)shot_buf;
    struct sockaddr_in to __attribute__((aligned(8)));
    uint32_t c;

    if (!bytes)
        return -1;
    if (shot_prefix)
        return shot_file(name, bytes);
    if (sock < 0 || !pc_get(&to)) {
        printf("netshot: no network or no PC; %s not sent\n", name);
        return -1;
    }
    shot_count++;
    snprintf(text, sizeof text, "%s", name);
    shot_send(&to, SH4DER_NETLOAD_SHOT_BEGIN, w | (h << 16), chunks, text,
              strlen(text) + 1u);
    for (c = 0u; c < chunks; c++) {
        const uint32_t at = c * SH4DER_NETLOAD_CHUNK;
        const uint32_t left = bytes - at;

        shot_send(&to, SH4DER_NETLOAD_SHOT_DATA, c, chunks, px + at,
                  left < SH4DER_NETLOAD_CHUNK ? left : SH4DER_NETLOAD_CHUNK);
        if ((c + 1u) % SHOT_BURST == 0u)
            thd_sleep(SHOT_REST_MS);
    }
    shot_send(&to, SH4DER_NETLOAD_SHOT_END, chunks, 0u, NULL, 0u);
    snprintf(text, sizeof text, "netshot: %s sent, %u chunks", name, (unsigned)chunks);
    sh4der_netload_log(text);
    return 0;
}

void sh4der_netload_log(const char *line) {
    printf("%s\n", line);
    fflush(stdout);
    log_line(line);
}

#endif /* _arch_dreamcast */
