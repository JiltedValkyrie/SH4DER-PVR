/* SH4DER-PVR spike: four ways to send a game's map to the tile accelerator.
   demo/submitbench/submitbench.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths

   The test map is loaded from the PC at start (TEST_MAP_DIR, given to build.py; the data is
   never part of this repository). It is drawn the way a game draws its map: each piece whose box
   is in view is transformed by ksma_xform_vertex32 (the clip test picked from where the box
   lies), drawn nearest first, one textured pass per piece with the baked vertex colour sent as it
   is. A strip walker joins consecutive triangles into one strip, ends the strip at a culled
   triangle, and clips a triangle that crosses the near plane or the guard band and sends it on
   its own. The camera circles the map's centre.

   The rows run that same path and differ only in the last step:
     1   RAM      the transform in RAM; each vertex written to pvr_dr_target and committed.
     1b  SQSEND   the same, each vertex sent by sh4der_sqsend_vtx.
     2   SCRATCH  the transform in the operand cache's 8 KB scratch area (CCR.ORA, 0x7c001000);
                  each vertex by pvr_dr_target.
     3   PINNED   Falco Girgis's way: the cache indexed by address bit 25 (CCR.OIX) and 8 KB of
                  lines claimed over a cached mirror of the TA input (0x92000000); each vertex is
                  written into the next line and the line written back (OCBWB), which sends it.
                  Where the lines do not hold (an emulator without OIX), the plain C path sends
                  by sh4der_sqsend_vtx and the row says so.
   Each row runs the same frames, then sends one line over the network: the SH-4's time to cull,
   transform and send, the TA's list time, the render time and the frame period, all averaged.

   Every piece of the map is split at load into batches of at most BATCH_MAX vertices (8 KB of
   32-byte records, the size of the scratch area), with the strips' indices renumbered, so every
   row draws the same batches. */

#include <kos.h>
#include <dc/cache.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_xform.h>

#include "sh4der_pvrx.h"
#include "sh4der_sqsend.h"
#include "sh4der_netload.h"

#ifndef TEST_MAP_DIR
#error "give the test map's folder: build.py --map-dir"
#endif
#define MAP_TEXT(x)   #x
#define MAP_STRING(x) MAP_TEXT(x)

KOS_INIT_FLAGS(INIT_DEFAULT);   /* the loader starts the network itself */

/* The file layout (the folder's FORMAT.md). */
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

/* Batches. */
#define BATCH_MAX        256u          /* 8 KB of 32-byte records */
#define CHUNK_VERTS_MAX  4096u

/* The view. */
#define SCREEN_W         640.0f
#define SCREEN_H         480.0f
#define FOCAL            420.0f
#define NEAR_Z           0.0625f
#define FAR_Z            1000.0f
#define GUARD            2.0f
#define ORBIT_RADIUS_K   0.95f         /* times the map's largest half-extent */
#define ORBIT_HEIGHT_K   0.55f
#define ORBIT_TURN       0.0065f       /* radians per frame */

/* The clipped polygon: a triangle cut by five planes has at most eight corners. */
#define CLIP_MAX         8u
#define CLIP_PLANES      5u

/* The rows. */
#define WARM_FRAMES      30u
#define MEAS_FRAMES      240u
#define VERTEX_BUF_BYTES (2560 * 1024)
#define UPLOAD_TIMEOUT   500000u
#define TEXT_MAX         160u

/* The scratch area and the pinned lines. */
#define SCRATCH_BASE     0x7c001000u
#define PINNED_BASE      0x92000000u   /* a cached mirror of the TA input, address bit 25 set */
#define PINNED_BYTES     8192u
#define PINNED_LINES     (PINNED_BYTES / 32u)

enum {
    ROW_RAM,
    ROW_SQSEND,
    ROW_SCRATCH,
    ROW_PINNED,
    ROWS
};

/* How a vertex leaves the walker. */
enum {
    SEND_DR,
    SEND_SQ,
    SEND_LINE
};

