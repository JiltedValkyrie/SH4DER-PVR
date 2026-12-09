/* The Paper Dancers: the curved world shared by every module

   demo/thepaperdancers/pd_curve.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   The frame's bend, its horizon on the screen, the sky's things standing on it, the bands drawn along it, and a screen
   point followed down to the bent ground. What each call does and the order to call them: pd_curve.h. */

#include <kos.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#include "pd_curve.h"
#include "sh4der_guard.h"

pd_curve_t pd_curve;

void pd_curve_off(void) {
    static const float eye[3] = { 0.0f, 0.0f, 0.0f }, fwd[3] = { 0.0f, 0.0f, -1.0f };

    memset(&pd_curve, 0, sizeof pd_curve);
    (void)sh4der_curve_make(&pd_curve.c, eye, fwd, 0.0f, 0.0f, 0.0f);   /* refused on purpose: a bend of nothing */
    pd_curve.reach = pd_curve.drop_max = 1.0e30f;
    pd_curve.arc_top = 480.0f;
}

int pd_curve_dir(const pd_cam_t *cam, const float d[3], float *x, float *y) {
    const float z = sh4der_dot3_(d, cam->view.f);
    float iz;

    if (!(z > 0.25f)) return 0;
    iz = sh4der_recip_pos_(z);
    *x = 320.0f + cam->focal * sh4der_dot3_(d, cam->view.r) * iz;
    *y = 240.0f - cam->focal * sh4der_dot3_(d, cam->view.u) * iz;
    return 1;
}

void pd_curve_sky(float az, float el, float d[3]) {
    float s, c;

    sh4der_curve_horizon_dir(&pd_curve.c, pd_curve.height, az - pd_curve.yaw, d);
    if (el != 0.0f) {
        sh4der_sincos_(el, &s, &c);
        d[1] += s * sh4der_recip_pos_(c);
    }
}

void pd_curve_planet(float radius, float start, float side) {
    pd_curve.radius = radius;
    pd_curve.start = start;
    pd_curve.side = side;
}

void pd_curve_frame(const pd_cam_t *cam, float ground_y) {
    const float *e = cam->view.e;
    unsigned i;

    (void)sh4der_curve_make(&pd_curve.c, e, cam->view.f, pd_curve.radius, pd_curve.start, pd_curve.side);
    pd_curve.ground_y = ground_y;
    pd_curve.height = shz_fmaxf(e[1] - ground_y, 0.0f);
    pd_curve.reach = sh4der_curve_reach(&pd_curve.c, pd_curve.height);
    if (pd_curve.c.k > 0.0f) {
        const float k = shz_fmaxf(pd_curve.reach - pd_curve.c.start, 0.0f);

        pd_curve.drop_max = pd_curve.c.k * k * k;
    } else pd_curve.drop_max = 1.0e30f;
    pd_curve.yaw = shz_atan2f(pd_curve.c.fx, -pd_curve.c.fz);

    pd_curve.arc_top = 480.0f;
    for (i = 0; i < PD_CURVE_ARC_N; i++) {
        const float az = pd_curve.yaw + PD_CURVE_ARC_AZ * ((float)i * (2.0f / (float)(PD_CURVE_ARC_N - 1u)) - 1.0f);
        float d[3];

        pd_curve_sky(az, 0.0f, d);
        pd_curve.arc_ok[i] = (uint8_t)pd_curve_dir(cam, d, &pd_curve.arc_x[i], &pd_curve.arc_y[i]);
        if (pd_curve.arc_ok[i] && pd_curve.arc_y[i] < pd_curve.arc_top) pd_curve.arc_top = pd_curve.arc_y[i];
    }
}

float pd_curve_arc_y(float x) {
    float px = 0.0f, py = 480.0f;
    int have = 0;
    unsigned i;

    for (i = 0; i < PD_CURVE_ARC_N; i++) {
        if (!pd_curve.arc_ok[i]) continue;
        if (x <= pd_curve.arc_x[i]) {
            const float w = pd_curve.arc_x[i] - px;

            if (!have || !(w > 1.0e-3f)) return pd_curve.arc_y[i];   /* left of the arc's first point */
            return py + (pd_curve.arc_y[i] - py) * (x - px) * sh4der_recip_pos_(w);
        }
        px = pd_curve.arc_x[i];
        py = pd_curve.arc_y[i];
        have = 1;
    }
    return py;                              /* right of its last point, or 480 when there is no arc */
}

/* one screen quad as a strip of four corners, both triangles tested */
static void pd_curve_quad(const float x[4], const float y[4], const uint32_t c[4], float z) {
    pvr_vertex_t v[4];
    unsigned k;

    if (!sh4der_tri_area_px_ok(x[0], y[0], x[1], y[1], x[2], y[2], SH4DER_GUARD_MIN_AREA2_PX) ||
        !sh4der_tri_area_px_ok(x[1], y[1], x[2], y[2], x[3], y[3], SH4DER_GUARD_MIN_AREA2_PX)) return;
    for (k = 0; k < 4u; k++) {
        v[k].flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[k].x = x[k]; v[k].y = y[k]; v[k].z = z;
        v[k].u = v[k].v = 0.0f;
        v[k].argb = c[k];
        v[k].oargb = 0u;
    }
    pvr_prim(v, sizeof v);
}

void pd_curve_band(float up, float down, int fill, float z, uint32_t top, uint32_t bottom) {
    const uint32_t c[4] = { top, bottom, top, bottom };
    unsigned i;

    for (i = 0; i + 1u < PD_CURVE_ARC_N; i++) {
        const float xa = pd_curve.arc_x[i], xb = pd_curve.arc_x[i + 1u], ya = pd_curve.arc_y[i], yb = pd_curve.arc_y[i + 1u];

        if (!pd_curve.arc_ok[i] || !pd_curve.arc_ok[i + 1u]) continue;
        if ((xa < -8.0f && xb < -8.0f) || (xa > 648.0f && xb > 648.0f)) continue;
        {
            const float x[4] = { xa, xa, xb, xb };
            const float y[4] = { ya - up, fill ? 488.0f : ya + down, yb - up, fill ? 488.0f : yb + down };

            if (y[1] - y[0] < 0.5f || y[3] - y[2] < 0.5f) continue;
            pd_curve_quad(x, y, c, z);
        }
    }
}

int pd_curve_ray_at(const pd_curve_t *pc, const pd_cam_t *cam, float sx, float sy, float out[3]) {
    const float inv = sh4der_recip_pos_(cam->focal), a = (sx - 320.0f) * inv, b = (sy - 240.0f) * inv;
    float d[3];
    unsigned i;
    int hit;

    for (i = 0; i < 3u; i++) d[i] = cam->view.f[i] + a * cam->view.r[i] - b * cam->view.u[i];
    hit = sh4der_curve_ray(&pc->c, pc->height, d, out);
    out[1] += pc->ground_y;
    return hit;
}
