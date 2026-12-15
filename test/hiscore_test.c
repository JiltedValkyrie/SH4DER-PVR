/* SH4DER-PVR: host test of the high-score table (include/sh4der_hiscore.h)

   test/hiscore_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   What it checks:
     1 table    a score of 0 never enters; scores sort best first; an equal score goes under the older one; a full
                table drops its last row; the extra bytes travel with their row; the size is held to 1 .. the most
     2 file     the bytes of the data, field by field at their fixed places; the CRC32 against its known check value;
                a table encodes and decodes to itself at every size
     3 damage   every single-bit flip of the data is refused and leaves the table as it was, and so are another
                game's magic, a short file, a count past the size and initials that are not letters
     4 screen   the font's letters fit 4 x 5; text widths; a dot off the screen is ignored; the table's rows land on
                their lines; the packed picture is the screen turned half round, bit by bit
     5 icon     hexadecimal rows pack two pixels per byte, the left one high

   Build (from the repository's root):
     cc -std=c99 -O2 -Wall -Wextra -Iinclude test/hiscore_test.c -o build/hiscore_test
*/

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sh4der_hiscore.h"

static unsigned checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static const char magic[4] = { 'T', 'S', 'T', '1' };

static void t_table(void) {
    static const uint8_t ex_a[SH4DER_HISCORE_EXTRA] = { 1, 2, 3, 4, 5 }, ex_b[SH4DER_HISCORE_EXTRA] = { 9, 8, 7, 6, 5 };
    sh4der_hiscore_t t;
    unsigned i;

    memset(&t, 0, sizeof t);
    t.status = SH4DER_HISCORE_FULL;
    sh4der_hiscore_init(&t, 3u);
    CHECK(t.rows == 3u && t.count == 0u && t.status == SH4DER_HISCORE_FULL);
    CHECK(sh4der_hiscore_rank(&t, 0u) == -1 && sh4der_hiscore_insert(&t, "AAA", 0u, NULL) == -1 && t.count == 0u);
    CHECK(sh4der_hiscore_insert(&t, "AAA", 100u, ex_a) == 0);
    CHECK(sh4der_hiscore_insert(&t, "BBB", 300u, ex_b) == 0);
    CHECK(sh4der_hiscore_insert(&t, "CCC", 100u, NULL) == 2);            /* equal: under the older row */
    CHECK(t.count == 3u && t.row[0].score == 300u && t.row[1].score == 100u && t.row[2].score == 100u);
    CHECK(!memcmp(t.row[0].initials, "BBB", 3u) && !memcmp(t.row[1].initials, "AAA", 3u) && !memcmp(t.row[2].initials, "CCC", 3u));
    CHECK(!memcmp(t.row[0].extra, ex_b, SH4DER_HISCORE_EXTRA) && !memcmp(t.row[1].extra, ex_a, SH4DER_HISCORE_EXTRA));
    for (i = 0; i < SH4DER_HISCORE_EXTRA; i++) CHECK(t.row[2].extra[i] == 0u);
    CHECK(sh4der_hiscore_rank(&t, 100u) == -1 && sh4der_hiscore_rank(&t, 99u) == -1);   /* full: must beat the last */
    CHECK(sh4der_hiscore_insert(&t, "DDD", 200u, NULL) == 1 && t.count == 3u);
    CHECK(t.row[0].score == 300u && t.row[1].score == 200u && t.row[2].score == 100u && !memcmp(t.row[2].initials, "AAA", 3u));
    CHECK(!memcmp(t.row[2].extra, ex_a, SH4DER_HISCORE_EXTRA));           /* the bytes moved down with their row */

    sh4der_hiscore_init(&t, 0u);
    CHECK(t.rows == 1u);
    sh4der_hiscore_init(&t, 99u);
    CHECK(t.rows == SH4DER_HISCORE_ROWS_MAX);
    for (i = 1; i <= SH4DER_HISCORE_ROWS_MAX + 3u; i++) sh4der_hiscore_insert(&t, "ZZZ", i, NULL);
    CHECK(t.count == SH4DER_HISCORE_ROWS_MAX && t.row[0].score == SH4DER_HISCORE_ROWS_MAX + 3u && t.row[SH4DER_HISCORE_ROWS_MAX - 1u].score == 4u);
}