typedef struct {
    uint16_t kind;
    uint16_t two_sided;
    int pak;                    /* the pak entry of its texture, -1 for none */
} material_t;

typedef struct {
    uint32_t first_vtx;         /* into vtx_pool */
    uint32_t nverts;
    uint32_t first_idx;         /* into idx_pool: strips, each a length then local indices */
    uint32_t nidx;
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
    int mode;                   /* the clip test ksma_xform_vertex32 runs */
} drawn_t;

/* One corner of a clipped polygon: view position, texture and colour channels. */
typedef struct {
    float x;
    float y;
    float z;
    float u;
    float v;
    float a;
    float r;
    float g;
    float b;
} corner_t;

/* The walker's send state. */
typedef struct {
    uint32_t sq;
    uint32_t line;
    uint32_t triangles;
} send_t;

/* The walker's run state: the vertex held back from the strip being built, -1 for none. */
typedef struct {
    int32_t pending;
} run_t;

typedef struct {
    uint64_t sh4_ns;
    uint64_t list_ns;
    uint64_t render_ns;
    uint64_t frame_ns;
    uint32_t frames;
    uint32_t triangles;
} row_result_t;

static const char *const row_names[ROWS] = { "1 RAM", "1b SQSEND", "2 SCRATCH", "3 PINNED" };

static uint8_t *geo;
static uint8_t *pak;
static material_t *materials;
static uint32_t nmaterials;
static pak_entry_t *pak_entries;
static uint32_t npak;
static pvr_ptr_t *pak_vram;

static uint32_t *vtx_pool;      /* 32-byte source records: x y z u v n n argb */
static uint16_t *idx_pool;
static batch_t *batches;
static uint32_t nbatches;
static drawn_t *drawn;
static uint32_t ndrawn;
static float map_lo[3];
static float map_hi[3];

static pvr_poly_hdr_t *hdr_base;   /* one per material, 32-byte aligned */

static float xf_ram[BATCH_MAX * VTX_WORDS] __attribute__((aligned(32)));
static uint8_t codes[BATCH_MAX];

static float view_m[16] __attribute__((aligned(32)));   /* world to view, column after column */
static float eye[3];
static ksma_clip_t clip;
static int pinned_works;
static row_result_t results[ROWS];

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

/* ---- load ---- */

