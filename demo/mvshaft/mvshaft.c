/* SH4DER-PVR demo: a light shaft made with modifier volumes.
   demo/mvshaft/mvshaft.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths

   A room with a concrete floor, two brick walls and a window in the left wall. Light comes in
   through the window and falls on the floor and on three crates. The shaft is a closed prism
   (sh4der_modbox_extrude of the window along the light, down to the floor) sent as an inclusion
   volume. Every surface is drawn in two-volume mode: outside the shaft it uses its first colour
   set, inside it uses the second, brighter and tinted in the shaft's colour. The PVR picks one per
   pixel, so the edge of the shaft is exact on every surface, with no extra fill.

   Each crate's top, extruded along the light in the same way, is sent after the shaft as an
   exclusion volume. It takes the crate's shadow out of the lit area, the way the shadow puppet
   scene's cut-out and box test modes use one. What an exclusion volume does is described in
   include/sh4der_modbox.h.

   A faint sheet of the shaft's colour, added over the scene, shows the beam in the air.

   STATIC LIGHT: the light's direction is fixed (MVS_LIGHT); the shaft, the crate shadows and the
   surfaces' lighting are worked out once at load.

   Controls: A changes the colour, X makes the shaft stronger, B weaker, Y turns the beam sheet in
   the air on and off. */

#include <kos.h>
#include "sh4der_reset.h"
#include <dc/minifont.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_sqsend.h>

#include "sh4der_pvrx.h"
#include "sh4der_modbox.h"
#include "sh4der_sqsend.h"
#include "mvs_assets.h"
#include "mvs_model.h"
#include "ph_credit.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

/* The view. */
#define SCREEN_W        640.0f
#define SCREEN_H        480.0f
#define FOCAL           520.0f
#define ORBIT_RADIUS    10.5f
#define ORBIT_HEIGHT    4.6f
#define ORBIT_CENTRE    0.785f   /* radians: the camera swings round the open corner of the room */
#define ORBIT_SWING     0.55f    /* radians either side */
#define ORBIT_SPEED     0.12f    /* radians of the swing's phase per second */
#define FRAME_SECONDS   (1.0f / 60.0f)

/* The room, in world units: the floor at y 0, walls at x -ROOM_HALF and z -ROOM_HALF. */
#define ROOM_HALF       4.0f
#define WALL_HEIGHT     4.0f
#define CELL            0.5f
#define FLOOR_CELLS     16u
#define WALL_CELLS_X    16u
#define WALL_CELLS_Y    8u
#define FLOOR_TILE      4.0f     /* world units per repeat of the floor texture */
#define WALL_TILE       2.0f
#define WINDOW_Z0       (-1.0f)
#define WINDOW_Z1       1.0f
#define WINDOW_Y0       1.5f
#define WINDOW_Y1       3.5f
#define WINDOW_INSET    0.05f    /* the shaft starts this far inside the wall */
#define SHAFT_FLOOR     (-0.05f) /* the shaft's bottom cap, under the floor it must mark */

/* The light: the way it travels, fixed. */
static const float MVS_LIGHT[3] = { 1.0f, -0.9f, 0.25f };

/* Colours. */
#define AMBIENT         0.42f    /* every surface's light outside the shaft */
#define SHAFT_GAIN      1.5f     /* shaft light on a surface facing it squarely, strength 1 */
#define SHAFT_GLOW      0.22f    /* tinted offset colour added inside the shaft, strength 1 */
#define BEAM_TOP        0.30f    /* the air sheet's brightness at the window, at strength 1 */
#define BEAM_BOTTOM     0.01f    /* and at the floor */
#define STRENGTH_STEPS  8u
#define STRENGTH_START  4u
#define STRENGTH_UNIT   0.25f
#define COLOURS         4u

/* The crates (demo/models/crate.obj). */
#define CRATES          3u
#define CRATE_SCALE     1.5f
#define CRATE_VERTS_MAX 256u

