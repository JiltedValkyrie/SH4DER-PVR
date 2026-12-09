/* SH4DER-PVR: the rows of the packed-normal light test, and their check (plain C: the console program and its host test both use it).
   demo/psm/normbench/normbench_rows.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths.

   Six rows light a mesh from its normals; each writes bytes 0 .. 255 and is checked against the exact answer worked in double:
     F1  one light, floats: dot3, ambient + sun x max(d, 0), saturate, x 255 truncated (the shape of the hero's light loop)
     P1  one light, packed words: ksma_normal_lit1
     O1  one light, octahedral: two 16-bit numbers -> floats -> ksma_normal_oct_decode -> dot (the vertex20 normal field)
     F4  four lights, floats, four passes (one dot loop a light)
     F4F four lights, floats, one pass (four dots a vertex)
     P4  four lights, packed words: ksma_normal_lit4 (one FTRV a vertex)
   A row passes when every byte is within 1 of the exact answer (the rows that round and the rows that truncate each against their
   own exact byte), and for P1 and P4 within 1 of the plain-code version of its routine (lit1_c, lit4_c). A row that
   fails has its time voided. */

#ifndef NORMBENCH_ROWS_H
#define NORMBENCH_ROWS_H

#include <stdint.h>
#include <stddef.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_normal.h>

#define NB_NMAX   8192u
#define NB_AMB    0.30f
#define NB_SUN    0.70f

static float            nb_nf[NB_NMAX][3] __attribute__((aligned(32)));    /* the unit normals */
static ksma_normal_t nb_w[NB_NMAX] __attribute__((aligned(32)));        /* the same, packed */
static int16_t          nb_oct[NB_NMAX][2] __attribute__((aligned(32)));   /* the same, octahedral 16-bit */
static float            nb_light[4][3];
static ksma_normal_lights4_t nb_L;

static uint8_t nb_o_f1[NB_NMAX] __attribute__((aligned(32)));
static uint8_t nb_o_p1[NB_NMAX] __attribute__((aligned(32)));
static uint8_t nb_o_o1[NB_NMAX] __attribute__((aligned(32)));
static uint8_t nb_o_f4[4][NB_NMAX] __attribute__((aligned(32)));
static uint8_t nb_o_f4f[4][NB_NMAX] __attribute__((aligned(32)));
static uint8_t nb_o_p4[NB_NMAX][4] __attribute__((aligned(32)));
static uint8_t nb_c_p1[NB_NMAX], nb_c_p4[NB_NMAX][4];                      /* bytes from the plain-code versions */
static uint8_t nb_x_one_t[NB_NMAX], nb_x_one_r[NB_NMAX];                   /* exact bytes, one light: truncated, rounded */
static uint8_t nb_x_four_t[4][NB_NMAX], nb_x_four_r[4][NB_NMAX];           /* exact bytes, four lights */

static inline uint32_t nb_rand(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s; }