static uint8_t *load_file(const char *name, uint32_t *size) {
    char path[TEXT_MAX];
    FILE *f;
    long n;
    uint8_t *buf;

    snprintf(path, sizeof path, "%s/%s", MAP_STRING(TEST_MAP_DIR), name);
    f = fopen(path, "rb");
    if (!f) {
        printf("submitbench: cannot open %s\n", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = memalign(32, ((uint32_t)n + 63u) & ~31u);
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    *size = (uint32_t)n;
    return buf;
}

static int pak_parse(uint32_t size) {
    uint32_t i;

    if (size < PAK_FIRST_ENTRY || rd32(pak) != PAK_MAGIC)
        return 0;
    npak = rd32(pak + 4u);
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

/* Opens a new batch for material mat. */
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

/* Splits every piece into batches of at most BATCH_MAX vertices, strip by strip. */
static int batches_build(void) {
    const uint32_t nchunks = rd32(geo + 16u);
    const uint32_t nverts = rd32(geo + 20u);
    const uint32_t nidx = rd32(geo + 24u);
    const uint8_t *chunks = geo + rd32(geo + 72u);
    const uint8_t *src_v = geo + rd32(geo + 76u);
    const uint16_t *src_i = (const uint16_t *)(const void *)(geo + rd32(geo + 80u));
    static int16_t local[CHUNK_VERTS_MAX];
    uint32_t pool_v = 0u;
    uint32_t pool_i = 0u;
    uint32_t c;

    /* a vertex is copied at most once per strip it is in */
    vtx_pool = memalign(32, (nidx + nverts) * VTX_BYTES);
    idx_pool = malloc(nidx * 2u * sizeof(uint16_t));
    batches = calloc(nidx, sizeof *batches);
    if (!vtx_pool || !idx_pool || !batches)
        return 0;
    for (c = 0u; c < nchunks; c++) {
        const uint8_t *ch = chunks + c * CHUNK_BYTES;
        const uint16_t mat = rd16(ch + 2u);
        const uint32_t fi = rd32(ch + 4u);
        const uint32_t icount = rd32(ch + 8u);
        const uint32_t fv = rd32(ch + 12u);
        const uint32_t vcount = rd32(ch + 16u);
        uint32_t j = fi;
        batch_t *b = NULL;
        uint32_t k;

        if (vcount > CHUNK_VERTS_MAX || mat >= nmaterials)
            continue;
        while (j < fi + icount) {
            const uint32_t n = src_i[j];
            uint32_t fresh = 0u;

            if (b)
                for (k = 0u; k < n; k++)
                    fresh += local[src_i[j + 1u + k]] < 0;
            if (!b || b->nverts + fresh > BATCH_MAX) {
                for (k = 0u; k < vcount; k++)
                    local[k] = -1;
                b = batch_open(pool_v, pool_i, mat);
            }
            idx_pool[pool_i++] = (uint16_t)n;
            for (k = 0u; k < n; k++) {
                const uint32_t li = src_i[j + 1u + k];

                if (local[li] < 0) {
                    const uint8_t *sv = src_v + (fv + li) * VTX_BYTES;
                    uint32_t *dv = vtx_pool + pool_v * VTX_WORDS;
                    uint32_t w;

                    for (w = 0u; w < VTX_WORDS; w++)
                        dv[w] = rd32(sv + 4u * w);
                    for (w = 0u; w < 3u; w++) {
                        const float p = rdf(sv + 4u * w);

                        b->lo[w] = p < b->lo[w] ? p : b->lo[w];
                        b->hi[w] = p > b->hi[w] ? p : b->hi[w];
                    }
                    local[li] = (int16_t)b->nverts++;
                    pool_v++;
                }
                idx_pool[pool_i++] = (uint16_t)local[li];
            }
            b->nidx = pool_i - b->first_idx;
            j += n + 1u;
        }
    }
    drawn = malloc(nbatches * sizeof *drawn);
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
    return batches_build();
}

static void upload(pvr_ptr_t dst, const void *src, uint32_t bytes) {
    if (sh4der_pvrx_vram_upload(dst, src, (bytes + 31u) & ~31u, SH4DER_PVRX_AREA_64,
                                UPLOAD_TIMEOUT) != 0)
        sh4der_netload_log("submitbench: a texture upload did not finish");
}

static pvr_list_t list_of(uint16_t kind) {
    if (kind == KIND_BLEND)
        return PVR_LIST_TR_POLY;
    if (kind == KIND_PUNCH)
        return PVR_LIST_PT_POLY;
    return PVR_LIST_OP_POLY;
}

/* One header per material. Back faces are culled by the walker, so the PVR culls nothing. */
static void textures_and_headers(void) {
    pvr_poly_cxt_t cxt;
    uint32_t i;

    for (i = 0u; i < npak; i++) {
        pak_vram[i] = pvr_mem_malloc((pak_entries[i].size + 31u) & ~31u);
        upload(pak_vram[i], pak + pak_entries[i].offset, pak_entries[i].size);
    }
    hdr_base = memalign(32, nmaterials * sizeof *hdr_base);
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
        cxt.gen.culling = PVR_CULLING_NONE;
        pvr_poly_compile(&hdr_base[i], &cxt);
    }
}

/* ---- the view ---- */

/* The camera on its circle round the map's centre, frame f of a row. */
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
        const float h = 0.5f * (map_hi[k] - map_lo[k]);

        centre[k] = map_lo[k] + h;
        half = h > half ? h : half;
    }
    sc = shz_sincosf((float)f * ORBIT_TURN);
    eye[0] = centre[0] + half * ORBIT_RADIUS_K * sc.cos;
    eye[1] = centre[1] + half * ORBIT_RADIUS_K * sc.sin;
    eye[2] = centre[2] + half * ORBIT_HEIGHT_K;
    for (k = 0u; k < 3u; k++)
        fw[k] = centre[k] - eye[k];
    inv = shz_inv_sqrtf(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
    for (k = 0u; k < 3u; k++)
        fw[k] *= inv;
    /* right = forward x world up (z), up = right x forward */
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
}

static void clip_setup(void) {
    clip.kx = SCREEN_W * 0.5f * shz_invf(FOCAL);
    clip.ky = SCREEN_H * 0.5f * shz_invf(FOCAL);
    clip.gkx = GUARD * clip.kx;
    clip.gky = GUARD * clip.ky;
    clip.near_z = NEAR_Z;
    clip.far_z = FAR_Z;
}

/* ---- culling ---- */

/* -1 when the batch's box is wholly outside one plane; otherwise the clip test its vertices
   need: none when every corner is inside the sides, the sides only when every corner is in
   front of the near plane and inside the guard band, else the full test. */
static int box_mode(const batch_t *b) {
    uint32_t all = 0x7fu;
    uint32_t any = 0u;
    unsigned c;

    for (c = 0u; c < 8u; c++) {
        const float x = (c & 1u) ? b->hi[0] : b->lo[0];
        const float y = (c & 2u) ? b->hi[1] : b->lo[1];
        const float z = (c & 4u) ? b->hi[2] : b->lo[2];
        const shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(x, y, z));
        const uint32_t code = ksma_clip_full(p.x, p.y, p.z, &clip);

        all &= code;
        any |= code;
    }
    if (all & ~KSMA_CLIP_GUARD)
        return -1;
    if (!any)
        return KSMA_XFORM_NONE;
    if (!(any & (KSMA_CLIP_NEAR | KSMA_CLIP_FAR | KSMA_CLIP_GUARD)))
        return KSMA_XFORM_SIDES;
    return KSMA_XFORM_FULL;
}

