/* Host test of the shadow fade test's tables and the town's calls to the fade (demo/psm/psm_fade_sweep.h; the routines are
   the library's: include/sh4der_distfade.h, sh4der_campath.h, sh4der_costsweep.h), on the closed square with
   PSM_WORLD_BOUND, route A, the full ground, the movers frozen, the sun fixed:
     the moves start at the town's boot pose and every frame of them is inside the walk area and clear of its circles;
     the uniform fit is the same map in every frame of every move (the bound's fit: the walk never leaves it), and the
     farthest ground point the layer could cover is under DRAW DISTANCE's 75 m;
     with the fade off (FULL) the layer's records are the plain layer's, white; at a reach past the farthest ground point
     (D75) they are the same records exactly; at every reach the layer sends no more vertices than FULL, every vertex's
     colour has k in all four channels, and the store queue's records match the plain send's;
     the opaque list is the same at every setting at the same frame (what the sweep's difference needs);
   and it prints the layer's vertices a frame (mean and most over each move's counted frames) for every setting, and the
   farthest ground point from the eye over the walk. Plain C. */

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
#include "../psm_fade_sweep.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static psm_scene_t scene;
static psm_frame_t frame;

/* One frame at a pose and a reach, as psm_dc.c makes it on route A (the map pass's casters, the ground's map coordinates,
   then the fade). reach 0: the fade off. */
static void make_frame(psm_state_t *st, const sh4der_campath_pose_t *p, float reach) {
    st->x = p->x; st->z = p->z; st->yaw = p->yaw;
    psm_town_update(&scene, st, 1.0f / 30.0f);
    psm_frame_setup(&frame, &scene, st);
    psm_place_geo(&frame, &scene);
    psm_frame_unshadowed(&frame, &scene);
    psm_frame_a_casters(&frame, &scene);
    psm_frame_a_ground(&frame);
    if (sh4der_distfade_make(&frame.lf, frame.cam.eye, reach, SH4DER_DISTFADE_FEATHER))
        sh4der_distfade_bytes(&frame.lf, &frame.gpos[0][0], 3u * sizeof(float), frame.gvn, frame.gfade, 1u);
    psm_colour(&frame, &scene);
}

/* the layer's records (psm_send_ground, layer 1) into rec; returns its vertices */
static unsigned send_layer(int fast) {
    psm_sink_t k;
    unsigned v;

    rec_n = 0;
    psm_sink_reset(&k, 1, 0, 0u, NULL);
    k.fast = fast;
    v = psm_send_ground(&k, &frame, &scene, 1);
    return v;
}

static unsigned send_op(void) {
    psm_sink_t k;

    rec_n = 0;
    psm_sink_reset(&k, 1, 0, 0u, NULL);
    psm_send_op(&k, &frame, &scene, NULL);
    return rec_n;
}

