/* SH4DER-PVR spike: the CPU, the tile accelerator and the PVR working on a frame at once.
   demo/apexframe/apexframe.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths

   The test map is loaded from the PC at start (TEST_MAP_DIR, given to build.py; the data is
   never part of this repository), cut into batches of at most BATCH_MAX vertices, and each
   batch baked once as a KOSMOS Maths mesh (ksma_mesh.h, strip-ordered form). Every frame the
   camera circles the map, the batches whose box is in view are sorted nearest first, and each
   is drawn by ksma_mesh_draw, which transforms its vertices and sends them to the TA through
   the store queues in one pass. The PVR culls the back faces.

   The program runs these ways of drawing the same frames, one after the other:
     serial    KallistiOS's two whole-frame parameter sets. Each frame starts once the last
               frame's render is done, so the CPU and the PVR take turns.
     overlap   The same sets. Each frame starts as soon as the PVR has taken the last one, so
               the CPU builds frame N+1 while the PVR draws frame N.
     bands     sh4der_band.h: three bands of the screen, two parameter sets used in turn, the
               CPU building band b+1 while the PVR draws band b. Run with the map drawn 1, 2,
               3 ... times in the same frame (COPIES_MAX), to raise the polygon count until a
               limit is reached.
   The extra copies of the map are drawn at the same depth as the first: the PVR sets up and
   depth-tests every copy's triangles, and shows the first. The blended list is drawn once.

   A dense scene is built on the console from the one small map: APEX_INSTANCES copies of it
   side by side (up to 16, four to a row), each drawn with its own view matrix, so no large
   file is read over dcload.

   The sweep raises the vertex count in steps and says whether each step holds 30 fps. With
   APEX_REUSE it runs a second time with the far batches replayed: their vertices are
   transformed and lit into RAM once every APEX_REUSE frames, one group a frame, and DMA
   channel 2 (sh4der_apexfeed.h) sends them to the TA on the frames between, while the CPU
   refreshes the next group. The near batches go fresh through the store queue every frame.

   For each run the program prints one line through dcload: the CPU's time a frame (cull and
   send, waits left out), its time waiting for the PVR, the PVR's render time, the time from
   one frame on screen to the next, the triangles and vertices sent, and the TA's error events.
   It writes a picture of one fixed view for serial, overlap and bands through dcload
   (sh4der_netshot_files), then shuts everything down and returns, so dcload takes the console
   back. */

#include <kos.h>
#include <kos/cache.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_xform.h>
#include <ksma_mesh.h>
#include <ksma_mesh_lit.h>
#include <ksma_light2_pass.h>
#include <ksma_mesh_ram_lit.h>

#include "sh4der_reset.h"
#include "sh4der_pvrx.h"
#include "sh4der_sqsend.h"
#include "sh4der_band.h"
#include "sh4der_netload.h"
#include "sh4der_apexfeed.h"

#ifndef TEST_MAP_DIR
#error "give the test map's folder: build.py --map-dir"
#endif
#define MAP_TEXT(x)   #x
#define MAP_STRING(x) MAP_TEXT(x)
#ifndef APEX_TAG
#define APEX_TAG      untagged
#endif

/* Build options (build.py). */
#ifndef APEX_COPIES_MAX
#define APEX_COPIES_MAX   6u           /* the band runs draw the map 1 .. this many times */
#endif
#ifndef APEX_LIT
#define APEX_LIT          0            /* LIT_ values: how every vertex is lit, every frame */
#endif
#define LIT_NONE          0            /* the baked colours */
#define LIT_SEND          1            /* ksma_mesh_send_lit; clipped meshes by the pass */
#define LIT_PASS          2            /* ksma_light2_pass on the records, then ksma_mesh_draw */
#define LIT_KERNEL        3            /* ksma_meshr_lit_send_ta from a baked lit stream */
#ifndef APEX_SWEEP_FIRST
#define APEX_SWEEP_FIRST  0u           /* 0: the copies runs; else the sweep's first vertex count */
#endif
#ifndef APEX_SWEEP_STEP
#define APEX_SWEEP_STEP   10000u
#endif
#ifndef APEX_SWEEP_COUNT
#define APEX_SWEEP_COUNT  8u
#endif
#ifndef APEX_BANDS_ONLY
#define APEX_BANDS_ONLY   0            /* 1: skip the KallistiOS runs, only load there */
#endif
#ifndef APEX_KOS_ONLY
#define APEX_KOS_ONLY     0            /* 1: skip the band runs */
#endif
#ifndef APEX_INSTANCES
#define APEX_INSTANCES    1u           /* copies of the map side by side, INST_COLUMNS a row */
#endif
#define INST_MAX          16u
#define INST_COLUMNS      (APEX_INSTANCES > 4u ? 4u : 2u)
#ifndef APEX_REUSE
#define APEX_REUSE        0u           /* far batches: refreshed one group a frame, this many
                                          groups, replayed by DMA; 0 sends every batch fresh */
#endif
#ifndef APEX_REUSE_NEAR_PCT
#define APEX_REUSE_NEAR_PCT 35u        /* the nearest share of the scene's vertices sent fresh */
#endif
#ifndef REUSE_ARENA_KB
#define REUSE_ARENA_KB    1536u        /* the RAM records of one group, in KB */
#endif
#ifndef APEX_UV16
#define APEX_UV16         0            /* 1: the lit kernel's vertices carry 16-bit U and V */
#endif
#ifndef APEX_KOS_BIN
#define APEX_KOS_BIN      16u          /* words in a tile bin of KallistiOS's opaque list */
#endif
#ifndef APEX_BAND_BIN
#define APEX_BAND_BIN     32u          /* words in a tile bin of the band sets' opaque list */
#endif
#if APEX_REUSE && APEX_LIT != LIT_KERNEL
#error "the DMA replay (APEX_REUSE) needs the lit kernel (APEX_LIT 3)"
#endif
#if APEX_UV16 && APEX_LIT != LIT_KERNEL
#error "16-bit U and V (APEX_UV16) are for the lit kernel's vertices (APEX_LIT 3)"
#endif
#ifndef APEX_STRIP_LEN
#define APEX_STRIP_LEN    2            /* strip length in every polygon header: 2 or 6 */
#endif
#ifndef APEX_BANDS
#define APEX_BANDS        3u
#endif
#ifndef APEX_SETS
#define APEX_SETS         2u
#endif
#ifndef APEX_VBLANKS
#define APEX_VBLANKS      1u           /* 1: show each frame at the first blank; 2: hold 30 fps */
#endif

KOS_INIT_FLAGS(INIT_DEFAULT);

/* The file layout (the map folder's FORMAT.md). */
#define GEO_MAGIC        0x53424344u   /* "DCBS" */
#define PAK_MAGIC        0x4d424344u   /* "DCBM" */
#define GEO_HEADER       128u
#define MAT_BYTES        16u
#define CHUNK_BYTES      48u
#define VTX_BYTES        32u
#define VTX_WORDS        8u
#define PAK_ENTRY_BYTES  32u
#define PAK_FIRST_ENTRY  8u
#define NO_TEXTURE       0xffffffffu
#define FMT_VQ_FLAG      2u
#define ARGB_WORD        7u

enum {
    KIND_OPAQUE = 0,
    KIND_BLEND = 1,
    KIND_PUNCH = 3
};

#ifndef BATCH_MAX
#define BATCH_MAX        256u          /* the most vertices in one batch */
#endif
#define CHUNK_VERTS_MAX  4096u

/* The view. */
#define SCREEN_W         640.0f
#define SCREEN_H         480.0f
#define FOCAL            420.0f
#define NEAR_Z           0.0625f
#define FAR_Z            1000.0f
#define GUARD            2.0f
#define MESH_CULLING     PVR_CULLING_CW   /* front faces are counter-clockwise on screen */
#define ORBIT_RADIUS_K   0.95f
#define ORBIT_HEIGHT_K   0.55f
#define ORBIT_TURN       0.0065f
#define BAND_EDGE_PX     2.0f             /* a batch's screen extent is widened by this */
#define INST_SPACING     1.05f            /* a copy of the map sits this many map widths on */
#define SUN_X            0.35f            /* the direction to the sun, world space (z is up) */
#define SUN_Y            -0.45f
#define SUN_Z            0.82f
#define SUN_DIFFUSE      0.7f
#define SUN_AMBIENT      0.35f
#define OPAQUE_ALPHA     0xff000000u      /* the lit colour's alpha byte */
#define SUN_FACE_A       1.0f             /* the intensity header's face colour: white */
#define SUN_FACE_RGB     1.0f

/* The runs. */
#define WARM_FRAMES      30u
#define MEAS_FRAMES      150u
#define SHOT_FRAMES      4u
#define SHOT_VIEW        0u
#define SWEEP_FRAMES     240u
#define SWEEP_MISSES_MAX 3u
#define MOVING_SHOT_STEPS 3u              /* sweep steps that also take a picture in motion */
#define VBLANK_NS        16683350ull      /* one vertical blank at 59.94 Hz */
/* Two vertical blanks: a frame shown on every second blank, 30 fps. */
#define SWEEP_FRAME_LIMIT_NS (2ull * VBLANK_NS)
#define SWEEP_SETTLE     2u               /* frames after the warm-up before the watch starts */
#define TEXT_MAX         200u
#define READ_STEP        (256u * 1024u)   /* bytes in one dcload file read */
#define US_PER_MS        1000u

/* KallistiOS's sets for the serial and overlap runs: the bench's sizes. */
#ifndef KOS_VERTEX_KB
#define KOS_VERTEX_KB    2560u
#endif
#define KOS_VERTEX_BUF   (KOS_VERTEX_KB * 1024u)
#define KOS_OPB_OVERFLOW 3u
#define ALL_BANDS        0xffffffffu
/* KallistiOS's own sets while the bands run: small, so the band sets get the video memory. */
#define KOS_SMALL_VERTEX (128u * 1024u)
#define KOS_SMALL_OVERFLOW 1u

/* What the TA stores in a set's vertex buffer: for each piece of a strip (at most the header's
   strip length in triangles) a 12-byte polygon header and the piece's vertices, 24 bytes each
   (x, y, z, u, v, colour). A batch is drawn only when its worst case still fits, so the TA
   never runs out of vertex buffer: running out leaves it broken until the PVR is reset. */
#define TA_PIECE_HDR_BYTES 12u
#define TA_VERTEX_BYTES    24u
/* A vertex of the lit kernel's fast path: 4 bytes less when U and V are 16-bit each. */
#define TA_FAST_VERTEX_BYTES (APEX_UV16 ? 20u : TA_VERTEX_BYTES)
#define BUDGET_SLACK       (64u * 1024u)  /* near-plane clipping's extra pieces, the bg polygon */
/* The most one sent vertex can store: a long strip, one header and strip length + 2 vertices
   for each strip length vertices sent. */
#define SENT_VERTEX_MOST_BYTES \
    ((TA_PIECE_HDR_BYTES + (APEX_STRIP_LEN + 2u) * TA_VERTEX_BYTES + APEX_STRIP_LEN - 1u) \
     / APEX_STRIP_LEN)
#define MESH_ROOM_ANY      0x7fffffffu    /* ksma_mesh_draw's vertex room: the bytes rule */

/* The band sets. */
#define BAND_VERTEX_BYTES  (2240u * 1024u)
#define BAND_OPB_OVERFLOW  12u
#define BAND_BG_ARGB       0xff404c66u

#define SHOT_PREFIX "/pc/j/dev/kosmos-scratch/pvr-shots/apexframe-" MAP_STRING(APEX_TAG) "-"

/* Bit 23 of the header's command word, Group_En (KallistiOS calls it auto_strip_len): the TA
   takes the strip length from the header only when it is set. */
#define GROUP_ENABLE true

#if APEX_STRIP_LEN == 6
#define STRIP_LEN_ENUM PVR_STRIP_LEN_6
#else
#define STRIP_LEN_ENUM PVR_STRIP_LEN_2
#endif