static int drawn_nearer(const void *a, const void *b) {
    const float da = ((const drawn_t *)a)->d;
    const float db = ((const drawn_t *)b)->d;

    return (da > db) - (da < db);
}

/* The batches in view, nearest first. */
static void cull_and_sort(void) {
    uint32_t i;

    shz_xmtrx_load_unaligned_4x4(view_m);
    ndrawn = 0u;
    for (i = 0u; i < nbatches; i++) {
        const batch_t *b = &batches[i];
        const int mode = box_mode(b);
        float d = 0.0f;
        unsigned k;

        if (mode < 0)
            continue;
        for (k = 0u; k < 3u; k++) {
            const float c = 0.5f * (b->lo[k] + b->hi[k]) - eye[k];

            d += c * c;
        }
        drawn[ndrawn].d = d;
        drawn[ndrawn].batch = i;
        drawn[ndrawn].mode = mode;
        ndrawn++;
    }
    qsort(drawn, ndrawn, sizeof *drawn, drawn_nearer);
}

/* ---- sending ---- */

/* Writes one cache line back to the address it caches: here, a 32-byte burst into the TA. */
static inline void line_write_back(void *line) {
    __asm__ __volatile__("ocbwb @%0" : : "r"(line) : "memory");
}

/* One finished vertex, out by the row's way. */
static inline __attribute__((always_inline)) void vertex_out(send_t *s, const int how,
                                                            uint32_t flags, float x, float y,
                                                            float z, float u, float v,
                                                            uint32_t argb) {
    pvr_vertex_t *o;

    if (how == SEND_SQ) {
        s->sq = sh4der_sqsend_vtx(s->sq, flags, x, y, z, u, v, argb);
        return;
    }
    if (how == SEND_DR)
        o = (pvr_vertex_t *)pvr_dr_target();
    else
        o = (pvr_vertex_t *)(uintptr_t)(PINNED_BASE + 32u * (s->line++ & (PINNED_LINES - 1u)));
    o->flags = flags;
    o->x = x;
    o->y = y;
    o->z = z;
    o->u = u;
    o->v = v;
    o->argb = argb;
    o->oargb = 0u;
    if (how == SEND_DR)
        pvr_dr_commit(o);
    else
        line_write_back(o);
}