/* The text strip at the bottom: controls on the first line, the credit on the second. */
#define TEXT_W          512u
#define TEXT_H          16u
#define GLYPH_W         8u
#define GLYPH_TOP       0u       /* texel rows above the controls line in its texture */
#define TEXT_TOP        424.0f   /* the controls line, above the credit line */
#define TEXT_Z          10.0f
#define UPLOAD_TIMEOUT  500000u  /* microseconds */
#define BG_R            0.02f    /* the background behind the room: near black, a touch of blue */
#define BG_G            0.02f
#define BG_B            0.03f
/* a bound no model coordinate reaches, to start a min / max search */
#define BOUND_START     1e9f
/* half a crate's width or depth: its top's corners sit this far out */
#define HALF            0.5f
#define VERTEX_BUF_BYTES (512 * 1024)
#define OPB_SPARE       4        /* spare object-list blocks for tiles the volumes make busy */

static const float colours[COLOURS][3] = {
    { 1.00f, 0.85f, 0.55f },     /* warm sun */
    { 0.60f, 0.80f, 1.00f },     /* cold moon */
    { 0.55f, 1.00f, 0.60f },     /* green */
    { 1.00f, 0.55f, 0.80f }      /* rose */
};

static const float crate_at[CRATES][3] = {
    { -1.3f, 0.0f, 0.6f },
    { 1.6f, 0.0f, -2.2f },
    { -2.9f, 0.0f, -2.8f }
};

/* A flat surface split into square cells: origin, the two directions it spreads along (one cell
   each), its texture repeat, and a hole (cells hole_u0 .. hole_u1 - 1 by hole_v0 .. hole_v1 - 1)
   left open, for the window. */
typedef struct {
    float origin[3];
    float du[3];
    float dv[3];
    unsigned nu;
    unsigned nv;
    float uv_scale;
    unsigned hole_u0;
    unsigned hole_u1;
    unsigned hole_v0;
    unsigned hole_v1;
    float facing;                /* how squarely it faces the light: 0 to 1 */
    int texture;
} surface_t;

enum {
    TEX_FLOOR,
    TEX_WALL,
    TEX_COUNT
};

/* One crate vertex: where it is, and how squarely it faces the light and how bright it is. */
typedef struct {
    float p[3];
    float facing;
    float grey;
} crate_vtx_t;

static surface_t surfaces[3];
static crate_vtx_t crate_world[CRATES][CRATE_VERTS_MAX];
static unsigned crate_n;
static sh4der_modbox_t shaft;
static sh4der_modbox_t crate_shadow[CRATES];
static int crate_shadow_ok[CRATES];

static pvr_ptr_t tex[TEX_COUNT];
static pvr_ptr_t text_tex;
static uint16_t text_px[TEXT_W * TEXT_H] __attribute__((aligned(32)));

static pvr_poly_mod_hdr_t hdr_surface[TEX_COUNT] __attribute__((aligned(32)));
static pvr_poly_mod_hdr_t hdr_crate __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr_beam __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr_text __attribute__((aligned(32)));
static pvr_mod_hdr_t vol_first[2];
static pvr_mod_hdr_t vol_last[2];

static unsigned colour_index;
static unsigned strength_step = STRENGTH_START;
static int beam_on = 1;

/* ---- small helpers ---- */

static float clamp01(float v) {
    if (v < 0.0f)
        return 0.0f;
    if (v > 1.0f)
        return 1.0f;
    return v;
}

static uint32_t argb(float r, float g, float b) {
    const uint32_t ri = (uint32_t)(clamp01(r) * 255.0f);
    const uint32_t gi = (uint32_t)(clamp01(g) * 255.0f);
    const uint32_t bi = (uint32_t)(clamp01(b) * 255.0f);

    return 0xff000000u | (ri << 16) | (gi << 8) | bi;
}

static float strength(void) {
    return (float)strength_step * STRENGTH_UNIT;
}

/* How squarely a surface with normal n faces the light: 0 when it faces away. */
static float facing_light(const float n[3]) {
    float l[3] = { -MVS_LIGHT[0], -MVS_LIGHT[1], -MVS_LIGHT[2] };
    float d;

    sh4der_norm3_(l);
    d = sh4der_dot3_(l, n);

    return d > 0.0f ? d : 0.0f;
}

/* A world point on the screen; 0 when it is not in front of the near plane. */
static int project(const sh4der_modbox_view_t *v, const float w[3], float scr[3]) {
    float vw[3];

    sh4der_modbox_to_view(v, w, vw);
    if (!(vw[2] > v->near))
        return 0;
    sh4der_modbox_to_screen(v, vw, scr);
    return 1;
}