enum {
    MODE_SERIAL,
    MODE_OVERLAP,
    MODE_BANDS
};

typedef struct {
    uint16_t kind;
    uint16_t two_sided;
    int pak;
} material_t;

typedef struct {
    uint32_t first_vtx;
    uint32_t nverts;
    uint32_t first_idx;
    uint32_t nidx;
    uint32_t param_bytes;       /* the most the TA stores for the batch */
    uint32_t first_rec;         /* its mesh's first normal in rec_normals */
    uint32_t *stream;           /* its lit stream (ksma_mesh_ram_lit.h), LIT_KERNEL only */
    uint16_t material;
    uint16_t kind;
    float lo[3];
    float hi[3];
} batch_t;

typedef struct {
    uint32_t tag;
    uint32_t offset;
    uint32_t size;
    uint16_t side;
    uint8_t fmt;
    uint8_t flags;
} pak_entry_t;

typedef struct {
    float d;                    /* the box centre's distance squared from the eye */
    uint32_t batch;
    uint32_t inst;              /* which copy of the map */
    uint32_t bands;             /* one bit per band the box reaches on screen */
    uint32_t sq_now;            /* 1: a far batch the store queue sends fresh this frame */
} drawn_t;

/* One run's sums over its measured frames. */
typedef struct {
    uint64_t cpu_ns;
    uint64_t wait_ns;
    uint64_t render_ns;
    uint64_t frame_ns;
    uint32_t frames;
    uint32_t triangles;         /* the last frame's, sent */
    uint32_t scene_triangles;   /* the last frame's, each mesh once */
    uint32_t vertices;          /* the last frame's, headers included */
    uint32_t no_room;           /* batches left out for want of room, every measured frame */
    uint32_t timeouts;
    uint64_t frame_max_ns;      /* the longest frame */
    uint64_t cpu_max_ns;        /* the CPU's longest frame */
    uint64_t ta_ns;             /* the TA's time, scene or band start to the last list done */
    uint32_t scene_vertices;    /* the last frame's, each mesh once */
    uint32_t clipped;           /* meshes sent unlit by the clipping path, every frame */
    uint32_t param_max;         /* the most vertex buffer bytes one parameter set held */
    uint32_t flips;             /* frames the watch saw put on the screen */
    uint64_t reuse_wait_ns;     /* the CPU waiting for the replay DMA, every measured frame */
    uint32_t reuse_replayed;    /* the last frame's vertices replayed by DMA */
    uint32_t reuse_refreshed;   /* vertices written to RAM for later frames, every frame */
    uint32_t reuse_failed;      /* DMA sends refused or stopped, every frame */
    uint32_t reuse_sends;       /* DMA sends, every measured frame */
} __attribute__((aligned(8))) run_t;

_Static_assert(sizeof(run_t) % 8u == 0u, "run_t: not a multiple of 8 bytes");

static uint8_t *geo;
static uint8_t *pak;
static material_t *materials;
static uint32_t nmaterials;
static pak_entry_t *pak_entries;
static uint32_t npak;
static pvr_ptr_t *pak_vram;
static uint32_t pak_bytes;

static uint32_t *vtx_pool;
static uint16_t *idx_pool;
static batch_t *batches;
static uint32_t nbatches;
static drawn_t *drawn;
static uint32_t ndrawn;
static float map_lo[3];
static float map_hi[3];
static batch_t map_box;             /* the whole map's box, to cull a copy at once */

static pvr_poly_hdr_t *hdr_cull;   /* one per material, the PVR culling back faces */
static ksma_mesh_t *meshes;
static ksma_mesh_view_t mesh_view;
static ksma_mesh_scratch_t mesh_scratch;
static float (*rec_normals)[4];    /* one normal for each baked record, every mesh in turn */
static ksma_mesh_light_t light;    /* the sun, in world space (the map has no world matrix) */
static ksma_mesh_light2_t light2;  /* the same sun for ksma_light2_pass, a second light off */
static uint32_t *kept_colours;      /* a clipped mesh's baked colours while the pass lights it */
static float (*clip_normals)[4];    /* a clipped mesh's normals, LIT_KERNEL (worked out then) */
static pvr_poly_hdr_t *hdr_int;     /* one per material, intensity colour, LIT_KERNEL */
static shz_mat4x4_t screen_view[INST_MAX]; /* Screen x View of each copy, for each band */
static uint32_t vertex_cap;        /* the most vertices a frame's scene holds; 0 for no cap */

static float view_m[16] __attribute__((aligned(32)));
/* View x World of each copy of the map: View with the copy's offset folded in. */
static float inst_view[INST_MAX][16] __attribute__((aligned(32)));
static float inst_offset[INST_MAX][3];  /* where each copy of the map sits */
static float inst_reach[3];         /* the farthest offset on each axis */
static uint32_t cur_inst;           /* the copy being sent */
static float eye[3];
static ksma_clip_t clip;
static sh4der_band_params_t band_prm;
static uint32_t band_budget;

/* What one frame sent. */
static uint32_t frame_tris;         /* sent, a mesh in two bands counted twice */
static uint32_t frame_scene_tris;   /* in the scene, each mesh counted once */
static uint32_t frame_scene_verts;  /* the same for vertices */
static uint32_t frame_clipped;      /* meshes sent by the clipping path, which is not lit */
static uint32_t frame_verts;
static uint32_t frame_no_room;
static uint64_t frame_reuse_wait_ns;
static uint32_t frame_reuse_replayed;
static uint32_t frame_reuse_refreshed;
static uint32_t frame_reuse_failed;
static uint32_t frame_reuse_sends;

/* Far batches replayed by DMA (APEX_REUSE groups). Each far opaque batch belongs to one group.
   Each frame one group's far batches are transformed and lit into a spare RAM arena, while the
   DMA replays every group's arena from earlier frames into the opaque list; the spare then
   becomes that group's arena. The near batches go fresh through the store queue after it. */
#define REUSE_GROUPS      (APEX_REUSE ? APEX_REUSE : 1u)
#define REUSE_POOL        (REUSE_GROUPS + 1u)     /* an arena per group and the spare */
#define REUSE_ARENA_BYTES (REUSE_ARENA_KB * 1024u)
#define REUSE_RUN         32u      /* batches in a row that share a group: neighbours on the map */
#define FEED_WAIT_US      50000u   /* the longest wait for one replay DMA */
#define PERCENT           100u

typedef struct {
    uint32_t *recs;             /* 32-byte records: each batch's header, then its vertices */
    uint32_t bytes;
    uint32_t verts;             /* vertices, headers left out */
    uint32_t tris;
    uint32_t param;             /* the most the TA stores for them */
} arena_t;

static arena_t reuse_pool[REUSE_POOL];
static uint32_t reuse_cur[REUSE_GROUPS];   /* the pool arena each group replays */
static uint32_t reuse_spare;               /* the pool arena refilled this frame */
static uint32_t reuse_frame;
static const arena_t *reuse_queue[REUSE_GROUPS];
static uint32_t reuse_queued;
static uint32_t reuse_next;                /* the next queued arena to send */
static int reuse_active;                   /* 1 while a run replays far batches */
static int feed_on;                        /* 1 while sh4der_apexfeed owns DMA channel 2 */
static uint32_t near_end;                  /* drawn[0 .. near_end) go fresh; the rest are far */

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16)
           | ((uint32_t)p[3] << 24);
}

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static float rdf(const uint8_t *p) {
    union {
        uint32_t u;
        float f;
    } v;

    v.u = rd32(p);
    return v.f;
}

static uint32_t ms_whole(uint64_t ns, uint32_t frames) {
    return (uint32_t)(ns / frames / 1000000u);
}

static uint32_t ms_tenths(uint64_t ns, uint32_t frames) {
    return (uint32_t)(ns / frames / 100000u % 10u);
}

/* ---- load ---- */

/* Reads n bytes in READ_STEP pieces with fs_read. Each dcload read is one request and one
   reply, never sent again, so few large reads keep the chance of a lost packet small; fread
   would ask for 1 KB at a time. */
static int read_in_steps(file_t f, uint8_t *buf, uint32_t n, const char *name) {
    uint32_t done = 0u;

    while (done < n) {
        const uint32_t step = n - done < READ_STEP ? n - done : READ_STEP;

        if (fs_read(f, buf + done, step) != (ssize_t)step)
            return 0;
        done += step;
    }
    printf("apexframe: %s read, %lu KB\n", name, (unsigned long)(n / 1024u));
    return 1;
}

static uint8_t *load_file(const char *name, uint32_t *size) {
    char path[TEXT_MAX];
    file_t f;
    size_t n;
    uint8_t *buf;

    snprintf(path, sizeof path, "%s/%s", MAP_STRING(TEST_MAP_DIR), name);
    f = fs_open(path, O_RDONLY);
    if (f == FILEHND_INVALID) {
        printf("apexframe: cannot open %s\n", path);
        return NULL;
    }
    n = fs_total(f);
    if (n == (size_t)-1) {
        fs_close(f);
        return NULL;
    }
    buf = memalign(32, ((uint32_t)n + 63u) & ~31u);
    if (buf && !read_in_steps(f, buf, (uint32_t)n, name)) {
        free(buf);
        buf = NULL;
    }
    fs_close(f);
    *size = (uint32_t)n;
    return buf;
}

static int pak_entry_ok(const pak_entry_t *e, uint32_t size) {
    return e->offset % 32u == 0u && (uint64_t)e->offset + e->size <= size;
}

static int pak_parse(uint32_t size) {
    uint32_t i;

    if (size < PAK_FIRST_ENTRY || rd32(pak) != PAK_MAGIC)
        return 0;
    npak = rd32(pak + 4u);
    if (PAK_FIRST_ENTRY + (uint64_t)npak * PAK_ENTRY_BYTES > size)
        return 0;
    pak_entries = calloc(npak, sizeof *pak_entries);
    pak_vram = calloc(npak, sizeof *pak_vram);
    if (!pak_entries || !pak_vram)
        return 0;
    for (i = 0u; i < npak; i++) {
        const uint8_t *e = pak + PAK_FIRST_ENTRY + i * PAK_ENTRY_BYTES;

        pak_entries[i].tag = rd32(e);
        pak_entries[i].offset = rd32(e + 4u);
        pak_entries[i].size = rd32(e + 8u);
        pak_entries[i].side = rd16(e + 16u);
        pak_entries[i].fmt = e[18];
        pak_entries[i].flags = e[19];
        if (!pak_entry_ok(&pak_entries[i], size))
            return 0;
        pak_bytes += (pak_entries[i].size + 31u) & ~31u;
    }
    return 1;
}

static int pak_find(uint32_t tag) {
    uint32_t i;

    for (i = 0u; i < npak; i++)
        if (pak_entries[i].tag == tag)
            return (int)i;
    return -1;
}

static batch_t *batch_open(uint32_t pool_v, uint32_t pool_i, uint16_t mat) {
    batch_t *b = &batches[nbatches++];
    unsigned k;

    b->first_vtx = pool_v;
    b->first_idx = pool_i;
    b->material = mat;
    b->kind = materials[mat].kind;
    for (k = 0u; k < 3u; k++) {
        b->lo[k] = 1e30f;
        b->hi[k] = -1e30f;
    }
    return b;
}

/* Copies source vertex li of a chunk into the pool and grows the batch's box. */
static void batch_add_vertex(batch_t *b, const uint8_t *sv, uint32_t pool_v) {
    uint32_t *dv = vtx_pool + pool_v * VTX_WORDS;
    uint32_t w;

    for (w = 0u; w < VTX_WORDS; w++)
        dv[w] = rd32(sv + 4u * w);
    for (w = 0u; w < 3u; w++) {
        const float p = rdf(sv + 4u * w);

        b->lo[w] = p < b->lo[w] ? p : b->lo[w];
        b->hi[w] = p > b->hi[w] ? p : b->hi[w];
    }
}