/* A transformed vertex (view x y z, u v in floats 0..4 of xf) projected and sent. */
static inline __attribute__((always_inline)) void strip_vertex(send_t *s, const int how,
                                                              const float *xf,
                                                              const uint32_t *argb,
                                                              uint32_t i, uint32_t flags) {
    const float *p = &xf[i * VTX_WORDS];
    const float inv = shz_invf_fsrra(p[2]);
    const float sx = SCREEN_W * 0.5f + FOCAL * p[0] * inv;
    const float sy = SCREEN_H * 0.5f - FOCAL * p[1] * inv;

    vertex_out(s, how, flags, sx, sy, inv, p[3], p[4], argb[i * VTX_WORDS]);
}

/* 1 when the view-space triangle a b c faces away from the eye. The view basis is left-handed,
   so a front face's normal points away from its own position. */
static inline int back_facing(const float *a, const float *b, const float *c) {
    const float e1x = b[0] - a[0];
    const float e1y = b[1] - a[1];
    const float e1z = b[2] - a[2];
    const float e2x = c[0] - a[0];
    const float e2y = c[1] - a[1];
    const float e2z = c[2] - a[2];
    const float nx = e1y * e2z - e1z * e2y;
    const float ny = e1z * e2x - e1x * e2z;
    const float nz = e1x * e2y - e1y * e2x;

    return nx * a[0] + ny * a[1] + nz * a[2] <= 0.0f;
}

static void corner_load(corner_t *k, const float *p, uint32_t argb) {
    k->x = p[0];
    k->y = p[1];
    k->z = p[2];
    k->u = p[3];
    k->v = p[4];
    k->a = (float)(argb >> 24);
    k->r = (float)((argb >> 16) & 0xffu);
    k->g = (float)((argb >> 8) & 0xffu);
    k->b = (float)(argb & 0xffu);
}

/* The signed distance of a corner from clip plane n: inside when not negative. */
static float plane_side(const corner_t *k, unsigned n) {
    switch (n) {
    case 0:
        return k->z - NEAR_Z;
    case 1:
        return clip.gkx * k->z - k->x;
    case 2:
        return clip.gkx * k->z + k->x;
    case 3:
        return clip.gky * k->z - k->y;
    default:
        return clip.gky * k->z + k->y;
    }
}

static void corner_lerp(corner_t *o, const corner_t *p, const corner_t *q, float t) {
    o->x = p->x + (q->x - p->x) * t;
    o->y = p->y + (q->y - p->y) * t;
    o->z = p->z + (q->z - p->z) * t;
    o->u = p->u + (q->u - p->u) * t;
    o->v = p->v + (q->v - p->v) * t;
    o->a = p->a + (q->a - p->a) * t;
    o->r = p->r + (q->r - p->r) * t;
    o->g = p->g + (q->g - p->g) * t;
    o->b = p->b + (q->b - p->b) * t;
}

/* Cuts polygon in (n corners) by plane `plane` into out; returns the corners left. */
static unsigned clip_plane(const corner_t *in, unsigned n, corner_t *out, unsigned plane) {
    unsigned m = 0u;
    unsigned i;

    for (i = 0u; i < n; i++) {
        const corner_t *p = &in[i];
        const corner_t *q = &in[i + 1u == n ? 0u : i + 1u];
        const float dp = plane_side(p, plane);
        const float dq = plane_side(q, plane);

        if (dp >= 0.0f)
            out[m++] = *p;
        if ((dp >= 0.0f) != (dq >= 0.0f))
            corner_lerp(&out[m++], p, q, dp * shz_invf(dp - dq));
    }
    return m;
}

static uint32_t corner_argb(const corner_t *k) {
    return ((uint32_t)k->a << 24) | ((uint32_t)k->r << 16) | ((uint32_t)k->g << 8)
           | (uint32_t)k->b;
}

