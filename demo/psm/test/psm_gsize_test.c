/* Host test of the ground's size (psm_frame_t.g_rk, g_ck; demo/psm/psm_scene.h psm_frame_setup) on the closed square with
   PSM_WORLD_BOUND, at the four sizes of the view cost test's short run (psm_viewcost.h vc_ground_rk / vc_ground_ck: the full
   lattice, about 2,300, 1,200 and 400 triangles at the boot view). For every size and pose:
     the ground is the same lattice, coarser: every vertex is the full lattice's point (ring gring[r], spoke (k0 + c) x ck),
     the same float bits, so a vertex does not swim while the camera turns;
     every ground point the screen shows inside the walls (a ray through a 40 x 30 grid of pixels, to the ground, inside bnd,
     nearer than DRAW DISTANCE) lies in a cell that is sent (or on the chord between two rings whose cells are sent): no hole;
     routes A and B run, and the screen's lists with sink.fast give the same records as the plain send;
   all of it in the bounded world and in the program's default (unbound) one; and a size changed on a live frame gives the
   same colours, map coordinates and lists as a fresh frame at that size (size_change_check_);
   and it prints the triangles and vertices the ground sends at the boot pose and the mean and most over the turn, a size a
   line, and the route A map coordinates of a coarse cell checked against the map at the cell's middle (the uniform map is
   affine on the ground: a cell interpolates it exactly). Plain C. */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../psm_scene.h"
#include "../psm_sky.h"

typedef struct { int eol, hdr; float x, y, z, u, v; uint32_t argb; } rec_t;
#define REC_MAX 60000u
static rec_t rec[REC_MAX], ref[REC_MAX];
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
#include "../psm_send.h"
#define VC_PART 9
#include "../psm_viewcost.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static psm_scene_t scene;
static psm_frame_t frame, live, fresh;
static uint16_t depth[1024u * 1024u];
static uint16_t kdepth[2][2][PSM_MAP_STATIC * PSM_MAP_STATIC];

static void run(psm_frame_t *f, const psm_state_t *st) {
    psm_frame_setup(f, &scene, st);
    psm_place_geo(f, &scene);
    if (st->route == PSM_ROUTE_A) { psm_frame_unshadowed(f, &scene); psm_frame_a_casters(f, &scene); psm_frame_a_ground(f); }
    else if (psm_frame_b_begin(f, &scene, depth)) { psm_frame_b_casters(f, &scene, 0); psm_frame_b_receivers(f, &scene, st); }
    else psm_frame_unshadowed(f, &scene);
    psm_colour(f, &scene);
}

/* 1 when cell (r, c) is sent (psm_cell_ok on the ground list) */
static int sent(const psm_frame_t *f, int r, int c) {
    if (r < 0 || c < 0 || r + 1 >= (int)f->grows || c + 1 >= (int)f->gcols) return 0;
    return psm_cell_ok(f, (unsigned)r, (unsigned)c, 0);
}

/* the ground point p (y 0) is in a sent cell: its spoke from the angle round the grid's centre, its ring from the radius
   (a cell is the quad of its chords, so a point just inside the outer arc is in the next ring's cell: both are tried, and
   a point within 2 cm of a spoke both spokes) */
static int covered(const psm_frame_t *f, const psm_scene_t *s, const float p[3]) {
    const float dx = p[0] - f->gc[0], dz = p[2] - f->gc[1], rho = sqrtf(dx * dx + dz * dz);
    const float mid = ((float)f->gpos_k0 + 0.5f * (float)(f->gcols - 1u)) * f->g_step, two_pi = 6.2831853f;
    float phi = atan2f(dx, -dz), t, dc;
    int c, r, k, ok = 0;

    phi += two_pi * floorf((mid - phi) / two_pi + 0.5f);              /* the turn the window's spokes are in */
    t = phi / f->g_step - (float)f->gpos_k0;
    c = (int)floorf(t);
    dc = (t - (float)c) * f->g_step * rho;
    for (r = 0; r + 1 < (int)f->grows && s->row_r[f->gring[r + 1]] < rho; r++) {}
    for (k = -1; k <= 1 && !ok; k++) {
        ok |= sent(f, r + k, c);
        if (dc < 0.02f || dc > f->g_step * rho - 0.02f) ok |= sent(f, r + k, dc < 0.02f ? c - 1 : c + 1);
    }
    return ok;
}

/* A size change on a live frame (its kept positions, placement, colours, map and picture state) against a fresh frame at
   the new size, the pose and the scene the same: with every switch of the short run (KEEP_SUN, KEEP_CAST, KEEP_RECV,
   KEEP_COLOUR, the picture, PLACE_VIS, the store-queue runs) and the sun as the program has it (PSM_SUN_FIXED), both routes, the bounded
   world and not, every pair of sizes (the same size twice is the control). The ground colours, route A's map coordinates
   and the sent lists must be the same. Returns the runs that differ. */
