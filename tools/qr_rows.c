/* SH4DER-PVR: a QR code as a C table of module rows, made on the host for a program that draws the code itself

   tools/qr_rows.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Needs: Project Nayuki's QR Code generator library (qrcodegen.c, qrcodegen.h; MIT License, Copyright (c) Project
   Nayuki, https://www.nayuki.io/page/qr-code-generator-library). It is not in this repository: demo/psm/tools/fetch.py
   downloads it into demo/psm/assets/_dl. A program that shows a code made with it credits Project Nayuki.

   Build and run on the host:

       cc -O2 -Idemo/psm/assets/_dl tools/qr_rows.c demo/psm/assets/_dl/qrcodegen.c -o qr_rows
       qr_rows <text> <version> <L|M|Q|H> <name> <header out> [<module dump out>]

   The code is made at exactly that version and error correction level, its mask chosen by the encoder; a text that
   does not fit is refused. The header holds <NAME>_SIZE (modules a side), <NAME>_TEXT, and <name>_rows[]: one 64-bit
   word per row, bit x set where module x of that row is dark. It has no quiet zone: the program draws a light border
   of four modules round it. The module dump is the form tools/qr_check.py --matrix decodes, to prove the table reads
   back as the text. Neither file is overwritten. */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "qrcodegen.h"

static FILE *open_new(const char *path) {
    FILE *f = fopen(path, "r");

    if (f) { fclose(f); fprintf(stderr, "qr_rows: refuse to overwrite %s\n", path); return NULL; }
    if ((f = fopen(path, "w")) == NULL) fprintf(stderr, "qr_rows: cannot write %s\n", path);
    return f;
}

int main(int argc, char **argv) {
    static uint8_t code[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
    static const char levels[] = "LMQH";
    const char *dot;
    char upper[64];
    enum qrcodegen_Ecc ecl;
    FILE *h, *d = NULL;
    int ver, n, x, y;
    size_t i;

    if (argc < 6 || argc > 7) {
        fprintf(stderr, "usage: qr_rows <text> <version> <L|M|Q|H> <name> <header out> [<module dump out>]\n");
        return 2;
    }
    ver = atoi(argv[2]);
    dot = argv[3][0] && !argv[3][1] ? strchr(levels, argv[3][0]) : NULL;
    if (ver < 1 || ver > 11 || !dot) { fprintf(stderr, "qr_rows: version 1 to 11 (rows fit in 64 bits), level L, M, Q or H\n"); return 2; }
    ecl = (enum qrcodegen_Ecc)(dot - levels);
    for (i = 0; argv[4][i] && i + 1 < sizeof upper; i++) {
        if (!isalnum((unsigned char)argv[4][i]) && argv[4][i] != '_') { fprintf(stderr, "qr_rows: the name is a C name\n"); return 2; }
        upper[i] = (char)toupper((unsigned char)argv[4][i]);
    }
    upper[i] = '\0';
    for (i = 0; argv[1][i]; i++)
        if (argv[1][i] == '"' || argv[1][i] == '\\' || (unsigned char)argv[1][i] < 32) { fprintf(stderr, "qr_rows: the text has a character this header does not quote\n"); return 2; }
    if (!qrcodegen_encodeText(argv[1], tmp, code, ecl, ver, ver, qrcodegen_Mask_AUTO, false)) {
        fprintf(stderr, "qr_rows: the text does not fit version %d at level %c\n", ver, *dot);
        return 1;
    }
    n = qrcodegen_getSize(code);
    if ((h = open_new(argv[5])) == NULL) return 1;
    if (argc == 7 && (d = open_new(argv[6])) == NULL) { fclose(h); return 1; }
    fprintf(h, "/* A QR code of \"%s\": version %d, level %c, %d x %d modules, no quiet zone. Written by tools/qr_rows.c with\n"
               "   Project Nayuki's QR Code generator library (MIT License); do not edit by hand. Bit x of row y is module x of\n"
               "   row y, set where it is dark. */\n\n", argv[1], ver, *dot, n, n);
    fprintf(h, "#ifndef %s_H\n#define %s_H\n\n#include <stdint.h>\n\n", upper, upper);
    fprintf(h, "#define %s_SIZE %du\n#define %s_TEXT \"%s\"\n\n", upper, n, upper, argv[1]);
    fprintf(h, "static const uint64_t %s_rows[%s_SIZE] = {\n", argv[4], upper);
    if (d) fprintf(d, "CODE %d %d %s\n", ver, n, argv[1]);
    for (y = 0; y < n; y++) {
        unsigned long long row = 0;

        for (x = 0; x < n; x++) {
            const int dark = qrcodegen_getModule(code, x, y);

            if (dark) row |= 1ull << x;
            if (d) fputc(dark ? '1' : '0', d);
        }
        if (d) fputc('\n', d);
        fprintf(h, "    0x%016llxull,\n", row);
    }
    fprintf(h, "};\n\n#endif\n");
    fclose(h);
    if (d) fclose(d);
    printf("qr_rows: %s, version %d, level %c, %d modules a side\n", argv[1], ver, *dot, n);
    return 0;
}
