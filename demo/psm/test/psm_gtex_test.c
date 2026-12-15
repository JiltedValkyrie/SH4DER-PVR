/* Host test of PSM_GTEX_B (demo/psm/psm_scene.h: route B's ground shadow as a picture, psm_frame_b_gtex) on the closed
   square. Two route B frames go through the same 240 steps (the movers walking a frame a step, or the people 3 s on a step
   in turns of 40, the camera still and turning, the sun stepped a clock minute), both with PSM_KEEP_CAST and
   PSM_WORLD_BOUND: one compares the ground a vertex as before, the
   other writes the picture, two of them in turn. For every step:
     the picture written (only the movers' boxes while the static map is kept) is the same bytes as the whole picture made
     again from this frame's depth map;
     the picture read at each ground vertex the way the PVR's filter reads it (bilinear with PCF, the nearest texel without)
     gives the vertex compare's share, within one step of a byte, at nearly every vertex inside the walls;
     the ground is lit (255) under the picture, and the models are compared as before (the same bytes).
   The picture's frame also has PSM_KEEP_RECV and PSM_KEEP_COLOUR: its static models are compared once and then only
   round the movers' boxes, their colours and store-queue records made again only where a share changed; at every vertex
   sent the shares, colours and records must be the same bytes as the frame that compares every seen vertex.
   It prints the texels written a step against the whole picture, and the model vertices compared a step. Plain C. */

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PSM_SUN_FIXED 0                  /* the moving sun the keeps are proved against (psm_town.h; the program's sun stands) */
#include "../psm_scene.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static psm_scene_t scene;
static psm_frame_t fr, fk;
static uint16_t d_r[PSM_MAP_STATIC * PSM_MAP_STATIC], k_r[PSM_MAP_STATIC * PSM_MAP_STATIC];
static uint16_t d_k[PSM_MAP_STATIC * PSM_MAP_STATIC], k_k[PSM_MAP_STATIC * PSM_MAP_STATIC];
static uint16_t pic0[PSM_MAP_STATIC * PSM_MAP_STATIC] __attribute__((aligned(32))), pic1[PSM_MAP_STATIC * PSM_MAP_STATIC] __attribute__((aligned(32)));
static uint16_t whole[PSM_MAP_STATIC * PSM_MAP_STATIC] __attribute__((aligned(32)));

static float lit_at(const uint16_t *p, unsigned n, int x, int y) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= (int)n) x = (int)n - 1;
    if (y >= (int)n) y = (int)n - 1;
    return p[(unsigned)y * n + (unsigned)x] == 0xffffu ? 1.0f : 0.0f;
}

/* the picture at map coordinates (u, v) as the PVR's filter reads it: texel centres at (i + 0.5) / n, clamped */
static float sample(const uint16_t *p, unsigned n, float u, float v, int bilinear) {
    const float tx = u * (float)n - 0.5f, ty = v * (float)n - 0.5f;
    const int ix = (int)floorf(tx), iy = (int)floorf(ty);
    const float fx = tx - (float)ix, fy = ty - (float)iy;

    if (!bilinear) return lit_at(p, n, (int)floorf(u * (float)n), (int)floorf(v * (float)n));
    return (lit_at(p, n, ix, iy) * (1.0f - fx) + lit_at(p, n, ix + 1, iy) * fx) * (1.0f - fy)
         + (lit_at(p, n, ix, iy + 1) * (1.0f - fx) + lit_at(p, n, ix + 1, iy + 1) * fx) * fy;
}