static void live_run_(psm_frame_t *f, const psm_state_t *st, int w) {
    psm_frame_setup(f, &scene, st);
    psm_place_geo(f, &scene);
    if (st->route == PSM_ROUTE_A) { psm_frame_unshadowed(f, &scene); psm_frame_a_casters(f, &scene); psm_frame_a_ground(f); }
    else if (psm_frame_b_keep(f, &scene, kdepth[w][0], kdepth[w][1])) psm_frame_b_receivers(f, &scene, st);
    else psm_frame_unshadowed(f, &scene);
    psm_colour(f, &scene);
    psm_frame_pack_models(f, &scene);
}

static void live_opts_(psm_frame_t *f, unsigned g, unsigned world) {
    f->world_opt = world; f->place_opt = 7u | PSM_PLACE_GROUND | PSM_PLACE_VIS;
    f->keep_opt = PSM_KEEP_SUN | PSM_KEEP_CAST | PSM_KEEP_RECV | PSM_KEEP_COLOUR; f->gtex_opt = PSM_GTEX_B;
    f->colour_opt = PSM_COLOUR_TABLE | PSM_COLOUR_SEEN;
    f->g_rk = vc_ground_rk(VC_G(g)); f->g_ck = vc_ground_ck(VC_G(g));
}

static unsigned live_send_(psm_frame_t *f, const psm_state_t *st) {
    psm_sink_t k;

    rec_n = 0;
    psm_sink_reset(&k, 1, 0, 0u, NULL);
    k.fast = 1;
    psm_send_op(&k, f, &scene, NULL);
    psm_send_tr(&k, f, &scene, st, st->route == PSM_ROUTE_A && f->built, 0u);
    return rec_n;
}