static void fill(sh4der_hiscore_t *t, unsigned rows, unsigned n) {
    unsigned i, k;

    memset(t, 0, sizeof *t);
    sh4der_hiscore_init(t, rows);
    for (i = 0; i < n; i++) {
        char in[3];
        uint8_t ex[SH4DER_HISCORE_EXTRA];

        in[0] = (char)('A' + i); in[1] = ' '; in[2] = (char)('Z' - i);
        for (k = 0; k < SH4DER_HISCORE_EXTRA; k++) ex[k] = (uint8_t)(i * 16u + k + 1u);
        sh4der_hiscore_insert(t, in, 0x01020304u * (n - i), ex);
    }
}

static int same(const sh4der_hiscore_t *a, const sh4der_hiscore_t *b) {
    unsigned i;

    if (a->rows != b->rows || a->count != b->count || a->status != b->status) return 0;
    for (i = 0; i < SH4DER_HISCORE_ROWS_MAX; i++)
        if (memcmp(a->row[i].initials, b->row[i].initials, 3u) || memcmp(a->row[i].extra, b->row[i].extra, SH4DER_HISCORE_EXTRA) ||
            a->row[i].score != b->row[i].score) return 0;
    return 1;
}

static void t_file(void) {
    uint8_t d[SH4DER_HISCORE_DATA_MAX];
    sh4der_hiscore_t t, u;
    unsigned rows, len, i;

    CHECK(sh4der_hiscore_crc32((const uint8_t *)"123456789", 9u) == 0xcbf43926u);
    CHECK(SH4DER_HISCORE_DATA_MAX == 132u);

    /* the bytes at their places: a table of five rows with two in use */
    fill(&t, 5u, 2u);
    memset(d, 0xaa, sizeof d);
    len = sh4der_hiscore_encode(&t, magic, d);
    CHECK(len == 72u && sh4der_hiscore_data_len(&t) == 72u);
    CHECK(!memcmp(d, "TST1", 4u) && d[4] == 2u && d[5] == 0u && d[6] == 0u && d[7] == 0u);
    CHECK(sh4der_hiscore_get32_(d + 8) == sh4der_hiscore_crc32(d + 12, 60u));
    CHECK(d[12] == 'A' && d[13] == ' ' && d[14] == 'Z' && d[15] == 1u);                      /* initials, extra[0] */
    CHECK(d[16] == 0x08u && d[17] == 0x06u && d[18] == 0x04u && d[19] == 0x02u);             /* the score, low byte first */
    CHECK(d[20] == 2u && d[21] == 3u && d[22] == 4u && d[23] == 5u);                         /* extra[1] .. extra[4] */
    CHECK(d[24] == 'B' && d[27] == 17u && sh4der_hiscore_get32_(d + 28) == 0x01020304u);
    for (i = 36; i < 72u; i++) CHECK(d[i] == 0u);                                            /* rows past the count */

    /* round trip at every size, empty to full */
    for (rows = 1; rows <= SH4DER_HISCORE_ROWS_MAX; rows++)
        for (i = 0; i <= rows; i++) {
            fill(&t, rows, i);
            t.status = SH4DER_HISCORE_NO_CARD;
            len = sh4der_hiscore_encode(&t, magic, d);
            memset(&u, 0, sizeof u);
            u.status = SH4DER_HISCORE_NO_CARD;
            sh4der_hiscore_init(&u, rows);
            CHECK(sh4der_hiscore_decode(&u, magic, d, len) == 1 && same(&t, &u));
            CHECK(sh4der_hiscore_decode(&u, magic, d, len + 40u) == 1);      /* a longer file with the same head: taken */
        }
}

