/*
 * SH4DER-PVR demo: the PVR hacks disc, scene 11 (SHADOW PUPPETS: a street of blocks at dusk) on the Dreamcast.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * Three flat card puppets, a hen, a hand and a paper dart, fly over a street of yellow paving and teal blocks while the
 * camera glides down it. Each card faces a fixed light; each convex piece of it is pushed along the light into a closed
 * prism that reaches under the floor (include/sh4der_modbox.h), sent in the opaque modifier list. The PVR counts, for
 * every pixel, the prism's faces in front of the nearest opaque surface: an odd count is inside. The floor and the
 * blocks are compiled as receivers, so inside a prism their colour is multiplied by one scale for the whole frame (the
 * cheap shadow). The shadows bend exactly over every step and edge and cost no fill.
 *
 * Modes: PUPPETS (inclusion prisms: shadows); CUT-OUT (one big inclusion box over the street, then the puppets' prisms
 * as exclusion volumes); BOX TEST (box A, inclusion, and a tall box B, exclusion, sliding through it). The hardware
 * manual's words and its formula disagree on what an exclusion volume does; the last two modes show which the console
 * follows, and the check settles it.
 *
 * Top right: the check's target, a white floor under box A and box B, read back every 120 frames and compared with the
 * expected flag of every pixel under each reading (the dials line). The check: three cases, box A alone, box A then box
 * B as an exclusion volume, both as inclusion volumes.
 *
 * Needs the opaque modifier list: the frame's pvr_init gives it bins (opb_sizes[1]). Without them the scene draws no
 * volumes and says so.
 *
 * Keys: X the mode; Y the glass view (the prisms drawn as added light); A holds the glide and the puppets still or lets
 * them move; left and right the shadow's scale; up and down the number of puppets.
 */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "ph_frame.h"
#include "ph_box.h"
#include "sh4der_pvrx.h"

#define S11_READ_EVERY 120u                 /* frames between read-backs outside the check, with the breakdowns on */
#define S11_THUMB_X    496.0f               /* the check's target, top right, at half size */
#define S11_THUMB_Y    52.0f
#define S11_THUMB_W    128.0f

static const char *const mode_name[PHB_MODES] = { "PUPPETS", "CUT-OUT", "BOX TEST" };
static const char *const read_name[SH4DER_MODBOX_READINGS] = { "the manual's words", "the manual's formula", "B ignored", "B as inclusion" };
static const char *const case_name[PHB_CK_N] = { "A alone", "A, then B excludes", "A and B include" };

static pvr_ptr_t target;
static pvr_poly_hdr_t hdr_op, hdr_rcv, hdr_thumb;
static pvr_mod_hdr_t mod_first[2], mod_last[2];      /* [SH4DER_MODBOX_INCLUDE or _EXCLUDE] */
static uint16_t rb[PHB_TW * PHB_TW] __attribute__((aligned(32)));
static uint8_t  mask[PHB_CK_N][16];

/* one read-back against the expected flags: the pixels compared, the wrong ones under each reading, the ones that are
   neither white nor grey, and the first grey value seen */
typedef struct { unsigned n, wrong[SH4DER_MODBOX_READINGS], other; uint16_t grey; } s11_read_t;

static struct {
    phb_dial_t d;
    int hold;                               /* the glide and the puppets held still */
    int mod_ok;                             /* the opaque modifier list has bins */
    float clk;                              /* the scene's own clock, stopped while held */
    float scale_set;                        /* the cheap shadow's scale in the register, or -1 */
    unsigned frames;
    s11_read_t live;
    unsigned dma_fail, rtt_fail;
} s11;