/* How much the batch pools hold. */
typedef struct {
    uint32_t verts;
    uint32_t idx;
    uint32_t batches;
} pool_count_t;

/* Cuts every chunk into batches of at most BATCH_MAX vertices, strip by strip. With fill 0 it
   only counts what the pools need; with fill 1 it writes the pools and the batches. */
static void batches_walk(int fill, pool_count_t *n) {
    const uint32_t nchunks = rd32(geo + 16u);
    const uint8_t *chunks = geo + rd32(geo + 72u);
    const uint8_t *src_v = geo + rd32(geo + 76u);
    const uint16_t *src_i = (const uint16_t *)(const void *)(geo + rd32(geo + 80u));
    static int16_t local[CHUNK_VERTS_MAX];
    uint32_t c;

    n->verts = 0u;
    n->idx = 0u;
    n->batches = 0u;
    for (c = 0u; c < nchunks; c++) {
        const uint8_t *ch = chunks + c * CHUNK_BYTES;
        const uint16_t mat = rd16(ch + 2u);
        const uint32_t fi = rd32(ch + 4u);
        const uint32_t icount = rd32(ch + 8u);
        const uint32_t fv = rd32(ch + 12u);
        const uint32_t vcount = rd32(ch + 16u);
        uint32_t j = fi;
        batch_t *b = NULL;
        uint32_t bverts = 0u;
        int open = 0;
        uint32_t k;

        if (vcount > CHUNK_VERTS_MAX || mat >= nmaterials)
            continue;
        while (j < fi + icount) {
            const uint32_t len = src_i[j];
            uint32_t fresh = 0u;

            if (len < 3u) {
                j += len + 1u;
                continue;
            }
            if (open)
                for (k = 0u; k < len; k++)
                    fresh += local[src_i[j + 1u + k]] < 0;
            if (!open || bverts + fresh > BATCH_MAX) {
                for (k = 0u; k < vcount; k++)
                    local[k] = -1;
                b = fill ? batch_open(n->verts, n->idx, mat) : NULL;
                bverts = 0u;
                open = 1;
                n->batches++;
            }
            if (fill)
                idx_pool[n->idx] = (uint16_t)len;
            n->idx++;
            for (k = 0u; k < len; k++) {
                const uint32_t li = src_i[j + 1u + k];

                if (local[li] < 0) {
                    if (fill)
                        batch_add_vertex(b, src_v + (fv + li) * VTX_BYTES, n->verts);
                    local[li] = (int16_t)bverts++;
                    n->verts++;
                }
                if (fill)
                    idx_pool[n->idx] = (uint16_t)local[li];
                n->idx++;
            }
            if (fill) {
                b->nverts = bverts;
                b->nidx = n->idx - b->first_idx;
            }
            j += len + 1u;
        }
    }
}

/* Counts the pools, sizes them exactly, then fills them. */
static int batches_build(void) {
    pool_count_t n;

    batches_walk(0, &n);
    vtx_pool = memalign(32, n.verts * VTX_BYTES);
    idx_pool = malloc(n.idx * sizeof(uint16_t));
    batches = calloc(n.batches, sizeof *batches);
    if (!vtx_pool || !idx_pool || !batches)
        return 0;
    nbatches = 0u;
    batches_walk(1, &n);
    drawn = malloc(nbatches * APEX_INSTANCES * sizeof *drawn);
    return drawn != NULL;
}

static int map_load(void) {
    uint32_t gsize;
    uint32_t psize;
    uint32_t i;
    const uint8_t *m;

    geo = load_file("geometry.dcb", &gsize);
    pak = load_file("textures.pak", &psize);
    if (!geo || !pak || gsize < GEO_HEADER || rd32(geo) != GEO_MAGIC || !pak_parse(psize))
        return 0;
    nmaterials = rd32(geo + 8u);
    materials = calloc(nmaterials, sizeof *materials);
    if (!materials)
        return 0;
    m = geo + rd32(geo + 64u);
    for (i = 0u; i < nmaterials; i++) {
        const uint32_t tag = rd32(m + i * MAT_BYTES + 8u);

        materials[i].kind = rd16(m + i * MAT_BYTES + 12u);
        materials[i].two_sided = rd16(m + i * MAT_BYTES + 14u);
        materials[i].pak = tag == NO_TEXTURE ? -1 : pak_find(tag);
    }
    for (i = 0u; i < 3u; i++) {
        map_lo[i] = rdf(geo + 36u + 4u * i);
        map_hi[i] = rdf(geo + 48u + 4u * i);
    }
    if (!batches_build())
        return 0;
    free(geo);
    geo = NULL;
    return 1;
}

static pvr_list_t list_of(uint16_t kind) {
    if (kind == KIND_BLEND)
        return PVR_LIST_TR_POLY;
    if (kind == KIND_PUNCH)
        return PVR_LIST_PT_POLY;
    return PVR_LIST_OP_POLY;
}

/* The header for the lit kernel: the material's own, with the vertex colour an intensity and
   the face colour, which the intensity scales, the sun's. */
static void intensity_header(pvr_poly_hdr_t *hdr, pvr_poly_cxt_t *cxt) {
    cxt->fmt.color = PVR_CLRFMT_INTENSITY;
    cxt->fmt.uv = APEX_UV16 != 0;        /* true: 16-bit U and V */
    pvr_poly_compile(hdr, cxt);
    hdr->m0.strip_len = STRIP_LEN_ENUM;
    hdr->m0.auto_strip_len = GROUP_ENABLE;
    hdr->a = SUN_FACE_A;
    hdr->r = SUN_FACE_RGB;
    hdr->g = SUN_FACE_RGB;
    hdr->b = SUN_FACE_RGB;
}

/* Every texture into video memory (a load, so pvr_txr_load), then one header per material,
   compiled into the same array every time so the meshes' header pointers stay good. */
static int textures_and_headers(void) {
    pvr_poly_cxt_t cxt;
    uint32_t i;

    for (i = 0u; i < npak; i++) {
        pak_vram[i] = pvr_mem_malloc((pak_entries[i].size + 31u) & ~31u);
        if (!pak_vram[i]) {
            printf("apexframe: no video memory for texture %lu\n", (unsigned long)i);
            return 0;
        }
        pvr_txr_load(pak + pak_entries[i].offset, pak_vram[i],
                     (pak_entries[i].size + 31u) & ~31u);
    }
    if (!hdr_cull)
        hdr_cull = memalign(32, nmaterials * sizeof *hdr_cull);
    if (!hdr_int)
        hdr_int = memalign(32, nmaterials * sizeof *hdr_int);
    if (!hdr_cull || !hdr_int)
        return 0;
    for (i = 0u; i < nmaterials; i++) {
        const material_t *mt = &materials[i];
        const pvr_list_t list = list_of(mt->kind);

        if (mt->pak < 0) {
            pvr_poly_cxt_col(&cxt, list);
        } else {
            const pak_entry_t *e = &pak_entries[mt->pak];
            int fmt = (int)((uint32_t)e->fmt << 27);

            if (e->flags & FMT_VQ_FLAG)
                fmt |= PVR_TXRFMT_VQ_ENABLE;
            pvr_poly_cxt_txr(&cxt, list, fmt | PVR_TXRFMT_TWIDDLED, e->side, e->side,
                             pak_vram[mt->pak], PVR_FILTER_BILINEAR);
            cxt.txr.mipmap = PVR_MIPMAP_ENABLE;
        }
        cxt.gen.culling = mt->two_sided ? PVR_CULLING_NONE : MESH_CULLING;
        pvr_poly_compile(&hdr_cull[i], &cxt);
        hdr_cull[i].m0.strip_len = STRIP_LEN_ENUM;
        hdr_cull[i].m0.auto_strip_len = GROUP_ENABLE;
        if (APEX_LIT == LIT_KERNEL)
            intensity_header(&hdr_int[i], &cxt);
    }
    return 1;
}

static void textures_free(void) {
    uint32_t i;

    for (i = 0u; i < npak; i++)
        if (pak_vram[i])
            pvr_mem_free(pak_vram[i]);
}

/* ---- the meshes ---- */

static void mesh_source(ksma_mesh_vtx_t *dst, const batch_t *b) {
    const uint32_t *v = &vtx_pool[b->first_vtx * VTX_WORDS];
    uint32_t i;
    uint32_t w;

    for (i = 0u; i < b->nverts; i++) {
        const uint32_t *in = v + i * VTX_WORDS;
        shz_alias_uint32_t *o = (shz_alias_uint32_t *)(void *)&dst[i];

        for (w = 0u; w < 5u; w++)
            o[w] = in[w];
        o[5] = in[ARGB_WORD];
        o[6] = 0u;
        o[7] = 0u;
    }
}

/* The most the TA stores for a baked mesh. The TA cuts each strip into pieces of at most
   APEX_STRIP_LEN triangles, and each piece keeps a header and all its vertices. A strip
   whose length is not a multiple of APEX_STRIP_LEN ends in one short piece, so there are at
   most triangles / APEX_STRIP_LEN + strips pieces. */
static uint32_t mesh_param_bytes(const ksma_mesh_t *m) {
    const uint32_t tris = m->send_count - 2u * m->strip_count;
    const uint32_t pieces = tris / APEX_STRIP_LEN + m->strip_count;

    return pieces * TA_PIECE_HDR_BYTES + (tris + 2u * pieces) * TA_FAST_VERTEX_BYTES;
}

static int mesh_bake_one(ksma_mesh_t *m, const ksma_mesh_src_t *src, const pvr_poly_hdr_t *hdr) {
    uint32_t nv;
    uint32_t nl;
    ksma_mesh_vtx_t *vtx;
    uint16_t *list;

    if (!ksma_mesh_bake_size(src, KSMA_MESH_STRIPS, &nv, &nl))
        return 0;
    vtx = memalign(32, nv * sizeof *vtx);
    list = malloc(nl * sizeof *list);
    if (!vtx || !list)
        return 0;
    return ksma_mesh_bake(m, vtx, nv, list, nl, src, KSMA_MESH_STRIPS, hdr);
}

static void clip_setup(void) {
    clip.kx = SCREEN_W * 0.5f * shz_invf(FOCAL);
    clip.ky = SCREEN_H * 0.5f * shz_invf(FOCAL);
    clip.gkx = GUARD * clip.kx;
    clip.gky = GUARD * clip.ky;
    clip.near_z = NEAR_Z;
    clip.far_z = FAR_Z;
}

static void mesh_view_setup(void) {
    mesh_view.sx = FOCAL;
    mesh_view.sy = FOCAL;
    mesh_view.cx = SCREEN_W * 0.5f;
    mesh_view.cy = SCREEN_H * 0.5f;
    mesh_view.zs = 1.0f;
    mesh_view.oargb = 0u;
    mesh_view.clip = clip;
    mesh_view.scale = 1.0f;
    ksma_mesh_view_set(&mesh_view);
}

static shz_vec3_t rec_pos(const ksma_mesh_vtx_t *r) {
    return shz_vec3_init(r->x, r->y, r->z);
}

/* One normal for each record of a strip-ordered mesh: the sum of the faces of its strip that
   use it, made unit length. Each strip alternates its winding, so every second face is turned
   round to face the same way as the first. */
