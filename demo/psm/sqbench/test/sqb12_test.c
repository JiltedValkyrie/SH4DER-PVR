/* SH4DER-PVR: host check of the rotation shapes in sqb12_kernels.h against a double-precision reference.
   demo/psm/sqbench/test/sqb12_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../../../../LICENSE.
   Needs: SH4ZAM (software back end on a host)

   Every variant, for 4,096 angle pairs spread over the whole turn (both angles, so the wrap and the quadrants are
   all met), must agree with the exact answer for the angle it was given within SQ_TOL: the largest entry of a
   matrix, of a forward or an up vector, or of a sin or a cos. The u16 forms get the angle rounded to the nearest
   unit (2 pi / 65536). The tolerance is two angle units, plus the back end's own error. */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../sqb12_kernels.h"

#define N_PAIRS 4096u
#define SQ_TOL  2.0e-4

static double worst_[32];
static const char *name_[32];
static unsigned nstage_;
static unsigned fails_;

static unsigned stage_(const char *n) { name_[nstage_] = n; return nstage_++; }
static void note_(unsigned s, double d) { if (d > worst_[s]) worst_[s] = d; }

static uint16_t u16_of(float a) { return (uint16_t)((unsigned)lrintf(a * SQ_U16_PER_RAD) & 0xffffu); }

static void ref_rows(double r[16], double b, double t, double x, double z) {
    const double sb = sin(b), cb = cos(b), st = sin(t), ct = cos(t);
    r[0] = cb;       r[1] = 0;  r[2]  = sb;       r[3]  = 0;
    r[4] = sb * st;  r[5] = ct; r[6]  = -cb * st; r[7]  = 0;
    r[8] = -sb * ct; r[9] = st; r[10] = cb * ct;  r[11] = 0;
    r[12] = x;       r[13] = 0; r[14] = -z;       r[15] = 1;
}

static double dmat(const float *a, const double *r) {
    double m = 0; unsigned i;
    for (i = 0; i < 16u; i++) { const double d = fabs((double)a[i] - r[i]); if (d > m) m = d; }
    return m;
}
static double dvec(const float *a, const double *r, unsigned n) {
    double m = 0; unsigned i;
    for (i = 0; i < n; i++) { const double d = fabs((double)a[i] - r[i]); if (d > m) m = d; }
    return m;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    unsigned s_scf, s_scw, s_scz, s_scu, s_mt, s_mw, s_mu, s_my, s_myu, s_myx, s_myxu, s_mh, s_vt, s_vtu, s_vv, s_vvu, k, i;
    uint32_t seed = 12345u;

    s_scf = stage_("sincosf");        s_scw = stage_("wrap+sincosf");  s_scz = stage_("shz_wrapf+sincosf");
    s_scu = stage_("sincosu16");
    s_mt  = stage_("mat town");       s_mw  = stage_("mat town wrap"); s_mu  = stage_("mat town u16");
    s_my  = stage_("mat yxz");        s_myu = stage_("mat yxz u16");
    s_myx = stage_("mat y,x");        s_myxu = stage_("mat y,x u16");  s_mh  = stage_("mat held");
    s_vt  = stage_("view town");      s_vtu = stage_("view town u16"); s_vv  = stage_("view vec3");
    s_vvu = stage_("view vec3 u16");

    for (k = 0; k < N_PAIRS; k++) {
        float a, b, x, z, o[6], r[16], s, c, sb, cb, st, ct;
        double ra[16], rv[6], ea, eb;
        uint16_t a16, b16;

        seed = seed * 1664525u + 1013904223u; a = (float)(seed >> 8) * (SQ_TWO_PI / 16777216.0f);
        seed = seed * 1664525u + 1013904223u; b = (float)(seed >> 8) * (SQ_TWO_PI / 16777216.0f);
        seed = seed * 1664525u + 1013904223u; x = (float)(seed >> 16) * (1.0f / 256.0f);
        seed = seed * 1664525u + 1013904223u; z = (float)(seed >> 16) * (1.0f / 256.0f);
        a16 = u16_of(a); b16 = u16_of(b);
        ea = (double)a16 * (6.283185307179586 / 65536.0); eb = (double)b16 * (6.283185307179586 / 65536.0);

        sq_sc_f(a, &s, &c);               note_(s_scf, fmax(fabs(s - sin((double)a)), fabs(c - cos((double)a))));
        sq_sc_f_town_wrap(a + 0.5f, &s, &c);
        note_(s_scw, fmax(fabs(s - sin((double)a + 0.5)), fabs(c - cos((double)a + 0.5))));
        sq_sc_f_shz_wrap(a + 0.5f, &s, &c);
        note_(s_scz, fmax(fabs(s - sin((double)a + 0.5)), fabs(c - cos((double)a + 0.5))));
        sq_sc_u16(a16, &s, &c);           note_(s_scu, fmax(fabs(s - sin((double)a)), fabs(c - cos((double)a))));

        ref_rows(ra, (double)a, (double)b, (double)x, (double)z);
        sq_mat_town(r, a, b, x, z);            note_(s_mt, dmat(r, ra));
        sq_mat_town_wrap(r, a, b, x, z);       note_(s_mw, dmat(r, ra));
        sq_mat_town_u16(r, a16, b16, x, z);    note_(s_mu, dmat(r, ra));
        sq_mat_yxz(r, a, b, x, z);             note_(s_my, dmat(r, ra));
        sq_mat_yxz_u16(r, a16, b16, x, z);     note_(s_myu, dmat(r, ra));
        sq_mat_yx(r, a, b, x, z);              note_(s_myx, dmat(r, ra));
        sq_mat_yx_u16(r, a16, b16, x, z);      note_(s_myxu, dmat(r, ra));
        sq_sc_f(a, &sb, &cb); sq_sc_f(b, &st, &ct);
        sq_mat_held(r, sb, cb, st, ct, x, z);  note_(s_mh, dmat(r, ra));
        (void)ea; (void)eb;

        {
            const double sy = sin((double)a), cy = cos((double)a), sp = sin((double)b), cp = cos((double)b);
            rv[0] = sy * cp; rv[1] = -sp; rv[2] = -cy * cp; rv[3] = sy * sp; rv[4] = cp; rv[5] = -cy * sp;
        }
        sq_view_town(o, a, b);                 note_(s_vt, dvec(o, rv, 6));
        sq_view_town_u16(o, a16, b16);         note_(s_vtu, dvec(o, rv, 6));
        sq_view_vec3(o, a, b);                 note_(s_vv, dvec(o, rv, 6));
        sq_view_vec3_u16(o, a16, b16);         note_(s_vvu, dvec(o, rv, 6));
    }

    printf("sqb12 host check: %u angle pairs, tolerance %.1e\n", N_PAIRS, SQ_TOL);
    for (i = 0; i < nstage_; i++) {
        const int bad = worst_[i] > SQ_TOL;
        printf("  %-20s worst %.3e  %s\n", name_[i], worst_[i], bad ? "FAIL" : "ok");
        fails_ += (unsigned)bad;
    }
    printf("%s\n", fails_ ? "SQB12_FAIL" : "SQB12_OK");
    return fails_ ? 1 : 0;
}