/* ---- load ---- */

static void surface_set(surface_t *s, const float origin[3], const float du[3], const float dv[3],
                        unsigned nu, unsigned nv, float tile, int texture, const float normal[3]) {
    unsigned k;

    for (k = 0u; k < 3u; k++) {
        s->origin[k] = origin[k];
        s->du[k] = du[k];
        s->dv[k] = dv[k];
    }
    s->nu = nu;
    s->nv = nv;
    s->uv_scale = CELL * shz_invf(tile);
    s->hole_u0 = 0u;
    s->hole_u1 = 0u;
    s->hole_v0 = 0u;
    s->hole_v1 = 0u;
    s->facing = facing_light(normal);
    s->texture = texture;
}

static void room_build(void) {
    static const float floor_o[3] = { -ROOM_HALF, 0.0f, -ROOM_HALF };
    static const float floor_u[3] = { CELL, 0.0f, 0.0f };
    static const float floor_v[3] = { 0.0f, 0.0f, CELL };
    static const float floor_n[3] = { 0.0f, 1.0f, 0.0f };
    static const float back_o[3] = { -ROOM_HALF, WALL_HEIGHT, -ROOM_HALF };
    static const float back_u[3] = { CELL, 0.0f, 0.0f };
    static const float back_v[3] = { 0.0f, -CELL, 0.0f };
    static const float back_n[3] = { 0.0f, 0.0f, 1.0f };
    static const float left_o[3] = { -ROOM_HALF, WALL_HEIGHT, -ROOM_HALF };
    static const float left_u[3] = { 0.0f, 0.0f, CELL };
    static const float left_v[3] = { 0.0f, -CELL, 0.0f };
    static const float left_n[3] = { 1.0f, 0.0f, 0.0f };
    surface_t *left = &surfaces[2];

    surface_set(&surfaces[0], floor_o, floor_u, floor_v, FLOOR_CELLS, FLOOR_CELLS, FLOOR_TILE,
                TEX_FLOOR, floor_n);
    surface_set(&surfaces[1], back_o, back_u, back_v, WALL_CELLS_X, WALL_CELLS_Y, WALL_TILE,
                TEX_WALL, back_n);
    surface_set(left, left_o, left_u, left_v, WALL_CELLS_X, WALL_CELLS_Y, WALL_TILE,
                TEX_WALL, left_n);
    left->hole_u0 = (unsigned)((WINDOW_Z0 + ROOM_HALF) * shz_invf(CELL));
    left->hole_u1 = (unsigned)((WINDOW_Z1 + ROOM_HALF) * shz_invf(CELL));
    left->hole_v0 = (unsigned)((WALL_HEIGHT - WINDOW_Y1) * shz_invf(CELL));
    left->hole_v1 = (unsigned)((WALL_HEIGHT - WINDOW_Y0) * shz_invf(CELL));
}

static void shaft_build(void) {
    const float x = -ROOM_HALF + WINDOW_INSET;
    const float window[4][3] = {
        { x, WINDOW_Y1, WINDOW_Z0 },
        { x, WINDOW_Y1, WINDOW_Z1 },
        { x, WINDOW_Y0, WINDOW_Z1 },
        { x, WINDOW_Y0, WINDOW_Z0 }
    };

    if (!sh4der_modbox_extrude(&shaft, (const float (*)[3])window, 4u, MVS_LIGHT, 0.0f,
                               SHAFT_FLOOR))
        printf("mvshaft: the shaft did not build\n");
}

