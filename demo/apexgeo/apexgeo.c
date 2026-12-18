/* SH4DER-PVR demo: test maps drawn through the fast mesh path, with a screenshot of each view
   and the parameter bytes the tile accelerator stored, against the bytes worked out from the
   strips.
   demo/apexgeo/apexgeo.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths

   The maps are read from the PC at start (MAP_ROOT, given to build.py; no map is part of this
   repository). Each map's vertex records are put in the mesh record layout where they lie in
   the loaded file, and each chunk becomes one indexed mesh over them (ksma_mesh_adopt), so a
   map needs no copy beside its file. Every chunk is drawn with ksma_mesh_draw under the bench
   camera, opaque, punch-through and blended lists in turn.

   Dense scenes can be built on the console instead of read from the PC (a scene with a split
   in the scene list). Every triangle of the loaded map is cut into split x split smaller ones
   by lines parallel to its sides, each with its position, texture coordinates and colour
   blended from the corners, so the picture stays the same. Each row of small triangles is one
   strip: 1 + 2 / split vertices sent a triangle. Split 2 gives 4 times the triangles, split 3
   gives 9 times. Building one takes a moment; reading a dense map over dcload takes minutes.

   For each map and each view the program takes a screenshot, then draws a few frames and
   prints one line: the chunks by path, the vertices sent, the bytes the tile accelerator wrote
   into its parameter buffer (KallistiOS's vertex buffer reading) and the bytes worked out from
   the strips of the chunks sent by the fast path. The parameter bytes a frame asks for are
   capped so the buffer cannot overflow, and a map that needs more is drawn in part, with its
   line saying how many chunks did not fit. How the cap works:
   - A reserve the size of the largest chunk's clipping-path worst case (every triangle cut by
     the near plane into two pieces) is kept back from the start of each frame.
   - A chunk is drawn only when its fast-path bytes, plus a margin, fit the bytes left.
   - A chunk that went by the fast path is charged those bytes.
   - A chunk that went by the clipping path is charged its clipping-path worst case. When the
     bytes left cannot cover that, the reserve has been used and the frame draws no more.

   Every header asks the tile accelerator to cut strips into pieces of six triangles (the
   group bit and the strip length in the header's command word); without it each piece holds
   two triangles, and each piece stores its own header words and vertices.

   Every wait has a timeout. A wait that fails or times out prints a line and the program goes
   straight to its shutdown. Maps are read in pieces with a line per megabyte, and the free RAM
   is printed before and after each map.

   When every map is done the program shuts the PVR down and returns, and dcload-ip comes back. */

#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_mesh.h>

#include "sh4der_reset.h"
#include "sh4der_pvrx.h"
#include "sh4der_sqsend.h"
#include "sh4der_netload.h"

#ifndef MAP_ROOT
#error "give the folder that holds the map folders: build.py --map-root"
#endif
#ifndef SHOT_PREFIX
#define SHOT_PREFIX "/pc/j/dev/kosmos-scratch/pvr-shots/apexgeo-"
#endif
#define TEXT(x)   #x
#define STRING(x) TEXT(x)

KOS_INIT_FLAGS(INIT_DEFAULT);

/* The file layout (tools/apex/dcbs.py). */
#define GEO_MAGIC        0x53424344u   /* "DCBS" */
#define PAK_MAGIC        0x4d424344u   /* "DCBM" */
#define GEO_HEADER       128u
#define MAT_BYTES        16u
#define CHUNK_BYTES      48u
#define VTX_BYTES        32u
#define VTX_WORDS        8u
#define ARGB_WORD        7u
#define PAK_ENTRY_BYTES  32u
#define PAK_FIRST_ENTRY  8u
#define NO_TEXTURE       0xffffffffu
#define FMT_VQ_FLAG      2u

enum {
    KIND_OPAQUE = 0,
    KIND_BLEND = 1,
    KIND_PUNCH = 3
};

/* The view: the submit-path bench's camera. */
#define SCREEN_W         640.0f
#define SCREEN_H         480.0f
#define FOCAL            420.0f
#define NEAR_Z           0.0625f
#define FAR_Z            1000.0f
#define GUARD            2.0f
#define ORBIT_RADIUS_K   0.95f
#define ORBIT_HEIGHT_K   0.55f
#define ORBIT_TURN       0.0065f

