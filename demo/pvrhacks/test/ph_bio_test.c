/* SH4DER-PVR demo: host checks of the PVR hacks disc's thirteenth scene (white blood cells hunting bacteria)

   demo/pvrhacks/test/ph_bio_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs the whole story on the host and checks that it holds together: no buffer ever fills; the germs multiply and
   pull apart when they split; the white cells roll inside the vessel, squeeze out through the wall and catch every
   germ they are given; the macrophage takes every germ left and the dead white cells; the sparks of the catches never
   come faster than about three per second; every pixel of the tissue's target belongs to a cone; every pixel the blob
   targets can set lies in a tile the screen shows; the burn's palette and the two fog tables stay in range; the camera
   keeps the act's subject inside the eyepiece.

   -ppm <dir> also draws the screen at a few moments, the expected result worked out in plain code (the targets from
   their models, the passes in order with the depth test and the blends): <dir>/phi_<t>_<look>.ppm and the tissue's
   target <dir>/phi_cells_<t>_<look>.ppm. A file already there is never overwritten. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ph_bio.h"

static unsigned fails, checks;

#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const phi_dial_t look_stain = { PHI_LOOK_STAIN, PHI_LOOK_STAIN, 0.0f, PHI_VIEW_ALL, 0.0f, 0 };

/* ---- the story ---- */

static void check_story(void) {
    unsigned i, h, born12 = 0, maxp = 0, maxv = 0, maxs = 0, maxb = 0, maxn = 0, maxd = 0, full = 0;
    float t;

    for (i = 0; i < PHI_NB; i++) born12 += phi_germ[i].born <= 12.0f;
    CHECK(born12 >= 16u, "only %u germs by the end of the second act", born12);
    CHECK(phi_neat == 10u, "%u catches, not 10", phi_neat);
    for (t = 0.0f; t < PHI_PLAY_S; t += 0.05f) {
        phi_build(t, &look_stain);
        full += phi_full;
        if (phi_npoly > maxp) maxp = phi_npoly;
        if (phi_nv > maxv) maxv = phi_nv;
        if (phi_nsite > maxs) maxs = phi_nsite;
        if (phi_nbody > maxb) maxb = phi_nbody;
        if (phi_nnuc > maxn) maxn = phi_nnuc;
        if (phi_ndisc > maxd) maxd = phi_ndisc;
    }
    CHECK(full == 0u, "a buffer filled %u times", full);
    printf("most per frame: %u polygons, %u vertices, %u cones, %u body blobs, %u nucleus blobs, %u ring discs\n", maxp, maxv, maxs, maxb, maxn, maxd);

    for (i = PHI_NF; i < PHI_NB; i++) {     /* a daughter is clear of its parent once it has slid out */
        const phi_germ_t *g = &phi_germ[i];
        float a[2], b[2], aa, ab, la, lb;
        const float tt = g->born + 1.2f;

        if (tt >= g->eaten || tt >= phi_germ[g->parent].eaten) continue;
        CHECK(phi_germ_at(i, tt, a, &aa, &la) && phi_germ_at((unsigned)g->parent, tt, b, &ab, &lb), "germ %u or its parent missing at %.1f", i, (double)tt);
        CHECK(phi_len_(a[0] - b[0], a[1] - b[1]) >= 3.6f, "germ %u still on its parent %.2f um after the split", i, (double)phi_len_(a[0] - b[0], a[1] - b[1]));
    }
    for (i = 0; i < PHI_NB; i++) {          /* every germ is caught, and gone by the bill */
        float p[2], a, l;

        CHECK(phi_germ[i].eaten < 60.0f, "germ %u caught at %.1f", i, (double)phi_germ[i].eaten);
        CHECK(!phi_germ_at(i, 63.5f, p, &a, &l), "germ %u still there at 63.5", i);
    }
    for (h = 0; h < PHI_NH; h++) {          /* rolling in the lumen, then out on the tissue side */
        phi_hstate_t s;

        for (t = 19.0f; t < phi_ts[h] - 0.3f; t += 0.1f) {
            phi_hunter_at(h, t, &s);
            if (s.p[0] < phi_f.cx - 200.0f) continue;
            CHECK(s.p[1] > PHI_UP_BOT && s.p[1] < PHI_LOW_TOP, "white cell %u out of the lumen at %.1f (y %.1f)", h, (double)t, (double)s.p[1]);
        }
        for (t = phi_ts[h] + 2.8f; t < 64.0f; t += 0.1f) {
            phi_hunter_at(h, t, &s);
            CHECK(s.p[1] > PHI_LOW_BOT + 4.0f, "white cell %u back in the wall at %.1f (y %.1f)", h, (double)t, (double)s.p[1]);
        }
        if (phi_die_at[h] < PHI_NEVER) {
            phi_hunter_at(h, 70.0f, &s);
            CHECK(s.gone >= 1.0f, "dead white cell %u never taken", h);
        }
    }
    for (i = 1; i < phi_neat; i++)          /* the bursts of light: never more than about three per second */
        for (h = 0; h < i; h++)
            CHECK(sh4der_abs_(phi_eat[i].t - phi_eat[h].t) >= 0.34f, "catches %u and %u %.2f s apart", h, i, (double)sh4der_abs_(phi_eat[i].t - phi_eat[h].t));
}

