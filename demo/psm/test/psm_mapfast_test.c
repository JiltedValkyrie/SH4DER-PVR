/* Host test of psm_send_map_fast (demo/psm/psm_send.h, the turn plan's route A p1) on the closed square: over the walk's
   poses, three pitches and twelve headings, the uniform map (every caster W exactly 1) and the warp (W not 1: the clip
   path), the fast form sends the same headers and the same vertices in the same order as psm_send_map, and counts the
   same verts, strips, pieces and bytes. Its run is written the way psm_dc.c writes it: each triangle straight into the
   record (here an array, there the store queue) and counted by psm_sink_tri3_count_, the header sent with the first.
   And the screen's lists (psm_send_op and psm_send_tr, route A's layer and SHED 0 to 4) with sink.fast, the ground's and
   the models' strips as runs through PSM_SINK_V, or, on one pose in two, the models' from the packed 16-byte records
   (psm_frame_pack_models, PSM_SINK_MSTRIP as psm_dc.c writes it), against the plain send: the same records and counts.
   Plain C. */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../psm_scene.h"
#include "../psm_sky.h"

typedef struct { int eol, hdr; float x, y, z, u, v; uint32_t argb; } rec_t;
#define REC_MAX 60000u
static rec_t rec[REC_MAX];
static unsigned rec_n, rec_over;

static void rec_put(int hdr, int eol, float x, float y, float z, float u, float v, uint32_t argb) {
    if (rec_n >= REC_MAX) { rec_over++; return; }
    memset(&rec[rec_n], 0, sizeof rec[0]);
    rec[rec_n].hdr = hdr; rec[rec_n].eol = eol; rec[rec_n].x = x; rec[rec_n].y = y; rec[rec_n].z = z;
    rec[rec_n].u = u; rec[rec_n].v = v; rec[rec_n].argb = argb;
    rec_n++;
}

#define PSM_SINK_HDR(kind) rec_put(100 + (kind), 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0u)
#define PSM_SINK_VTX(eol, X, Y, Z, U, V, ARGB, OARGB) rec_put(0, (eol), (X), (Y), (Z), (U), (V), (ARGB))
/* psm_dc.c's form of the runs, into the record */
#define PSM_SINK_RUN_BEGIN(k) unsigned sqn_ = 0; const int sqd_ = (k)->live && !(k)->chk
#define PSM_SINK_RUN_END(k)   psm_sink_tri3_count_n_((k), sqn_)
#define PSM_SINK_V(k, eol, x, y, z, u, v, argb) do {                            \
        if (sqd_) {                                                             \
            if ((k)->pend >= 0) psm_sink_hdr_now(k);                            \
            rec_put(0, (eol), (x), (y), (z), (u), (v), (argb));                 \
            psm_sink_vcount_((k), (eol));                                       \
        } else psm_sink_vtx((k), (eol), (x), (y), (z), (u), (v), (argb), 0u);   \
    } while (0)
/* and psm_dc.c's model strips from the packed records (sh4der_sqsend_model_tri_aos's order: mt[i][0], mt[i][1], mt[i .. end][2]) */
#define PSM_SINK_MSTRIP(k, verts, mt, i, end) do {                              \
        if (sqd_) {                                                             \
            unsigned j_;                                                        \
            if ((k)->pend >= 0) psm_sink_hdr_now(k);                            \
            rec_put(0, 0, (verts)[(mt)[i][0]].x, (verts)[(mt)[i][0]].y, (verts)[(mt)[i][0]].iw, 0.0f, 0.0f, (verts)[(mt)[i][0]].argb); \
            rec_put(0, 0, (verts)[(mt)[i][1]].x, (verts)[(mt)[i][1]].y, (verts)[(mt)[i][1]].iw, 0.0f, 0.0f, (verts)[(mt)[i][1]].argb); \
            for (j_ = (i); j_ <= (end); j_++)                                   \
                rec_put(0, j_ == (end), (verts)[(mt)[j_][2]].x, (verts)[(mt)[j_][2]].y, (verts)[(mt)[j_][2]].iw, 0.0f, 0.0f, (verts)[(mt)[j_][2]].argb); \
            psm_sink_vcount_n_((k), (end) - (i) + 3u);                          \
        } else psm_mstrip_vtx_((k), (verts), (mt), (i), (end));                 \
    } while (0)