static void mesh_normals(const ksma_mesh_t *m, float (*n)[4]) {
    const shz_vec3_t up = shz_vec3_init(0.0f, 0.0f, 1.0f);
    uint32_t at = 0u;
    uint32_t i;
    uint32_t k;

    shz_memset8(n, 0u, m->vtx_count * sizeof *n);
    while (at < m->strips_len) {
        const uint32_t count = m->strips[at];
        const uint16_t *s = &m->strips[at + 1u];

        for (k = 0u; k + 2u < count; k++) {
            const shz_vec3_t p0 = rec_pos(&m->vtx[s[k]]);
            const shz_vec3_t e1 = shz_vec3_sub(rec_pos(&m->vtx[s[k + 1u]]), p0);
            const shz_vec3_t e2 = shz_vec3_sub(rec_pos(&m->vtx[s[k + 2u]]), p0);
            shz_vec3_t f = shz_vec3_cross(e1, e2);
            uint32_t c;

            if (k & 1u)
                f = shz_vec3_neg(f);
            for (c = 0u; c < 3u; c++) {
                float *d = n[s[k + c]];

                d[0] += f.x;
                d[1] += f.y;
                d[2] += f.z;
            }
        }
        at += count + 1u;
    }
    for (i = 0u; i < m->vtx_count; i++) {
        const shz_vec3_t u = shz_vec3_normalize_or(shz_vec3_init(n[i][0], n[i][1], n[i][2]),
                                                   up);

        n[i][0] = u.x;
        n[i][1] = u.y;
        n[i][2] = u.z;
        n[i][3] = 0.0f;
    }
}

/* Normals for every mesh, in one array, each batch pointing at its own. */
static int normals_build(void) {
    uint32_t total = 0u;
    uint32_t i;

    for (i = 0u; i < nbatches; i++) {
        batches[i].first_rec = total;
        total += meshes[i].vtx_count;
    }
    rec_normals = memalign(32, total * sizeof *rec_normals);
    if (!rec_normals)
        return 0;
    for (i = 0u; i < nbatches; i++)
        mesh_normals(&meshes[i], &rec_normals[batches[i].first_rec]);
    return 1;
}

#define UV16_HALF   0xffff0000u    /* a float's top 16 bits: sign, exponent, 7 mantissa bits */
#define UV16_ROUND  0x00008000u    /* half of the dropped bits, to round to the nearest */
#define UV16_SHIFT  16u

/* A stream's U and V words rewritten as one word, U's rounded top 16 bits over V's, then a 0
   word: the layout of an intensity vertex with 16-bit U and V. The kernel copies both words. */
static void stream_uv16(uint32_t *s, uint32_t n) {
    uint32_t i;

    for (i = 0u; i < n; i++) {
        uint32_t *t = &s[ksma_meshr_lit_uv_at(i)];
        const uint32_t u = (t[0] + UV16_ROUND) & UV16_HALF;
        const uint32_t v = (t[1] + UV16_ROUND) & UV16_HALF;

        t[0] = u | (v >> UV16_SHIFT);
        t[1] = 0u;
    }
}

/* The lit kernel's streams: each mesh's records, normals and texture coordinates baked into
   one stream (ksma_meshr_lit_bake). The normals are worked out into a scratch array the size
   of the largest mesh, which then stays for the meshes the near plane cuts. */
static int streams_build(uint32_t most) {
    uint32_t i;

    clip_normals = memalign(32, most * sizeof *clip_normals);
    if (!clip_normals)
        return 0;
    for (i = 0u; i < nbatches; i++) {
        const ksma_mesh_t *m = &meshes[i];
        const uint32_t words = ksma_meshr_lit_words(m->send_count);
        uint32_t *s = memalign(32, words * sizeof *s);

        if (!s)
            return 0;
        mesh_normals(m, clip_normals);
        if (ksma_meshr_lit_bake(s, words, m, (const float (*)[4])clip_normals)
            != m->send_count)
            return 0;
        if (APEX_UV16)
            stream_uv16(s, m->send_count);
        batches[i].stream = s;
    }
    return 1;
}

static void light_setup(void) {
    const shz_vec3_t to_sun = shz_vec3_normalize(shz_vec3_init(SUN_X, SUN_Y, SUN_Z));
    const float dir[3] = { to_sun.x, to_sun.y, to_sun.z };

    const float grey[3] = { SUN_AMBIENT, SUN_AMBIENT, SUN_AMBIENT };
    const float white[3] = { SUN_DIFFUSE, SUN_DIFFUSE, SUN_DIFFUSE };
    const float off[3] = { 0.0f, 0.0f, 0.0f };

    ksma_mesh_light_make(&light, dir, SUN_DIFFUSE, SUN_AMBIENT);
    ksma_mesh_light2_make(&light2, to_sun, to_sun, 1.0f, grey, white, off, OPAQUE_ALPHA);
}

static int meshes_build(void) {
    static ksma_mesh_vtx_t src_vtx[BATCH_MAX];
    uint32_t most = 0u;
    uint32_t i;

    meshes = calloc(nbatches, sizeof *meshes);
    if (!meshes)
        return 0;
    for (i = 0u; i < nbatches; i++) {
        const batch_t *b = &batches[i];
        ksma_mesh_src_t src;

        mesh_source(src_vtx, b);
        src.vtx = src_vtx;
        src.vtx_count = b->nverts;
        src.strips = &idx_pool[b->first_idx];
        src.strips_len = b->nidx;
        if (!mesh_bake_one(&meshes[i], &src, &hdr_cull[b->material])) {
            printf("apexframe: batch %lu did not bake\n", (unsigned long)i);
            return 0;
        }
        batches[i].param_bytes = mesh_param_bytes(&meshes[i]);
        if (meshes[i].vtx_count > most)
            most = meshes[i].vtx_count;
    }
    /* The baked meshes hold their own copies: the pools are done with. */
    free(vtx_pool);
    free(idx_pool);
    vtx_pool = NULL;
    idx_pool = NULL;
    if ((APEX_LIT == LIT_SEND || APEX_LIT == LIT_PASS) && !normals_build())
        return 0;
    if (APEX_LIT == LIT_KERNEL && !streams_build(most))
        return 0;
    mesh_scratch.xf = memalign(32, most * VTX_BYTES);
    mesh_scratch.codes = malloc(most);
    mesh_scratch.argb = memalign(32, most * sizeof(uint32_t));
    mesh_scratch.cap = most;
    kept_colours = malloc(most * sizeof *kept_colours);
    mesh_view_setup();
    return mesh_scratch.xf && mesh_scratch.codes && mesh_scratch.argb && kept_colours;
}

/* ---- the view and the cull ---- */

/* The copies of the map: INST_COLUMNS a row, each a map's size and a gap from the last. */
static void inst_setup(void) {
    uint32_t k;

    for (k = 0u; k < 3u; k++) {
        map_box.lo[k] = map_lo[k];
        map_box.hi[k] = map_hi[k];
    }
    for (k = 0u; k < APEX_INSTANCES; k++) {
        inst_offset[k][0] = (float)(k % INST_COLUMNS) * (map_hi[0] - map_lo[0]) * INST_SPACING;
        inst_offset[k][1] = (float)(k / INST_COLUMNS) * (map_hi[1] - map_lo[1]) * INST_SPACING;
        inst_offset[k][2] = 0.0f;
        inst_reach[0] = inst_offset[k][0] > inst_reach[0] ? inst_offset[k][0] : inst_reach[0];
        inst_reach[1] = inst_offset[k][1] > inst_reach[1] ? inst_offset[k][1] : inst_reach[1];
    }
}

/* View x World of each copy: a copy moved by o is View with its translation moved by the
   view's rotation of o. */
static void inst_views_make(void) {
    const shz_vec3_t rt = shz_vec3_init(view_m[0], view_m[4], view_m[8]);
    const shz_vec3_t up = shz_vec3_init(view_m[1], view_m[5], view_m[9]);
    const shz_vec3_t fw = shz_vec3_init(view_m[2], view_m[6], view_m[10]);
    uint32_t k;

    for (k = 0u; k < APEX_INSTANCES; k++) {
        const shz_vec3_t o = shz_vec3_init(inst_offset[k][0], inst_offset[k][1],
                                           inst_offset[k][2]);

        shz_memcpy(inst_view[k], view_m, sizeof view_m);
        inst_view[k][12] += shz_vec3_dot(rt, o);
        inst_view[k][13] += shz_vec3_dot(up, o);
        inst_view[k][14] += shz_vec3_dot(fw, o);
    }
}

static void frame_setup(uint32_t f) {
    float centre[3];
    float half = 0.0f;
    float fw[3];
    float rt[3];
    float up[3];
    shz_sincos_t sc;
    float inv;
    unsigned k;

    for (k = 0u; k < 3u; k++) {
        const float h = 0.5f * (map_hi[k] - map_lo[k] + inst_reach[k]);

        centre[k] = map_lo[k] + h;
        half = h > half ? h : half;
    }
    sc = shz_sincosf((float)f * ORBIT_TURN);
    eye[0] = centre[0] + half * ORBIT_RADIUS_K * sc.cos;
    eye[1] = centre[1] + half * ORBIT_RADIUS_K * sc.sin;
    eye[2] = centre[2] + half * ORBIT_HEIGHT_K;
    for (k = 0u; k < 3u; k++)
        fw[k] = centre[k] - eye[k];
    inv = shz_inv_sqrtf(shz_vec3_dot(shz_vec3_init(fw[0], fw[1], fw[2]),
                                     shz_vec3_init(fw[0], fw[1], fw[2])));
    for (k = 0u; k < 3u; k++)
        fw[k] *= inv;
    rt[0] = fw[1];
    rt[1] = -fw[0];
    rt[2] = 0.0f;
    inv = shz_inv_sqrtf(rt[0] * rt[0] + rt[1] * rt[1]);
    rt[0] *= inv;
    rt[1] *= inv;
    up[0] = rt[1] * fw[2] - rt[2] * fw[1];
    up[1] = rt[2] * fw[0] - rt[0] * fw[2];
    up[2] = rt[0] * fw[1] - rt[1] * fw[0];
    for (k = 0u; k < 3u; k++) {
        view_m[k * 4u + 0u] = rt[k];
        view_m[k * 4u + 1u] = up[k];
        view_m[k * 4u + 2u] = fw[k];
        view_m[k * 4u + 3u] = 0.0f;
    }
    view_m[12] = -(rt[0] * eye[0] + rt[1] * eye[1] + rt[2] * eye[2]);
    view_m[13] = -(up[0] * eye[0] + up[1] * eye[1] + up[2] * eye[2]);
    view_m[14] = -(fw[0] * eye[0] + fw[1] * eye[1] + fw[2] * eye[2]);
    view_m[15] = 1.0f;
    inst_views_make();
}

/* The bands a screen extent [y0, y1] reaches, one bit each. */
static uint32_t band_mask(float y0, float y1) {
    const float rows_px = (float)(sh4der_band_rows(&band_prm) * SH4DER_BAND_TILE);
    const float inv = shz_invf(rows_px);
    int b0 = (int)((y0 - BAND_EDGE_PX) * inv);
    int b1 = (int)((y1 + BAND_EDGE_PX) * inv);
    const int last = (int)band_prm.bands - 1;

    b0 = y0 - BAND_EDGE_PX < 0.0f ? 0 : b0;
    b1 = b1 > last ? last : b1;
    if (b1 < 0 || b0 > last || b1 < b0)
        return 0u;
    return ((2u << b1) - 1u) & ~((1u << b0) - 1u);
}

/* 0 when the batch's box is wholly outside the view; otherwise the bands its corners reach on
   screen (every band when a corner is not in front of the near plane). XMTRX holds the view. */
static uint32_t box_bands(const batch_t *b) {
    const uint32_t all_bands = (1u << band_prm.bands) - 1u;
    uint32_t all = 0x7fu;
    uint32_t behind = 0u;
    float y0 = 1e30f;
    float y1 = -1e30f;
    unsigned c;

    for (c = 0u; c < 8u; c++) {
        const float x = (c & 1u) ? b->hi[0] : b->lo[0];
        const float y = (c & 2u) ? b->hi[1] : b->lo[1];
        const float z = (c & 4u) ? b->hi[2] : b->lo[2];
        const shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(x, y, z));

        all &= ksma_clip_full(p.x, p.y, p.z, &clip);
        if (p.z <= NEAR_Z) {
            behind = 1u;
        } else {
            const float sy = SCREEN_H * 0.5f - FOCAL * p.y * shz_invf_fsrra(p.z);

            y0 = sy < y0 ? sy : y0;
            y1 = sy > y1 ? sy : y1;
        }
    }
    if (all & ~KSMA_CLIP_GUARD)
        return 0u;
    return behind ? all_bands : band_mask(y0, y1);
}