/* the subject of each moment inside the eyepiece */
static int on_screen(float x, float y) {
    return sh4der_len2_(phi_sx_(x) - 320.0f, phi_sy_(y) - 240.0f) < (PHI_EYE_R - 30.0f) * (PHI_EYE_R - 30.0f);
}

static void check_camera(void) {
    float t, p[2], a, l;
    phi_hstate_t s;
    unsigned i;

    for (i = 0; i < PHI_NF; i++) {          /* the founders as they come in */
        t = phi_germ[i].born + 2.0f;
        phi_build(t, &look_stain);
        CHECK(phi_germ_at(i, t, p, &a, &l) && on_screen(p[0], p[1]), "founder %u off screen at %.1f", i, (double)t);
    }
    for (t = 20.0f; t < 29.0f; t += 0.5f) { /* the first white cell, rolling, squeezing */
        phi_build(t, &look_stain);
        phi_hunter_at(0, t, &s);
        CHECK(on_screen(s.p[0], s.p[1]), "the first white cell off screen at %.1f", (double)t);
    }
    for (t = 44.0f; t < 50.0f; t += 0.5f) { /* the close-up of a catch */
        phi_build(t, &look_stain);
        phi_hunter_at(0, t, &s);
        CHECK(on_screen(s.p[0], s.p[1]), "the close-up lost its white cell at %.1f", (double)t);
    }
    for (t = 52.0f; t < 63.0f; t += 0.5f) { /* the macrophage */
        phi_build(t, &look_stain);
        phi_mac_at_(t, p);
        CHECK(on_screen(p[0], p[1]), "the macrophage off screen at %.1f", (double)t);
    }
}

/* every pixel of the tissue's target belongs to a cone */
static void check_cover(void) {
    static const float at[] = { 1.0f, 20.0f, 27.0f, 46.0f, 60.0f, 74.0f };
    unsigned k, x, y, none = 0, border = 0;

    for (k = 0; k < sizeof at / sizeof at[0]; k++) {
        phi_build(at[k], &look_stain);
        for (y = 0; y < PHI_TW; y += 3u)
            for (x = 0; x < PHI_TW; x += 3u) {
                int b, n;

                (void)phi_model_cell(&look_stain, 1, 0u, x, y, 0.5f, 1.5f, &b, &n);
                none += (unsigned)n;
                border += (unsigned)b;
            }
    }
    CHECK(none == 0u, "%u pixels of the tissue's target belong to no cone", none);
    printf("cover: %u sampled pixels near a border\n", border);
}

/* the blob targets are shown only in the tiles a blob touches: no pixel whose bit is 1 may lie outside them, or the
   screen cuts a straight edge into a membrane, a body or a nucleus */