static void t_damage(void) {
    static const char other[4] = { 'T', 'S', 'T', '2' };
    uint8_t d[SH4DER_HISCORE_DATA_MAX], e[SH4DER_HISCORE_DATA_MAX];
    sh4der_hiscore_t t, u, keep;
    unsigned len, bit;

    fill(&t, 5u, 4u);
    len = sh4der_hiscore_encode(&t, magic, d);
    fill(&keep, 5u, 1u);

    for (bit = 0; bit < len * 8u; bit++) {
        memcpy(e, d, len);
        e[bit / 8u] ^= (uint8_t)(1u << (bit % 8u));
        u = keep;
        CHECK(sh4der_hiscore_decode(&u, magic, e, len) == 0 && same(&u, &keep));
    }
    u = keep;
    CHECK(sh4der_hiscore_decode(&u, other, d, len) == 0 && same(&u, &keep));
    CHECK(sh4der_hiscore_decode(&u, magic, d, len - 1u) == 0 && same(&u, &keep));

    /* a good checksum over bad contents: a count past the size, and initials that are not letters */
    memcpy(e, d, len);
    e[4] = 6u;
    CHECK(sh4der_hiscore_decode(&u, magic, e, len) == 0 && same(&u, &keep));
    memcpy(e, d, len);
    e[12] = 'a';
    sh4der_hiscore_put32_(e + 8, sh4der_hiscore_crc32(e + 12, 60u));
    CHECK(sh4der_hiscore_decode(&u, magic, e, len) == 0 && same(&u, &keep));

    /* a table of another size does not take the file */
    memset(&u, 0, sizeof u);
    sh4der_hiscore_init(&u, 6u);
    CHECK(sh4der_hiscore_decode(&u, magic, d, len) == 0 && u.count == 0u);
    sh4der_hiscore_init(&u, 4u);
    CHECK(sh4der_hiscore_decode(&u, magic, d, len) == 0 && u.count == 0u);
}

static unsigned lit(const uint8_t *pix, int x0, int y0, int x1, int y1) {
    unsigned n = 0;
    int x, y;

    for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) n += pix[y * SH4DER_HISCORE_LCD_W + x] != 0u;
    return n;
}