/* One triangle crossing the near plane or the guard band: clipped, then sent on its own as a
   strip that zig-zags across the polygon. */
static inline __attribute__((always_inline)) void clip_send(send_t *s, const int how,
                                                           const float *xf,
                                                           const uint32_t *argb, uint32_t ia,
                                                           uint32_t ib, uint32_t ic) {
    corner_t poly[2][CLIP_MAX];
    unsigned n = 3u;
    unsigned cur = 0u;
    unsigned plane;
    unsigned lo = 0u;
    unsigned hi;
    unsigned sent;

    corner_load(&poly[0][0], &xf[ia * VTX_WORDS], argb[ia * VTX_WORDS]);
    corner_load(&poly[0][1], &xf[ib * VTX_WORDS], argb[ib * VTX_WORDS]);
    corner_load(&poly[0][2], &xf[ic * VTX_WORDS], argb[ic * VTX_WORDS]);
    for (plane = 0u; plane < CLIP_PLANES && n >= 3u; plane++) {
        n = clip_plane(poly[cur], n, poly[cur ^ 1u], plane);
        cur ^= 1u;
    }
    if (n < 3u)
        return;
    hi = n - 1u;
    for (sent = 0u; sent < n; sent++) {
        const corner_t *k = (sent & 1u) ? &poly[cur][hi--] : &poly[cur][lo++];
        const float inv = shz_invf(k->z);
        const float sx = SCREEN_W * 0.5f + FOCAL * k->x * inv;
        const float sy = SCREEN_H * 0.5f - FOCAL * k->y * inv;
        const uint32_t flags = sent + 1u == n ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;

        vertex_out(s, how, flags, sx, sy, inv, k->u, k->v, corner_argb(k));
    }
    s->triangles += n - 2u;
}

static inline __attribute__((always_inline)) void run_end(send_t *s, const int how,
                                                         const float *xf,
                                                         const uint32_t *argb, run_t *r) {
    if (r->pending >= 0) {
        strip_vertex(s, how, xf, argb, (uint32_t)r->pending, PVR_CMD_VERTEX_EOL);
        r->pending = -1;
    }
}

/* Triangle k of a strip, (s[k], s[k+1], s[k+2]) in strip order; odd ones wind the other way. */
static inline __attribute__((always_inline)) void walk_tri(send_t *s, const int how,
                                                          const float *xf,
                                                          const uint32_t *argb, run_t *r,
                                                          uint32_t ia, uint32_t ib,
                                                          uint32_t ic, int odd, int cull) {
    const uint8_t oa = codes[ia];
    const uint8_t ob = codes[ib];
    const uint8_t oc = codes[ic];
    const float *a = &xf[ia * VTX_WORDS];
    const float *b = &xf[ib * VTX_WORDS];
    const float *c = &xf[ic * VTX_WORDS];
    const uint32_t reject = oa & ob & oc & (uint32_t)~KSMA_CLIP_GUARD;
    int away = 0;

    if (cull)
        away = odd ? back_facing(b, a, c) : back_facing(a, b, c);
    if (reject || away) {
        run_end(s, how, xf, argb, r);
        return;
    }
    if ((oa | ob | oc) & (KSMA_CLIP_NEAR | KSMA_CLIP_GUARD)) {
        run_end(s, how, xf, argb, r);
        if (odd)
            clip_send(s, how, xf, argb, ib, ia, ic);
        else
            clip_send(s, how, xf, argb, ia, ib, ic);
        return;
    }
    if (r->pending < 0) {
        strip_vertex(s, how, xf, argb, ia, PVR_CMD_VERTEX);
        r->pending = (int32_t)ib;
    }
    strip_vertex(s, how, xf, argb, (uint32_t)r->pending, PVR_CMD_VERTEX);
    r->pending = (int32_t)ic;
    s->triangles++;
}