static void check_tiles(void) {
    static const float at[] = { 9.0f, 26.5f, 28.0f, 41.5f, 45.2f, 48.4f, 54.0f, 60.0f };
    const unsigned tile = PHI_TW / PHI_TILES;
    unsigned k, x, y, cut = 0, set = 0;

    for (k = 0; k < sizeof at / sizeof at[0]; k++) {
        phi_build(at[k], &look_stain);
        for (y = 0; y < PHI_TW; y += 2u)
            for (x = 0; x < PHI_TW; x += 2u) {
                const unsigned m = (y / tile) * PHI_TILES + x / tile;
                int u, rim, nuc;

                rim = phi_model_bit(PHI_THR_RIM, x, y, 0.5f, &u, NULL);
                nuc = phi_model_nuc(x, y, 0.5f, &u);
                set += (unsigned)rim + (unsigned)nuc;
                cut += (unsigned)(rim && !phi_mask[0][m]) + (unsigned)(nuc && !phi_mask[1][m]);
            }
    }
    CHECK(set > 0u, "no blob pixel set at the moments checked");
    CHECK(cut == 0u, "%u blob pixels lie in tiles that are not shown", cut);
}

static void check_tables(void) {
    unsigned k, i;
    float t;

    for (k = 0; k < SH4DER_CELLS_TABLE; k++) CHECK(phi_seam_tbl[k] >= 0.0f && phi_seam_tbl[k] <= 1.0f, "seam table %u: %f", k, (double)phi_seam_tbl[k]);
    CHECK(sh4der_cells_fog_at(phi_seam_tbl, PHI_SEAM_FAR, PHI_TIP - 0.01f) > 0.8f, "no nucleus at a cell's middle");
    CHECK(sh4der_cells_fog_at(phi_seam_tbl, PHI_SEAM_FAR, PHI_TIP - 0.2f * (PHI_TIP - PHI_RIM)) < 0.05f, "the cell's body is fogged");
    CHECK(sh4der_cells_fog_at(phi_seam_tbl, PHI_SEAM_FAR, PHI_RIM + 0.05f) > 0.8f, "no membrane at a cell's edge");
    for (t = 0.0f; t < PHI_PLAY_S; t += 0.5f) {
        phi_build(t, &look_stain);
        for (k = 0; k < SH4DER_CELLS_TABLE; k++) CHECK(phi_f.haze_tbl[k] >= 0.0f && phi_f.haze_tbl[k] <= phi_f.haze_most + 1e-4f, "haze table %u at %.1f", k, (double)t);
        CHECK(sh4der_fogcurve_at(phi_f.haze_tbl, PHI_HAZE_FAR, phi_f.zf) < 0.01f, "the focal plane is hazed at %.1f", (double)t);
        for (i = 0; i < 256u; i++)
            if ((float)i >= phi_f.burn * 255.0f) CHECK(phi_f.pal[0][i] >> 24 == 0u && phi_f.pal[1][i] >> 24 == 0u, "burn entry %u shows at %.1f", i, (double)t);
    }
}

/* ---- the preview ---- */

#define W 640u
#define H 480u

static float fb[W * H][3], zb[W * H];
static uint32_t tex_cells[PHI_TW * PHI_TW], tex_rim[PHI_TW * PHI_TW], tex_body[PHI_TW * PHI_TW], tex_nuc[PHI_TW * PHI_TW];
static uint32_t tex_burn[2][PHI_BURN_TEX * PHI_BURN_TEX];

enum { B_OPAQUE, B_BLEND, B_ADD };
enum { Z_GEQ_W, Z_LESS, Z_GEQ };
enum { T_NONE, T_CELLS, T_BURN0, T_BURN1, T_RIM, T_BODY, T_NUC, T_RING };
typedef struct { unsigned blend, ztest, tex, haze, offset; } mode_t_;

static void sample_(const uint32_t *tx, unsigned side, float u, float v, float out[4]) {
    const float s = u * (float)side - 0.5f, t = v * (float)side - 0.5f;
    const int i = (int)floorf(s), j = (int)floorf(t);
    const float a = s - (float)i, b = t - (float)j;
    unsigned c;
    int di, dj;

    for (c = 0; c < 4u; c++) out[c] = 0.0f;
    for (dj = 0; dj < 2; dj++)
        for (di = 0; di < 2; di++) {
            const int x = i + di < 0 ? 0 : i + di >= (int)side ? (int)side - 1 : i + di, y = j + dj < 0 ? 0 : j + dj >= (int)side ? (int)side - 1 : j + dj;
            const uint32_t p = tx[(unsigned)y * side + (unsigned)x];
            const float w = (di ? a : 1.0f - a) * (dj ? b : 1.0f - b);

            out[0] += w * (float)(p >> 24); out[1] += w * (float)((p >> 16) & 255u); out[2] += w * (float)((p >> 8) & 255u); out[3] += w * (float)(p & 255u);
        }
}