/* The parameter buffer. KallistiOS puts each TA set and its frame buffer in one 4 MB half of
   video memory, so one set's vertex buffer, its object pointer blocks (32-word opaque bins,
   16-word punch-through and blended bins, four overflow sets), its tile matrix and a 640 x 480
   16-bit frame must fit in 4 MB, with room left for the textures. */
#define VERTEX_BUF_BYTES (2752u * 1024u)
#define OPB_OVERFLOW     4
/* The bytes a frame may ask the parameter buffer for: the vertex buffer less a margin. */
#define PARAM_BUDGET     (VERTEX_BUF_BYTES - 64u * 1024u)
#define PIECE_TRIANGLES  6u            /* the strip length the headers ask for */
#define CHARGE_MARGIN    16u           /* a fast chunk is charged its bytes plus 1/16 */
#define CLIP_TRI_BYTES   168u          /* the clipping path's worst triangle: 2 pieces of 3 */
#define HDR_GROUP_EN     (1u << 23)    /* command word: take the strip length below */
#define HDR_STRIP_LEN_6  (3u << 18)    /* command word: pieces of six triangles */
#define PIECE_HEADER_B   12u           /* ISP/TSP, TSP and texture words */
#define VTX_B_TEXTURED   24u           /* x y z u v colour */
#define VTX_B_PLAIN      16u           /* x y z colour */

/* The run. */
#define LOAD_ROOM        (1024u * 1024u)   /* RAM kept free beside a map file: stack, scratch */
#define READ_PIECE       (256u * 1024u)    /* bytes read from the PC in one call */
#define READ_NOTE        (1024u * 1024u)   /* a line every this many bytes read */
#define WARM_FRAMES      2u
#define MEAS_FRAMES      8u
#define VIEW_COUNT       2u
#define TEXT_MAX         192u

#ifndef APEXGEO_READ_DENSE
#define APEXGEO_READ_DENSE 0           /* 1: also read dense-090k from the PC (minutes) */
#endif
#define COLOUR_MOST      255.0f        /* one 8-bit colour channel */

/* One scene: a map folder read from the PC, drawn as it is (split 0) or built denser on the
   console (split 2 or more). Scenes from the same folder in a row share one read. */
typedef struct {
    const char *folder;
    const char *name;           /* the name in the lines and screenshots */
    uint32_t split;
} scene_t;

static const scene_t scenes[] = {
    { "bench-map", "bench-map", 0u },
    { "bench-map", "gen-090k", 2u },
    { "bench-map", "gen-200k", 3u },
    { "apex/maps/real-restrip", "real-restrip", 0u },
#if APEXGEO_READ_DENSE
    { "apex/maps/dense-090k", "dense-090k", 0u },
#endif
};
#define SCENE_COUNT (sizeof scenes / sizeof scenes[0])

static const uint32_t view_frames[VIEW_COUNT] = { 0u, 120u };

typedef struct {
    uint16_t kind;
    uint16_t two_sided;
    int pak;                    /* the pak entry of its texture, -1 for none */
} material_t;

typedef struct {
    uint32_t tag;
    uint32_t offset;
    uint32_t size;
    uint16_t side;
    uint8_t fmt;
    uint8_t flags;
} pak_entry_t;

typedef struct {
    ksma_mesh_t mesh;
    uint32_t param_bytes;       /* what the TA stores for the chunk's strips, pieces of six */
    uint32_t charge;            /* what the fast path is charged: param_bytes and a margin */
    uint32_t clip_charge;       /* the most the clipping path can store for it */
    uint16_t kind;
    uint16_t vtx_b;             /* bytes the TA stores for one of its vertices */
} chunk_t;

typedef struct {
    uint32_t paths[KSMA_MESH_REFUSED + 1];
    uint32_t sent;              /* vertices sent */
    uint32_t predicted;         /* parameter bytes of the chunks sent by the fast path */
    uint32_t skipped;           /* chunks that did not fit the byte or vertex budget */
    uint32_t charged;           /* the bytes charged to the budget */
    uint32_t pad[7];
} __attribute__((aligned(32))) frame_count_t;  /* 64 bytes on 32, for shz_memset8 */

static uint8_t *pak;
static pak_entry_t *pak_entries;
static uint32_t npak;
static pvr_ptr_t *pak_vram;

static uint8_t *geo;
static material_t *materials;
static uint32_t nmaterials;
static chunk_t *chunks;         /* the chunks drawn: the map's own, or a built set */
static uint32_t nchunks;
static chunk_t *file_chunks;    /* the map's own chunks while a built set is drawn */
static uint32_t file_nchunks;
static ksma_mesh_vtx_t *gen_vtx;    /* the built set's records */
static uint16_t *gen_idx;           /* the built set's strip lists */
static chunk_t *gen_chunks;
static float map_lo[3];
static float map_hi[3];
static pvr_poly_hdr_t *hdrs;    /* one per material, 32-byte aligned */

