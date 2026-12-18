/* SH4DER-PVR probe: the test streams for the tile accelerator probe

   demo/apexprobe/apexprobe_stream.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   Builds, in RAM, the exact 32-byte records a probe case sends to the tile accelerator (TA):
   polygon or sprite headers and the vertices of their strips, with the TA's command word in
   each record. Plain C with no KallistiOS in it, so test/apexprobe_test.c (in this folder)
   checks it on a PC. The console program (apexprobe.c) compiles the headers and hands their
   eight words in.

   Placement. A case's strips are spread evenly over the 640 x 480 screen's 32 x 32 tiles:
   strip s lands in tile s * tiles / strips, so neighbouring strips share a tile, as they do in
   a real mesh. Each shape below fixes where a triangle sits inside its tile, and so how many
   tiles its bounding box covers.
*/

#ifndef APEXPROBE_STREAM_H
#define APEXPROBE_STREAM_H

#include <stdint.h>

#define APX_TILE            32u
#define APX_TILES_X         20u
#define APX_TILES_Y         15u
#define APX_SCREEN_W        640.0f
#define APX_SCREEN_H        480.0f
#define APX_RECORD_WORDS    8u
#define APX_RECORD_BYTES    32u
#define APX_CMD_VERTEX      0xe0000000u
#define APX_CMD_VERTEX_EOL  0xf0000000u
#define APX_SLOTS           8u           /* strips stacked in one tile before they repeat */
#define APX_SLOT_STEP       4.0f         /* pixels between stacked strips */
#define APX_STRIP_X0        4.0f         /* a strip's box inside its tile */
#define APX_STRIP_W         24.0f
#define APX_STRIP_H         3.0f
#define APX_OFF_X           (-1000.0f)   /* the off-screen shape's shift: left of every tile */
#define APX_DEPTH           0.5f
#define APX_JOIN_GROUP      8u           /* strips joined into one by degenerate triangles */
#define APX_HOT_RECORDS     256u         /* the repeated block of a hot case: 8 KB */
#define APX_INTENSITY_ONE   0x3f800000u  /* 1.0f: full base intensity */
#define APX_OFFSET_ARGB     0xff202020u
#define APX_COVER_DEPTH     1.0f         /* the cover sprite: nearer than every case triangle */
#define APX_GROUP_EN        0x00800000u  /* header word 0: take the strip length below */
#define APX_STRIP_LEN_SHIFT 18u          /* header word 0: strip length code, 1 2 4 or 6 */
#define APX_STRIP_LEN_MASK  (3u << APX_STRIP_LEN_SHIFT)

/* The vertex and header formats a case sends. */
enum {
    APX_FMT_TEX = 0,     /* textured, packed colour, 32-bit U and V */
    APX_FMT_TEXOFS,      /* the same with the offset colour on */
    APX_FMT_TEX16,       /* textured, packed colour, 16-bit U and V */
    APX_FMT_COL,         /* untextured, packed colour */
    APX_FMT_INT,         /* untextured, intensity (the face colour in the header) */
    APX_FMT_TEXINT,      /* textured, intensity */
    APX_FMT_SPRITE,      /* textured sprite: one 64-byte quad after the header */
    APX_FMTS
};

/* Where a triangle sits in its tile; the tiles its bounding box covers in brackets. */
enum {
    APX_SHAPE_T1 = 0,    /* a 24 x 3 sliver inside one tile (1) */
    APX_SHAPE_T2,        /* a 24 x 3 sliver across one vertical tile edge (2) */
    APX_SHAPE_T3,        /* a 56 x 3 sliver across two vertical tile edges (3) */
    APX_SHAPE_T4,        /* an 8 x 8 triangle on a tile corner, touching all four (4) */
    APX_SHAPE_T4X,       /* a 10 x 10 right triangle on a corner that misses the fourth (4) */
    APX_SHAPE_T6,        /* a 56 x 8 triangle across two vertical and one horizontal edge (6) */
    APX_SHAPE_H30,       /* an 8 x 30 sliver, the height of a tile, inside one tile (1) */
    APX_SHAPE_F30,       /* a 30 x 30 right triangle filling half a tile (1) */
    APX_SHAPE_OFF,       /* the T1 sliver moved left of the screen (0) */
    APX_SHAPES
};