static int drawn_nearer(const void *a, const void *b) {
    const float da = ((const drawn_t *)a)->d;
    const float db = ((const drawn_t *)b)->d;

    return (da > db) - (da < db);
}

/* Keeps the nearest batches whose vertices add up to vertex_cap at most, so a sweep draws a
   scene of a chosen size: the nearest part of the view. */
static void drawn_cap(void) {
    uint32_t total = 0u;
    uint32_t i;

    for (i = 0u; i < ndrawn; i++) {
        const uint32_t n = meshes[drawn[i].batch].send_count;

        if (total + n > vertex_cap)
            break;
        total += n;
    }
    ndrawn = i;
}

/* The batches of one copy of the map in view, added to drawn. */
static void cull_copy(uint32_t inst) {
    const float *o = inst_offset[inst];
    uint32_t i;

    shz_xmtrx_load_unaligned_4x4(inst_view[inst]);
    if (!box_bands(&map_box))
        return;
    for (i = 0u; i < nbatches; i++) {
        const batch_t *b = &batches[i];
        const uint32_t bands = box_bands(b);
        shz_vec3_t c;

        if (!bands)
            continue;
        c = shz_vec3_init(0.5f * (b->lo[0] + b->hi[0]) + o[0] - eye[0],
                          0.5f * (b->lo[1] + b->hi[1]) + o[1] - eye[1],
                          0.5f * (b->lo[2] + b->hi[2]) + o[2] - eye[2]);
        drawn[ndrawn].d = shz_vec3_dot(c, c);
        drawn[ndrawn].batch = i;
        drawn[ndrawn].inst = inst;
        drawn[ndrawn].bands = bands;
        drawn[ndrawn].sq_now = 0u;
        ndrawn++;
    }
}

/* The batches in view, every copy, nearest first, each with the bands it reaches. */
static void cull_and_sort(void) {
    uint32_t k;

    ndrawn = 0u;
    for (k = 0u; k < APEX_INSTANCES; k++)
        cull_copy(k);
    qsort(drawn, ndrawn, sizeof *drawn, drawn_nearer);
    if (vertex_cap)
        drawn_cap();
    near_end = ndrawn;
}

/* ---- sending ---- */

/* The colour words of a mesh's own records, 32 bytes apart. The records are the program's
   (mesh_bake_one allocates them), so the light pass may write them. */
static uint32_t *mesh_colours(const ksma_mesh_t *mesh) {
    return (uint32_t *)(uintptr_t)&mesh->vtx[0].argb;
}

/* A mesh lit by ksma_light2_pass, its colour words rewritten from its normals, then drawn by
   ksma_mesh_draw: the fast path or the clipping path, every vertex lit either way. Reloads
   XMTRX with View, which the pass overwrites. */
static int mesh_draw_pass_lit(const batch_t *b, const ksma_mesh_t *mesh, uint32_t *sq,
                              uint32_t *room) {
    ksma_light2_pass(mesh_colours(mesh), sizeof(ksma_mesh_vtx_t),
                     (const float (*)[4])&rec_normals[b->first_rec], &light2, mesh->vtx_count);
    shz_xmtrx_load_unaligned_4x4(inst_view[cur_inst]);
    return ksma_mesh_draw(mesh, &mesh_view, &mesh_scratch, sq, room);
}

/* A mesh the near plane or a guard plane cuts, for the ksma_mesh_send_lit way: its colour
   words are kept, lit by the pass, sent by the clipping path, then put back, so the next
   frame's lit send scales the baked colours again. */
static int mesh_draw_clipped_lit(const batch_t *b, const ksma_mesh_t *mesh, uint32_t *sq,
                                 uint32_t *room) {
    uint32_t *colour = mesh_colours(mesh);
    uint32_t i;
    int path;

    for (i = 0u; i < mesh->vtx_count; i++)
        kept_colours[i] = colour[i * VTX_WORDS];
    path = mesh_draw_pass_lit(b, mesh, sq, room);
    for (i = 0u; i < mesh->vtx_count; i++)
        colour[i * VTX_WORDS] = kept_colours[i];
    frame_clipped += path == KSMA_MESH_CLIPPED;
    return path;
}

/* One mesh, lit: the sphere test under View; a mesh wholly in front of the near plane and
   inside the guard band goes with its header through ksma_mesh_send_lit under Screen x View;
   any other through mesh_draw_clipped_lit. `room` is the vertex room, taken off as
   ksma_mesh_draw does. */
static int mesh_send_lit(const batch_t *b, const ksma_mesh_t *mesh, uint32_t *sq,
                         uint32_t *room) {
    uintptr_t a;
    int path;

    shz_xmtrx_load_unaligned_4x4(inst_view[cur_inst]);
    path = ksma_mesh_classify(mesh, &mesh_view, mesh_view.scale);
    if (path == KSMA_MESH_CULLED)
        return path;
    if (path != KSMA_MESH_FAST)
        return mesh_draw_clipped_lit(b, mesh, sq, room);
    a = sh4der_sqsend_hdr32(*sq, mesh->hdr);
    shz_xmtrx_load_4x4(&screen_view[cur_inst]);
    ksma_mesh_send_lit(mesh, &mesh_view, (const float (*)[4])&rec_normals[b->first_rec],
                       &light, KSMA_MESH_LIT_ARGB, &a, 1);
    *sq = (uint32_t)a;
    *room -= mesh->send_count;
    return path;
}

/* A mesh the near plane or a guard plane cuts, for the lit kernel: its normals worked out,
   its colour words lit by the pass, then the clipping path with its ARGB header. */
static int mesh_draw_clipped_kernel(const ksma_mesh_t *mesh, uint32_t *sq, uint32_t *room) {
    int path;

    mesh_normals(mesh, clip_normals);
    ksma_light2_pass(mesh_colours(mesh), sizeof(ksma_mesh_vtx_t),
                     (const float (*)[4])clip_normals, &light2, mesh->vtx_count);
    shz_xmtrx_load_unaligned_4x4(inst_view[cur_inst]);
    path = ksma_mesh_draw(mesh, &mesh_view, &mesh_scratch, sq, room);
    frame_clipped += path == KSMA_MESH_CLIPPED;
    return path;
}

/* One mesh through the lit kernel: the sphere test under View; a mesh wholly inside goes with
   its intensity header through ksma_meshr_lit_send_ta, P x View in XMTRX; any other through
   mesh_draw_clipped_kernel. */
static int mesh_send_kernel(const batch_t *b, const ksma_mesh_t *mesh, uint32_t *sq,
                            uint32_t *room) {
    int path;

    shz_xmtrx_load_unaligned_4x4(inst_view[cur_inst]);
    path = ksma_mesh_classify(mesh, &mesh_view, mesh_view.scale);
    if (path == KSMA_MESH_CULLED)
        return path;
    if (path != KSMA_MESH_FAST)
        return mesh_draw_clipped_kernel(mesh, sq, room);
    *sq = sh4der_sqsend_hdr32(*sq, &hdr_int[b->material]);
    shz_xmtrx_load_4x4(&screen_view[cur_inst]);
    ksma_meshr_lit_send_ta(b->stream, mesh->send_count, &light, sq);
    *room -= mesh->send_count;
    return path;
}

/* The projection times View of each copy for the lit sends, with the view's centre as it is
   now (each band moves it): ksma_screen_matrix's form for ksma_mesh_send_lit, the kernel's
   own (ksma_meshr_xmtrx_apply) for ksma_meshr_lit_send_ta. */
static void screen_view_make(void) {
    shz_mat4x4_t screen;
    uint32_t k;

    ksma_screen_matrix(&screen, &mesh_view);
    for (k = 0u; k < APEX_INSTANCES; k++) {
        if (APEX_LIT == LIT_KERNEL) {
            shz_xmtrx_load_unaligned_4x4(inst_view[k]);
            ksma_meshr_xmtrx_apply(&mesh_view);
        } else {
            shz_xmtrx_load_4x4(&screen);
            shz_xmtrx_apply_unaligned_4x4(inst_view[k]);
        }
        shz_xmtrx_store_4x4(&screen_view[k]);
    }
}

/* One batch's mesh drawn the APEX_LIT way, counted. `budget` is the bytes left in the set's
   vertex buffer: the mesh is drawn only when its worst case fits. A clipped mesh is charged
   for what it sent at the most a sent vertex can store. `first` is 1 when this is the first
   band the mesh is sent to this frame, so the scene's triangle count takes each mesh once. */
static void mesh_draw_counted(const batch_t *b, const ksma_mesh_t *mesh, uint32_t *sq,
                              uint32_t *budget, int first) {
    uint32_t room = MESH_ROOM_ANY;
    uint32_t sent;
    uint32_t tris;
    int path;

    if (b->param_bytes > *budget) {
        frame_no_room++;
        return;
    }
    if (APEX_LIT == LIT_SEND)
        path = mesh_send_lit(b, mesh, sq, &room);
    else if (APEX_LIT == LIT_PASS)
        path = mesh_draw_pass_lit(b, mesh, sq, &room);
    else if (APEX_LIT == LIT_KERNEL)
        path = mesh_send_kernel(b, mesh, sq, &room);
    else {
        shz_xmtrx_load_unaligned_4x4(inst_view[cur_inst]);
        path = ksma_mesh_draw(mesh, &mesh_view, &mesh_scratch, sq, &room);
    }
    if (path == KSMA_MESH_NO_ROOM || path == KSMA_MESH_REFUSED)
        frame_no_room++;
    if (path != KSMA_MESH_FAST && path != KSMA_MESH_CLIPPED)
        return;
    sent = MESH_ROOM_ANY - room;
    tris = mesh->send_count - 2u * mesh->strip_count;
    frame_verts += sent;
    frame_tris += tris;
    if (first) {
        frame_scene_tris += tris;
        frame_scene_verts += mesh->send_count;
    }
    if (path == KSMA_MESH_FAST)
        *budget -= b->param_bytes;
    else
        *budget = sent * SENT_VERTEX_MOST_BYTES < *budget ?
                  *budget - sent * SENT_VERTEX_MOST_BYTES : 0u;
}

/* ---- far batches replayed by DMA ---- */

/* 1 when drawn[i] is a far opaque batch its group's arena replays, so it is not sent fresh. */
static int reuse_replays(uint32_t i) {
    return reuse_active && i >= near_end && batches[drawn[i].batch].kind == KIND_OPAQUE
           && !drawn[i].sq_now;
}

static uint32_t reuse_group(const drawn_t *d) {
    return (d->batch / REUSE_RUN + d->inst) % REUSE_GROUPS;
}

/* The nearest batches that hold APEX_REUSE_NEAR_PCT of the scene's vertices are near; the
   rest are far. drawn is sorted nearest first. */
static void near_split(void) {
    uint32_t total = 0u;
    uint32_t near = 0u;
    uint32_t i;

    for (i = 0u; i < ndrawn; i++)
        total += meshes[drawn[i].batch].send_count;
    for (i = 0u; i < ndrawn && near * PERCENT < total * APEX_REUSE_NEAR_PCT; i++)
        near += meshes[drawn[i].batch].send_count;
    near_end = i;
}

/* The arenas in RAM, out of the operand cache: the store queues write them around the cache,
   so a dirty line written back later would overwrite records. */
static int reuse_alloc(void) {
    uint32_t k;

    for (k = 0u; k < REUSE_POOL; k++) {
        if (!reuse_pool[k].recs)
            reuse_pool[k].recs = memalign(32, REUSE_ARENA_BYTES);
        if (!reuse_pool[k].recs)
            return 0;
        dcache_purge_range((uintptr_t)reuse_pool[k].recs, REUSE_ARENA_BYTES);
    }
    return 1;
}