/* PLAY ALL's script: a the mode, b the glass view, c the scale (k / 8), d the puppets */
static const ph_cue_t cue[] = {
    { PHB_MODE_PUPPETS, 0, 4, 3, { "Card puppets fly over a street of blocks.", "The light stays fixed." } },
    { PHB_MODE_PUPPETS, 1, 4, 3, { "Each shadow is a set of closed boxes (prisms),", "pushed out from the card along the light." } },
    { PHB_MODE_PUPPETS, 0, 2, 3, { "The chip asks of every pixel: is it inside a", "box? If so, its colour is changed." } },
    { PHB_MODE_PUPPETS, 0, 6, 3, { "Inside, the colour is scaled by one number a frame.", "The chip fills nothing: it only tests." } },
    { PHB_MODE_CUTOUT,  0, 3, 3, { "Cut-out: one box darkens the street, and the", "puppets are left out of the darkening." } },
    { PHB_MODE_CUTOUT,  1, 3, 3, { "The chip's manual says the puppets are lit;", "its formula says the beams are lit instead." } },
    { PHB_MODE_BOXES,   1, 4, 2, { "Box A includes, box B excludes.", "The manual describes this in two ways." } },
    { PHB_MODE_BOXES,   0, 4, 2, { "By the words, B cuts a hole in A.", "By the formula, B only trims A down." } },
    { PHB_MODE_PUPPETS, 0, 4, 3, { "Back to the card puppets over the street.", "Next: the check names which rule the chip follows." } },
};

static void s11_fini(void) {
    if (target) pvr_mem_free(target);
    target = NULL;
}

static int s11_init(void) {
    pvr_poly_cxt_t cxt;
    unsigned c;

    target = NULL;
    if (!phb_ck_init()) return 0;
    for (c = 0; c < PHB_CK_N; c++) phb_ck_masks(c, mask[c]);
    target = pvr_mem_malloc(sizeof rb);
    if (!target) return 0;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky, the cards and the faces turned from the light */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the floor and the blocks' lit faces: receivers */
    cxt.gen.culling = PVR_CULLING_NONE;
    sh4der_modbox_receiver(&cxt);
    pvr_poly_compile(&hdr_rcv, &cxt);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, PHB_TW, PHB_TW, target, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_thumb, &cxt);
    sh4der_modbox_hdrs(&mod_first[SH4DER_MODBOX_INCLUDE], &mod_last[SH4DER_MODBOX_INCLUDE], SH4DER_MODBOX_INCLUDE);
    sh4der_modbox_hdrs(&mod_first[SH4DER_MODBOX_EXCLUDE], &mod_last[SH4DER_MODBOX_EXCLUDE], SH4DER_MODBOX_EXCLUDE);
    for (c = 0; c < 2u; c++)
        if (!sh4der_poly_hdr_ok((const uint32_t *)&mod_first[c]) || !sh4der_poly_hdr_ok((const uint32_t *)&mod_last[c])) { s11_fini(); return 0; }
    if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_rcv) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_thumb)) { s11_fini(); return 0; }   /* the frame calls fini only for a scene that started */
    return 1;
}

static void s11_enter(int mode) {
    (void)mode;
    s11.d.mode = PHB_MODE_PUPPETS; s11.d.glass = 0; s11.d.scale_k = PHB_SCALE_K; s11.d.puppets = PHB_PUPPETS;
    s11.hold = 0; s11.clk = 0.0f; s11.frames = 0u; s11.scale_set = -1.0f;
    memset(&s11.live, 0, sizeof s11.live);
    s11.mod_ok = ((PVR_GET(PVR_OPB_CFG) >> 4) & 3u) != 0u;   /* the opaque modifier list's bin size: 0 when it is off */
    pvr_set_bg_color(0.12f, 0.09f, 0.32f);
}

static void s11_leave(void) {
    ph_wait_idle();                         /* the register is read while a render draws */
    pvr_set_shadow_scale(false, 1.0f);
}

static void s11_cue_to(const ph_cue_t *now, const ph_cue_t *before) {
    (void)before;
    s11.d.mode = now->a % PHB_MODES;
    s11.d.glass = now->b != 0u;
    s11.d.scale_k = now->c > 8u ? 8u : now->c;
    s11.d.puppets = now->d > PHB_PUPPETS ? PHB_PUPPETS : now->d;
    s11.hold = 0;
}

