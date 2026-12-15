/* SH4DER-PVR: host check of the packed-normal light test's rows (demo/psm/normbench/normbench_rows.h).
   Copyright (c) 2026 Jilted Valkyrie. See ../../../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths.

   What it decides, in plain words: every row of the console test writes bytes that match the exact answer (worked in double) to within
   1 of 255, and the packed rows match the plain-code versions of their routines, on both mesh sizes, so a console time
   is never taken from a row that computes the wrong light. The same check code runs on the console after the timed runs. */

#include <stdio.h>
#include "../normbench_rows.h"

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    static const unsigned mesh[2] = { 1465u, 8192u };
    int fails = 0;
    unsigned m, r;

    nb_build();
    for (m = 0u; m < 2u; m++)
        for (r = 0u; r < NB_ROWS; r++) {
            int worst;

            nb_rows[r].run(mesh[m]);
            worst = nb_check(r, mesh[m]);
            printf("%-20s n=%4u worst byte diff %d\n", nb_rows[r].name, mesh[m], worst);
            if (worst > 1) fails++;
        }
    /* the check can fail: a wrong byte must be seen */
    nb_run_p1(8192u);
    nb_o_p1[17] = (uint8_t)(nb_o_p1[17] + 5u);
    if (nb_check(1u, 8192u) <= 1) { printf("FAIL: a byte off by 5 was not seen\n"); fails++; }
    if (fails) { printf("normbench_test: %d FAILED\n", fails); return 1; }
    printf("normbench_test OK\n");
    return 0;
}