/* One probe case. */
typedef struct {
    const char *name;
    uint8_t fmt;
    uint8_t shape;
    uint8_t strip_tris;  /* triangles a strip; a sprite case ignores it (one quad each) */
    uint8_t hdr_every;   /* strips between headers; 0: one header for the whole list */
    uint8_t join;        /* 1: every APX_JOIN_GROUP strips joined by degenerate triangles */
    uint8_t hot;         /* 1: the console resends a cache-hot block instead of the stream */
    uint8_t dump;        /* 1: the console saves the object lists and their pointers */
    uint8_t strip_len;   /* 0: the header as compiled; 1-4: TA strip pieces of 1, 2, 4, 6 */
    uint8_t cover;       /* 1: a full-screen sprite in front hides every triangle of the case */
    uint32_t tris;       /* triangles, a sprite counting two */
} apx_case_t;

/* What a built stream holds. */
typedef struct {
    uint32_t records;    /* 32-byte records, a sprite vertex counting two */
    uint32_t verts;      /* vertices sent, the degenerate joins' included; a sprite counts 4 */
    uint32_t strips;     /* strips (a joined group counts one); sprites: quads */
    uint32_t hdrs;
    uint32_t tris;       /* triangles drawn, degenerate ones left out */
    uint32_t degen;      /* degenerate triangles from the joins */
    uint32_t bbox_tiles; /* over every drawn triangle, the tiles its bounding box covers */
    uint32_t hot_records; /* the repeated block of a hot case, whole strips; 0 otherwise */
    uint32_t hot_verts;  /* the vertices in that block */
} apx_info_t;

typedef struct {
    uint32_t *w;
    uint32_t *end;
    int full;
    apx_info_t *info;
} apx_out_t;

/* A triangle's three corners, relative to its tile's top-left corner. */
typedef struct {
    float x[3];
    float y[3];
} apx_tri_t;

static inline uint32_t apx_bits(float f) {
    union {
        float f;
        uint32_t u;
    } v;

    v.f = f;
    return v.u;
}

/* The 16-bit form of a texture coordinate: its float's top half. */
static inline uint32_t apx_uv16(float u, float v) {
    return (apx_bits(u) & 0xffff0000u) | (apx_bits(v) >> 16);
}

static inline int apx_floor_tile(float p) {
    const int i = (int)p;

    if (p < 0.0f && (float)i != p)
        return (i - (int)APX_TILE) / (int)APX_TILE;
    return i / (int)APX_TILE;
}

static inline float apx_min3(const float *p) {
    float m = p[0] < p[1] ? p[0] : p[1];

    return m < p[2] ? m : p[2];
}

static inline float apx_max3(const float *p) {
    float m = p[0] > p[1] ? p[0] : p[1];

    return m > p[2] ? m : p[2];
}

/* Tiles of the screen the bounding box of a triangle covers (screen coordinates). */
static inline uint32_t apx_bbox_tiles(const float *x, const float *y) {
    int x0 = apx_floor_tile(apx_min3(x));
    int x1 = apx_floor_tile(apx_max3(x));
    int y0 = apx_floor_tile(apx_min3(y));
    int y1 = apx_floor_tile(apx_max3(y));

    x0 = x0 < 0 ? 0 : x0;
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > (int)APX_TILES_X - 1 ? (int)APX_TILES_X - 1 : x1;
    y1 = y1 > (int)APX_TILES_Y - 1 ? (int)APX_TILES_Y - 1 : y1;
    if (x1 < x0 || y1 < y0)
        return 0u;
    return (uint32_t)((x1 - x0 + 1) * (y1 - y0 + 1));
}

/* The tiles a shape needs across and down, from its tile's corner. */
static inline uint32_t apx_shape_wide(uint8_t shape) {
    if (shape == APX_SHAPE_T3 || shape == APX_SHAPE_T6)
        return 3u;
    if (shape == APX_SHAPE_T2 || shape == APX_SHAPE_T4 || shape == APX_SHAPE_T4X)
        return 2u;
    return 1u;
}

static inline uint32_t apx_shape_tall(uint8_t shape) {
    if (shape == APX_SHAPE_T4 || shape == APX_SHAPE_T4X || shape == APX_SHAPE_T6)
        return 2u;
    return 1u;
}

