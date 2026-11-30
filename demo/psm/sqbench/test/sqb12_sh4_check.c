/* SH4DER-PVR: the u16 angle variants as the SH-4 runs them, against a double-precision answer.
   demo/psm/sqbench/test/sqb12_sh4_check.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../../../../LICENSE.

   sqb12_sh4_check <kernels.elf>   (sqb12_interp.py builds both and runs it)
   Host program: loads the ELF made from sqb12_sh4_kernels.c, runs every variant in the interpreter for 4,096 random
   angle pairs over the whole turn, and compares each output with sin and cos in double. The interpreter checks the
   register rules of the calling convention and every alignment on the way; with its vector unit models the FSCA gives
   the console's own bits. The largest difference of each variant is printed; SQ_TOL is the pass line. */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "sh4_check.h"
#include "sqb12_job.h"

#define PAIRS  4096u
#define SQ_TOL 2.0e-4

enum { K_SC, K_MAT, K_VIEW };
static const struct { const char *sym, *name; int shape; } ks[] = {
    { "_k_sc_f",   "sincosf",           K_SC   }, { "_k_sc_wt",  "wrap2pi+sincosf",   K_SC   },
    { "_k_sc_ws",  "shz_wrapf+sincosf", K_SC   }, { "_k_sc_u",   "sincosu16",         K_SC   },
    { "_k_m_town", "mat town float",    K_MAT  }, { "_k_m_wrap", "mat town+wrap",     K_MAT  },
    { "_k_m_tu",   "mat town u16",      K_MAT  }, { "_k_m_yxz",  "mat shz yxz",       K_MAT  },
    { "_k_m_yu",   "mat shz yxz u16",   K_MAT  }, { "_k_m_yx",   "mat shz y,x",       K_MAT  },
    { "_k_m_yxu",  "mat shz y,x u16",   K_MAT  }, { "_k_m_held", "mat held",          K_MAT  },
    { "_k_v_town", "view town float",   K_VIEW }, { "_k_v_tu",   "view town u16",     K_VIEW },
    { "_k_v_vec",  "view shz vec3",     K_VIEW }, { "_k_v_vu",   "view shz vec3 u16", K_VIEW },
};
#define NK (sizeof ks / sizeof ks[0])

int main(int argc, char **argv) {
    const int rc = check_open(argc, argv);
    double worst[NK];
    unsigned k, p;
    const uint32_t aj = rc ? 0u : ram(sizeof(sqb12_job_t), 32, 0);

    if (rc) return rc;
    for (k = 0; k < NK; k++) worst[k] = 0.0;
    for (p = 0; p < PAIRS; p++) {
        sqb12_job_t j;
        const float a = t_frand(0.0f, 6.2831853f), b = t_frand(0.0f, 6.2831853f);
        const double da = (double)a, db = (double)b;

        memset(&j, 0, sizeof j);
        j.a = a; j.b = b; j.x = t_frand(-60.0f, 60.0f); j.z = t_frand(-60.0f, 60.0f);
        j.sb = sinf(a); j.cb = cosf(a); j.st = sinf(b); j.ct = cosf(b);
        j.a16 = (uint32_t)lrintf(a * (65536.0f / 6.2831853f)) & 0xffffu;
        j.b16 = (uint32_t)lrintf(b * (65536.0f / 6.2831853f)) & 0xffffu;
        for (k = 0; k < NK; k++) {
            double r[16], d = 0.0;
            unsigned i, n;
            sqb12_job_t o;

            memcpy(host(aj, sizeof j), &j, sizeof j);
            t_checks++;
            if (sh4_call(S, sh4_sym(S, ks[k].sym), aj, 0, 0, 0) != 0) {
                if (t_fails++ < 20) printf("FAIL %s: %s\n", ks[k].sym, sh4_error(S));
                continue;
            }
            memcpy(&o, host(aj, sizeof o), sizeof o);
            if (ks[k].shape == K_SC) {
                r[0] = sin(da); r[1] = cos(da); n = 2;
            } else if (ks[k].shape == K_MAT) {
                const double sb = sin(da), cb = cos(da), st = sin(db), ct = cos(db);
                const double m[16] = { cb, 0, sb, 0, sb * st, ct, -cb * st, 0, -sb * ct, st, cb * ct, 0,
                                       (double)j.x, 0, -(double)j.z, 1 };
                memcpy(r, m, sizeof m); n = 16;
            } else {
                const double sy = sin(da), cy = cos(da), sp = sin(db), cp = cos(db);
                r[0] = sy * cp; r[1] = -sp; r[2] = -cy * cp; r[3] = sy * sp; r[4] = cp; r[5] = -cy * sp; n = 6;
            }
            for (i = 0; i < n; i++) { const double e = fabs((double)o.out[i] - r[i]); if (e > d) d = e; }
            if (d > worst[k]) worst[k] = d;
            T_CHECK(d <= SQ_TOL, "%s: angles %g %g: difference %g", ks[k].name, (double)a, (double)b, d);
        }
    }
    for (k = 0; k < NK; k++) printf("  %-20s worst %.3e\n", ks[k].name, worst[k]);
    printf("sqb12: %u variants, %u angle pairs each, tolerance %.1e\n", (unsigned)NK, PAIRS, SQ_TOL);
    return t_done("sqb12_check");
}