static void s11_key(unsigned hit) {
    if (hit & CONT_X) s11.d.mode = (s11.d.mode + 1u) % PHB_MODES;
    if (hit & CONT_Y) s11.d.glass = !s11.d.glass;
    if (hit & CONT_A) s11.hold = !s11.hold;
    if ((hit & CONT_DPAD_RIGHT) && s11.d.scale_k < 8u) s11.d.scale_k++;
    if ((hit & CONT_DPAD_LEFT) && s11.d.scale_k > 0u) s11.d.scale_k--;
    if ((hit & CONT_DPAD_UP) && s11.d.puppets < PHB_PUPPETS) s11.d.puppets++;
    if ((hit & CONT_DPAD_DOWN) && s11.d.puppets > 0u) s11.d.puppets--;
}

/* the reading that matched every pixel, or -1 */
static int s11_verdict(const s11_read_t *r) {
    unsigned i;

    if (!r->n) return -1;
    for (i = 0; i < SH4DER_MODBOX_READINGS; i++) if (r->wrong[i] == 0u) return (int)i;
    return -1;
}

static void s11_hud(char *route, char *line, char *dials) {
    static const char *const what[PHB_MODES] = {
        "each piece's prism includes: inside, the colour times the scale",
        "one box over the street includes; the puppets' prisms exclude",
        "box A includes; box B, sliding, excludes: which rule holds?",
    };
    const unsigned m = s11.d.mode % PHB_MODES;
    const int v = s11_verdict(&s11.live);

    snprintf(route, PH_LINE + 1u, "11 SHADOW PUPPETS  %s  SCALE %.3f  %u PUPPETS%s%s", mode_name[m], (double)phb_scale(&s11.d),
             s11.d.puppets, s11.d.glass ? "  GLASS" : "", s11.hold ? "  HELD" : "");
    snprintf(line, PH_LINE + 1u, "%s", what[m]);
    if (!s11.mod_ok)
        snprintf(dials, PH_LINE + 1u, "no bins for the opaque modifier list: no volumes drawn");
    else if (!s11.live.n)
        snprintf(dials, PH_LINE + 1u, "box test: not read back yet");
    else
        snprintf(dials, PH_LINE + 1u, "box test read back: words %u off, formula %u off: %s", s11.live.wrong[SH4DER_MODBOX_WORDS],
                 s11.live.wrong[SH4DER_MODBOX_FORMULA], v == SH4DER_MODBOX_WORDS ? "WORDS" : v == SH4DER_MODBOX_FORMULA ? "FORMULA" : v >= 0 ? "OTHER" : "NEITHER");
}

/* ---- the check: the white floor and a case's boxes into the target ---- */

static void check_volumes(unsigned ck) {
    pvr_list_begin(PVR_LIST_OP_MOD);
    (void)sh4der_modbox_send(&phb_ck_box[0], (const float (*)[3])phb_ck_scr[0], (const float (*)[3])phb_ck_vw[0], phb_ck_view.near,
                             &mod_first[SH4DER_MODBOX_INCLUDE], &mod_last[SH4DER_MODBOX_INCLUDE]);
    if (ck != PHB_CK_ALONE) {
        const int kind = ck == PHB_CK_EXCLUDE ? SH4DER_MODBOX_EXCLUDE : SH4DER_MODBOX_INCLUDE;

        (void)sh4der_modbox_send(&phb_ck_box[1], (const float (*)[3])phb_ck_scr[1], (const float (*)[3])phb_ck_vw[1], phb_ck_view.near,
                                 &mod_first[kind], &mod_last[kind]);
    }
    pvr_list_finish();
}

static int check_pass(unsigned ck) {
    static const uint8_t corner[4] = { 0u, 1u, 3u, 2u };   /* the strip's order of the target's corners */
    pvr_vertex_t v[4];
    unsigned i;

    ph_wait_idle();                         /* the shadow's scale changes: no render may be drawing */
    pvr_set_shadow_scale(true, SH4DER_MODBOX_SCALE);
    s11.scale_set = SH4DER_MODBOX_SCALE;
    if (ph_scene_begin_rtt(target, PHB_TW, PHB_TW, PHB_TW) < 0) { s11.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr_rcv, sizeof hdr_rcv);
    for (i = 0; i < 4u; i++) {              /* the floor: the target's square at the floor plane's own 1/w */
        const unsigned k = corner[i];

        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (k == 1u || k == 2u) ? (float)PHB_TW : 0.0f;
        v[i].y = k >= 2u ? (float)PHB_TW : 0.0f;
        v[i].z = phb_ck_corner_iz[k];
        v[i].u = v[i].v = 0.0f;
        v[i].argb = 0xffffffffu;
        v[i].oargb = 0u;
    }
    pvr_prim(v, sizeof v);
    pvr_list_finish();
    check_volumes(ck);
    ph_scene_finish();
    ph_wait_idle();
    return 1;
}