static float ch_(uint32_t c, unsigned sh) { return (float)((c >> sh) & 255u); }

static void tri_(const sh4der_sqsend_rec_t *a, const sh4der_sqsend_rec_t *b, const sh4der_sqsend_rec_t *c, const mode_t_ *m, const uint16_t *ring) {
    const float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    int x0, x1, y0, y1, x, y;

    if (fabsf(area) < 1e-6f) return;
    x0 = (int)floorf(fminf(a->x, fminf(b->x, c->x))); x1 = (int)ceilf(fmaxf(a->x, fmaxf(b->x, c->x)));
    y0 = (int)floorf(fminf(a->y, fminf(b->y, c->y))); y1 = (int)ceilf(fmaxf(a->y, fmaxf(b->y, c->y)));
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > (int)W - 1 ? (int)W - 1 : x1; y1 = y1 > (int)H - 1 ? (int)H - 1 : y1;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            const float w0 = ((b->x - px) * (c->y - py) - (b->y - py) * (c->x - px)) / area;
            const float w1 = ((c->x - px) * (a->y - py) - (c->y - py) * (a->x - px)) / area;
            const float w2 = 1.0f - w0 - w1;
            const unsigned k = (unsigned)y * W + (unsigned)x;
            float z, col[4], t4[4], s, d;
            unsigned i;

            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
            z = w0 * a->z + w1 * b->z + w2 * c->z;
            if (m->ztest == Z_LESS ? !(z < zb[k]) : !(z >= zb[k])) continue;
            col[0] = w0 * ch_(a->argb, 24) + w1 * ch_(b->argb, 24) + w2 * ch_(c->argb, 24);
            for (i = 1; i < 4u; i++) col[i] = w0 * ch_(a->argb, 24u - 8u * i) + w1 * ch_(b->argb, 24u - 8u * i) + w2 * ch_(c->argb, 24u - 8u * i);
            if (m->tex != T_NONE) {
                const float u = w0 * a->u + w1 * b->u + w2 * c->u, v = w0 * a->v + w1 * b->v + w2 * c->v;

                if (m->tex == T_RING) {
                    const float side = (float)SH4DER_RIPPLE_TEX;
                    const unsigned tx = (unsigned)sh4der_clamp_(u * side, 0.0f, side - 1.0f), ty = (unsigned)sh4der_clamp_(v * side, 0.0f, side - 1.0f);
                    const float lv = sh4der_ripple_level(ring[sh4der_normalmap_twiddle(tx, ty)], a->oargb);

                    col[0] *= lv;                   /* the level in the alpha: the rings are blended, not added */
                } else {
                    const uint32_t *tx = m->tex == T_CELLS ? tex_cells : m->tex == T_BURN0 ? tex_burn[0] : m->tex == T_BURN1 ? tex_burn[1] :
                                         m->tex == T_RIM ? tex_rim : m->tex == T_BODY ? tex_body : tex_nuc;
                    const unsigned side = (m->tex == T_BURN0 || m->tex == T_BURN1) ? PHI_BURN_TEX : PHI_TW;

                    sample_(tx, side, u, v, t4);
                    for (i = 0; i < 4u; i++) col[i] *= t4[i] * (1.0f / 255.0f);
                    if (m->offset) for (i = 1; i < 4u; i++) col[i] += ch_(a->oargb, 24u - 8u * i);
                }
            }
            if (m->haze) {
                const float f = sh4der_fogcurve_at(phi_f.haze_tbl, PHI_HAZE_FAR, z);

                col[0] = 255.0f * f;
                for (i = 1; i < 4u; i++) col[i] = ch_(phi_f.haze_rgb, 24u - 8u * i);
            }
            s = sh4der_sat_(col[0] * (1.0f / 255.0f));
            for (i = 0; i < 3u; i++) {
                const float src = fminf(col[i + 1u], 255.0f);

                d = fb[k][i];
                fb[k][i] = m->blend == B_OPAQUE ? src : m->blend == B_BLEND ? src * s + d * (1.0f - s) : fminf(d + src * s, 255.0f);
            }
            if (m->ztest == Z_GEQ_W) zb[k] = z;
        }
}