/* Every arena empty, group k replaying pool arena k, the last one spare. */
static void reuse_clear(void) {
    uint32_t k;

    for (k = 0u; k < REUSE_POOL; k++) {
        reuse_pool[k].bytes = 0u;
        reuse_pool[k].verts = 0u;
        reuse_pool[k].tris = 0u;
        reuse_pool[k].param = 0u;
    }
    for (k = 0u; k < REUSE_GROUPS; k++)
        reuse_cur[k] = k;
    reuse_spare = REUSE_GROUPS;
    reuse_frame = 0u;
}

static void reuse_frame_reset(void) {
    frame_reuse_wait_ns = 0u;
    frame_reuse_replayed = 0u;
    frame_reuse_refreshed = 0u;
    frame_reuse_failed = 0u;
    frame_reuse_sends = 0u;
}

/* Starts the next queued arena's DMA once the last one has ended. */
static void reuse_pump(void) {
    const arena_t *a;
    int rc;

    if (reuse_next >= reuse_queued || sh4der_apexfeed_poll() == SH4DER_APEXFEED_BUSY)
        return;
    a = reuse_queue[reuse_next++];
    rc = sh4der_apexfeed_send(a->recs, a->bytes);
    if (rc == SH4DER_APEXFEED_OK) {
        frame_reuse_sends++;
    } else {
        frame_reuse_failed++;
        frame_no_room++;
    }
}

/* One header record into RAM through the store queue, after the record at *sq: eight word
   stores into the queue, then PREF sends it. */
static void reuse_header(uintptr_t *sq, const pvr_poly_hdr_t *hdr) {
    const sh4der_apexfeed_word_t *in = (const sh4der_apexfeed_word_t *)hdr;
    sh4der_apexfeed_word_t *out = (sh4der_apexfeed_word_t *)(*sq + SH4DER_APEXFEED_RECORD);
    uint32_t w;

    for (w = 0u; w < SH4DER_APEXFEED_RECORD_WORDS; w++)
        out[w] = in[w];
    SHZ_PREFETCH(out);
    *sq += SH4DER_APEXFEED_RECORD;
}

/* Group g's far batches, transformed and lit with this frame's view, into the spare arena.
   A far batch that the sphere test does not pass as wholly inside, or that the arena has no
   room for, is marked to go fresh through the store queue this frame. Keeps the replay DMA
   going between batches. */
static void reuse_refresh(uint32_t g) {
    arena_t *a = &reuse_pool[reuse_spare];
    uintptr_t sq = ksma_meshr_ram_begin(a->recs);
    uint32_t i;

    a->bytes = 0u;
    a->verts = 0u;
    a->tris = 0u;
    a->param = 0u;
    for (i = near_end; i < ndrawn; i++) {
        drawn_t *d = &drawn[i];
        const batch_t *b = &batches[d->batch];
        const ksma_mesh_t *m = &meshes[d->batch];
        const uint32_t need = (m->send_count + 1u) * SH4DER_APEXFEED_RECORD;
        int path;

        if (b->kind != KIND_OPAQUE || reuse_group(d) != g)
            continue;
        shz_xmtrx_load_unaligned_4x4(inst_view[d->inst]);
        path = ksma_mesh_classify(m, &mesh_view, mesh_view.scale);
        if (path == KSMA_MESH_CULLED)
            continue;
        if (path != KSMA_MESH_FAST || a->bytes + need > REUSE_ARENA_BYTES) {
            d->sq_now = 1u;
            continue;
        }
        reuse_header(&sq, &hdr_int[b->material]);
        shz_xmtrx_load_4x4(&screen_view[d->inst]);
        ksma_meshr_lit_send_ram(b->stream, m->send_count, &light, &sq);
        a->bytes += need;
        a->verts += m->send_count;
        a->tris += m->send_count - 2u * m->strip_count;
        a->param += b->param_bytes;
        reuse_pump();
    }
    ksma_meshr_ram_end();
    frame_reuse_refreshed += a->verts;
}

/* Queues every group's arena that fits the budget, in the open opaque list. */
static void reuse_queue_arenas(uint32_t *budget) {
    uint32_t k;

    reuse_queued = 0u;
    reuse_next = 0u;
    for (k = 0u; k < REUSE_GROUPS; k++) {
        const arena_t *a = &reuse_pool[reuse_cur[k]];

        if (!a->bytes)
            continue;
        if (a->param > *budget) {
            frame_no_room++;
            continue;
        }
        *budget -= a->param;
        reuse_queue[reuse_queued++] = a;
        frame_reuse_replayed += a->verts;
        frame_scene_verts += a->verts;
        frame_scene_tris += a->tris;
        frame_tris += a->tris;
        frame_verts += a->verts;
    }
}

/* The far part of the opaque list: the arenas from earlier frames replayed by DMA while this
   frame's group is refreshed into the spare, then the wait for the last DMA. The spare becomes
   the group's arena for the frames after. */
static void reuse_replay(uint32_t *budget) {
    const uint32_t g = reuse_frame % REUSE_GROUPS;
    uint64_t t0;
    uint32_t old;

    reuse_queue_arenas(budget);
    reuse_pump();
    reuse_refresh(g);
    t0 = timer_ns_gettime64();
    for (;;) {
        reuse_pump();
        if (reuse_next >= reuse_queued)
            break;
        if (sh4der_apexfeed_wait(FEED_WAIT_US) != SH4DER_APEXFEED_OK)
            frame_reuse_failed++;
    }
    if (sh4der_apexfeed_wait(FEED_WAIT_US) != SH4DER_APEXFEED_OK)
        frame_reuse_failed++;
    frame_reuse_wait_ns += timer_ns_gettime64() - t0;
    old = reuse_cur[g];
    reuse_cur[g] = reuse_spare;
    reuse_spare = old;
    reuse_frame++;
}

/* Every drawn batch of `kind` that reaches a band in `band_bit`, `copies` times. */
static void list_send(uint16_t kind, uint32_t band_bit, uint32_t copies, uint32_t *sq,
                      uint32_t *budget) {
    uint32_t c;
    uint32_t i;

    for (c = 0u; c < copies; c++)
        for (i = 0u; i < ndrawn; i++) {
            const uint32_t bi = drawn[i].batch;
            const uint32_t bands = drawn[i].bands;
            const int first = band_bit == ALL_BANDS || (bands & (band_bit - 1u)) == 0u;

            if (batches[bi].kind != kind || !(bands & band_bit) || reuse_replays(i))
                continue;
            cur_inst = drawn[i].inst;
            mesh_draw_counted(&batches[bi], &meshes[bi], sq, budget, first);
        }
}

static const uint16_t kinds[3] = { KIND_OPAQUE, KIND_PUNCH, KIND_BLEND };

static uint32_t copies_of(uint16_t kind, uint32_t copies) {
    return kind == KIND_BLEND ? 1u : copies;
}

/* ---- the KallistiOS runs ---- */

/* ---- the frames on screen ---- */

/* At each vertical blank, a frame buffer address (FB_R_SOF1) that changed since the blank
   before is a new frame on the screen. The gaps between them, counted in blanks, are the
   frame times the viewer sees, whichever way the frames are drawn. */
static volatile uint32_t watch_vbl;
static volatile uint32_t watch_last_fb;
static volatile uint32_t watch_last_flip;
static volatile uint32_t watch_flips;
static volatile uint32_t watch_gap_max;
static __typeof__(vblank_handler_add(NULL, NULL)) watch_handle;

static void flip_watch(uint32_t code, void *data) {
    const uint32_t fb = PVR_GET(PVR_FB_ADDR);

    (void)code;
    (void)data;
    watch_vbl = watch_vbl + 1u;
    if (fb == watch_last_fb)
        return;
    watch_last_fb = fb;
    if (watch_flips && watch_vbl - watch_last_flip > watch_gap_max)
        watch_gap_max = watch_vbl - watch_last_flip;
    watch_flips = watch_flips + 1u;
    watch_last_flip = watch_vbl;
}

static void watch_reset(void) {
    const int old = irq_disable();

    watch_flips = 0u;
    watch_gap_max = 0u;
    watch_last_fb = PVR_GET(PVR_FB_ADDR);
    irq_restore(old);
}

/* The longest gap since watch_reset, in nanoseconds; the flips seen go to *flips. */
static uint64_t watch_longest_ns(uint32_t *flips) {
    *flips = watch_flips;
    return (uint64_t)watch_gap_max * VBLANK_NS;
}

static uint64_t max_u64(uint64_t a, uint64_t b) {
    return a > b ? a : b;
}

/* What every measured frame adds to a run. */
static void run_add(run_t *r, uint64_t cpu_ns) {
    r->cpu_ns += cpu_ns;
    r->cpu_max_ns = max_u64(r->cpu_max_ns, cpu_ns);
    r->frames++;
    r->triangles = frame_tris;
    r->scene_triangles = frame_scene_tris;
    r->scene_vertices = frame_scene_verts;
    r->vertices = frame_verts;
    r->no_room += frame_no_room;
    r->clipped += frame_clipped;
    r->reuse_wait_ns += frame_reuse_wait_ns;
    r->reuse_replayed = frame_reuse_replayed;
    r->reuse_refreshed += frame_reuse_refreshed;
    r->reuse_failed += frame_reuse_failed;
    r->reuse_sends += frame_reuse_sends;
}

static void kos_frame(int mode, run_t *r, int measure) {
    uint32_t budget = KOS_VERTEX_BUF - BUDGET_SLACK;
    pvr_stats_t st;
    uint64_t w0;
    uint64_t t0;
    uint64_t t1;
    unsigned k;

    w0 = timer_ns_gettime64();
    if (mode == MODE_OVERLAP)
        sh4der_pvrx_wait_ready_poll(SH4DER_PVRX_WAIT_US);
    else
        sh4der_pvrx_wait_idle();
    t0 = timer_ns_gettime64();
    pvr_get_stats(&st);
    frame_tris = 0u;
    frame_scene_tris = 0u;
    frame_scene_verts = 0u;
    frame_clipped = 0u;
    frame_verts = 0u;
    frame_no_room = 0u;
    reuse_frame_reset();
    sh4der_pvrx_scene_begin();
    cull_and_sort();
    if (reuse_active)
        near_split();
    mesh_view.cy = SCREEN_H * 0.5f;
    if (APEX_LIT)
        screen_view_make();
    for (k = 0u; k < 3u; k++) {
        uint32_t sq;

        pvr_list_begin(list_of(kinds[k]));
        if (reuse_active && kinds[k] == KIND_OPAQUE)
            reuse_replay(&budget);
        if (feed_on && sh4der_apexfeed_sq_begin() != SH4DER_APEXFEED_OK)
            frame_reuse_failed++;
        sq = sh4der_sqsend_begin();
        list_send(kinds[k], ALL_BANDS, 1u, &sq, &budget);
        sh4der_sqsend_end(sq);
        pvr_list_finish();
        if (feed_on)
            sh4der_apexfeed_sq_end();
    }
    t1 = timer_ns_gettime64();
    sh4der_pvrx_scene_finish();
    if (!measure)
        return;
    run_add(r, t1 - t0);
    r->wait_ns += t0 - w0;
    r->render_ns += st.rnd_last_time;
    r->frame_ns += st.frame_last_time;
    r->ta_ns += st.reg_last_time;
    if (st.vtx_buffer_used > r->param_max)
        r->param_max = (uint32_t)st.vtx_buffer_used;
}

/* ---- the band runs ---- */