static void crates_build(void) {
    const demo_model_t *m = &demo_models[M_CRATE];
    float lo[3] = { BOUND_START, BOUND_START, BOUND_START };
    float hi[3] = { -BOUND_START, -BOUND_START, -BOUND_START };
    unsigned c;
    unsigned i;
    unsigned k;

    crate_n = m->n < CRATE_VERTS_MAX ? m->n : CRATE_VERTS_MAX;
    for (i = 0u; i < crate_n; i++)
        for (k = 0u; k < 3u; k++) {
            const float v = m->v[i * 6u + k];

            lo[k] = v < lo[k] ? v : lo[k];
            hi[k] = v > hi[k] ? v : hi[k];
        }
    for (c = 0u; c < CRATES; c++) {
        const float top_y = (hi[1] - lo[1]) * CRATE_SCALE;
        float top[4][3];

        for (i = 0u; i < crate_n; i++) {
            crate_vtx_t *o = &crate_world[c][i];

            /* standing on the floor, centred on crate_at */
            o->p[0] = crate_at[c][0] + (m->v[i * 6u + 0u] - HALF * (lo[0] + hi[0])) * CRATE_SCALE;
            o->p[1] = crate_at[c][1] + (m->v[i * 6u + 1u] - lo[1]) * CRATE_SCALE;
            o->p[2] = crate_at[c][2] + (m->v[i * 6u + 2u] - HALF * (lo[2] + hi[2])) * CRATE_SCALE;
            o->facing = facing_light(&m->v[i * 6u + 3u]);
            o->grey = (float)m->c[i] * shz_invf(255.0f);
        }
        /* the top's four corners, in one turning order */
        for (i = 0u; i < 4u; i++) {
            const int right = i == 1u || i == 2u;
            const int far_side = i >= 2u;

            top[i][0] = crate_at[c][0] + (right ? HALF : -HALF) * (hi[0] - lo[0]) * CRATE_SCALE;
            top[i][1] = crate_at[c][1] + top_y;
            top[i][2] = crate_at[c][2] + (far_side ? HALF : -HALF) * (hi[2] - lo[2]) * CRATE_SCALE;
        }
        crate_shadow_ok[c] = sh4der_modbox_extrude(&crate_shadow[c], (const float (*)[3])top, 4u,
                                                   MVS_LIGHT, SH4DER_MODBOX_LIFT, SHAFT_FLOOR);
    }
}

static int upload(pvr_ptr_t dst, const void *src, uint32_t bytes) {
    if (sh4der_pvrx_vram_upload(dst, src, bytes, SH4DER_PVRX_AREA_64, UPLOAD_TIMEOUT) == 0)
        return 1;
    printf("mvshaft: a texture upload did not finish\n");
    return 0;
}

static void text_line(const char *s) {
    unsigned n = 0u;
    unsigned x;

    while (s[n])
        n++;
    x = (TEXT_W - n * GLYPH_W) / 2u;
    minifont_draw_str(text_px + GLYPH_TOP * TEXT_W + x, TEXT_W, s);
}

static void textures_load(void) {
    const uint32_t bytes = MVS_TEX_SIZE * MVS_TEX_SIZE * 2u;

    tex[TEX_FLOOR] = pvr_mem_malloc(bytes);
    tex[TEX_WALL] = pvr_mem_malloc(bytes);
    text_tex = pvr_mem_malloc(sizeof text_px);
    upload(tex[TEX_FLOOR], mvs_tex_floor, bytes);
    upload(tex[TEX_WALL], mvs_tex_wall, bytes);
    shz_memset8(text_px, 0u, sizeof text_px);
    text_line("A colour   X stronger   B weaker   Y beam in the air");
    upload(text_tex, text_px, sizeof text_px);
}

/* Every header draws both faces: the room's surfaces and the crate model are not all wound the
   same way, and a KallistiOS header culls one winding by default. */