static void poly_(const sh4der_sqsend_rec_t *v, unsigned n, const mode_t_ *m, const uint16_t *ring) {
    unsigned i;

    for (i = 1; i + 1u < n; i++) tri_(&v[0], &v[i], &v[i + 1u], m, ring);
}

static const mode_t_ *pass_mode(unsigned pass) {
    static const mode_t_ mo[PHI_P_N] = {
        { B_OPAQUE, Z_GEQ_W, T_CELLS, 0, 0 }, { B_OPAQUE, Z_GEQ_W, T_NONE, 0, 0 }, { B_OPAQUE, Z_LESS, T_NONE, 0, 0 },
        { B_OPAQUE, Z_GEQ_W, T_NONE, 0, 0 }, { B_BLEND, Z_GEQ, T_BURN0, 0, 0 }, { B_ADD, Z_GEQ, T_BURN1, 0, 0 },
        { B_BLEND, Z_GEQ, T_RIM, 0, 1 }, { B_BLEND, Z_GEQ, T_BODY, 0, 0 }, { B_BLEND, Z_GEQ, T_NUC, 0, 1 },
        { B_ADD, Z_GEQ, T_NONE, 0, 0 }, { B_BLEND, Z_GEQ, T_NONE, 0, 0 }, { B_BLEND, Z_GEQ, T_NONE, 1, 0 },
    };

    return &mo[pass];
}

