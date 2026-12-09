/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 1 (BONE FENCE) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A hen walks behind a picket fence at dusk. Where the planks and rails cover her, her skeleton and a dark ghost of her
 * body show through them; in the gaps and in the open she is an ordinary hen. The X-ray is only an order of depth tests
 * in the opaque list (include/sh4der_xray.h): no stencil, no read-back. The scene itself is ph_scene.h.
 *
 * The check: the same frame drawn with one flat ID colour per pass, read back from the screen, and compared with the
 * expected result of the same order worked out on the SH-4 (sh4der_xray_tri on the same projected polygons), in three
 * cases.
 *
 * Keys: A the X-ray on and off; X the variant; Y the hidden layers; left and right the bones' depth compare; up and down
 * the X-ray range (the bones' depth scaled).
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>
#include "ph_frame.h"
#include "ph_scene.h"
#include "sh4der_guard.h"
#include "sh4der_pvrx.h"

static pvr_poly_hdr_t hdr_solid, hdr_hidden[8], hdr_sorted;

static struct {
    int var, layers, xray, cmp, free;
    float k;                                /* the X-ray range: the bones' depth x k */
    float sweep_t;                          /* seconds since the X-ray was turned on (the scan's sweep and the flash) */
} s1;

#define CLIP_MAX 1024u
static ksma_sqsend_rec_t clip_v[CLIP_MAX];
static unsigned clip_n;

/* PLAY ALL's script: a the variant, b the layers, c the X-ray */
static const ph_cue_t cue[] = {
    { PH_V_RIGHT,  PH_L_BOTH, 0, 0, { "A hen walks behind a picket fence.", "The X-ray is off: she looks like any hen." } },
    { PH_V_RIGHT,  PH_L_BOTH, 1, 0, { "X-ray on. Her bones show only where", "the fence covers her." } },
    { PH_V_WRONG,  PH_L_BOTH, 1, 0, { "Wrong order: her body is drawn first.", "Now her bones show through her everywhere." } },
    { PH_V_LIFE,   PH_L_BOTH, 1, 0, { "Roles swapped: a skeleton stands in the open,", "and the live hen is behind the fence." } },
    { PH_V_SORTED, PH_L_BOTH, 1, 0, { "In the wrong list the depth test is ignored:", "the bones do not show at all." } },
    { PH_V_RIGHT,  PH_L_BOTH, 1, 0, { "Back to the right order.", "Next: a check of what the chip drew." } },
};

#define SWEEP_S 0.9f
#define FLASH_S 0.05f

static int s1_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned i;

    if (!ph_init()) return 0;
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;     /* back faces are dropped on the SH-4 */
    sh4der_xray_cxt(&cxt, SH4DER_XRAY_SOLID);
    pvr_poly_compile(&hdr_solid, &cxt);
    for (i = 0; i < 8u; i++) {              /* the hidden layers' header in every compare: the bones' dial */
        pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
        cxt.gen.culling = PVR_CULLING_NONE;
        sh4der_xray_cxt(&cxt, SH4DER_XRAY_HIDDEN);
        cxt.depth.comparison = (pvr_depthcmp_mode_t)i;
        pvr_poly_compile(&hdr_hidden[i], &cxt);
    }
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* the hidden layers in the sorted list: the compare is ignored there */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_LESS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_sorted, &cxt);
    return sh4der_poly_hdr_ok((const uint32_t *)&hdr_solid) && sh4der_poly_hdr_ok((const uint32_t *)&hdr_hidden[SH4DER_XRAY_CMP_LESS]);
}

static void s1_fini(void) {}

static void s1_enter(int mode) {
    s1.var = PH_V_RIGHT; s1.layers = PH_L_BOTH; s1.cmp = SH4DER_XRAY_CMP_LESS; s1.k = 1.0f;
    s1.sweep_t = 0.0f;
    s1.free = mode == PH_MODE_FREE;
    s1.xray = s1.free;
    pvr_set_bg_color(0.0f, 0.0f, 0.0f);
}

static void s1_leave(void) {}

static void s1_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    if (now->c && (!s1.xray || !before || before->a != now->a)) s1.sweep_t = 0.0f;
    s1.var = now->a; s1.layers = now->b; s1.xray = now->c;
}