/* The single triangle of a shape at stacking slot `slot`. */
static inline void apx_shape_tri(uint8_t shape, uint32_t slot, apx_tri_t *t) {
    const float y = APX_SLOT_STEP * (float)slot;
    static const float corner[APX_SHAPES][6] = {
        { 4.0f, 28.0f, 16.0f, 0.0f, 0.0f, 3.0f },     /* T1: x0 x1 x2, y0 y1 y2 */
        { 20.0f, 44.0f, 32.0f, 0.0f, 0.0f, 3.0f },    /* T2 */
        { 20.0f, 76.0f, 48.0f, 0.0f, 0.0f, 3.0f },    /* T3 */
        { 28.0f, 36.0f, 32.0f, 28.0f, 28.0f, 36.0f }, /* T4 */
        { 26.0f, 36.0f, 26.0f, 26.0f, 26.0f, 36.0f }, /* T4X */
        { 20.0f, 76.0f, 48.0f, 28.0f, 28.0f, 36.0f }, /* T6 */
        { 4.0f, 12.0f, 8.0f, 1.0f, 1.0f, 31.0f },     /* H30 */
        { 1.0f, 31.0f, 1.0f, 1.0f, 1.0f, 31.0f },     /* F30 */
        { 4.0f, 28.0f, 16.0f, 0.0f, 0.0f, 3.0f }      /* OFF (shifted by the caller) */
    };
    const int stacked = shape <= APX_SHAPE_T3 || shape == APX_SHAPE_OFF;
    unsigned k;

    for (k = 0u; k < 3u; k++) {
        t->x[k] = corner[shape][k];
        t->y[k] = corner[shape][3u + k] + (stacked ? y : 0.0f);
    }
}

/* The colour of every vertex in tile (tx, ty), so a screenshot shows which tile got what. */
static inline uint32_t apx_tile_argb(uint32_t tx, uint32_t ty) {
    return 0xff000000u | ((40u + tx * 10u) << 16) | ((40u + ty * 13u) << 8) | 0x90u;
}

static inline void apx_put(apx_out_t *o, const uint32_t *words, uint32_t n) {
    uint32_t i;

    if (o->w + n > o->end) {
        o->full = 1;
        return;
    }
    for (i = 0u; i < n; i++)
        o->w[i] = words[i];
    o->w += n;
    o->info->records += n / APX_RECORD_WORDS;
}

static inline void apx_put_hdr(apx_out_t *o, const uint32_t *hdr) {
    apx_put(o, hdr, APX_RECORD_WORDS);
    o->info->hdrs++;
}

/* One polygon vertex in format `fmt`, with command word `cmd`. */
static inline void apx_put_vertex(apx_out_t *o, uint8_t fmt, uint32_t cmd, float x, float y,
                                  float u, float v, uint32_t argb) {
    uint32_t r[APX_RECORD_WORDS];

    r[0] = cmd;
    r[1] = apx_bits(x);
    r[2] = apx_bits(y);
    r[3] = apx_bits(APX_DEPTH);
    r[4] = apx_bits(u);
    r[5] = apx_bits(v);
    r[6] = argb;
    r[7] = 0u;
    if (fmt == APX_FMT_TEXOFS)
        r[7] = APX_OFFSET_ARGB;
    if (fmt == APX_FMT_TEX16) {
        r[4] = apx_uv16(u, v);
        r[5] = 0u;
    }
    if (fmt == APX_FMT_COL || fmt == APX_FMT_INT) {
        r[4] = 0u;
        r[5] = 0u;
    }
    if (fmt == APX_FMT_INT || fmt == APX_FMT_TEXINT)
        r[6] = APX_INTENSITY_ONE;
    apx_put(o, r, APX_RECORD_WORDS);
    o->info->verts++;
}

/* One textured sprite at depth z: corners a (top left), b (top right), c (bottom right),
   d (bottom left). The TA takes it as one 64-byte vertex record that ends its own strip. */
static inline void apx_put_sprite(apx_out_t *o, float x0, float y0, float x1, float y1,
                                  float z) {
    uint32_t r[2u * APX_RECORD_WORDS];

    r[0] = APX_CMD_VERTEX_EOL;
    r[1] = apx_bits(x0);
    r[2] = apx_bits(y0);
    r[3] = apx_bits(z);
    r[4] = apx_bits(x1);
    r[5] = apx_bits(y0);
    r[6] = apx_bits(z);
    r[7] = apx_bits(x1);
    r[8] = apx_bits(y1);
    r[9] = apx_bits(z);
    r[10] = apx_bits(x0);
    r[11] = apx_bits(y1);
    r[12] = 0u;
    r[13] = apx_uv16(0.0f, 0.0f);
    r[14] = apx_uv16(1.0f, 0.0f);
    r[15] = apx_uv16(1.0f, 1.0f);
    apx_put(o, r, 2u * APX_RECORD_WORDS);
    o->info->verts += 4u;
}

/* The full-screen sprite in front of a cover case, with its own header. Not counted in the
   case's vertices or headers. */