static ksma_mesh_view_t mesh_view;
static ksma_mesh_scratch_t scratch;
static float view_m[16] __attribute__((aligned(32)));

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

/* RAM the allocator can still hand out: the heap's free bytes and the room it can still grow
   into. The main stack sits at the top of that room, so the figure is high by the stack. */
static uint32_t ram_free(void) {
    const struct mallinfo mi = mallinfo();
    const uint32_t brk = (uint32_t)(uintptr_t)sbrk(0);

    return (uint32_t)mi.fordblks + ((uint32_t)_arch_mem_top - brk);
}

/* Reads `n` bytes from the PC in pieces, printing a line every READ_NOTE bytes so a slow
   read shows in the log. 1 when every byte came.

   The read goes straight to the file system, not through stdio: a stdio read is cut into
   1 KB refills, and through dcload-ip each one is a request and reply over UDP that is never
   sent again if a packet is lost. One lost packet then stops the console for good, and a
   3 MB map is over 3,000 of them. A 256 KB piece is one request. */
static int read_pieces(file_t f, uint8_t *buf, uint32_t n) {
    const uint64_t t0 = timer_ms_gettime64();
    uint32_t done = 0u;
    uint32_t note = READ_NOTE;

    while (done < n) {
        const uint32_t want = n - done < READ_PIECE ? n - done : READ_PIECE;
        const ssize_t got = fs_read(f, buf + done, want);

        if (got <= 0)
            return 0;
        done += (uint32_t)got;
        if (done >= note) {
            printf("apexgeo: read %lu of %lu bytes, %lu ms\n", (unsigned long)done,
                   (unsigned long)n, (unsigned long)(timer_ms_gettime64() - t0));
            note += READ_NOTE;
        }
    }
    return 1;
}