/* Every strip of a batch. */
static inline __attribute__((always_inline)) void walk_batch(send_t *s, const int how,
                                                            const batch_t *b,
                                                            const float *xf) {
    const uint32_t *argb = &vtx_pool[b->first_vtx * VTX_WORDS + ARGB_WORD];
    const uint16_t *p = &idx_pool[b->first_idx];
    const uint16_t *const end = p + b->nidx;
    const int cull = !materials[b->material].two_sided;
    run_t r = { -1 };

    while (p < end) {
        const uint32_t n = *p++;
        const uint16_t *st = p;
        uint32_t tris = n >= 3u ? n - 2u : 0u;

        p += n;
        while (tris) {
            walk_tri(s, how, xf, argb, &r, st[0], st[1], st[2], 0, cull);
            if (!--tris)
                break;
            walk_tri(s, how, xf, argb, &r, st[1], st[2], st[3], 1, cull);
            st += 2;
            tris--;
        }
        run_end(s, how, xf, argb, &r);
    }
}

/* The ways a row sends, each its own copy of the walker. */
static void walk_dr(send_t *s, const batch_t *b, const float *xf) {
    walk_batch(s, SEND_DR, b, xf);
}

static void walk_sq(send_t *s, const batch_t *b, const float *xf) {
    walk_batch(s, SEND_SQ, b, xf);
}

static void walk_line(send_t *s, const batch_t *b, const float *xf) {
    walk_batch(s, SEND_LINE, b, xf);
}

/* The drawn batches of one list, nearest first. */
static uint32_t pass(unsigned row, uint16_t kind) {
    const int sq_row = row == ROW_SQSEND || (row == ROW_PINNED && !pinned_works);
    float *xf = row == ROW_SCRATCH ? (float *)(uintptr_t)SCRATCH_BASE : xf_ram;
    send_t s = { 0u, 0u, 0u };
    int last_mat = -1;
    uint32_t i;

    shz_xmtrx_load_unaligned_4x4(view_m);
    if (sq_row)
        s.sq = sh4der_sqsend_begin();
    for (i = 0u; i < ndrawn; i++) {
        const batch_t *b = &batches[drawn[i].batch];
        const float *src = (const float *)(const void *)&vtx_pool[b->first_vtx * VTX_WORDS];

        if (b->kind != kind)
            continue;
        if (b->material != last_mat) {
            if (sq_row)
                s.sq = sh4der_sqsend_hdr(s.sq, &hdr_base[b->material]);
            else
                pvr_prim(&hdr_base[b->material], sizeof hdr_base[0]);
            last_mat = b->material;
        }
        ksma_xform_vertex32(xf, codes, src, b->nverts, drawn[i].mode, &clip);
        if (sq_row)
            walk_sq(&s, b, xf);
        else if (row == ROW_PINNED)
            walk_line(&s, b, xf);
        else
            walk_dr(&s, b, xf);
    }
    if (sq_row)
        sh4der_sqsend_end(s.sq);
    return s.triangles;
}

/* ---- the cache modes ---- */

static void scratch_on(void) {
    const int old = irq_disable();

    arch_dcache_purge_all();
    dcache_toggle_ocram(true);
    irq_restore(old);
}

static void scratch_off(void) {
    const int old = irq_disable();

    arch_dcache_purge_all();
    dcache_toggle_ocram(false);
    irq_restore(old);
}

/* The cache indexed by bit 25, and every line of the half that bit selects claimed over the
   TA mirror, without reading it (MOVCA.L). */
static void pinned_on(void) {
    const int old = irq_disable();
    uint32_t a;

    arch_dcache_purge_all();
    dcache_toggle_ocindex(true);
    for (a = PINNED_BASE; a < PINNED_BASE + PINNED_BYTES; a += 32u)
        __asm__ __volatile__("movca.l r0, @%0" : : "r"(a) : "r0", "memory");
    irq_restore(old);
}

/* The lines dropped without writing them back (they cache the TA), then the usual index. */
static void pinned_off(void) {
    const int old = irq_disable();

    dcache_inval_range(PINNED_BASE, PINNED_BYTES);
    arch_dcache_purge_all();
    dcache_toggle_ocindex(false);
    irq_restore(old);
}