static uint32_t from565_(uint16_t c) {
    const unsigned r = (c >> 11) & 31u, g = (c >> 5) & 63u, b = c & 31u;

    return 0xff000000u | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

static void make_targets(const phi_dial_t *d) {
    unsigned x, y;

    for (y = 0; y < PHI_TW; y++)
        for (x = 0; x < PHI_TW; x++) {
            const unsigned k = y * PHI_TW + x;
            int b, n, u;
            float rgb[3];

            tex_cells[k] = from565_(phi_model_cell(d, 1, phi_f.c[PHI_C_SEAM], x, y, 0.5f, 0.0f, &b, &n));
            tex_rim[k] = phi_model_bit(PHI_THR_RIM, x, y, 0.5f, &u, NULL) ? 0xff000000u : 0u;
            tex_body[k] = phi_model_bit(PHI_THR_BODY, x, y, 0.5f, &u, rgb) ?
                          0xff000000u | ((uint32_t)rgb[0] & 0xf8u) << 16 | ((uint32_t)rgb[1] & 0xf8u) << 8 | ((uint32_t)rgb[2] & 0xf8u) : 0u;
            tex_nuc[k] = phi_model_nuc(x, y, 0.5f, &u) ? 0xff000000u : 0u;
        }
    for (x = 0; x < PHI_BURN_TEX * PHI_BURN_TEX; x++) {
        tex_burn[0][x] = phi_f.pal[0][phi_burn_idx[x]];
        tex_burn[1][x] = phi_f.pal[1][phi_burn_idx[x]];
    }
}

static int write_ppm(const char *path, const float (*px)[3], const uint32_t *argb, unsigned w, unsigned h) {
    FILE *f = fopen(path, "rb");
    unsigned i;

    if (f) { fclose(f); printf("%s is already there: not overwritten\n", path); return 0; }
    f = fopen(path, "wb");
    if (!f) { printf("cannot write %s\n", path); return 0; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (i = 0; i < w * h; i++) {
        unsigned char c[3];

        if (px) { c[0] = (unsigned char)fminf(px[i][0], 255.0f); c[1] = (unsigned char)fminf(px[i][1], 255.0f); c[2] = (unsigned char)fminf(px[i][2], 255.0f); }
        else { c[0] = (unsigned char)(argb[i] >> 16); c[1] = (unsigned char)(argb[i] >> 8); c[2] = (unsigned char)argb[i]; }
        fwrite(c, 1, 3, f);
    }
    fclose(f);
    return 1;
}

typedef struct { float z; unsigned i, ring; } tr_t;
static int tr_cmp(const void *a, const void *b) {
    const tr_t *p = a, *q = b;

    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    if (p->ring != q->ring) return (int)p->ring - (int)q->ring;
    return (int)p->i - (int)q->i;
}

static void preview(const char *dir, float t, const phi_dial_t *d, const char *name) {
    static tr_t tr[PHI_POLY_MAX + PHI_DISC_MAX * SH4DER_RIPPLE_CELLS];
    static const mode_t_ ring_mode = { B_BLEND, Z_GEQ, T_RING, 0, 0 };
    char path[512];
    unsigned i, n = 0, p;

    phi_build(t, d);
    make_targets(d);
    for (i = 0; i < W * H; i++) { fb[i][0] = fb[i][1] = fb[i][2] = 0.0f; zb[i] = PH_BG_Z; }
    for (p = PHI_P_FLOOR; p <= PHI_P_EYE; p++)
        for (i = 0; i < phi_npoly; i++)
            if (phi_poly[i].pass == p) poly_(&phi_v[phi_poly[i].off], phi_poly[i].n, pass_mode(p), NULL);
    for (i = 0; i < phi_npoly; i++) {
        float z = 0.0f;
        unsigned k;

        if (phi_poly[i].pass < PHI_P_BURN) continue;
        for (k = 0; k < phi_poly[i].n; k++) z = fmaxf(z, phi_v[phi_poly[i].off + k].z);
        tr[n].z = z; tr[n].i = i; tr[n].ring = 0u; n++;
    }
    for (i = 0; i < phi_nrpoly; i++) if (phi_rpoly[i].pass == 0u) { tr[n].z = PHI_Z_RING; tr[n].i = i; tr[n].ring = 1u; n++; }
    qsort(tr, n, sizeof tr[0], tr_cmp);
    for (i = 0; i < n; i++) {
        if (tr[i].ring) poly_(&phi_rv[phi_rpoly[tr[i].i].off], phi_rpoly[tr[i].i].n, &ring_mode, phi_ring_tex);
        else poly_(&phi_v[phi_poly[tr[i].i].off], phi_poly[tr[i].i].n, pass_mode(phi_poly[tr[i].i].pass), NULL);
    }
    snprintf(path, sizeof path, "%s/phi_%04.1f_%s.ppm", dir, (double)t, name);
    if (write_ppm(path, (const float (*)[3])fb, NULL, W, H)) printf("wrote %s\n", path);
    snprintf(path, sizeof path, "%s/phi_cells_%04.1f_%s.ppm", dir, (double)t, name);
    if (write_ppm(path, NULL, tex_cells, PHI_TW, PHI_TW)) printf("wrote %s\n", path);
}

int main(int argc, char **argv) {
    CHECK(phi_init(), "the story did not build");
    check_story();
    check_camera();
    check_cover();
    check_tiles();
    check_tables();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        static const float at[] = { 1.5f, 5.0f, 9.0f, 14.5f, 21.0f, 26.5f, 28.0f, 33.0f, 39.0f, 45.2f, 48.4f, 54.0f, 60.0f, 66.0f, 73.0f };
        const phi_dial_t glow = { PHI_LOOK_GLOW, PHI_LOOK_GLOW, 0.0f, PHI_VIEW_ALL, 0.0f, 0 };
        const phi_dial_t phase = { PHI_LOOK_PHASE, PHI_LOOK_PHASE, 0.0f, PHI_VIEW_ALL, 0.0f, 0 };
        unsigned i;

        for (i = 0; i < sizeof at / sizeof at[0]; i++) preview(argv[2], at[i], &look_stain, "stain");
        preview(argv[2], 45.2f, &glow, "glow");
        preview(argv[2], 21.0f, &phase, "phase");
    }
    printf("ph_bio_test: %u checks, %u failed\n", checks, fails);
    return fails ? 1 : 0;
}