static void s1_key(unsigned hit) {
    if (hit & CONT_A) { s1.xray = !s1.xray; s1.sweep_t = 0.0f; }
    if (hit & CONT_X) { s1.var = (s1.var + 1) % PH_V_N; s1.sweep_t = 0.0f; }
    if (hit & CONT_Y) s1.layers = (s1.layers + 1) % PH_L_N;
    if (hit & CONT_DPAD_RIGHT) s1.cmp = (s1.cmp + 1) & 7;
    if (hit & CONT_DPAD_LEFT) s1.cmp = (s1.cmp + 7) & 7;
    if ((hit & CONT_DPAD_UP) && s1.k < 1.45f) s1.k += 0.1f;
    if ((hit & CONT_DPAD_DOWN) && s1.k > 0.55f) s1.k -= 0.1f;
}

static void s1_hud(char *route, char *line, char *dials) {
    static const char *const cmp_name[8] = { "NEVER", "LESS", "EQUAL", "LEQUAL", "GREATER", "NOTEQUAL", "GEQUAL", "ALWAYS" };

    if (s1.free) snprintf(route, PH_LINE + 1u, "1 BONE FENCE  %s  %s%s", ph_variant_name[s1.var], ph_layer_name[s1.layers], s1.xray ? "" : "  X-RAY OFF");
    else         snprintf(route, PH_LINE + 1u, "1 BONE FENCE  %s%s", ph_variant_name[s1.var], s1.xray ? "" : "  X-RAY OFF");
    snprintf(line, PH_LINE + 1u, "%s", ph_variant_line[s1.var]);
    snprintf(dials, PH_LINE + 1u, "compare %s  range %.1f", cmp_name[s1.cmp], (double)s1.k);
}

/* polygon i clipped to the screen's left of x (1 / w and the colour carry over unchanged in screen space) into clip_v;
   returns its first record or NULL when nothing is left */
static ksma_sqsend_rec_t *clip_left(unsigned i, float x, unsigned *n_out) {
    const ph_poly_t *p = &ph_poly[i];
    const ksma_sqsend_rec_t *v = &ph_v.scr[p->off];
    ksma_sqsend_rec_t *o = &clip_v[clip_n];
    unsigned k, n = 0;

    if (clip_n + PH_POLY_N_MAX > CLIP_MAX) return NULL;
    for (k = 0; k < p->n; k++) {
        const ksma_sqsend_rec_t *a = &v[k], *b = &v[(k + 1u) % p->n];
        const int ina = a->x <= x, inb = b->x <= x;

        if (ina) o[n++] = *a;
        if (ina != inb && n < PH_POLY_N_MAX) {
            const float s = (x - a->x) / (b->x - a->x);

            o[n] = *a;
            o[n].x = x;
            o[n].y = a->y + (b->y - a->y) * s;
            o[n].z = a->z + (b->z - a->z) * s;
            n++;
        }
    }
    if (n < 3u) return NULL;
    clip_n += n;
    *n_out = n;
    return o;
}

static inline int poly_area_ok(unsigned n, const ksma_sqsend_rec_t *v) {
    float a = 0.0f;
    unsigned k;

    for (k = 0; k < n; k++) {
        const ksma_sqsend_rec_t *q = &v[k], *r = &v[(k + 1u) % n];

        a += q->x * r->y - r->x * q->y;
    }
    return sh4der_abs_(a) >= SH4DER_GUARD_MIN_AREA2_PX;   /* a face seen edge-on has no area: dropped, never sent */
}

/* every polygon of a pass, sent as one strip each after `hdr`; `scan` < 640 clips them to the left of it */
static void send_pass(const pvr_poly_hdr_t *hdr, unsigned pass, float scan) {
    uint32_t sq;
    unsigned i;

    if (scan >= 640.0f) { ph_send(hdr, ph_poly, ph_npoly, ph_v.scr, pass); return; }
    pvr_prim((void *)hdr, sizeof *hdr);
    sq = sh4der_sqsend_begin();
    for (i = 0; i < ph_npoly; i++) {
        const ksma_sqsend_rec_t *v;
        unsigned n;

        if (ph_poly[i].pass != pass) continue;
        v = clip_left(i, scan, &n);
        if (!v || !poly_area_ok(n, v)) continue;
        sq = sh4der_sqsend_model(sq, v, ph_strip[n], n);
    }
    sh4der_sqsend_end(sq);
}