static void t_screen(void) {
    static uint8_t pix[SH4DER_HISCORE_LCD_W * SH4DER_HISCORE_LCD_H];
    uint8_t raw[SH4DER_HISCORE_LCD_BYTES];
    sh4der_hiscore_t t;
    char s[8];
    int c, x, y;

    for (c = 32; c < 127; c++) CHECK(sh4der_hiscore_glyph((char)c) < (1u << 20));
    CHECK(sh4der_hiscore_glyph('A') != 0u && sh4der_hiscore_glyph('a') == sh4der_hiscore_glyph('A'));
    CHECK(sh4der_hiscore_glyph('x') != sh4der_hiscore_glyph('X') && sh4der_hiscore_glyph(' ') == 0u && sh4der_hiscore_glyph('#') == 0u);
    CHECK(sh4der_hiscore_lcd_text_w("", 1) == 0 && sh4der_hiscore_lcd_text_w("A", 1) == 4 && sh4der_hiscore_lcd_text_w("AB", 2) == 18);

    sh4der_hiscore_number(s, 0u);        CHECK(!strcmp(s, "0"));
    sh4der_hiscore_number(s, 9999999u);  CHECK(!strcmp(s, "9999999"));
    sh4der_hiscore_number(s, 4000000000u); CHECK(!strcmp(s, "9999999"));

    sh4der_hiscore_lcd_clear(pix);
    sh4der_hiscore_lcd_dot(pix, -1, 0);
    sh4der_hiscore_lcd_dot(pix, 0, -1);
    sh4der_hiscore_lcd_dot(pix, SH4DER_HISCORE_LCD_W, 0);
    sh4der_hiscore_lcd_dot(pix, 0, SH4DER_HISCORE_LCD_H);
    CHECK(lit(pix, 0, 0, SH4DER_HISCORE_LCD_W, SH4DER_HISCORE_LCD_H) == 0u);

    /* a letter at twice the size covers four times the pixels, inside its 8 x 10 box */
    sh4der_hiscore_lcd_text(pix, 3, 2, "E", 1);
    c = (int)lit(pix, 0, 0, SH4DER_HISCORE_LCD_W, SH4DER_HISCORE_LCD_H);
    CHECK(c == 13 &&(int)lit(pix, 3, 2, 7, 7) == c);
    sh4der_hiscore_lcd_clear(pix);
    sh4der_hiscore_lcd_text(pix, 3, 2, "E", 2);
    CHECK((int)lit(pix, 3, 2, 11, 12) == 4 * c && (int)lit(pix, 0, 0, SH4DER_HISCORE_LCD_W, SH4DER_HISCORE_LCD_H) == 4 * c);
    sh4der_hiscore_lcd_clear(pix);
    sh4der_hiscore_lcd_text_mid(pix, 0, "II", 1);                         /* 9 wide: columns 19 .. 27 */
    CHECK(lit(pix, 0, 0, 19, 5) == 0u && lit(pix, 28, 0, SH4DER_HISCORE_LCD_W, 5) == 0u && lit(pix, 19, 0, 28, 5) > 0u);

    /* the table: one line of text per row, six pixels apart, nothing under the last row in use */
    fill(&t, 5u, 3u);
    sh4der_hiscore_lcd_clear(pix);
    sh4der_hiscore_lcd_table(pix, &t);
    for (y = 0; y < 3; y++) CHECK(lit(pix, 0, 1 + y * 6, SH4DER_HISCORE_LCD_W, 6 + y * 6) > 0u);
    CHECK(lit(pix, 0, 18, SH4DER_HISCORE_LCD_W, SH4DER_HISCORE_LCD_H) == 0u && lit(pix, 0, 0, 2, SH4DER_HISCORE_LCD_H) == 0u);
    CHECK(lit(pix, 47, 0, 48, SH4DER_HISCORE_LCD_H) == 0u);              /* ten letters end at column 46 */
    fill(&t, 5u, 0u);
    sh4der_hiscore_lcd_clear(pix);
    sh4der_hiscore_lcd_table(pix, &t);
    CHECK(lit(pix, 0, 0, SH4DER_HISCORE_LCD_W, SH4DER_HISCORE_LCD_H) == 0u);

    /* the pack: each pixel alone lands on one bit, at the place turned half round */
    for (y = 0; y < SH4DER_HISCORE_LCD_H; y++)
        for (x = 0; x < SH4DER_HISCORE_LCD_W; x++) {
            const int rx = SH4DER_HISCORE_LCD_W - 1 - x, ry = SH4DER_HISCORE_LCD_H - 1 - y;
            unsigned i, set = 0;

            sh4der_hiscore_lcd_clear(pix);
            sh4der_hiscore_lcd_dot(pix, x, y);
            sh4der_hiscore_lcd_pack(pix, raw);
            for (i = 0; i < SH4DER_HISCORE_LCD_BYTES; i++) set += raw[i] != 0u;
            CHECK(set == 1u && raw[ry * 6 + rx / 8] == (uint8_t)(0x80u >> (rx & 7)));
        }
    sh4der_hiscore_lcd_clear(pix);
    sh4der_hiscore_lcd_dot(pix, 0, 0);
    sh4der_hiscore_lcd_pack(pix, raw);
    CHECK(raw[SH4DER_HISCORE_LCD_BYTES - 1] == 0x01u);                    /* the top left pixel: the last byte's lowest bit */
}

static void t_icon(void) {
    const char *rows[32];
    uint8_t out[512];
    unsigned i;

    for (i = 0; i < 32u; i++) rows[i] = "0123456789abcdef0123456789abcdef";
    rows[31] = "f000000000000000000000000000000a";
    sh4der_hiscore_icon_pack(rows, out);
    CHECK(out[0] == 0x01u && out[1] == 0x23u && out[7] == 0xefu && out[8] == 0x01u && out[15] == 0xefu);
    CHECK(out[31 * 16] == 0xf0u && out[31 * 16 + 15] == 0x0au && out[30 * 16 + 4] == 0x89u);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    t_table();
    t_file();
    t_damage();
    t_screen();
    t_icon();
    printf("hiscore_test: %u checks, %u failed\n", checks, fails);
    return fails ? 1 : 0;
}