static uint32_t rec_hash(void) {
    uint32_t h = 2166136261u;
    const unsigned char *b = (const unsigned char *)rec;
    size_t i;

    for (i = 0; i < (size_t)rec_n * sizeof rec[0]; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    psm_state_t st;
    psm_walk_limits_t lim;
    float fit_m[16], far_m = 0.0f;
    unsigned s, m, f, i, fit_bad = 0u, op_bad = 0u, full_ne75 = 0u, more = 0u, kbad = 0u, fastbad = 0u;
    static unsigned full_v[PSM_FADE_MOVES][1024];
    static uint32_t op_h[PSM_FADE_MOVES][1024];

    psm_scene_init_town(&scene);
    CHECK(scene.bound_ok);
    psm_state_town(&st);
    CHECK(st.x == PSM_FADE_X0 && st.z == PSM_FADE_Z0 && st.yaw == PSM_FADE_YAW0);   /* the moves start at the boot pose */
    psm_scene_limits(&scene, &lim);
    for (m = 0; m < PSM_FADE_MOVES; m++) {
        const unsigned bad = sh4der_campath_clear(&psm_fade_move[m], lim.x0, lim.x1, lim.z0, lim.z1, lim.circle, lim.n);

        CHECK(bad == 0u);
        CHECK(sh4der_campath_body(&psm_fade_move[m]) <= 1024u);
    }
    {
        sh4der_costsweep_t c;

        CHECK(sh4der_costsweep_init(&c, psm_fade_set, PSM_FADE_SETS, PSM_FADE_REF, psm_fade_move, PSM_FADE_MOVES));
        printf("psm_fade_test: %u settings x %u moves, %u frames a run (both passes, leads in)\n", (unsigned)PSM_FADE_SETS,
               (unsigned)PSM_FADE_MOVES, sh4der_costsweep_total(&c));
    }

    st.route = PSM_ROUTE_A; st.pitch = 0.12217f; st.freeze = 1; st.dist_i = PSM_BOUND_DIST_I; st.inset = 0;
    frame.world_opt = PSM_WORLD_BOUND;
    frame.place_opt = 7u | PSM_PLACE_GROUND | PSM_PLACE_VIS;
    frame.keep_opt = PSM_KEEP_SUN | PSM_KEEP_COLOUR;
    frame.colour_opt = PSM_COLOUR_TABLE | PSM_COLOUR_SEEN;
    frame.g_rk = 1.0f; frame.g_ck = 1u;

    /* FULL first: the reference counts, the opaque lists, the fit, the farthest ground point */
    for (m = 0; m < PSM_FADE_MOVES; m++) {
        const sh4der_campath_move_t *mv = &psm_fade_move[m];

        for (f = 0; f < sh4der_campath_frames(mv); f++) {
            sh4der_campath_pose_t p;
            const int counted = sh4der_campath_pose(mv, f, &p);

            make_frame(&st, &p, 0.0f);
            if (!counted) continue;
            if (m == 0u && f == mv->lead) memcpy(fit_m, frame.map.m, sizeof fit_m);
            else if (memcmp(fit_m, frame.map.m, sizeof fit_m)) fit_bad++;
            for (i = 0; i < frame.gvn; i++) {
                const float dx = frame.gpos[i][0] - frame.cam.eye[0], dz = frame.gpos[i][2] - frame.cam.eye[2], d = sqrtf(dx * dx + dz * dz);

                if (frame.gok[i] && d > far_m) far_m = d;
            }
            full_v[m][f - mv->lead] = send_layer(0);
            for (i = 0; i < rec_n; i++) if (!rec[i].hdr && rec[i].argb != 0xffffffffu) kbad++;   /* off: white */
            send_op();
            op_h[m][f - mv->lead] = rec_hash();
        }
    }
    CHECK(fit_bad == 0u);
    CHECK(far_m > 10.0f && far_m < 70.0f);           /* D75 keeps every cell; under DRAW DISTANCE's 75 m */
    printf("psm_fade_test: the farthest ground point with map coordinates from the eye over the walk: %.1f m (DRAW DISTANCE 75 m)\n", (double)far_m);

    for (s = 0; s < PSM_FADE_SETS; s++) {
        const sh4der_costsweep_set_t *set = &psm_fade_set[s];
        const int layer = !(set->flags & PSM_FADE_NO_LAYER);
        char line[160];
        int n = snprintf(line, sizeof line, "psm_fade_test: %-4s layer vertices mean / most:", set->name);

        for (m = 0; m < PSM_FADE_MOVES; m++) {
            const sh4der_campath_move_t *mv = &psm_fade_move[m];
            unsigned long sum = 0u;
            unsigned most = 0u, cnt = 0u;

            for (f = 0; f < sh4der_campath_frames(mv); f++) {
                sh4der_campath_pose_t p;
                const int counted = sh4der_campath_pose(mv, f, &p);
                const unsigned j = f - (counted ? mv->lead : 0u);
                unsigned v = 0u;

                make_frame(&st, &p, set->value);
                if (!counted) continue;
                if (layer) {
                    unsigned nfast;

                    v = send_layer(0);
                    if (v > full_v[m][j]) more++;
                    for (i = 0; i < rec_n; i++)
                        if (!rec[i].hdr) {
                            const uint32_t a = rec[i].argb, k = a & 255u;

                            if (a != ((k << 24) | (k << 16) | (k << 8) | k)) kbad++;
                        }
                    if (set->value >= 75.0f || set->value <= 0.0f) {   /* D75 and FULL: the plain layer's records */
                        if (v != full_v[m][j]) full_ne75++;
                    }
                    if ((j % 16u) == 0u) {                   /* the store queue's records against the plain send's */
                        const unsigned np = rec_n;

                        memcpy(ref, rec, (size_t)np * sizeof rec[0]);
                        nfast = send_layer(1);
                        if (nfast != v || rec_n != np || memcmp(ref, rec, (size_t)np * sizeof rec[0])) fastbad++;
                    }
                }
                if ((j % 8u) == 0u) { send_op(); if (rec_hash() != op_h[m][j]) op_bad++; }   /* the rest of the picture: the same */
                sum += v; if (v > most) most = v; cnt++;
            }
            n += snprintf(line + n, sizeof line - (size_t)n, "  %s %5lu / %5u", sh4der_costsweep_move_name(mv), cnt ? (sum + cnt / 2u) / cnt : 0ul, most);
        }
        printf("%s\n", line);
    }
    CHECK(more == 0u && kbad == 0u && full_ne75 == 0u && fastbad == 0u && op_bad == 0u && rec_over == 0u);
    printf(fails ? "psm_fade_test: %d FAILED\n" : "psm_fade_test: ok\n", fails);
    return fails != 0;
}