static uint8_t *load_file(const char *folder, const char *name, uint32_t *size) {
    char path[TEXT_MAX];
    file_t f;
    ssize_t n;
    uint8_t *buf;

    snprintf(path, sizeof path, "%s/%s/%s", STRING(MAP_ROOT), folder, name);
    f = fs_open(path, O_RDONLY);
    if (f < 0) {
        printf("apexgeo: cannot open %s\n", path);
        return NULL;
    }
    n = fs_total(f);
    printf("apexgeo: reading %s, %ld bytes, %lu bytes of RAM free\n", path, (long)n,
           (unsigned long)ram_free());
    if (n <= 0 || (uint32_t)n + LOAD_ROOM > ram_free()) {
        printf("apexgeo: no room in RAM for %s\n", path);
        fs_close(f);
        return NULL;
    }
    buf = memalign(32, ((uint32_t)n + 63u) & ~31u);
    if (buf && !read_pieces(f, buf, (uint32_t)n)) {
        printf("apexgeo: the read of %s stopped short\n", path);
        free(buf);
        buf = NULL;
    }
    fs_close(f);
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

/* The textures, uploaded once; every map uses the same pak. */
static int textures_load(void) {
    uint32_t size;
    uint32_t i;

    pak = load_file(scenes[0].folder, "textures.pak", &size);
    if (!pak || !pak_parse(size))
        return 0;
    for (i = 0u; i < npak; i++) {
        const uint32_t bytes = (pak_entries[i].size + 31u) & ~31u;

        pak_vram[i] = pvr_mem_malloc(bytes);
        if (!pak_vram[i])
            return 0;
        pvr_txr_load(pak + pak_entries[i].offset, pak_vram[i], bytes);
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

static pvr_list_t list_of(uint16_t kind) {
    if (kind == KIND_BLEND)
        return PVR_LIST_TR_POLY;
    if (kind == KIND_PUNCH)
        return PVR_LIST_PT_POLY;
    return PVR_LIST_OP_POLY;
}

/* One header per material. Back faces are dropped by the PVR unless the material is two-sided:
   front faces run counter-clockwise on screen. */
static int headers_build(void) {
    pvr_poly_cxt_t cxt;
    uint32_t i;

    hdrs = memalign(32, nmaterials * sizeof *hdrs);
    if (!hdrs)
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
        cxt.gen.culling = mt->two_sided ? PVR_CULLING_NONE : PVR_CULLING_CW;
        pvr_poly_compile(&hdrs[i], &cxt);
        hdrs[i].cmd |= HDR_GROUP_EN | HDR_STRIP_LEN_6;
    }
    return 1;
}

/* The bytes the TA stores for a strip list: each strip is cut into pieces of at most `piece`
   triangles, and each piece keeps its header words and its own vertices. */
static uint32_t strips_param_bytes(const uint16_t *list, uint32_t len, uint32_t vtx_b,
                                   uint32_t piece) {
    uint32_t at = 0u;
    uint32_t bytes = 0u;

    while (at < len) {
        const uint32_t n = list[at];
        const uint32_t tris = n - 2u;
        const uint32_t pieces = (tris + piece - 1u) / piece;

        bytes += PIECE_HEADER_B * pieces + vtx_b * (tris + 2u * pieces);
        at += n + 1u;
    }
    return bytes;
}

/* The bytes a chunk is predicted to store by the fast path, what that path is charged, and the
   most the clipping path can store: every triangle slot of the strips cut into two pieces. */
static void chunk_costs(chunk_t *c, uint32_t vtx_b) {
    const ksma_mesh_t *m = &c->mesh;
    const uint32_t slots = m->send_count - 2u * m->strip_count;

    c->vtx_b = (uint16_t)vtx_b;
    c->param_bytes = strips_param_bytes(m->strips, m->strips_len, vtx_b, PIECE_TRIANGLES);
    c->charge = c->param_bytes + c->param_bytes / CHARGE_MARGIN;
    c->clip_charge = CLIP_TRI_BYTES * slots;
}

/* The reserve kept back in every frame: the largest clipping-path worst case of the chunks
   drawn. Worked out whenever the chunks drawn change. */
static uint32_t clip_reserve;

static void reserve_update(void) {
    uint32_t i;

    clip_reserve = 0u;
    for (i = 0u; i < nchunks; i++)
        if (chunks[i].clip_charge > clip_reserve)
            clip_reserve = chunks[i].clip_charge;
}

/* Room in the clipping path's scratch for meshes of up to `most` records. It only grows, and a
   failed grow keeps the scratch there was. */
static int scratch_fit(uint32_t most) {
    float *xf;
    uint8_t *codes;
    uint32_t *argb;

    if (most <= scratch.cap)
        return 1;
    xf = memalign(32, most * VTX_BYTES);
    codes = malloc(most);
    argb = memalign(32, most * sizeof(uint32_t));
    if (!xf || !codes || !argb) {
        free(xf);
        free(codes);
        free(argb);
        return 0;
    }
    free(scratch.xf);
    free(scratch.codes);
    free(scratch.argb);
    scratch.xf = xf;
    scratch.codes = codes;
    scratch.argb = argb;
    scratch.cap = most;
    return 1;
}

/* Every chunk an indexed mesh over the file's own records, which are first put in the mesh
   record layout where they lie: the colour from word 7 to word 5, words 6 and 7 cleared. */
static int chunks_build(void) {
    const uint8_t *ch = geo + rd32(geo + 72u);
    const uint32_t vtx_off = rd32(geo + 76u);
    const uint32_t idx_off = rd32(geo + 80u);
    const uint32_t nverts = rd32(geo + 20u);
    uint32_t *w = (uint32_t *)(void *)(geo + vtx_off);
    const uint16_t *idx = (const uint16_t *)(const void *)(geo + idx_off);
    uint32_t most = 0u;
    uint32_t i;

    if ((vtx_off & 31u) || (idx_off & 1u))
        return 0;
    for (i = 0u; i < nverts; i++) {
        uint32_t *r = w + i * VTX_WORDS;

        r[5] = r[ARGB_WORD];
        r[6] = 0u;
        r[7] = 0u;
    }
    nchunks = rd32(geo + 16u);
    chunks = memalign(32, nchunks * sizeof *chunks);
    if (!chunks)
        return 0;
    for (i = 0u; i < nchunks; i++) {
        const uint8_t *c = ch + i * CHUNK_BYTES;
        const uint16_t mat = rd16(c + 2u);
        const uint32_t fi = rd32(c + 4u);
        const uint32_t ic = rd32(c + 8u);
        const uint32_t fv = rd32(c + 12u);
        const uint32_t vc = rd32(c + 16u);
        const ksma_mesh_vtx_t *recs = (const ksma_mesh_vtx_t *)(const void *)(w + fv * VTX_WORDS);
        uint32_t vtx_b;

        if (mat >= nmaterials
            || !ksma_mesh_adopt(&chunks[i].mesh, recs, vc, idx + fi, ic, &hdrs[mat], NULL)) {
            printf("apexgeo: chunk %lu did not adopt\n", (unsigned long)i);
            return 0;
        }
        vtx_b = materials[mat].pak < 0 ? VTX_B_PLAIN : VTX_B_TEXTURED;
        chunks[i].kind = materials[mat].kind;
        chunk_costs(&chunks[i], vtx_b);
        most = vc > most ? vc : most;
    }
    reserve_update();
    return scratch_fit(most);
}

/* ---- denser scenes built on the console ---- */

/* Walks the triangles of a strip list as they are drawn (every second one turned round), and
   skips those with a repeated corner. */
typedef struct {
    const uint16_t *list;
    uint32_t len;
    uint32_t at;                /* the strip's count entry */
    uint32_t k;                 /* the triangle within the strip */
} tri_walk_t;

static int tri_next(tri_walk_t *w, uint16_t t[3]) {
    while (w->at < w->len) {
        const uint32_t n = w->list[w->at];
        const uint16_t *s;

        if (w->k + 2u >= n) {
            w->at += n + 1u;
            w->k = 0u;
            continue;
        }
        s = w->list + w->at + 1u + w->k;
        t[0] = (w->k & 1u) ? s[1] : s[0];
        t[1] = (w->k & 1u) ? s[0] : s[1];
        t[2] = s[2];
        w->k++;
        if (t[0] != t[1] && t[1] != t[2] && t[0] != t[2])
            return 1;
    }
    return 0;
}

static uint32_t mesh_triangles(const ksma_mesh_t *mesh) {
    tri_walk_t w = { mesh->strips, mesh->strips_len, 0u, 0u };
    uint16_t t[3];
    uint32_t n = 0u;

    while (tri_next(&w, t))
        n++;
    return n;
}

static uint32_t blend_argb(uint32_t ca, uint32_t cb, uint32_t cc, float wa, float wb, float wc) {
    uint32_t out = 0u;
    uint32_t shift;

    for (shift = 0u; shift < 32u; shift += 8u) {
        float v = wa * (float)((ca >> shift) & 0xffu) + wb * (float)((cb >> shift) & 0xffu)
                  + wc * (float)((cc >> shift) & 0xffu) + 0.5f;

        if (v > COLOUR_MOST)
            v = COLOUR_MOST;
        out |= (uint32_t)v << shift;
    }
    return out;
}

/* The points of one triangle (a, b, c) cut `split` ways: row r (0 at corner a) holds r + 1
   points, from the c side to the b side. */
static ksma_mesh_vtx_t *gen_points(ksma_mesh_vtx_t *out, const ksma_mesh_vtx_t *a,
                                   const ksma_mesh_vtx_t *b, const ksma_mesh_vtx_t *c,
                                   uint32_t split, float inv_split) {
    uint32_t r;
    uint32_t s;

    for (r = 0u; r <= split; r++) {
        for (s = 0u; s <= r; s++) {
            const float wb = (float)s * inv_split;
            const float wc = (float)(r - s) * inv_split;
            const float wa = 1.0f - wb - wc;

            out->x = wa * a->x + wb * b->x + wc * c->x;
            out->y = wa * a->y + wb * b->y + wc * c->y;
            out->z = wa * a->z + wb * b->z + wc * c->z;
            out->u = wa * a->u + wb * b->u + wc * c->u;
            out->v = wa * a->v + wb * b->v + wc * c->v;
            out->argb = blend_argb(a->argb, b->argb, c->argb, wa, wb, wc);
            out->cmd = 0u;
            out->spare = 0u;
            out++;
        }
    }
    return out;
}

/* One strip per row of small triangles. Its first triangle turns the same way as (a, b, c). */
static uint16_t *gen_rows(uint16_t *out, uint32_t base, uint32_t split) {
    uint32_t r;
    uint32_t s;

    for (r = 0u; r < split; r++) {
        const uint32_t row = base + r * (r + 1u) / 2u;
        const uint32_t next = base + (r + 1u) * (r + 2u) / 2u;

        *out++ = (uint16_t)(2u * r + 3u);
        for (s = 0u; s <= r; s++) {
            *out++ = (uint16_t)(next + s);
            *out++ = (uint16_t)(row + s);
        }
        *out++ = (uint16_t)(next + r + 1u);
    }
    return out;
}

/* Builds one chunk of the denser set from a chunk of the map. 1 when it adopted. */
static int gen_chunk(chunk_t *dst, const chunk_t *src, ksma_mesh_vtx_t *vtx, uint16_t *idx,
                     uint32_t split, float inv_split) {
    const ksma_mesh_t *m = &src->mesh;
    const uint32_t per_tri = (split + 1u) * (split + 2u) / 2u;
    tri_walk_t w = { m->strips, m->strips_len, 0u, 0u };
    ksma_mesh_vtx_t *v = vtx;
    uint16_t *ix = idx;
    uint16_t t[3];
    uint32_t base = 0u;

    while (tri_next(&w, t)) {
        v = gen_points(v, &m->vtx[t[0]], &m->vtx[t[1]], &m->vtx[t[2]], split, inv_split);
        ix = gen_rows(ix, base, split);
        base += per_tri;
    }
    if (!ksma_mesh_adopt(&dst->mesh, vtx, base, idx, (uint32_t)(ix - idx), m->hdr, NULL))
        return 0;
    dst->kind = src->kind;
    chunk_costs(dst, src->vtx_b);
    return 1;
}

/* Back to the map's own chunks. */
static void gen_free(void) {
    if (gen_chunks && chunks == gen_chunks) {
        chunks = file_chunks;
        nchunks = file_nchunks;
        reserve_update();
    }
    free(gen_chunks);
    free(gen_idx);
    free(gen_vtx);
    gen_chunks = NULL;
    gen_idx = NULL;
    gen_vtx = NULL;
}

/* Builds the denser set from the loaded map and draws it in place of the map's chunks. */
static int gen_build(uint32_t split) {
    const uint32_t per_tri = (split + 1u) * (split + 2u) / 2u;
    const uint32_t idx_per_tri = split * split + 3u * split;
    const float inv_split = shz_invf((float)split);
    const uint64_t t0 = timer_ms_gettime64();
    uint32_t tris = 0u;
    uint32_t most = 0u;
    uint32_t made = 0u;
    uint32_t vat = 0u;
    uint32_t iat = 0u;
    uint32_t need;
    uint32_t i;

    for (i = 0u; i < nchunks; i++) {
        const uint32_t n = mesh_triangles(&chunks[i].mesh);

        if (n * per_tri > KSMA_MESH_INDEX_MAX + 1u) {
            printf("apexgeo: chunk %lu is too big to cut %lu ways\n", (unsigned long)i,
                   (unsigned long)split);
            return 0;
        }
        tris += n;
        most = n * per_tri > most ? n * per_tri : most;
    }
    need = tris * per_tri * VTX_BYTES + tris * idx_per_tri * 2u + nchunks * sizeof(chunk_t);
    printf("apexgeo: building %lu triangles (%lu bytes), %lu bytes of RAM free\n",
           (unsigned long)(tris * split * split), (unsigned long)need, (unsigned long)ram_free());
    if (need + LOAD_ROOM > ram_free() || !scratch_fit(most))
        return 0;
    gen_vtx = memalign(32, tris * per_tri * VTX_BYTES);
    gen_idx = memalign(32, (tris * idx_per_tri * 2u + 31u) & ~31u);
    gen_chunks = memalign(32, nchunks * sizeof *gen_chunks);
    if (!gen_vtx || !gen_idx || !gen_chunks)
        return 0;
    for (i = 0u; i < nchunks; i++) {
        const uint32_t n = mesh_triangles(&chunks[i].mesh);

        if (n == 0u)
            continue;
        if (!gen_chunk(&gen_chunks[made], &chunks[i], gen_vtx + vat, gen_idx + iat, split,
                       inv_split)) {
            printf("apexgeo: built chunk %lu did not adopt\n", (unsigned long)i);
            return 0;
        }
        vat += n * per_tri;
        iat += n * idx_per_tri;
        made++;
    }
    file_chunks = chunks;
    file_nchunks = nchunks;
    chunks = gen_chunks;
    nchunks = made;
    reserve_update();
    printf("apexgeo: built in %lu ms, clipping reserve %lu bytes\n",
           (unsigned long)(timer_ms_gettime64() - t0), (unsigned long)clip_reserve);
    return 1;
}

static void map_free(void) {
    gen_free();
    free(chunks);
    free(hdrs);
    free(materials);
    free(geo);
    chunks = NULL;
    hdrs = NULL;
    materials = NULL;
    geo = NULL;
}

static int map_load(const char *folder) {
    uint32_t size;
    uint32_t i;
    const uint8_t *m;

    geo = load_file(folder, "geometry.dcb", &size);
    if (!geo || size < GEO_HEADER || rd32(geo) != GEO_MAGIC)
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
    return headers_build() && chunks_build();
}

/* ---- the view ---- */

/* The camera on its circle round the map's centre, at frame f. */
static void frame_setup(uint32_t f) {
    float centre[3];
    float eye[3];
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

/* The projection and view volume every mesh is drawn under. The map is in world space and
   XMTRX holds the camera alone (a turn and a move), so the scale is 1. */
static void view_setup(void) {
    const float kx = SCREEN_W * 0.5f * shz_invf(FOCAL);
    const float ky = SCREEN_H * 0.5f * shz_invf(FOCAL);

    mesh_view.sx = FOCAL;
    mesh_view.sy = FOCAL;
    mesh_view.cx = SCREEN_W * 0.5f;
    mesh_view.cy = SCREEN_H * 0.5f;
    mesh_view.zs = 1.0f;
    mesh_view.oargb = 0u;
    mesh_view.clip.kx = kx;
    mesh_view.clip.ky = ky;
    mesh_view.clip.gkx = GUARD * kx;
    mesh_view.clip.gky = GUARD * ky;
    mesh_view.clip.near_z = NEAR_Z;
    mesh_view.clip.far_z = FAR_Z;
    mesh_view.scale = 1.0f;
    ksma_mesh_view_set(&mesh_view);
}

/* ---- drawing ---- */

/* Takes a drawn chunk's bytes off the bytes left: the fast path its charge, the clipping path
   (and a clipping walk that stopped part way, REFUSED) its worst case. When the bytes left
   cannot cover the worst case, the chunk used the reserve, and the bytes left become 0 so the
   frame draws no more. */
static void bytes_take(const chunk_t *c, int path, uint32_t *bytes, frame_count_t *fc) {
    uint32_t take;

    if (path == KSMA_MESH_FAST)
        take = c->charge;
    else if (path == KSMA_MESH_CLIPPED || path == KSMA_MESH_REFUSED)
        take = c->clip_charge;
    else
        return;
    fc->charged += take;
    *bytes = take <= *bytes ? *bytes - take : 0u;
}

/* Every chunk of one kind. `budget` is the vertices the frame may still send (each header
   sent takes one); `bytes` is the parameter bytes it may still ask for, past the reserve. A
   chunk is drawn only when its fast-path charge fits the bytes left. */
static void list_draw(uint16_t kind, uint32_t *budget, uint32_t *bytes, frame_count_t *fc) {
    uint32_t sq;
    uint32_t i;

    shz_xmtrx_load_unaligned_4x4(view_m);
    sq = sh4der_sqsend_begin();
    for (i = 0u; i < nchunks; i++) {
        uint32_t room;
        int path;

        if (chunks[i].kind != kind)
            continue;
        if (*budget < 2u || chunks[i].charge > *bytes) {
            fc->skipped++;
            continue;
        }
        room = *budget - 1u;
        path = ksma_mesh_draw(&chunks[i].mesh, &mesh_view, &scratch, &sq, &room);
        fc->paths[path]++;
        if (path == KSMA_MESH_NO_ROOM)
            fc->skipped++;
        if (path == KSMA_MESH_FAST)
            fc->predicted += chunks[i].param_bytes;
        bytes_take(&chunks[i], path, bytes, fc);
        if (room != *budget - 1u || path == KSMA_MESH_FAST || path == KSMA_MESH_CLIPPED) {
            fc->sent += *budget - 1u - room;
            *budget = room;
        }
    }
    sh4der_sqsend_end(sq);
}

/* Waits until the PVR is idle. Both KallistiOS waits inside give up after 100 ms; 0 when
   either failed or timed out, after a line naming the place. */
static int idle_wait(const char *where) {
    if (sh4der_pvrx_wait_idle() == 0)
        return 1;
    printf("apexgeo: the PVR wait %s failed or timed out\n", where);
    return 0;
}

/* One frame. 0 when the wait before it failed: nothing is drawn then. */
static int frame_draw(frame_count_t *fc) {
    uint32_t budget = PARAM_BUDGET / VTX_B_PLAIN;
    uint32_t bytes = clip_reserve < PARAM_BUDGET ? PARAM_BUDGET - clip_reserve : 0u;

    shz_memset8(fc, 0u, sizeof *fc);
    if (!idle_wait("before a frame"))
        return 0;
    sh4der_pvrx_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    list_draw(KIND_OPAQUE, &budget, &bytes, fc);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_PT_POLY);
    list_draw(KIND_PUNCH, &budget, &bytes, fc);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    list_draw(KIND_BLEND, &budget, &bytes, fc);
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    return 1;
}

/* One view of the scene: the warm frames, the screenshot, then the measured frames and one
   line. 0 when a wait failed: the program then stops drawing. */
static int view_run(const char *base, uint32_t view) {
    frame_count_t fc;
    pvr_stats_t st;
    uint64_t render_ns = 0u;
    uint32_t used = 0u;
    char name[TEXT_MAX];
    uint32_t f;

    frame_setup(view_frames[view]);
    for (f = 0u; f < WARM_FRAMES; f++)
        if (!frame_draw(&fc))
            return 0;
    if (!idle_wait("before the screenshot"))
        return 0;
    snprintf(name, sizeof name, "%s-v%lu", base, (unsigned long)view_frames[view]);
    sh4der_netshot(name);
    for (f = 0u; f < MEAS_FRAMES; f++) {
        if (!frame_draw(&fc) || !idle_wait("after a measured frame"))
            return 0;
        pvr_get_stats(&st);
        render_ns += st.rnd_last_time;
        used = (uint32_t)st.vtx_buffer_used;
    }
    printf("apexgeo %s view %lu: chunks fast %lu clipped %lu culled %lu no-room %lu "
           "refused %lu, not fitted %lu; vertices sent %lu; parameter bytes stored %lu, "
           "worked out for the fast chunks %lu, charged %lu; render %lu us\n",
           base, (unsigned long)view_frames[view], (unsigned long)fc.paths[KSMA_MESH_FAST],
           (unsigned long)fc.paths[KSMA_MESH_CLIPPED], (unsigned long)fc.paths[KSMA_MESH_CULLED],
           (unsigned long)fc.paths[KSMA_MESH_NO_ROOM], (unsigned long)fc.paths[KSMA_MESH_REFUSED],
           (unsigned long)fc.skipped, (unsigned long)fc.sent, (unsigned long)used,
           (unsigned long)fc.predicted, (unsigned long)fc.charged,
           (unsigned long)(render_ns / (MEAS_FRAMES * 1000u)));
    return 1;
}

int main(void) {
    pvr_init_params_t params = {
        .opb_sizes = { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0,
                       PVR_BINSIZE_16 },
        .vertex_buf_size = VERTEX_BUF_BYTES,
        .opb_overflow_count = OPB_OVERFLOW,
        .vbuf_doublebuf_disabled = 1
    };
    const char *loaded = NULL;
    uint32_t si;
    uint32_t v;
    int ok = 1;

    sh4der_reset_install();
    sh4der_netshot_files(SHOT_PREFIX);
    if (pvr_init(&params) != 0) {
        printf("apexgeo: pvr_init failed\n");
        return 0;
    }
    sh4der_pvrx_wait_hook(1);
    pvr_set_bg_color(0.25f, 0.3f, 0.4f);
    view_setup();
    if (!textures_load()) {
        printf("apexgeo: the textures did not load\n");
    } else {
        printf("apexgeo: %lu textures, %lu bytes of video memory left\n", (unsigned long)npak,
               (unsigned long)pvr_mem_available());
        for (si = 0u; si < SCENE_COUNT && ok; si++) {
            const scene_t *sc = &scenes[si];

            if (!loaded || strcmp(loaded, sc->folder) != 0) {
                map_free();
                loaded = NULL;
                if (!map_load(sc->folder)) {
                    printf("apexgeo: map %s did not load\n", sc->folder);
                    map_free();
                    continue;
                }
                loaded = sc->folder;
            }
            if (sc->split > 1u && !gen_build(sc->split)) {
                printf("apexgeo: %s was not built\n", sc->name);
                gen_free();
                continue;
            }
            printf("apexgeo: %s ready, %lu chunks, %lu bytes of RAM free\n", sc->name,
                   (unsigned long)nchunks, (unsigned long)ram_free());
            for (v = 0u; v < VIEW_COUNT && ok; v++)
                ok = view_run(sc->name, v);
            idle_wait("after a scene");
            gen_free();
        }
        map_free();
    }
    idle_wait("before the shutdown");
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    printf("apexgeo: done\n");
    return 0;
}