static int read_target(void) {
    uint64_t a;

    pvr_wait_render_done();                 /* returns at once when no render is busy */
    a = timer_us_gettime64();
    if (sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) < 0) { s11.dma_fail++; return 0; }
    ph_dma_us((uint32_t)(timer_us_gettime64() - a));
    return 1;
}

/* the read-back against the expected flags, every `step`-th pixel each way, one look-up per pixel */
static void measure(unsigned ck, unsigned step, s11_read_t *r) {
    unsigned x, y, k;

    memset(r, 0, sizeof *r);
    for (y = 0; y < PHB_TW; y += step)
        for (x = 0; x < PHB_TW; x += step) {
            const uint8_t b = phb_ck_bits[y * PHB_TW + x];
            const uint16_t px = rb[y * PHB_TW + x];
            const int cls = phb_ck_class(px);
            const unsigned m = mask[ck][b & 15u];

            if (b & PHB_EDGE) continue;
            r->n++;
            if (cls < 0) { r->other++; for (k = 0; k < SH4DER_MODBOX_READINGS; k++) r->wrong[k]++; continue; }
            if (cls == 1 && !r->grey) r->grey = px;
            for (k = 0; k < SH4DER_MODBOX_READINGS; k++) r->wrong[k] += (unsigned)cls != ((m >> k) & 1u);
        }
}

/* ---- the screen ---- */

static void thumb_draw(void) {
    const float x0 = S11_THUMB_X, y0 = S11_THUMB_Y, w = S11_THUMB_W;
    pvr_vertex_t v[4];
    unsigned i;

    ph_rect(&ph_hdr_blend, x0 - 4.0f, y0 - 4.0f, x0 + w + 4.0f, y0 + w + 4.0f, 7.0f, 0xf0101018u);
    pvr_prim(&hdr_thumb, sizeof hdr_thumb);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = x0 + ((i & 1u) ? w : 0.0f);
        v[i].y = y0 + ((i & 2u) ? w : 0.0f);
        v[i].z = 8.0f;
        v[i].u = (i & 1u) ? 1.0f : 0.0f;
        v[i].v = (i & 2u) ? 1.0f : 0.0f;
        v[i].argb = 0xffffffffu;
        v[i].oargb = 0u;
    }
    pvr_prim(v, sizeof v);
}

/* out of line, as the other scenes' frames: it is called with a constant time from the check */
static __attribute__((noinline)) void s11_frame(float t, float dt, int mode) {
    const float scale = phb_scale(&s11.d);
    unsigned i;

    (void)t;
    if (mode != PH_MODE_CHECK && ph_tech && s11.mod_ok && s11.frames % S11_READ_EVERY == 0u)
        if (check_pass(PHB_CK_EXCLUDE) && read_target()) measure(PHB_CK_EXCLUDE, 2u, &s11.live);
    s11.frames++;
    if (!s11.hold) s11.clk += dt;
    phb_build(s11.clk, &s11.d);
    if (scale != s11.scale_set) {           /* one value for the whole frame, written only when it changes ... */
        ph_wait_idle();                     /* ... and only with no render running: the chip reads it while it draws */
        pvr_set_shadow_scale(true, scale);
        s11.scale_set = scale;
    }

    ph_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    ph_send(&hdr_op, phb_poly, phb_npoly, phb_v, PHB_P_PLAIN);
    ph_send(&hdr_rcv, phb_poly, phb_npoly, phb_v, PHB_P_RCV);
    pvr_list_finish();
    if (s11.mod_ok && phb_nvol) {
        pvr_list_begin(PVR_LIST_OP_MOD);
        for (i = 0; i < phb_nvol; i++) {
            const phb_vol_t *v = &phb_vol[i];

            (void)sh4der_modbox_send(&v->m, (const float (*)[3])v->scr, (const float (*)[3])v->vw, phb_view.near,
                                     &mod_first[v->kind], &mod_last[v->kind]);
        }
        pvr_list_finish();
    }
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (s11.d.glass) ph_send(&ph_hdr_add, phb_gpoly, phb_ngp, phb_gv, 0u);
    if (mode != PH_MODE_CHECK) {
        if (ph_tech && !ph_ui.bare && s11.live.n) thumb_draw();
        ph_overlay();
    }
    pvr_list_finish();
    ph_scene_finish();
}