#define PSM_SINK_TRI3(k, x0, y0, x1, y1, x2, y2, argb) do {                     \
        if (sqd_) {                                                             \
            if ((k)->pend >= 0) psm_sink_hdr_now(k);                            \
            rec_put(0, 0, (x0), (y0), 1.0f, 0.0f, 0.0f, (argb));                \
            rec_put(0, 0, (x1), (y1), 1.0f, 0.0f, 0.0f, (argb));                \
            rec_put(0, 1, (x2), (y2), 1.0f, 0.0f, 0.0f, (argb));                \
            sqn_++;                                                             \
        } else {                                                                \
            psm_sink_vtx((k), 0, (x0), (y0), 1.0f, 0.0f, 0.0f, (argb), 0u);     \
            psm_sink_vtx((k), 0, (x1), (y1), 1.0f, 0.0f, 0.0f, (argb), 0u);     \
            psm_sink_vtx((k), 1, (x2), (y2), 1.0f, 0.0f, 0.0f, (argb), 0u);     \
        }                                                                       \
    } while (0)
#include "../psm_send.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static psm_scene_t scene;
static psm_frame_t frame;
static rec_t ref[REC_MAX];
static sh4der_psm_pvr_vtx_t out[SH4DER_PSM_PVR_MAX_TRIS][3];

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    static const float pitches[3] = { PSM_PITCH, PSM_PITCH_DOWN, -0.25f };
    psm_state_t st;
    psm_sink_t a, b;
    unsigned poses = 0, bad = 0, bad_n = 0, fast_tris = 0, all_tris = 0, warp_poses = 0, ref_n, bad_s = 0;
    unsigned bad_f = 0, fast_sent = 0, fast_poses = 0, shed_seen = 0;
    unsigned long scr_verts = 0;
    float x, z;
    int pi, yi;

    psm_scene_init_town(&scene);
    psm_state_town(&st);
    st.route = PSM_ROUTE_A;
    frame.world_opt = PSM_WORLD_BOUND;
    frame.place_opt = 7u;
    frame.colour_opt = PSM_COLOUR_TABLE | PSM_COLOUR_SEEN;
    for (x = scene.x0; x <= scene.x1 + 0.01f; x += 4.1f)
        for (z = scene.z0; z <= scene.z1 + 0.01f; z += 4.7f)
            for (pi = 0; pi < 3; pi++)
                for (yi = 0; yi < 12; yi++) {
                    unsigned i, ta, tb;

                    st.x = x; st.z = z; st.pitch = pitches[pi]; st.yaw = 0.5236f * (float)yi + 0.11f * (float)pi;
                    st.warp = (poses % 4u) == 3u;                     /* the warp on one pose in four: W not 1, the clip */
                    st.movers_only = (poses % 7u) == 5u;
                    warp_poses += st.warp;
                    psm_town_update(&scene, &st, 1.0f / 30.0f);
                    psm_frame_setup(&frame, &scene, &st);
                    psm_frame_unshadowed(&frame, &scene);
                    psm_frame_a_casters(&frame, &scene);
                    poses++;

                    rec_n = 0; frame.tris = 0;
                    psm_sink_reset(&a, 1, 0, 0u, NULL);
                    ta = psm_send_map(&a, &frame, &scene, &st, 256u, out);
                    i = frame.tris;
                    ref_n = rec_n; memcpy(ref, rec, ref_n * sizeof rec[0]);
                    rec_n = 0; frame.tris = 0;
                    psm_sink_reset(&b, 1, 0, 0u, NULL);
                    tb = psm_send_map_fast(&b, &frame, &scene, &st, 256u, out);
                    CHECK(i == frame.tris);
                    {                                                 /* the fast way taken by exactly the triangles it is for, counted here */
                        unsigned jj, ii, ef = 0;

                        for (jj = 0; jj < scene.con; jj++) {
                            if (!frame.con[jj]) continue;
                            for (ii = scene.co[jj].t0; ii < scene.co[jj].t0 + scene.co[jj].tn; ii++) {
                                float px[3], py[3], area;
                                int c, in = 1;

                                if (!psm_caster_on(&scene, ii, st.movers_only)) continue;
                                for (c = 0; c < 3; c++) {
                                    const float *w = frame.ma[scene.ct[ii][c]];

                                    in &= w[3] == 1.0f && isfinite(w[0]) && isfinite(w[1]) && isfinite(w[2])
                                          && w[0] >= -1.0f && w[0] <= 1.0f && w[1] >= -1.0f && w[1] <= 1.0f;
                                    px[c] = (w[0] + 1.0f) * 128.0f; py[c] = (w[1] + 1.0f) * 128.0f;
                                }
                                if (!in) continue;
                                area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0]);
                                ef += area > 1.0e-3f || area < -1.0e-3f;
                            }
                        }
                        if (frame.drawn_fast != ef && ++bad_f < 5u) printf("pose %u (warp %d): fast way %u, expected %u\n", poses, st.warp, frame.drawn_fast, ef);
                        fast_sent += frame.drawn_fast;
                        if (!st.warp) fast_poses += frame.drawn_fast > 0u;
                        CHECK(!st.warp || frame.drawn_fast == 0u);   /* W not 1: never the fast way */
                    }
                    all_tris += ta;
                    if (ta != tb || ref_n != rec_n || memcmp(ref, rec, rec_n * sizeof rec[0])
                        || a.verts != b.verts || a.strips != b.strips || a.pieces != b.pieces || a.bytes != b.bytes || a.hdrs != b.hdrs
                        || memcmp(a.kv, b.kv, sizeof a.kv) || memcmp(a.kt, b.kt, sizeof a.kt)) {
                        if (++bad < 5u) printf("pose %u (warp %d): tris %u / %u, records %u / %u, bytes %u / %u\n", poses, st.warp, ta, tb, ref_n, rec_n,
                                              (unsigned)a.bytes, (unsigned)b.bytes);
                    }
                    {                                                 /* the screen's lists: the strips as runs (sink.fast) against the plain */
                        psm_place_geo(&frame, &scene);
                        psm_frame_a_ground(&frame);
                        psm_colour(&frame, &scene);
                        frame.maos_ok = 0;                    /* the plain send: mscr and mcol */
                        rec_n = 0;
                        psm_sink_reset(&a, 1, 0, poses % (PSM_SHED_MAX + 1u), NULL);
                        shed_seen |= 1u << (poses % (PSM_SHED_MAX + 1u));
                        psm_send_op(&a, &frame, &scene, NULL);
                        psm_send_tr(&a, &frame, &scene, &st, 1, poses);
                        ref_n = rec_n; memcpy(ref, rec, ref_n * sizeof rec[0]);
                        rec_n = 0;
                        psm_sink_reset(&b, 1, 0, poses % (PSM_SHED_MAX + 1u), NULL);
                        b.fast = 1;
                        if (poses % 2u) psm_frame_pack_models(&frame, &scene);   /* and the packed records on one pose in two */
                        psm_send_op(&b, &frame, &scene, NULL);
                        psm_send_tr(&b, &frame, &scene, &st, 1, poses);
                        scr_verts += a.verts;
                        if (ref_n != rec_n || memcmp(ref, rec, rec_n * sizeof rec[0]) || a.verts != b.verts || a.strips != b.strips
                            || a.pieces != b.pieces || a.bytes != b.bytes || a.hdrs != b.hdrs || a.bad_short != b.bad_short || a.bad_open != b.bad_open
                            || memcmp(a.kv, b.kv, sizeof a.kv) || memcmp(a.kt, b.kt, sizeof a.kt)) {
                            if (++bad_s < 5u) printf("pose %u screen: records %u / %u, verts %u / %u, bytes %u / %u\n", poses, ref_n, rec_n, a.verts, b.verts,
                                                    (unsigned)a.bytes, (unsigned)b.bytes);
                        }
                    }
                    if (!st.warp) {                                   /* how many took the fast way: W 1 and inside the square */
                        for (i = 0; i < scene.ctn; i++) {
                            const float *p = frame.ma[scene.ct[i][0]], *q = frame.ma[scene.ct[i][1]], *r = frame.ma[scene.ct[i][2]];

                            bad_n += !(p[3] == 1.0f && q[3] == 1.0f && r[3] == 1.0f);
                            fast_tris += p[3] == 1.0f && fabsf(p[0]) <= 1.0f && fabsf(p[1]) <= 1.0f && fabsf(q[0]) <= 1.0f && fabsf(q[1]) <= 1.0f
                                         && fabsf(r[0]) <= 1.0f && fabsf(r[1]) <= 1.0f;
                        }
                    }
                }
    CHECK(rec_over == 0u && bad == 0u && bad_s == 0u);
    CHECK(bad_f == 0u && fast_sent > 0u && fast_poses == poses - warp_poses);   /* the fast way runs, on every uniform pose */
    CHECK(shed_seen == (1u << (PSM_SHED_MAX + 1u)) - 1u);                       /* SHED 0 .. PSM_SHED_MAX all compared */
    printf("psm_mapfast_test: the fast way: %u of %u poses differ from the count made here; %u triangles a uniform pose, on %u of %u uniform poses\n",
           bad_f, poses, fast_sent / (poses - warp_poses), fast_poses, poses - warp_poses);
    printf("psm_mapfast_test: the screen's lists as runs: %u of %u poses differ, %lu vertices a pose\n", bad_s, poses, scr_verts / poses);
    CHECK(bad_n == 0u);                                               /* the uniform map: every caster vertex has W exactly 1 */
    CHECK(warp_poses > 10u && poses > 100u);
    printf("psm_mapfast_test: %u poses (%u warped): %u differ; %u map triangles sent; on the uniform map %u caster triangles of %u a pose wholly inside (the fast way)\n",
           poses, warp_poses, bad, all_tris, fast_tris / (poses - warp_poses), scene.ctn);
    printf(fails ? "psm_mapfast_test: %d FAILED\n" : "psm_mapfast_test: ok\n", fails);
    return fails != 0;
}