static void headers_build(void) {
    pvr_poly_cxt_t cxt;
    unsigned t;

    for (t = 0u; t < TEX_COUNT; t++) {
        pvr_poly_cxt_txr_mod(&cxt, PVR_LIST_OP_POLY,
                             PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, MVS_TEX_SIZE, MVS_TEX_SIZE,
                             tex[t], PVR_FILTER_BILINEAR,
                             PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, MVS_TEX_SIZE, MVS_TEX_SIZE,
                             tex[t], PVR_FILTER_BILINEAR);
        cxt.gen.specular = PVR_SPECULAR_ENABLE;
        cxt.gen.culling = PVR_CULLING_NONE;
        pvr_poly_mod_compile(&hdr_surface[t], &cxt);
    }
    pvr_poly_cxt_col_mod(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_mod_compile(&hdr_crate, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.blend.src = PVR_BLEND_ONE;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_beam, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED,
                     TEXT_W, TEXT_H, text_tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_text, &cxt);

    sh4der_modbox_hdrs(&vol_first[SH4DER_MODBOX_INCLUDE], &vol_last[SH4DER_MODBOX_INCLUDE],
                       SH4DER_MODBOX_INCLUDE);
    sh4der_modbox_hdrs(&vol_first[SH4DER_MODBOX_EXCLUDE], &vol_last[SH4DER_MODBOX_EXCLUDE],
                       SH4DER_MODBOX_EXCLUDE);
}

/* ---- each frame ---- */

/* The three colours of a surface that faces the light this squarely: outside the shaft, inside
   it, and the offset colour added inside it. */
static void surface_colours(float facing, float grey, uint32_t *out, uint32_t *in, uint32_t *glow) {
    const float *tint = colours[colour_index];
    const float lit = AMBIENT + strength() * SHAFT_GAIN * facing;
    const float g = strength() * SHAFT_GLOW * facing;

    *out = argb(AMBIENT * grey, AMBIENT * grey, AMBIENT * grey);
    *in = argb(tint[0] * lit * grey, tint[1] * lit * grey, tint[2] * lit * grey);
    *glow = argb(tint[0] * g, tint[1] * g, tint[2] * g);
}

/* One two-volume textured vertex: 64 bytes, sent as two 32-byte records. */
static uint32_t send_tpcm(uint32_t sq, uint32_t flags, const float scr[3], float u, float v,
                          uint32_t out, uint32_t in, uint32_t glow) {
    pvr_vertex_tpcm_t t __attribute__((aligned(32)));
    const ksma_sqsend_rec_t *half = (const ksma_sqsend_rec_t *)(const void *)&t;

    t.flags = flags;
    t.x = scr[0];
    t.y = scr[1];
    t.z = scr[2];
    t.u0 = u;
    t.v0 = v;
    t.argb0 = out;
    t.oargb0 = 0u;
    t.u1 = u;
    t.v1 = v;
    t.argb1 = in;
    t.oargb1 = glow;
    t.d1 = 0u;
    t.d2 = 0u;
    t.d3 = 0u;
    t.d4 = 0u;
    sq = sh4der_sqsend_rec_put_c(sq, &half[0], flags);
    /* record two starts with u1; rec_put_c writes its flags argument there, so pass u1 */
    return sh4der_sqsend_rec_put_c(sq, &half[1], half[1].flags);
}

static int in_hole(const surface_t *s, unsigned iu, unsigned iv) {
    return iu >= s->hole_u0 && iu < s->hole_u1 && iv >= s->hole_v0 && iv < s->hole_v1;
}

static void cell_corner(const surface_t *s, unsigned iu, unsigned iv, float w[3]) {
    unsigned k;

    for (k = 0u; k < 3u; k++)
        w[k] = s->origin[k] + s->du[k] * (float)iu + s->dv[k] * (float)iv;
}

static uint32_t send_surface(uint32_t sq, const sh4der_modbox_view_t *view, const surface_t *s) {
    uint32_t out;
    uint32_t in;
    uint32_t glow;
    unsigned iu;
    unsigned iv;

    surface_colours(s->facing, 1.0f, &out, &in, &glow);
    sq = sh4der_sqsend_hdr32(sq, &hdr_surface[s->texture]);
    for (iv = 0u; iv < s->nv; iv++)
        for (iu = 0u; iu < s->nu; iu++) {
            /* the cell's corners in strip order: (u, v), (u, v+1), (u+1, v), (u+1, v+1) */
            float w[4][3];
            float scr[4][3];
            unsigned c;
            int ok = 1;

            if (in_hole(s, iu, iv))
                continue;
            for (c = 0u; c < 4u; c++) {
                cell_corner(s, iu + (c >> 1), iv + (c & 1u), w[c]);
                ok &= project(view, w[c], scr[c]);
            }
            if (!ok)
                continue;
            for (c = 0u; c < 4u; c++) {
                const uint32_t flags = c == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                const float u = (float)(iu + (c >> 1)) * s->uv_scale;
                const float v = (float)(iv + (c & 1u)) * s->uv_scale;

                sq = send_tpcm(sq, flags, scr[c], u, v, out, in, glow);
            }
        }
    return sq;
}

static uint32_t send_crates(uint32_t sq, const sh4der_modbox_view_t *view) {
    unsigned c;
    unsigned i;

    sq = sh4der_sqsend_hdr32(sq, &hdr_crate);
    for (c = 0u; c < CRATES; c++)
        for (i = 0u; i + 3u <= crate_n; i += 3u) {
            float scr[3][3];
            unsigned k;
            int ok = 1;

            for (k = 0u; k < 3u; k++)
                ok &= project(view, crate_world[c][i + k].p, scr[k]);
            if (!ok)
                continue;
            for (k = 0u; k < 3u; k++) {
                const crate_vtx_t *v = &crate_world[c][i + k];
                pvr_vertex_pcm_t p __attribute__((aligned(32)));
                uint32_t glow;

                p.flags = k == 2u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                p.x = scr[k][0];
                p.y = scr[k][1];
                p.z = scr[k][2];
                surface_colours(v->facing, v->grey, &p.argb0, &p.argb1, &glow);
                p.d1 = 0u;
                p.d2 = 0u;
                sq = sh4der_sqsend_rec_put_c(sq, (const ksma_sqsend_rec_t *)(const void *)&p,
                                             p.flags);
            }
        }
    return sq;
}

static void send_opaque(const sh4der_modbox_view_t *view) {
    uint32_t sq;
    unsigned s;

    pvr_list_begin(PVR_LIST_OP_POLY);
    sq = sh4der_sqsend_begin();
    for (s = 0u; s < 3u; s++)
        sq = send_surface(sq, view, &surfaces[s]);
    sq = send_crates(sq, view);
    sh4der_sqsend_end(sq);
    pvr_list_finish();
}

/* The shaft as an inclusion volume, then each crate's shadow as an exclusion volume. */
static void send_volumes(const sh4der_modbox_view_t *view, float shaft_scr[][3], int *shaft_ok) {
    float vw[SH4DER_MODBOX_CORNERS_MAX][3];
    float scr[SH4DER_MODBOX_CORNERS_MAX][3];
    unsigned c;

    pvr_list_begin(PVR_LIST_OP_MOD);
    *shaft_ok = sh4der_modbox_project(view, &shaft, shaft_scr, vw);
    if (*shaft_ok) {
        sh4der_modbox_send(&shaft, (const float (*)[3])shaft_scr, (const float (*)[3])vw,
                           view->near, &vol_first[SH4DER_MODBOX_INCLUDE],
                           &vol_last[SH4DER_MODBOX_INCLUDE]);
        for (c = 0u; c < CRATES; c++) {
            if (!crate_shadow_ok[c] || !sh4der_modbox_project(view, &crate_shadow[c], scr, vw))
                continue;
            sh4der_modbox_send(&crate_shadow[c], (const float (*)[3])scr,
                               (const float (*)[3])vw, view->near,
                               &vol_first[SH4DER_MODBOX_EXCLUDE],
                               &vol_last[SH4DER_MODBOX_EXCLUDE]);
        }
    }
    pvr_list_finish();
}

/* The beam in the air: the shaft's four sides, added over the scene, bright at the window and
   fading toward the floor. */
static uint32_t send_beam(uint32_t sq, float shaft_scr[][3]) {
    const float *tint = colours[colour_index];
    const float top = strength() * BEAM_TOP;
    const float bottom = strength() * BEAM_BOTTOM;
    const uint32_t c_top = argb(tint[0] * top, tint[1] * top, tint[2] * top);
    const uint32_t c_bottom = argb(tint[0] * bottom, tint[1] * bottom, tint[2] * bottom);
    const unsigned n = shaft.n;
    unsigned i;

    sq = sh4der_sqsend_hdr32(sq, &hdr_beam);
    for (i = 0u; i < n; i++) {
        const float *a = shaft_scr[i];
        const float *b = shaft_scr[(i + 1u) % n];
        const float *a2 = shaft_scr[n + i];
        const float *b2 = shaft_scr[n + (i + 1u) % n];

        sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, a[0], a[1], a[2], 0.0f, 0.0f, c_top);
        sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, a2[0], a2[1], a2[2], 0.0f, 0.0f, c_bottom);
        sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, b[0], b[1], b[2], 0.0f, 0.0f, c_top);
        sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX_EOL, b2[0], b2[1], b2[2], 0.0f, 0.0f, c_bottom);
    }
    return sq;
}