static int band_frame(uint32_t copies, run_t *r, int measure) {
    sh4der_band_stats_t s0;
    sh4der_band_stats_t s1;
    uint64_t t0;
    uint64_t t1;
    uint32_t b;
    unsigned k;
    int ok = 1;

    sh4der_band_stats(&s0);
    t0 = timer_ns_gettime64();
    frame_tris = 0u;
    frame_scene_tris = 0u;
    frame_scene_verts = 0u;
    frame_clipped = 0u;
    frame_verts = 0u;
    frame_no_room = 0u;
    reuse_frame_reset();
    cull_and_sort();
    for (b = 0u; b < band_prm.bands; b++) {
        uint32_t budget = band_budget;
        uint32_t sq = sh4der_band_begin(b);

        if (sq == 0xffffffffu) {
            sh4der_band_end(sq);
            ok = 0;
            break;
        }
        mesh_view.cy = SCREEN_H * 0.5f - sh4der_band_top(b);
        if (APEX_LIT)
            screen_view_make();
        shz_xmtrx_load_unaligned_4x4(view_m);
        for (k = 0u; k < 3u; k++) {
            list_send(kinds[k], 1u << b, copies_of(kinds[k], copies), &sq, &budget);
            sq = sh4der_band_list_end(sq, list_of(kinds[k]));
        }
        sh4der_band_end(sq);
    }
    t1 = timer_ns_gettime64();
    sh4der_band_stats(&s1);
    if (!measure)
        return ok;
    r->wait_ns += s1.set_wait_ns - s0.set_wait_ns;
    run_add(r, (t1 - t0) - (s1.set_wait_ns - s0.set_wait_ns));
    return ok;
}

/* ---- results ---- */

static void ta_line(const sh4der_pvrx_ta_t *t) {
    const uint32_t *n = t->n;

    printf("  ta errors: isp %lu, strip %lu, param %lu, opb %lu, input %lu, overflow %lu; "
           "lost vertices or tiles: %s\n",
           (unsigned long)n[SH4DER_PVRX_TA_ISP], (unsigned long)n[SH4DER_PVRX_TA_STRIP],
           (unsigned long)n[SH4DER_PVRX_TA_PARAM], (unsigned long)n[SH4DER_PVRX_TA_OPB],
           (unsigned long)n[SH4DER_PVRX_TA_INPUT_ERR],
           (unsigned long)n[SH4DER_PVRX_TA_INPUT_OVERFLOW],
           sh4der_pvrx_ta_overflow(t) ? "YES" : "no");
}

static void run_line(const char *name, uint32_t copies, const run_t *r) {
    const uint32_t f = r->frames ? r->frames : 1u;
    const uint32_t fps10 = r->frame_ns ? (uint32_t)(10000000000ull * f / r->frame_ns) : 0u;

    printf("apexframe %s copies %lu: cpu %lu.%lu ms, wait %lu.%lu ms, render %lu.%lu ms, "
           "frame %lu.%lu ms (%lu.%lu fps); triangles %lu (scene %lu), vertices %lu; "
           "no room %lu, timeouts %lu, frames %lu\n",
           name, (unsigned long)copies, (unsigned long)ms_whole(r->cpu_ns, f),
           (unsigned long)ms_tenths(r->cpu_ns, f), (unsigned long)ms_whole(r->wait_ns, f),
           (unsigned long)ms_tenths(r->wait_ns, f), (unsigned long)ms_whole(r->render_ns, f),
           (unsigned long)ms_tenths(r->render_ns, f), (unsigned long)ms_whole(r->frame_ns, f),
           (unsigned long)ms_tenths(r->frame_ns, f), (unsigned long)(fps10 / 10u),
           (unsigned long)(fps10 % 10u), (unsigned long)r->triangles,
           (unsigned long)r->scene_triangles, (unsigned long)r->vertices,
           (unsigned long)r->no_room, (unsigned long)r->timeouts, (unsigned long)r->frames);
}

static void shot(const char *name) {
    const int ok = sh4der_netshot(name) == 0;

    printf("apexframe: picture %s %s\n", name, ok ? "saved" : "FAILED");
}

/* The TA's own error events. The ISP event is the renderer's sort cache filling during a
   render, printed on the "ta errors" line but not counted here. */
static uint32_t ta_errors_total(const sh4der_pvrx_ta_t *t) {
    uint32_t n = 0u;
    uint32_t i;

    for (i = SH4DER_PVRX_TA_STRIP; i < SH4DER_PVRX_TA_EVENTS; i++)
        n += t->n[i];
    return n;
}

/* A sweep step holds 30 fps when its longest frame is two vertical blanks at most, and it
   dropped nothing, timed out nowhere and raised no TA error. */
static int sweep_pass(const run_t *r, uint32_t ta_errors) {
    return r->frame_max_ns <= SWEEP_FRAME_LIMIT_NS && r->no_room == 0u && r->timeouts == 0u
           && ta_errors == 0u;
}

static void sweep_line(const char *name, uint32_t target, const run_t *r, uint32_t ta_errors) {
    const uint32_t f = r->frames ? r->frames : 1u;

    printf("apexframe sweep %s %lu: scene vertices %lu (triangles %lu), sent %lu; "
           "cpu %lu.%lu ms (longest %lu.%lu), ta %lu.%lu ms, render %lu.%lu ms, "
           "frame %lu.%lu ms (longest %lu.%lu); most set bytes %lu; no room %lu, clipped %lu, "
           "ta errors %lu, timeouts %lu, frames %lu, shown %lu: %s\n",
           name, (unsigned long)target, (unsigned long)r->scene_vertices,
           (unsigned long)r->scene_triangles, (unsigned long)r->vertices,
           (unsigned long)ms_whole(r->cpu_ns, f), (unsigned long)ms_tenths(r->cpu_ns, f),
           (unsigned long)ms_whole(r->cpu_max_ns, 1u),
           (unsigned long)ms_tenths(r->cpu_max_ns, 1u),
           (unsigned long)ms_whole(r->ta_ns, f), (unsigned long)ms_tenths(r->ta_ns, f),
           (unsigned long)ms_whole(r->render_ns, f), (unsigned long)ms_tenths(r->render_ns, f),
           (unsigned long)ms_whole(r->frame_ns, f), (unsigned long)ms_tenths(r->frame_ns, f),
           (unsigned long)ms_whole(r->frame_max_ns, 1u),
           (unsigned long)ms_tenths(r->frame_max_ns, 1u), (unsigned long)r->param_max,
           (unsigned long)r->no_room, (unsigned long)r->clipped, (unsigned long)ta_errors,
           (unsigned long)r->timeouts, (unsigned long)r->frames, (unsigned long)r->flips,
           sweep_pass(r, ta_errors) ? "HOLDS 30 FPS" : "misses");
}

static void reuse_line(const run_t *r) {
    const uint32_t f = r->frames ? r->frames : 1u;

    printf("  reuse: %lu groups, near %lu%%, replayed by DMA %lu vertices, refreshed %lu a "
           "frame, DMA sends %lu a frame, DMA wait %lu.%lu ms, failed %lu\n",
           (unsigned long)REUSE_GROUPS, (unsigned long)APEX_REUSE_NEAR_PCT,
           (unsigned long)r->reuse_replayed, (unsigned long)(r->reuse_refreshed / f),
           (unsigned long)(r->reuse_sends / f), (unsigned long)ms_whole(r->reuse_wait_ns, f),
           (unsigned long)ms_tenths(r->reuse_wait_ns, f), (unsigned long)r->reuse_failed);
}

/* A picture of the last frame drawn while the camera moved: the replayed batches lag up to
   APEX_REUSE frames behind the fresh ones. */
static void moving_shot(const char *name, uint32_t target) {
    char text[48];

    sh4der_pvrx_wait_idle();
    snprintf(text, sizeof text, "moving-%s-%lu", name, (unsigned long)target);
    shot(text);
}

static void sweep_shot(const char *name, uint32_t target) {
    char text[40];

    snprintf(text, sizeof text, "sweep-%s-%lu", name, (unsigned long)target);
    shot(text);
}

/* ---- the KallistiOS phase ---- */

static void kos_run(int mode) {
    const char *name = mode == MODE_OVERLAP ? "overlap" : "serial";
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    sh4der_pvrx_ta_t ta;
    run_t r;
    uint32_t f;

    shz_memset8(&r, 0u, sizeof r);
    for (f = 0u; f < WARM_FRAMES + MEAS_FRAMES; f++) {
        if (f == WARM_FRAMES)
            sh4der_pvrx_ta_errors(&ta0);
        frame_setup(f);
        kos_frame(mode, &r, f >= WARM_FRAMES);
    }
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &ta);
    r.timeouts = (uint32_t)sh4der_pvrx_wait_timeouts();
    run_line(name, 1u, &r);
    ta_line(&ta);
    for (f = 0u; f < SHOT_FRAMES; f++) {
        frame_setup(SHOT_VIEW);
        kos_frame(mode, &r, 0);
    }
    sh4der_pvrx_wait_idle();
    shot(name);
}

/* One sweep step through KallistiOS's sets in the overlap way: SWEEP_FRAMES measured frames
   with the scene cut to `target` vertices, then a picture. Returns 1 when it holds 30 fps. */
static int kos_sweep_one(uint32_t target) {
    const char *name = reuse_active ? "reuse" : "overlap";
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    sh4der_pvrx_ta_t ta;
    run_t r;
    uint32_t errors;
    uint32_t f;

    shz_memset8(&r, 0u, sizeof r);
    vertex_cap = target;
    if (reuse_active)
        reuse_clear();
    for (f = 0u; f < WARM_FRAMES + SWEEP_FRAMES; f++) {
        if (f == WARM_FRAMES)
            sh4der_pvrx_ta_errors(&ta0);
        if (f == WARM_FRAMES + SWEEP_SETTLE)
            watch_reset();
        frame_setup(f);
        kos_frame(MODE_OVERLAP, &r, f >= WARM_FRAMES);
    }
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &ta);
    r.timeouts = (uint32_t)sh4der_pvrx_wait_timeouts();
    errors = ta_errors_total(&ta);
    r.frame_max_ns = watch_longest_ns(&r.flips);
    errors += r.reuse_failed;
    sweep_line(name, target, &r, errors);
    ta_line(&ta);
    if (reuse_active)
        reuse_line(&r);
    if (target < APEX_SWEEP_FIRST + MOVING_SHOT_STEPS * APEX_SWEEP_STEP)
        moving_shot(name, target);
    for (f = 0u; f < SHOT_FRAMES; f++) {
        frame_setup(SHOT_VIEW);
        kos_frame(MODE_OVERLAP, &r, 0);
    }
    sh4der_pvrx_wait_idle();
    sweep_shot(name, target);
    vertex_cap = 0u;
    return sweep_pass(&r, errors);
}

/* The sweep, from the first count up. It goes on past the first miss, so the edge is clear,
   and stops after SWEEP_MISSES_MAX misses. */
static void kos_sweep_pass(void) {
    uint32_t misses = 0u;
    uint32_t i;

    for (i = 0u; i < APEX_SWEEP_COUNT && misses < SWEEP_MISSES_MAX; i++)
        misses += !kos_sweep_one(APEX_SWEEP_FIRST + i * APEX_SWEEP_STEP);
}

/* The sweep with every batch sent fresh, then, when the DMA replay is on, again with the far
   batches replayed. */
static void kos_sweep(void) {
    reuse_active = 0;
    kos_sweep_pass();
    if (!feed_on)
        return;
    reuse_active = 1;
    kos_sweep_pass();
    reuse_active = 0;
}

/* DMA channel 2 for the replay of far batches, with its RAM arenas. */
static void feed_start(void) {
    if (!APEX_REUSE)
        return;
    if (!reuse_alloc()) {
        printf("apexframe: no RAM for the replay arenas, the replay is off\n");
        return;
    }
    feed_on = sh4der_apexfeed_init() == SH4DER_APEXFEED_OK;
    if (!feed_on)
        printf("apexframe: DMA channel 2 was not free, the replay is off\n");
}