static inline void apx_put_cover(apx_out_t *o, const uint32_t *sprite_hdr) {
    apx_put(o, sprite_hdr, APX_RECORD_WORDS);
    apx_put_sprite(o, 0.0f, 0.0f, APX_SCREEN_W, APX_SCREEN_H, APX_COVER_DEPTH);
    o->info->verts -= 4u;
}

/* Case c's header: the compiled one, with the TA's strip length set when the case asks. */
static inline void apx_case_header(const apx_case_t *c, const uint32_t *compiled,
                                   uint32_t *out) {
    unsigned k;

    for (k = 0u; k < APX_RECORD_WORDS; k++)
        out[k] = compiled[k];
    if (c->strip_len == 0u)
        return;
    out[0] &= ~APX_STRIP_LEN_MASK;
    out[0] |= APX_GROUP_EN | ((uint32_t)(c->strip_len - 1u) << APX_STRIP_LEN_SHIFT);
}

/* Vertex k of a zig-zag strip of `nv` vertices in the standard strip box, tile-relative. */
static inline void apx_strip_corner(uint32_t k, uint32_t nv, float y0, float *x, float *y) {
    const uint32_t cols = (nv + 1u) / 2u;
    const float step = APX_STRIP_W / (float)(cols > 1u ? cols - 1u : 1u);

    *x = APX_STRIP_X0 + step * (float)(k >> 1);
    *y = y0 + ((k & 1u) ? APX_STRIP_H : 0.0f);
}

/* The screen corner of strip s's tile; strips fill the usable tiles in order. */
static inline void apx_tile_of(const apx_case_t *c, uint32_t s, uint32_t strips, uint32_t *tx,
                               uint32_t *ty) {
    const uint32_t cols = APX_TILES_X - (apx_shape_wide(c->shape) - 1u);
    const uint32_t rows = APX_TILES_Y - (apx_shape_tall(c->shape) - 1u);
    const uint32_t tiles = cols * rows;
    const uint32_t tn = (uint32_t)(((uint64_t)s * tiles) / strips);

    *tx = tn % cols;
    *ty = tn / cols;
}

/* Counts a drawn triangle (screen corners) and its bounding-box tiles. */
static inline void apx_count_tri(apx_info_t *in, const float *x, const float *y, int degen) {
    if (degen) {
        in->degen++;
        return;
    }
    in->tris++;
    in->bbox_tiles += apx_bbox_tiles(x, y);
}

/* The vertices of one strip of case c at tile corner (ox, oy), stacking slot `slot`.
   first/last: this strip opens or closes the TA strip (a joined group shares one). */
static void apx_emit_strip(apx_out_t *o, const apx_case_t *c, float ox, float oy,
                           uint32_t slot, uint32_t argb, int last, float *hist_x,
                           float *hist_y, uint32_t *hist_n) {
    const uint32_t nv = (uint32_t)c->strip_tris + 2u;
    const float shift = c->shape == APX_SHAPE_OFF ? APX_OFF_X : 0.0f;
    apx_tri_t t;
    uint32_t k;

    if (c->strip_tris == 1u)
        apx_shape_tri(c->shape, slot, &t);
    for (k = 0u; k < nv; k++) {
        const uint32_t cmd = (last && k + 1u == nv) ? APX_CMD_VERTEX_EOL : APX_CMD_VERTEX;
        float x;
        float y;

        if (c->strip_tris == 1u) {
            x = t.x[k];
            y = t.y[k];
        } else {
            apx_strip_corner(k, nv, APX_SLOT_STEP * (float)slot, &x, &y);
        }
        x += ox + shift;
        y += oy;
        apx_put_vertex(o, c->fmt, cmd, x, y, 0.25f * (float)(k >> 1), (float)(k & 1u), argb);
        hist_x[*hist_n % 3u] = x;
        hist_y[*hist_n % 3u] = y;
        (*hist_n)++;
        if (*hist_n >= 3u)
            apx_count_tri(o->info, hist_x, hist_y, k < 2u);
    }
}

/* The two vertices that join the strip just sent to the next one: the last vertex again and
   the next strip's first. Four degenerate triangles result (counted as the strips go). */
static void apx_emit_join(apx_out_t *o, const apx_case_t *c, float nx, float ny,
                          float *hist_x, float *hist_y, uint32_t *hist_n) {
    const float lx = hist_x[(*hist_n + 2u) % 3u];
    const float ly = hist_y[(*hist_n + 2u) % 3u];
    unsigned k;

    for (k = 0u; k < 2u; k++) {
        const float x = k ? nx : lx;
        const float y = k ? ny : ly;

        apx_put_vertex(o, c->fmt, APX_CMD_VERTEX, x, y, 0.0f, 0.0f, 0xff000000u);
        hist_x[*hist_n % 3u] = x;
        hist_y[*hist_n % 3u] = y;
        (*hist_n)++;
        apx_count_tri(o->info, hist_x, hist_y, 1);
    }
}