static uint32_t send_text(uint32_t sq) {
    const float x0 = (SCREEN_W - (float)TEXT_W) * 0.5f;
    const float x1 = x0 + (float)TEXT_W;
    const float y0 = TEXT_TOP;
    const float y1 = TEXT_TOP + (float)TEXT_H;
    const uint32_t white = 0xffffffffu;

    sq = sh4der_sqsend_hdr32(sq, &hdr_text);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, x0, y0, TEXT_Z, 0.0f, 0.0f, white);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, x0, y1, TEXT_Z, 0.0f, 1.0f, white);
    sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, x1, y0, TEXT_Z, 1.0f, 0.0f, white);
    return sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX_EOL, x1, y1, TEXT_Z, 1.0f, 1.0f, white);
}

static void send_translucent(float shaft_scr[][3], int shaft_ok) {
    uint32_t sq;

    pvr_list_begin(PVR_LIST_TR_POLY);
    sq = sh4der_sqsend_begin();
    if (beam_on && shaft_ok)
        sq = send_beam(sq, shaft_scr);
    sq = send_text(sq);
    sh4der_sqsend_end(sq);
    ph_credit_draw();
    pvr_list_finish();
}

static void view_at(sh4der_modbox_view_t *view, float seconds) {
    static const float target[3] = { -0.6f, 1.0f, -0.6f };
    const float a = ORBIT_CENTRE + ORBIT_SWING * shz_sinf(seconds * ORBIT_SPEED);
    const shz_sincos_t sc = shz_sincosf(a);
    const float eye[3] = { ORBIT_RADIUS * sc.cos, ORBIT_HEIGHT, ORBIT_RADIUS * sc.sin };

    sh4der_modbox_view(view, eye, target, FOCAL, SCREEN_W * 0.5f, SCREEN_H * 0.5f,
                       SH4DER_MODBOX_NEAR);
}