static void feed_stop(void) {
    if (feed_on && sh4der_apexfeed_shutdown() != SH4DER_APEXFEED_OK)
        printf("apexframe: the replay DMA had to be stopped at the end\n");
    feed_on = 0;
}

/* KallistiOS's two sets; the vertex DMA stays off, so channel 2 is free for the replay. */
static void kos_pvr_init(void) {
    pvr_init_params_t params = {
        .opb_sizes = { APEX_KOS_BIN, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0,
                       PVR_BINSIZE_16 },
        .vertex_buf_size = KOS_VERTEX_BUF,
        .dma_enabled = 0,
        .opb_overflow_count = KOS_OPB_OVERFLOW
    };

    pvr_init(&params);
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    pvr_set_bg_color(0.25f, 0.3f, 0.4f);
}

static void kos_pvr_end(void) {
    sh4der_pvrx_wait_idle();
    feed_stop();
    textures_free();
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
}

static int kos_phase(void) {
    kos_pvr_init();
    if (!textures_and_headers() || (!meshes && !meshes_build())) {
        printf("apexframe: the textures or the meshes did not load\n");
        kos_pvr_end();
        return 0;
    }
    printf("apexframe: video memory free after KallistiOS's sets and the textures: %lu bytes\n",
           (unsigned long)pvr_mem_available());
    feed_start();
    if (!APEX_BANDS_ONLY) {
        kos_run(MODE_SERIAL);
        kos_run(MODE_OVERLAP);
    }
    if (APEX_SWEEP_FIRST && !APEX_BANDS_ONLY)
        kos_sweep();
    kos_pvr_end();
    return 1;
}

/* ---- the band phase ---- */

static void band_info(void) {
    uint32_t fb[2];
    uint32_t s;

    sh4der_band_frame_buffers(fb);
    printf("apexframe: bands %lu of %lu lines, sets %lu, vertex buffer %lu KB a set, "
           "budget %lu bytes a band, frame buffers %06lx %06lx\n",
           (unsigned long)band_prm.bands,
           (unsigned long)(sh4der_band_rows(&band_prm) * SH4DER_BAND_TILE),
           (unsigned long)band_prm.sets, (unsigned long)(band_prm.vertex_bytes / 1024u),
           (unsigned long)band_budget, (unsigned long)fb[0], (unsigned long)fb[1]);
    for (s = 0u; s < band_prm.sets; s++) {
        const sh4der_band_set_t *i = sh4der_band_set_info(s);

        printf("  set %lu: vertex %06lx..%06lx, opb %06lx..%06lx, tiles %06lx, end %06lx\n",
               (unsigned long)s, (unsigned long)i->vertex, (unsigned long)i->vertex_end,
               (unsigned long)i->opb, (unsigned long)i->opb_end, (unsigned long)i->tile_table,
               (unsigned long)i->end);
    }
}

/* One band run of `copies`; 0 when a wait timed out (the run stops there). */
static int band_run(uint32_t copies) {
    sh4der_band_stats_t s;
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    sh4der_pvrx_ta_t ta;
    run_t r;
    uint32_t f;
    int ok = 1;

    shz_memset8(&r, 0u, sizeof r);
    for (f = 0u; f < WARM_FRAMES + MEAS_FRAMES && ok; f++) {
        if (f == WARM_FRAMES) {
            ok = sh4der_band_wait_idle() == 0;
            sh4der_band_stats_reset();
            sh4der_pvrx_ta_errors(&ta0);
        }
        frame_setup(f);
        ok = ok && band_frame(copies, &r, f >= WARM_FRAMES);
    }
    ok = sh4der_band_wait_idle() == 0 && ok;
    sh4der_band_stats(&s);
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &ta);
    r.render_ns = s.render_ns;
    r.timeouts = s.timeouts;
    if (s.frames_shown > 1u)
        r.frame_ns = (s.flip_last_ns - s.flip_first_ns) * r.frames / (s.frames_shown - 1u);
    run_line("bands", copies, &r);
    printf("  bands: begun %lu, listed %lu, rendered %lu, frames shown %lu, stray events %lu; "
           "most vertex bytes a band %lu, most overflow block bytes %lu\n",
           (unsigned long)s.bands_begun, (unsigned long)s.bands_listed,
           (unsigned long)s.bands_rendered, (unsigned long)s.frames_shown,
           (unsigned long)s.stray_events, (unsigned long)s.vertex_used_max,
           (unsigned long)s.opb_overflow_max);
    ta_line(&ta);
    return ok;
}

/* One sweep step through the bands: as kos_sweep_one. Returns -1 when a wait timed out
   (the sweep stops), else 1 when the step holds 30 fps and 0 when it misses. */
static int band_sweep_one(uint32_t target) {
    sh4der_band_stats_t s;
    sh4der_pvrx_ta_t ta0;
    sh4der_pvrx_ta_t ta1;
    sh4der_pvrx_ta_t ta;
    run_t r;
    uint32_t errors;
    uint32_t f;
    int ok = 1;

    shz_memset8(&r, 0u, sizeof r);
    vertex_cap = target;
    for (f = 0u; f < WARM_FRAMES + SWEEP_FRAMES && ok; f++) {
        if (f == WARM_FRAMES) {
            ok = sh4der_band_wait_idle() == 0;
            sh4der_band_stats_reset();
            sh4der_pvrx_ta_errors(&ta0);
        }
        if (f == WARM_FRAMES + SWEEP_SETTLE)
            watch_reset();
        frame_setup(f);
        ok = ok && band_frame(1u, &r, f >= WARM_FRAMES);
    }
    ok = sh4der_band_wait_idle() == 0 && ok;
    sh4der_band_stats(&s);
    sh4der_pvrx_ta_errors(&ta1);
    sh4der_pvrx_ta_since(&ta1, &ta0, &ta);
    r.render_ns = s.render_ns;
    r.ta_ns = s.ta_ns;
    r.timeouts = s.timeouts;
    r.param_max = s.vertex_used_max;
    if (s.frames_shown > 1u)
        r.frame_ns = (s.flip_last_ns - s.flip_first_ns) * r.frames / (s.frames_shown - 1u);
    errors = ta_errors_total(&ta);
    r.frame_max_ns = watch_longest_ns(&r.flips);
    sweep_line("bands", target, &r, errors);
    ta_line(&ta);
    for (f = 0u; f < SHOT_FRAMES && ok; f++) {
        frame_setup(SHOT_VIEW);
        ok = band_frame(1u, &r, 0);
    }
    ok = ok && sh4der_band_wait_idle() == 0;
    if (ok)
        sweep_shot("bands", target);
    vertex_cap = 0u;
    return ok ? sweep_pass(&r, errors) : -1;
}

static void band_sweep(void) {
    uint32_t misses = 0u;
    uint32_t i;

    for (i = 0u; i < APEX_SWEEP_COUNT && misses < SWEEP_MISSES_MAX; i++) {
        const int pass = band_sweep_one(APEX_SWEEP_FIRST + i * APEX_SWEEP_STEP);

        if (pass < 0) {
            printf("apexframe: a band wait timed out, the sweep stops here\n");
            return;
        }
        misses += !pass;
    }
}

static void band_shot(uint32_t copies) {
    char name[32];
    run_t r;
    uint32_t f;

    for (f = 0u; f < SHOT_FRAMES; f++) {
        frame_setup(SHOT_VIEW);
        if (!band_frame(copies, &r, 0))
            return;
    }
    if (sh4der_band_wait_idle() != 0)
        return;
    snprintf(name, sizeof name, "bands-x%lu", (unsigned long)copies);
    shot(name);
}

static void band_params_set(void) {
    band_prm.screen_w = (uint32_t)SCREEN_W;
    band_prm.screen_h = (uint32_t)SCREEN_H;
    band_prm.bytes_per_px = 2u;
    band_prm.bands = APEX_BANDS;
    band_prm.sets = APEX_SETS;
    band_prm.vertex_bytes = BAND_VERTEX_BYTES;
    band_prm.opb_words[PVR_LIST_OP_POLY] = APEX_BAND_BIN;
    band_prm.opb_words[PVR_LIST_OP_MOD] = 0u;
    band_prm.opb_words[PVR_LIST_TR_POLY] = 16u;
    band_prm.opb_words[PVR_LIST_TR_MOD] = 0u;
    band_prm.opb_words[PVR_LIST_PT_POLY] = 16u;
    band_prm.opb_overflow = BAND_OPB_OVERFLOW;
    band_prm.bg_argb = BAND_BG_ARGB;
    band_prm.vblanks_per_frame = APEX_VBLANKS;
    band_budget = BAND_VERTEX_BYTES - BUDGET_SLACK;
}

/* The band runs, from one copy of the map up, until a run fails. */
static void band_runs(void) {
    uint32_t copies;

    if (sh4der_band_start() != 0) {
        printf("apexframe: the bands did not start\n");
        return;
    }
    band_info();
    for (copies = 1u; copies <= APEX_COPIES_MAX && !APEX_SWEEP_FIRST; copies++) {
        if (!band_run(copies)) {
            printf("apexframe: bands copies %lu: a wait timed out, the runs stop here\n",
                   (unsigned long)copies);
            break;
        }
        if (copies == 1u || copies == 2u)
            band_shot(copies);
    }
    if (APEX_SWEEP_FIRST)
        band_sweep();
    if (sh4der_band_stop() != 0)
        printf("apexframe: the bands did not stop cleanly\n");
}

static int band_phase(void) {
    pvr_init_params_t params = {
        .opb_sizes = { PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0,
                       PVR_BINSIZE_16 },
        .vertex_buf_size = KOS_SMALL_VERTEX,
        .opb_overflow_count = KOS_SMALL_OVERFLOW
    };
    int ok;

    pvr_init(&params);
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    band_params_set();
    ok = sh4der_band_init(&band_prm) == 0;
    if (!ok)
        printf("apexframe: the band sets did not fit\n");
    ok = ok && textures_and_headers();
    if (ok) {
        printf("apexframe: video memory free after the band sets and textures: %lu bytes\n",
               (unsigned long)pvr_mem_available());
        band_runs();
    }
    sh4der_pvrx_wait_idle();
    textures_free();
    sh4der_band_free();
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    return ok;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    sh4der_reset_install();
    printf("apexframe: started, strip length %d, %u bands, %u sets, %u blanks a frame, "
           "lit %d, batches of %u vertices at most, KallistiOS vertex buffer %u KB\n",
           APEX_STRIP_LEN, (unsigned)APEX_BANDS, (unsigned)APEX_SETS, (unsigned)APEX_VBLANKS,
           APEX_LIT, (unsigned)BATCH_MAX, (unsigned)KOS_VERTEX_KB);
    printf("apexframe: %u copies of the map, replay groups %u (near %u%%, arenas %u KB), "
           "16-bit uv %d, bins %u words (KallistiOS) and %u (bands)\n",
           (unsigned)APEX_INSTANCES, (unsigned)APEX_REUSE, (unsigned)APEX_REUSE_NEAR_PCT,
           (unsigned)REUSE_ARENA_KB, APEX_UV16, (unsigned)APEX_KOS_BIN,
           (unsigned)APEX_BAND_BIN);
    if (!map_load()) {
        printf("apexframe: the test map did not load\n");
        return 1;
    }
    clip_setup();
    light_setup();
    inst_setup();
    sh4der_netshot_files(SHOT_PREFIX);
    band_params_set();
    printf("apexframe: %lu batches, %lu materials, %lu textures (%lu bytes)\n",
           (unsigned long)nbatches, (unsigned long)nmaterials, (unsigned long)npak,
           (unsigned long)pak_bytes);
    watch_handle = vblank_handler_add(flip_watch, NULL);
    if (kos_phase() && !APEX_KOS_ONLY)
        band_phase();
    vblank_handler_remove(watch_handle);
    (void)cont_btn_callback(0, CONT_RESET_BUTTONS, NULL);
    printf("apexframe: done\n");
    return 0;
}