/* ---- the check ---- */

static s11_read_t ck[PHB_CK_N];
static unsigned ck_dma_fail, ck_rtt_fail;

static void s11_check(void) {
    const phb_dial_t keep = s11.d;
    unsigned c;

    s11.dma_fail = s11.rtt_fail = 0u;
    for (c = 0; c < PHB_CK_N; c++) {
        ph_frame_wait();
        s11_frame(3.0f, 0.0f, PH_MODE_CHECK);
        ph_wait_idle();
        memset(&ck[c], 0, sizeof ck[c]);
        if (s11.mod_ok && check_pass(c) && read_target()) measure(c, 1u, &ck[c]);
        ph_ui.check_pass[c] = s11_verdict(&ck[c]) >= 0 && s11.dma_fail == 0u && s11.rtt_fail == 0u;
    }
    ck_dma_fail = s11.dma_fail;
    ck_rtt_fail = s11.rtt_fail;
    ph_ui.check_n = PHB_CK_N;
    ph_ui.check_done = 1u;
    s11.d = keep;
}

static void s11_report(void) {
    const int v = s11_verdict(&ck[PHB_CK_EXCLUDE]);
    unsigned c;

    ph_say("SHADOW PUPPETS: what an exclusion volume does, read back");
    ph_say("Each case: a white floor fills a %u x %u target; box A, an", PHB_TW, PHB_TW);
    ph_say("inclusion volume, and box B over it in the opaque modifier");
    ph_say("list; the cheap shadow's scale 0.5. Read back by DMA, each");
    ph_say("pixel classed white (lit) or grey (dark) and compared with");
    ph_say("the flag worked out on the SH-4, one pixel left out at every");
    ph_say("edge. The manual's words: B makes its inside lit. Its");
    ph_say("formula: where B covers the screen, dark only inside B.");
    if (!s11.mod_ok) ph_say("NOT CHECKED: the opaque modifier list has no bins.");
    ph_say(" ");
    for (c = 0; c < PHB_CK_N; c++) {
        const s11_read_t *q = &ck[c];

        if (c == PHB_CK_EXCLUDE) {
            ph_say("%-19s n %u  wrong pixels under each reading:", case_name[c], q->n);
            ph_say("  words %u  formula %u  ignored %u  union %u  %s", q->wrong[SH4DER_MODBOX_WORDS], q->wrong[SH4DER_MODBOX_FORMULA],
                   q->wrong[SH4DER_MODBOX_IGNORED], q->wrong[SH4DER_MODBOX_UNION], v >= 0 ? "PASS" : "FAIL");
        } else
            ph_say("%-19s n %u  wrong %u  %s", case_name[c], q->n, q->wrong[0], q->n && !q->wrong[0] ? "PASS" : "FAIL");
        if (q->other) ph_say("  neither white nor grey: %u", q->other);
    }
    ph_say("The console follows: %s", v >= 0 ? read_name[v] : "no reading: every one has wrong pixels");
    ph_say("The shadow's grey read back as %04x (RGB565).", ck[PHB_CK_ALONE].grey);
    ph_say("Downloads that failed %u, target scenes refused %u", ck_dma_fail, ck_rtt_fail);
    ph_say(" ");
}

const ph_scene_t ph_scene_box = {
    "11 SHADOW PUPPETS", "shadows bent over blocks by modifier volumes",
    "X mode  Y glass  A hold  <> scale  ^v puppets",
    cue, sizeof cue / sizeof cue[0],
    s11_init, s11_fini, s11_enter, s11_leave, s11_cue_to, s11_key, s11_hud, s11_frame, s11_check, s11_report,
};