static void read_pad(uint32_t *prev) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st;
    uint32_t now;
    uint32_t pressed;

    if (!dev)
        return;
    st = (cont_state_t *)maple_dev_status(dev);
    if (!st)
        return;
    now = st->buttons;
    pressed = now & ~*prev;
    *prev = now;
    if (pressed & CONT_A)
        colour_index = (colour_index + 1u) % COLOURS;
    if ((pressed & CONT_X) && strength_step < STRENGTH_STEPS)
        strength_step++;
    if ((pressed & CONT_B) && strength_step > 0u)
        strength_step--;
    if (pressed & CONT_Y)
        beam_on = !beam_on;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    sh4der_reset_install();
    pvr_init_params_t params = {
        .opb_sizes = { PVR_BINSIZE_32, PVR_BINSIZE_32, PVR_BINSIZE_16, PVR_BINSIZE_0,
                       PVR_BINSIZE_0 },
        .vertex_buf_size = VERTEX_BUF_BYTES,
        .opb_overflow_count = OPB_SPARE
    };
    sh4der_modbox_view_t view = { 0 };
    float shaft_scr[SH4DER_MODBOX_CORNERS_MAX][3];
    uint32_t buttons = 0u;
    float seconds = 0.0f;

    pvr_init(&params);
    sh4der_pvrx_wait_hook(1);
    pvr_set_bg_color(BG_R, BG_G, BG_B);
    room_build();
    shaft_build();
    crates_build();
    textures_load();
    headers_build();
    if (!ph_credit_init())
        printf("mvshaft: no video memory for the credit line\n");
    for (;;) {
        int shaft_ok;

        read_pad(&buttons);
        view_at(&view, seconds);
        sh4der_pvrx_wait_idle();
        sh4der_pvrx_scene_begin();
        send_opaque(&view);
        send_volumes(&view, shaft_scr, &shaft_ok);
        send_translucent(shaft_scr, shaft_ok);
        sh4der_pvrx_scene_finish();
        /* the orbit runs on frame count, one 60 Hz frame a step, not on the clock */
        seconds += FRAME_SECONDS;
    }
    return 0;
}