/* the bones' 1 / w times k: k over 1 pulls them toward the eye, so they show only well behind the fence */
static void bones_range(float k) {
    unsigned i, j;

    if (k == 1.0f) return;
    for (i = 0; i < ph_npoly; i++)
        if (ph_poly[i].pass == PH_P_BONES)
            for (j = 0; j < ph_poly[i].n; j++) ph_v.scr[ph_poly[i].off + j].z *= k;
}

/* the frame's vertex colours replaced by the check's one ID colour a pass */
static void id_colours(void) {
    unsigned i, j;

    for (i = 0; i < ph_npoly; i++) {
        const uint16_t c = ph_id565[ph_poly[i].pass];
        const uint32_t r = (c >> 11) & 31u, g = (c >> 5) & 63u, b = c & 31u;
        const uint32_t argb = 0xff000000u | (((r << 3) | (r >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((b << 3) | (b >> 2));

        for (j = 0; j < ph_poly[i].n; j++) ph_v.scr[ph_poly[i].off + j].argb = argb;
    }
}

/* one frame at time t; the check's mode draws its flat colours with nothing over the picture */
static void s1_frame(float t, float dt, int mode) {
    const int id = mode == PH_MODE_CHECK;
    const int var = id ? PH_V_RIGHT : s1.var;
    const int on = id || s1.xray;
    float scan;
    unsigned s;

    if (!id) s1.sweep_t += dt;
    scan = (!on || id || s1.sweep_t >= SWEEP_S) ? 640.0f : -40.0f + 720.0f * s1.sweep_t * (1.0f / SWEEP_S);
    ph_build(t);
    shz_xmtrx_load_4x4(&ph_f.mtx);
    ksma_pvr_project(ph_v.scr, ph_v.src, ph_nv);
    if (!id) bones_range(s1.k);
    if (id) id_colours();
    clip_n = 0u;

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    for (s = 0; s < PH_P_N; s++) {
        /* X-ray off: every variant is the plain scene, the right order with no hidden layer */
        const ph_step_t st = ph_order[on ? var : PH_V_RIGHT][s];
        const int layers = id ? PH_L_BOTH : s1.layers;

        if (st.kind == 0xff) continue;
        if (st.pass == PH_P_GHOST || st.pass == PH_P_BONES) {
            if (!on) continue;
            if (st.pass == PH_P_GHOST && (layers == PH_L_BONES || layers == PH_L_NONE)) continue;
            if (st.pass == PH_P_BONES && (layers == PH_L_GHOST || layers == PH_L_NONE)) continue;
        }
        if (st.kind == SH4DER_XRAY_HIDDEN) {
            /* the bones take the compare dial; the scan's sweep clips the hidden layers (not in the roles-turned variant,
               where clipping the hen would cut her in two) */
            const int cmp = st.pass == PH_P_BONES && !id ? s1.cmp : SH4DER_XRAY_CMP_LESS;

            send_pass(&hdr_hidden[cmp], st.pass, var == PH_V_LIFE ? 640.0f : scan);
        } else {
            send_pass(&hdr_solid, st.pass, 640.0f);
        }
    }
    pvr_list_finish();

    pvr_list_begin(PVR_LIST_TR_POLY);
    if (!id) {
        if (var == PH_V_SORTED && on) {             /* the hidden layers where the compare does not reach */
            unsigned i, j;

            for (i = 0; i < ph_npoly; i++)
                if (ph_poly[i].pass == PH_P_GHOST || ph_poly[i].pass == PH_P_BONES)
                    for (j = 0; j < ph_poly[i].n; j++) ph_v.scr[ph_poly[i].off + j].argb = (ph_v.scr[ph_poly[i].off + j].argb & 0x00ffffffu) | 0xa0000000u;
            if (s1.layers == PH_L_BOTH || s1.layers == PH_L_GHOST) send_pass(&hdr_sorted, PH_P_GHOST, 640.0f);
            if (s1.layers == PH_L_BOTH || s1.layers == PH_L_BONES) send_pass(&hdr_sorted, PH_P_BONES, 640.0f);
        }
        if (on && scan < 640.0f) ph_band(scan, 46.0f, 0x3cf0ffu, 1.0f);
        if (on && s1.sweep_t < FLASH_S) ph_rect(&ph_hdr_invert, 0.0f, 0.0f, 640.0f, 480.0f, 6.0f, 0xffffffffu);
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

#define CK_W 320u
#define CK_H 240u
static uint16_t ck_model[CK_W * CK_H], ck_seen[CK_W * CK_H];
static float    ck_z[CK_W * CK_H];

typedef struct { float t; int var; const char *what; unsigned differ, edge, bones_model, bones_seen; } ck_case_t;

static ck_case_t ck[3] = {
    { 5.4f, PH_V_RIGHT, "behind the fence", 0, 0, 0, 0 },
    { 1.0f, PH_V_RIGHT, "in the open", 0, 0, 0, 0 },
    { 8.6f, PH_V_RIGHT, "stopped, turning", 0, 0, 0, 0 },
};
static float ck_off;

/* the frame on screen at every other pixel (2i + 1, 2j + 1), from the scan-out address */
static void read_screen(void) {
    const uintptr_t frame = PVR_GET(PVR_FB_ADDR) & (PVR_RAM_SIZE - 1u);
    const volatile uint16_t *fb = (const volatile uint16_t *)((uintptr_t)PVR_RAM_BASE + frame);
    unsigned i, j;

    for (j = 0; j < CK_H; j++)
        for (i = 0; i < CK_W; i++) ck_seen[j * CK_W + i] = fb[(2u * j + 1u) * 640u + 2u * i + 1u];
}

static unsigned count_id(const uint16_t *p, uint16_t id) {
    unsigned i, n = 0;

    for (i = 0; i < CK_W * CK_H; i++) n += p[i] == id;
    return n;
}

static void s1_check(void) {
    sh4der_xray_buf_t b = { 0 };
    unsigned c, f;

    /* pixel p's sample sits at p + 0.5 when bit 0 of HALF_OFFSET is set (KallistiOS writes 7) */
    ck_off = 0.5f * (1.0f + ((PVR_GET(PVR_HALF_OFFSET) & 1u) ? 0.5f : 0.0f));
    pvr_set_bg_color(0.0f, 0.0f, 0.0f);
    for (c = 0; c < 3u; c++) {
        for (f = 0; f < 3u; f++) {          /* the same frame three times, so the one on screen is it */
            ph_frame_wait();
            s1_frame(ck[c].t, 0.0f, PH_MODE_CHECK);
        }
        ph_wait_idle();
        vid_waitvbl();
        vid_waitvbl();
        read_screen();
        ph_build(ck[c].t);                  /* the model of the frame just drawn, from the same projected polygons */
        shz_xmtrx_load_4x4(&ph_f.mtx);
        ksma_pvr_project(ph_v.scr, ph_v.src, ph_nv);
        sh4der_xray_buf_init(&b, ck_model, ck_z, CK_W, CK_H, 2.0f, ck_off);
        ph_model(&b, ck[c].var, PH_L_BOTH, ph_id565, NULL);
        sh4der_xray_diff(ck_model, ck_seen, CK_W, CK_H, &ck[c].differ, &ck[c].edge);
        ck[c].bones_model = count_id(ck_model, ph_id565[PH_P_BONES]);
        ck[c].bones_seen = count_id(ck_seen, ph_id565[PH_P_BONES]);
        ph_ui.check_pass[c] = ck[c].differ == 0u;
    }
    ph_ui.check_n = 3u;
    ph_ui.check_done = 1u;
}

static void s1_report(void) {
    unsigned c;

    ph_say("BONE FENCE: the X-ray hen against the expected result");
    ph_say("Each case: the frame drawn with one flat colour per pass,");
    ph_say("read back at every other pixel (320 x 240), against the same");
    ph_say("order worked out on the SH-4. Wrong: samples that differ");
    ph_say("more than one sample from an edge (expect 0). Edge: the fill");
    ph_say("rule's share.");
    ph_say("sample offset %.2f (HALF_OFFSET)", (double)ck_off);
    ph_say(" ");
    for (c = 0; c < 3u; c++) {
        ph_say("%-18s t %4.1f s  wrong %u  edge %u  %s", ck[c].what, (double)ck[c].t, ck[c].differ, ck[c].edge, ck[c].differ ? "FAIL" : "PASS");
        ph_say("    bone samples: expected %u, screen %u", ck[c].bones_model, ck[c].bones_seen);
    }
    ph_say(" ");
}

const ph_scene_t ph_scene_fence = {
    "1 BONE FENCE", "X-ray: a depth test turned round, no stencil",
    "A xray  X variant  Y layers  <> compare  ^v range",
    cue, sizeof cue / sizeof cue[0],
    s1_init, s1_fini, s1_enter, s1_leave, s1_cue_to, s1_key, s1_hud, s1_frame, s1_check, s1_report,
};