static unsigned size_change_check_(unsigned *runs_out) {
    unsigned runs = 0, bad = 0, w, rt, g1, g2, yi;
    float x, z;

    for (w = 0; w < 2u; w++)
        for (x = scene.x0; x <= scene.x1 + 0.01f; x += 9.7f)
            for (z = scene.z0; z <= scene.z1 + 0.01f; z += 10.3f)
                for (yi = 0; yi < 4u; yi++)
                    for (rt = 0; rt < 2u; rt++)
                        for (g1 = 0; g1 < 4u; g1++)
                            for (g2 = 0; g2 < 4u; g2++) {
                                const unsigned world = w ? 0u : PSM_WORLD_BOUND;
                                psm_state_t st;
                                unsigned i, nl;
                                int d = 0;

                                psm_state_town(&st);
                                st.x = x; st.z = z; st.pitch = PSM_PITCH; st.yaw = 1.5708f * (float)yi + 0.2f;
                                st.route = rt ? PSM_ROUTE_B : PSM_ROUTE_A; st.sun_step = PSM_SUN_STEP_H;
                                psm_town_update(&scene, &st, VC_DT);
                                memset(&live, 0, sizeof live); live_opts_(&live, g1, world);
                                live_run_(&live, &st, 0);
                                psm_town_update(&scene, &st, VC_DT);            /* the movers walk on between the frames */
                                live_run_(&live, &st, 0);
                                live_opts_(&live, g2, world);                  /* the size changes on the live frame */
                                psm_town_update(&scene, &st, VC_DT);
                                live_run_(&live, &st, 0);
                                memset(&fresh, 0, sizeof fresh); live_opts_(&fresh, g2, world);
                                live_run_(&fresh, &st, 1);
                                d |= live.gvn != fresh.gvn;
                                for (i = 0; !d && i < live.gvn; i++) {
                                    d |= live.gcol[i] != fresh.gcol[i];
                                    if (!rt && live.built) d |= memcmp(live.guv[i], fresh.guv[i], sizeof live.guv[i]) != 0;
                                }
                                nl = live_send_(&live, &st); memcpy(ref, rec, nl * sizeof rec[0]);
                                d |= live_send_(&fresh, &st) != nl || memcmp(ref, rec, nl * sizeof rec[0]) != 0;
                                if (d && ++bad < 4u) printf("size change %u -> %u, route %c, %s, pose %.1f %.1f %u: live and fresh differ\n",
                                                            g1, g2, rt ? 'B' : 'A', w ? "unbound" : "bound", (double)x, (double)z, yi);
                                runs++;
                            }
    *runs_out = runs;
    return bad;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    static const float pitches[3] = { PSM_PITCH, PSM_PITCH_DOWN, -0.25f };
    psm_state_t st;
    unsigned g, w;

    psm_scene_init_town(&scene);
    for (w = 0; w < 2u; w++)                                          /* the bounded world, then the program's default (unbound) */
    for (g = 0; g < 4u; g++) {
        const unsigned opt = VC_G(g);
        unsigned bound_n = 0, poses = 0, holes = 0, pts = 0, swim = 0, bad_s = 0, tsum = 0, tmax = 0, boot_t = 0, boot_v = 0, uv_bad = 0, uv_n = 0;
        float uv_err = 0.0f, x, z;
        int pi, yi;

        memset(&frame, 0, sizeof frame);
        frame.world_opt = w ? 0u : PSM_WORLD_BOUND; frame.place_opt = 7u | PSM_PLACE_GROUND; frame.keep_opt = PSM_KEEP_SUN;
        frame.colour_opt = PSM_COLOUR_TABLE | PSM_COLOUR_SEEN;
        frame.g_rk = vc_ground_rk(opt); frame.g_ck = vc_ground_ck(opt);
        {                                                             /* the boot view, as the view cost test sees it */
            psm_sink_t k;

            psm_state_town(&st);
            st.route = PSM_ROUTE_A; st.pitch = VC_PITCH_BOOT;
            psm_town_update(&scene, &st, VC_DT);
            run(&frame, &st);
            psm_sink_reset(&k, 0, 0, 0u, NULL);
            psm_send_ground(&k, &frame, &scene, 0);
            boot_t = k.kt[frame.dist > 0.0f ? PSM_HK_GROUND_FOG : PSM_HK_GROUND]; boot_v = k.verts;
        }
        for (x = scene.x0; x <= scene.x1 + 0.01f; x += 5.3f)
            for (z = scene.z0; z <= scene.z1 + 0.01f; z += 5.9f)
                for (pi = 0; pi < 3; pi++)
                    for (yi = 0; yi < 12; yi++) {
                        unsigned i, r, c, px, py;
                        psm_sink_t a, b;

                        psm_state_town(&st);
                        st.x = x; st.z = z; st.pitch = pitches[pi]; st.yaw = 0.5236f * (float)yi + 0.11f * (float)pi;
                        st.route = (poses & 1u) ? PSM_ROUTE_B : PSM_ROUTE_A;
                        psm_town_update(&scene, &st, VC_DT);
                        run(&frame, &st);
                        poses++;
                        for (c = 0; c < frame.gcols; c++) {                  /* the lattice's own points */
                            float sn, cs;

                            sh4der_sincos_((float)(frame.gpos_k0 + (int)c) * (PSM_COL_STEP * (float)frame.gpos_ck), &sn, &cs);
                            for (r = 0; r < frame.grows; r++) {
                                const float *p = frame.gpos[r * frame.gcols + c], rr = scene.row_r[frame.gring[r]];
                                const float qx = frame.gc[0] + rr * sn, qz = frame.gc[1] - rr * cs;

                                swim += memcmp(&qx, &p[0], 4) != 0 || memcmp(&qz, &p[2], 4) != 0;
                            }
                        }
                        for (r = 1; r < frame.grows; r++) swim += frame.gring[r] <= frame.gring[r - 1];
                        bound_n += frame.gbound != 0;                         /* every check runs bound or not */
                        for (py = 0; py < 30u; py++)                          /* the screen's ground inside the walls is covered */
                            for (px = 0; px < 40u; px++) {
                                const float sx = ((float)px + 0.5f) / 40.0f * 2.0f - 1.0f, sy = 1.0f - ((float)py + 0.5f) / 30.0f * 2.0f;
                                float right[3], d[3], t, p[3];

                                right[0] = frame.cam.fwd[1] * frame.cam.up[2] - frame.cam.fwd[2] * frame.cam.up[1];
                                right[1] = frame.cam.fwd[2] * frame.cam.up[0] - frame.cam.fwd[0] * frame.cam.up[2];
                                right[2] = frame.cam.fwd[0] * frame.cam.up[1] - frame.cam.fwd[1] * frame.cam.up[0];
                                for (i = 0; i < 3u; i++)
                                    d[i] = frame.cam.fwd[i] + (sx * PSM_TAN_HALF * PSM_ASPECT) * right[i] + (sy * PSM_TAN_HALF) * frame.cam.up[i];
                                if (!(d[1] < -1e-4f)) continue;
                                t = -frame.cam.eye[1] / d[1];
                                p[0] = frame.cam.eye[0] + t * d[0]; p[1] = 0.0f; p[2] = frame.cam.eye[2] + t * d[2];
                                if (p[0] < scene.bnd[0] || p[0] > scene.bnd[2] || p[2] < scene.bnd[1] || p[2] > scene.bnd[3]) continue;
                                if (frame.dist > 0.0f && t * (d[0] * frame.cam.fwd[0] + d[1] * frame.cam.fwd[1] + d[2] * frame.cam.fwd[2]) > 0.98f * frame.dist) continue;
                                pts++;
                                if (!covered(&frame, &scene, p)) {
                                    if (++holes < 4u) printf("size %u pose %u: hole at %.2f %.2f (gc %.2f %.2f)\n", g, poses, p[0], p[2], frame.gc[0], frame.gc[1]);
                                }
                            }
                        if (st.route == PSM_ROUTE_A && frame.built) {             /* the map's coordinates: affine, a cell's middle */
                            psm_xf_t xf;

                            psm_xf_load(&xf, frame.map.m);
                            for (r = 0; r + 1u < frame.grows; r++)
                                for (c = 0; c + 1u < frame.gcols; c++) {
                                    const unsigned q = r * frame.gcols + c, q1 = q + 1u, q2 = q + frame.gcols, q3 = q2 + 1u;
                                    float m[3], h[4], u0, v0, iw;

                                    if (!psm_cell_ok(&frame, r, c, 1)) continue;
                                    for (i = 0; i < 3u; i++) m[i] = 0.5f * (frame.gpos[q][i] + frame.gpos[q3][i]);   /* triangle (a, e, b)'s edge a..e */
                                    psm_xf_apply(&xf, m, h);
                                    iw = 1.0f / h[3];
                                    u0 = 0.5f * h[0] * iw + 0.5f; v0 = 0.5f * h[1] * iw + 0.5f;
                                    {
                                        const float e = fabsf(u0 - 0.5f * (frame.guv[q][0] + frame.guv[q3][0])) + fabsf(v0 - 0.5f * (frame.guv[q][1] + frame.guv[q3][1]));

                                        if (e > uv_err) uv_err = e;
                                        uv_bad += e > 1e-4f;
                                        uv_n++;
                                    }
                                    (void)q1; (void)q2;
                                }
                        }
                        {                                                     /* the strips as runs give the same lists */
                            unsigned ref_n;
                            const unsigned t = 0u;

                            rec_n = 0;
                            psm_sink_reset(&a, 1, 0, 0u, NULL);
                            psm_send_op(&a, &frame, &scene, NULL);
                            psm_send_tr(&a, &frame, &scene, &st, st.route == PSM_ROUTE_A && frame.built, poses);
                            ref_n = rec_n; memcpy(ref, rec, ref_n * sizeof rec[0]);
                            rec_n = 0;
                            psm_sink_reset(&b, 1, 0, 0u, NULL);
                            b.fast = 1;
                            psm_send_op(&b, &frame, &scene, NULL);
                            psm_send_tr(&b, &frame, &scene, &st, st.route == PSM_ROUTE_A && frame.built, poses);
                            bad_s += ref_n != rec_n || memcmp(ref, rec, rec_n * sizeof rec[0]) || a.verts != b.verts;
                            (void)t;
                        }
                        if (pi == 0) {
                            psm_sink_t k;
                            unsigned tg;

                            psm_sink_reset(&k, 0, 0, 0u, NULL);
                            psm_send_ground(&k, &frame, &scene, 0);
                            tg = k.kt[frame.dist > 0.0f ? PSM_HK_GROUND_FOG : PSM_HK_GROUND];
                            tsum += tg; if (tg > tmax) tmax = tg;
                        }
                    }
        printf("psm_gsize_test: %s, size %u (rings x %.1f, spokes x %u): boot %u triangles, %u vertices; over the walk at the boot pitch mean %u, most %u;"
               " %u poses, %u of %u screen ground points not covered, %u lattice points off, map uv on %u cells off by %.2g at most\n",
               w ? "unbound" : "bound", g, (double)frame.g_rk, frame.g_ck, boot_t, boot_v, tsum / (poses / 3u ? poses / 3u : 1u), tmax, poses, holes, pts, swim, uv_n, (double)uv_err);
        CHECK(holes == 0u && pts > 1000u);
        CHECK(swim == 0u);
        CHECK(bad_s == 0u && rec_over == 0u);
        CHECK(uv_bad == 0u && uv_n > 100u);
        CHECK(w ? bound_n == 0u : bound_n == poses);
        if (!w && g == 3u) CHECK(boot_t <= 450u);
        if (!w && g == 0u) CHECK(boot_t > 4000u);
    }
    {
        unsigned runs, bad = size_change_check_(&runs);

        printf("psm_gsize_test: a size change on a live frame against a fresh one (every short run switch, the sun stepped): %u of %u runs differ\n", bad, runs);
        CHECK(bad == 0u && runs > 1000u);
    }
    printf(fails ? "psm_gsize_test: %d FAILED\n" : "psm_gsize_test: ok\n", fails);
    return fails != 0;
}