/* 1 when a byte written to the pinned lines reads back: the cache holds them. */
static int pinned_check(void) {
    volatile uint8_t *p = (volatile uint8_t *)(uintptr_t)PINNED_BASE;
    int ok;

    pinned_on();
    p[0] = 0x5a;
    ok = p[0] == 0x5a;
    pinned_off();
    return ok;
}

/* ---- the rows ---- */

static void frame(unsigned row, row_result_t *r, int measure) {
    pvr_stats_t st;
    uint64_t t0;
    uint64_t t1;
    uint32_t tris = 0u;

    sh4der_pvrx_wait_idle();
    pvr_get_stats(&st);
    sh4der_pvrx_scene_begin();
    t0 = timer_ns_gettime64();
    cull_and_sort();
    if (row == ROW_SCRATCH)
        scratch_on();
    if (row == ROW_PINNED && pinned_works)
        pinned_on();
    pvr_list_begin(PVR_LIST_OP_POLY);
    tris += pass(row, KIND_OPAQUE);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_PT_POLY);
    tris += pass(row, KIND_PUNCH);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    tris += pass(row, KIND_BLEND);
    pvr_list_finish();
    if (row == ROW_PINNED && pinned_works)
        pinned_off();
    if (row == ROW_SCRATCH)
        scratch_off();
    t1 = timer_ns_gettime64();
    sh4der_pvrx_scene_finish();
    if (measure) {
        r->sh4_ns += t1 - t0;
        r->list_ns += st.reg_last_time;
        r->render_ns += st.rnd_last_time;
        r->frame_ns += st.frame_last_time;
        r->frames++;
        r->triangles = tris;
    }
}

static void row_run(unsigned row) {
    row_result_t *r = &results[row];
    char line[TEXT_MAX];
    const char *note = "";
    uint32_t f;
    uint32_t us_div;

    shz_memset8(r, 0u, sizeof *r);
    for (f = 0u; f < WARM_FRAMES + MEAS_FRAMES; f++) {
        frame_setup(f);
        frame(row, r, f >= WARM_FRAMES);
        sh4der_netload_poll();
    }
    if (row == ROW_PINNED && !pinned_works)
        note = " (lines not pinned: store-queue C path)";
    us_div = r->frames * 1000u;
    snprintf(line, sizeof line,
             "submitbench row %s: sh4 %lu us, list %lu us, render %lu us, frame %lu us, "
             "triangles %lu%s",
             row_names[row], (unsigned long)(r->sh4_ns / us_div),
             (unsigned long)(r->list_ns / us_div), (unsigned long)(r->render_ns / us_div),
             (unsigned long)(r->frame_ns / us_div), (unsigned long)r->triangles, note);
    sh4der_netload_log(line);
}

static void net_cleanup(void) {
    pvr_shutdown();
}

int main(void) {
    pvr_init_params_t params = {
        .opb_sizes = { PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0,
                       PVR_BINSIZE_16 },
        .vertex_buf_size = VERTEX_BUF_BYTES
    };
    char line[TEXT_MAX];
    unsigned row;

    sh4der_netload_mark("main started");
    if (!map_load()) {
        sh4der_netload_mark("the test map did not load");
        for (;;)
            thd_sleep(1000);
    }
    sh4der_netload_start(net_cleanup);
    pvr_init(&params);
    sh4der_pvrx_wait_hook(1);
    pvr_set_bg_color(0.25f, 0.3f, 0.4f);
    textures_and_headers();
    clip_setup();
    pinned_works = pinned_check();
    snprintf(line, sizeof line, "submitbench: %lu batches, %lu materials, %lu textures, lines %s",
             (unsigned long)nbatches, (unsigned long)nmaterials, (unsigned long)npak,
             pinned_works ? "pinned" : "not pinned");
    sh4der_netload_log(line);
    for (;;)
        for (row = 0u; row < ROWS; row++)
            row_run(row);
    return 0;
}