/* Builds case c into out (at most max_words words). hdr holds the compiled header of each
   format, eight words each. Returns the words written, 0 when the stream does not fit. */
static uint32_t apx_build(const apx_case_t *c, const uint32_t hdr[APX_FMTS][APX_RECORD_WORDS],
                          uint32_t *out, uint32_t max_words, apx_info_t *info) {
    const int sprite = c->fmt == APX_FMT_SPRITE;
    const uint32_t per = sprite ? 2u : c->strip_tris;
    const uint32_t strips = c->tris / per;
    const uint32_t strip_records = sprite ? 2u : (uint32_t)c->strip_tris + 2u;
    uint32_t case_hdr[APX_RECORD_WORDS];
    apx_out_t o;
    float hx[3] = { 0.0f, 0.0f, 0.0f };
    float hy[3] = { 0.0f, 0.0f, 0.0f };
    uint32_t hn = 0u;
    uint32_t s;

    info->records = info->verts = info->strips = info->hdrs = 0u;
    info->tris = info->degen = info->bbox_tiles = info->hot_records = info->hot_verts = 0u;
    o.w = out;
    o.end = out + max_words;
    o.full = 0;
    o.info = info;
    if (per == 0u || strips == 0u)
        return 0u;
    apx_case_header(c, hdr[c->fmt], case_hdr);
    if (c->cover)
        apx_put_cover(&o, hdr[APX_FMT_SPRITE]);
    for (s = 0u; s < strips; s++) {
        const int hdr_here = (c->hdr_every == 0u && s == 0u)
                             || (c->hdr_every != 0u && s % c->hdr_every == 0u);
        const uint32_t slot = s % APX_SLOTS;
        const int group_start = !c->join || (s % APX_JOIN_GROUP) == 0u;
        const int group_end = !c->join || (s % APX_JOIN_GROUP) == APX_JOIN_GROUP - 1u
                              || s + 1u == strips;
        uint32_t tx;
        uint32_t ty;
        float ox;
        float oy;

        apx_tile_of(c, s, strips, &tx, &ty);
        ox = (float)(tx * APX_TILE);
        oy = (float)(ty * APX_TILE);
        /* A hot case's block: the first header and the whole strips after it that fit 8 KB. */
        if (c->hot && !c->join && !c->cover && info->hot_records == 0u && s != 0u
            && info->records + (hdr_here ? 1u : 0u) + strip_records > APX_HOT_RECORDS) {
            info->hot_records = info->records;
            info->hot_verts = info->verts;
        }
        if (hdr_here)
            apx_put_hdr(&o, case_hdr);
        if (sprite) {
            const float x0 = ox + APX_STRIP_X0;
            const float y0 = oy + APX_SLOT_STEP * (float)slot;
            float tx3[3] = { x0, x0 + APX_STRIP_W, x0 + APX_STRIP_W };
            float ty3[3] = { y0, y0, y0 + APX_STRIP_H };

            apx_put_sprite(&o, x0, y0, x0 + APX_STRIP_W, y0 + APX_STRIP_H, APX_DEPTH);
            apx_count_tri(info, tx3, ty3, 0);
            apx_count_tri(info, tx3, ty3, 0);
            info->strips++;
            continue;
        }
        if (!group_start) {
            float nx;
            float ny;

            if (c->strip_tris == 1u) {
                apx_tri_t t;

                apx_shape_tri(c->shape, slot, &t);
                nx = t.x[0];
                ny = t.y[0];
            } else {
                apx_strip_corner(0u, (uint32_t)c->strip_tris + 2u,
                                 APX_SLOT_STEP * (float)slot, &nx, &ny);
            }
            apx_emit_join(&o, c, nx + ox, ny + oy, hx, hy, &hn);
        } else {
            hn = 0u;
        }
        apx_emit_strip(&o, c, ox, oy, slot, apx_tile_argb(tx, ty), group_end, hx, hy, &hn);
        if (group_end)
            info->strips++;
        if (o.full)
            return 0u;
    }
    if (o.full)
        return 0u;
    return (uint32_t)(o.w - out);
}

#endif /* APEXPROBE_STREAM_H */