static inline float nb_sat(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

static void nb_unit(float v[3], uint32_t *s) {
    float x, y, z, q;

    do {
        x = (float)(int32_t)(nb_rand(s) >> 8) * (1.0f / 8388608.0f) - 1.0f;
        y = (float)(int32_t)(nb_rand(s) >> 8) * (1.0f / 8388608.0f) - 1.0f;
        z = (float)(int32_t)(nb_rand(s) >> 8) * (1.0f / 8388608.0f) - 1.0f;
        q = x * x + y * y + z * z;
    } while (q < 0.01f || q > 1.0f);
    q = shz_inv_sqrtf(q);
    v[0] = x * q; v[1] = y * q; v[2] = z * q;
}

static int nb_ibyte(double l, int round) {
    if (l < 0.0) l = 0.0;
    if (l > 1.0) l = 1.0;
    return (int)(l * 255.0 + (round ? 0.5 : 0.0));
}

/* The data and the exact answers; once at load, never timed. */
static void nb_build(void) {
    uint32_t s = 0x4d2au;
    size_t i;
    unsigned k;

    for (k = 0u; k < 4u; k++) nb_unit(nb_light[k], &s);
    ksma_normal_lights4_make(&nb_L, (const float (*)[3])nb_light, 4u);
    for (i = 0u; i < NB_NMAX; i++) {
        float u, v;

        nb_unit(nb_nf[i], &s);
        nb_w[i] = ksma_normal_pack(nb_nf[i]);
        ksma_normal_oct_encode(nb_nf[i], &u, &v);
        nb_oct[i][0] = (int16_t)(int)(u * 32767.0f + (u >= 0.0f ? 0.5f : -0.5f));
        nb_oct[i][1] = (int16_t)(int)(v * 32767.0f + (v >= 0.0f ? 0.5f : -0.5f));
        for (k = 0u; k < 4u; k++) {
            const double d = (double)nb_nf[i][0] * nb_light[k][0] + (double)nb_nf[i][1] * nb_light[k][1] + (double)nb_nf[i][2] * nb_light[k][2];

            if (k == 0u) {
                nb_x_one_t[i] = (uint8_t)nb_ibyte((double)NB_AMB + (double)NB_SUN * (d > 0.0 ? d : 0.0), 0);
                nb_x_one_r[i] = (uint8_t)nb_ibyte((double)NB_AMB + (double)NB_SUN * (d > 0.0 ? d : 0.0), 1);
            }
            nb_x_four_t[k][i] = (uint8_t)nb_ibyte(d, 0);
            nb_x_four_r[k][i] = (uint8_t)nb_ibyte(d, 1);
        }
    }
    ksma_normal_lit1_c(nb_c_p1, nb_w, NB_NMAX, nb_light[0], NB_AMB, NB_SUN);
    ksma_normal_lit4_c(nb_c_p4, nb_w, NB_NMAX, &nb_L);
}

/* ---- the rows: each over the first n vertices ---- */
static __attribute__((noipa)) void nb_run_f1(unsigned n) {
    const float *l = nb_light[0];
    unsigned i;

    for (i = 0u; i < n; i++) {
        const float d = nb_nf[i][0] * l[0] + nb_nf[i][1] * l[1] + nb_nf[i][2] * l[2];

        nb_o_f1[i] = (uint8_t)(nb_sat(NB_AMB + NB_SUN * (d > 0.0f ? d : 0.0f)) * 255.0f);
    }
}

static __attribute__((noipa)) void nb_run_p1(unsigned n) { ksma_normal_lit1(nb_o_p1, nb_w, n, nb_light[0], NB_AMB, NB_SUN); }

static __attribute__((noipa)) void nb_run_o1(unsigned n) {
    const float *l = nb_light[0];
    unsigned i;

    for (i = 0u; i < n; i++) {
        float o[3], d;

        ksma_normal_oct_decode((float)nb_oct[i][0] * (1.0f / 32767.0f), (float)nb_oct[i][1] * (1.0f / 32767.0f), o);
        d = o[0] * l[0] + o[1] * l[1] + o[2] * l[2];
        nb_o_o1[i] = ksma_normal_byte(NB_AMB, NB_SUN, d);
    }
}

static __attribute__((noipa)) void nb_run_f4(unsigned n) {
    unsigned i, k;

    for (k = 0u; k < 4u; k++) {
        const float *l = nb_light[k];

        for (i = 0u; i < n; i++) {
            const float d = nb_nf[i][0] * l[0] + nb_nf[i][1] * l[1] + nb_nf[i][2] * l[2];

            nb_o_f4[k][i] = (uint8_t)(nb_sat(d > 0.0f ? d : 0.0f) * 255.0f);
        }
    }
}

static __attribute__((noipa)) void nb_run_f4f(unsigned n) {
    unsigned i, k;

    for (i = 0u; i < n; i++)
        for (k = 0u; k < 4u; k++) {
            const float d = nb_nf[i][0] * nb_light[k][0] + nb_nf[i][1] * nb_light[k][1] + nb_nf[i][2] * nb_light[k][2];

            nb_o_f4f[k][i] = (uint8_t)(nb_sat(d > 0.0f ? d : 0.0f) * 255.0f);
        }
}

static __attribute__((noipa)) void nb_run_p4(unsigned n) { ksma_normal_lit4(nb_o_p4, nb_w, n, &nb_L); }

typedef struct nb_row {
    const char *name;
    void (*run)(unsigned n);
    unsigned nout;                      /* lights written */
    int layout;                         /* 0: out[k][i], 1: out[i][k] */
    int round;                          /* 1: the row rounds its bytes, 0: it truncates */
    const uint8_t *out;
    const uint8_t *refc;                /* the plain-code version's bytes (one light: [i]; four lights: [i][4]) or NULL */
} nb_row_t;

#define NB_ROWS 6u
static const nb_row_t nb_rows[NB_ROWS] = {
    { "F1  float 1 light",  nb_run_f1,  1u, 0, 0, nb_o_f1,         NULL },
    { "P1  packed lit1",    nb_run_p1,  1u, 0, 1, nb_o_p1,         nb_c_p1 },
    { "O1  octahedral",     nb_run_o1,  1u, 0, 1, nb_o_o1,         NULL },
    { "F4  float 4 passes", nb_run_f4,  4u, 0, 0, &nb_o_f4[0][0],  NULL },
    { "F4F float 1 pass",   nb_run_f4f, 4u, 0, 0, &nb_o_f4f[0][0], NULL },
    { "P4  packed lit4",    nb_run_p4,  4u, 1, 1, &nb_o_p4[0][0],  &nb_c_p4[0][0] },
};

static inline int nb_absdiff(int a, int b) { return a > b ? a - b : b - a; }

/* The worst byte difference of row r over n vertices (against the exact bytes; for rows with a plain-code version, against its bytes too).
   0 or 1 passes. */
static int nb_check(unsigned r, unsigned n) {
    const nb_row_t *w = &nb_rows[r];
    int worst = 0;
    unsigned i, k;

    for (k = 0u; k < w->nout; k++)
        for (i = 0u; i < n; i++) {
            const int got = w->layout ? w->out[i * 4u + k] : w->out[k * NB_NMAX + i];
            const int want = w->nout == 1u ? (w->round ? nb_x_one_r[i] : nb_x_one_t[i]) : (w->round ? nb_x_four_r[k][i] : nb_x_four_t[k][i]);

            if (nb_absdiff(got, want) > worst) worst = nb_absdiff(got, want);
            if (w->refc) {
                const int ref = w->nout == 1u ? w->refc[i] : w->refc[i * 4u + k];

                if (nb_absdiff(got, ref) > worst) worst = nb_absdiff(got, ref);
            }
        }
    return worst;
}

#endif /* NORMBENCH_ROWS_H */