/* the static model vertices the frame sends (what route B compared a step before PSM_KEEP_RECV) */
static unsigned psm_count_seen_(const psm_frame_t *f, const psm_scene_t *s) {
    unsigned i, n = 0;

    for (i = 0; i < s->mdyn0 && i < s->mvn; i++) n += f->mvis[i] != 0u;
    return n;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    uint16_t *const pic[2] = { pic0, pic1 };
    psm_state_t st;
    unsigned step, col_kept = 0, gcol_bad = 0, on = 0, bad_whole = 0, bad_m = 0, glit_bad = 0, n_cmp = 0, n_dark = 0, n_part = 0, n_off = 0, n_far = 0, full_n = 0;
    unsigned long written = 0, whole_tx = 0, recv_redo = 0, recv_chg = 0, seen_n = 0;
    unsigned bad_mc = 0, recv_on = 0, recv_full = 0, mcol_kept = 0, maos_kept = 0;
    float yaw0, worst = 0.0f;

    psm_scene_init_town(&scene);
    CHECK(scene.bound_ok == 1);
    psm_state_town(&st);
    st.route = PSM_ROUTE_B; st.sun_step = PSM_SUN_STEP_H; st.tspeed = 3u;
    yaw0 = st.yaw;
    fr.place_opt = fk.place_opt = 7u;
    fr.colour_opt = fk.colour_opt = PSM_COLOUR_TABLE | PSM_COLOUR_SEEN;
    fr.world_opt = fk.world_opt = PSM_WORLD_BOUND;
    fr.keep_opt = fk.keep_opt = PSM_KEEP_SUN | PSM_KEEP_CAST;
    fr.g_ck = fk.g_ck = 2u; fr.g_rk = fk.g_rk = 2.0f;             /* a coarse ground: the case the picture is for */
    fk.gtex_opt = PSM_GTEX_B;
    fk.keep_opt |= PSM_KEEP_COLOUR | PSM_KEEP_RECV;                /* the lit ground's colours kept under the picture; the static models' compares */
    CHECK(psm_map_size(&st) <= PSM_MAP_STATIC);
    for (step = 0; step < 240u; step++) {
        unsigned i, w, n;
        const int jump = (step / 40u) % 2u == 1u;     /* a jump: the people 3 s further on their walks, out of last step's boxes (PSM_KEEP_RECV) */

        st.yaw = yaw0 + ((step % 60u) >= 30u ? 0.02f * (float)(step % 30u) : 0.0f);
        st.tspeed = jump ? 0u : 3u;                   /* the clock paused on a jump: the static map stays */
        if (jump) st.cast_t += 3.0f;
        psm_town_update(&scene, &st, 1.0f / 30.0f);
        psm_frame_setup(&fr, &scene, &st); psm_place_geo(&fr, &scene);
        psm_frame_setup(&fk, &scene, &st); psm_place_geo(&fk, &scene);
        if (psm_frame_b_keep(&fr, &scene, d_r, k_r)) psm_frame_b_receivers(&fr, &scene, &st);
        if (!psm_frame_b_keep(&fk, &scene, d_k, k_k)) { CHECK(0); continue; }
        psm_frame_b_receivers(&fk, &scene, &st);
        CHECK(fr.bt_ok == 0);
        if (!fk.bt_ok) continue;
        on++;
        n = fk.size;
        w = psm_frame_b_gtex(&fk, &scene, &st, pic, n);
        written += w; whole_tx += (unsigned long)n * n;
        if (w == n * n) full_n++;
        CHECK(fk.bt_valid[fk.bt_buf]);
        for (i = 0; i < scene.mvn; i++) if (fr.mvis[i] && fr.mlit[i] != fk.mlit[i]) { bad_m++; break; }   /* the vertices sent */
        for (i = 0; i < fk.gvn; i++) if (fk.glit[i] != 255u) { glit_bad++; break; }
        psm_colour(&fk, &scene);
        psm_colour(&fr, &scene);
        psm_frame_pack_models(&fk, &scene);
        psm_frame_pack_models(&fr, &scene);
        for (i = 0; i < scene.mvn; i++)
            if (fr.mvis[i] && (fr.mcol[i] != fk.mcol[i] || memcmp(&fr.maos[i], &fk.maos[i], sizeof fr.maos[i]))) { bad_mc++; break; }
        recv_on += fk.recv_ok != 0; recv_full += fk.recv_full; recv_redo += fk.recv_full ? 0u : fk.recv_redo; recv_chg += fk.mchg_n;
        mcol_kept += fk.mcol_static != 0; maos_kept += fk.maos_static != 0;
        seen_n += psm_count_seen_(&fr, &scene);
        col_kept += (fk.col_kept & 1u) != 0u;
        for (i = 0; i < fk.gvn; i++) if (fk.gneed[i] && fk.gcol[i] != fk.glut[255]) { gcol_bad++; break; }
        /* the same bytes as the whole picture again */
        CHECK(sh4der_psm_raster_plane_tex(&fk.raster, (const float[3]){ 0.5f * (scene.bnd[0] + scene.bnd[2]), 0.0f, 0.5f * (scene.bnd[1] + scene.bnd[3]) },
                                          (const float[3]){ 1.0f, 0.0f, 0.0f }, (const float[3]){ 0.0f, 0.0f, 1.0f }, fk.bt_bias[fk.bt_buf],
                                          0, 0, (int)n, (int)n, 0xffffu, psm_shadow565(&fk), whole, n) == n * n);
        if (memcmp(whole, pic[fk.bt_buf], (size_t)n * n * sizeof whole[0])) bad_whole++;
        /* against the vertex compare */
        for (i = 0; i < fk.gvn; i++) {
            const float *p = fk.gpos[i];
            float a, d;

            if (!fk.gneed[i] || !fk.gok[i]) continue;
            if (p[0] < scene.bnd[0] || p[0] > scene.bnd[2] || p[2] < scene.bnd[1] || p[2] > scene.bnd[3]) continue;
            a = sample(pic[fk.bt_buf], n, fk.guv[i][0], fk.guv[i][1], st.pcf != 0);
            d = fabsf(a * 255.0f - (float)fr.glit[i]);
            n_cmp++;
            n_dark += fr.glit[i] == 0u;
            n_part += fr.glit[i] != 0u && fr.glit[i] != 255u;
            if (d > 1.5f) n_off++;
            if (d > 128.0f) n_far++;
            if (d > worst) worst = d;
        }
    }
    CHECK(on > 200u);
    CHECK(bad_whole == 0u && bad_m == 0u && glit_bad == 0u);
    CHECK(n_cmp > 1000u);
    CHECK(gcol_bad == 0u && col_kept > 100u);
    CHECK(n_dark > 1000u && n_part > 100u);                        /* the walls' and the movers' shadows are on the ground */
    CHECK(n_off * 100u <= n_cmp);                                  /* at most 1 % of the vertices off by more than a byte */
    CHECK(full_n < on / 2u);                                       /* most steps write the movers' boxes only */
    CHECK(bad_mc == 0u);                                           /* PSM_KEEP_RECV and the colour keep: the same bytes where sent */
    CHECK(recv_on == on && recv_full >= 1u && recv_full < on / 4u && mcol_kept > on / 2u && maos_kept > on / 4u);
    printf("psm_gtex_test: PSM_KEEP_RECV: %u steps, every static vertex compared on %u; else %lu static vertices a step compared again"
           " (%lu changed), against %lu seen a step compared without it; static colours kept on %u steps, records on %u; %u steps differ\n",
           on, recv_full, on > recv_full ? recv_redo / (on - recv_full) : 0ul, on > recv_full ? recv_chg / (on - recv_full) : 0ul,
           on ? seen_n / on : 0ul, mcol_kept, maos_kept, bad_mc);
    printf("psm_gtex_test: %u route B steps with the picture; %u pictures differ from the whole made again, %u model shares differ,"
           " %u grounds not lit\n", on, bad_whole, bad_m, glit_bad);
    printf("psm_gtex_test: against the vertex compare (%s): %u ground vertices inside the walls (%u in shadow, %u at an edge), %u off by more than a byte (%u by"
           " more than half), largest %.0f of 255\n", st.pcf ? "bilinear, PCF" : "nearest", n_cmp, n_dark, n_part, n_off, n_far, worst);
    printf("psm_gtex_test: texels written a step %lu of %lu (%.1f %%); %u steps wrote the whole picture\n", on ? written / on : 0ul,
           on ? whole_tx / on : 0ul, whole_tx ? 100.0 * (double)written / (double)whole_tx : 0.0, full_n);
    printf("psm_gtex_test: PSM_KEEP_COLOUR: the lit ground's colours kept on %u steps, %u steps wrong\n", col_kept, gcol_bad);
    printf(fails ? "psm_gtex_test: %d FAILED\n" : "psm_gtex_test: ok\n", fails);
    return fails != 0;
}
