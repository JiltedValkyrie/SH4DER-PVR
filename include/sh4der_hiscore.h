/* SH4DER-PVR: a high-score table kept on the memory card, and pictures for the card's small screen

   include/sh4der_hiscore.h
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   A game keeps its best scores in a table of up to SH4DER_HISCORE_ROWS_MAX rows, best first. A row is three initials,
   a score, and SH4DER_HISCORE_EXTRA bytes that mean whatever the game says (a difficulty, a level reached, the number
   of players). The table is saved as one file on the first memory card KallistiOS finds, in the package format the
   console's own file list reads, with the game's name and icon. A damaged or foreign file loads as an empty table,
   and the next save writes a good file over it. With no card, or a full one, the table lives in memory and
   table->status says why.

   This header is plain C and knows nothing about any one game: the table, its bytes in the file, the checksum, and
   drawing into a 48 x 32 picture for the card's screen. The card itself (src/sh4der_hiscore.c, Dreamcast only) is
   three calls: sh4der_hiscore_load, sh4der_hiscore_save and sh4der_hiscore_screens. test/hiscore_test.c runs the
   plain part on the host.

   How to use it and its settings: wiki/effects/hiscore.md
   Start with: sh4der_hiscore_init(&table, 5): five rows of "AAA 123456" fill the card's screen
   Do:         load once at boot; save after the initials are entered, on a still screen (the card is written block by
               block and the frame stalls while it is); check your own extra bytes after a load and call
               sh4der_hiscore_init again when they make no sense
   Do not:     change a game's magic, row count or the meaning of its extra bytes without a new magic: the old file
               would load as a table of the new kind
   Maturity:   wiki/features.md

   THE FILE'S DATA (after the package's header and icon), every field written one byte at a time:
     head, 12 bytes   the game's 4-character magic, the rows in use, a zero byte, two pad bytes, and a CRC32 of all the
                      rows (little-endian)
     a row, 12 bytes  three initials (A to Z or a space), extra[0], the score (4 bytes, little-endian), extra[1] to
                      extra[4]. Rows past the count are zero.

   THE CARD'S SCREEN is 48 x 32 pixels, on or off. The caller draws into a picture of one byte per pixel, row 0 the
   top (sh4der_hiscore_lcd_clear, _dot, _text, _text_mid, _table, or its own bytes), and sh4der_hiscore_screens sends
   it to each card with a screen when it changed.
*/

#ifndef SH4DER_HISCORE_H
#define SH4DER_HISCORE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_mem.h>
#include <ksma_fill.h>

#define SH4DER_HISCORE_ROWS_MAX  10u     /* the most rows of a table */
#define SH4DER_HISCORE_EXTRA     5u      /* the game's own bytes per row */
#define SH4DER_HISCORE_HEAD      12u     /* the head of the file's data, bytes */
#define SH4DER_HISCORE_ROW       12u     /* one row in the file, bytes */
#define SH4DER_HISCORE_DATA_MAX  (SH4DER_HISCORE_HEAD + SH4DER_HISCORE_ROWS_MAX * SH4DER_HISCORE_ROW)
#define SH4DER_HISCORE_LCD_W     48      /* the card's screen, pixels */
#define SH4DER_HISCORE_LCD_H     32
#define SH4DER_HISCORE_LCD_BYTES (SH4DER_HISCORE_LCD_W * SH4DER_HISCORE_LCD_H / 8)   /* the picture as it is sent */
#define SH4DER_HISCORE_SEND_S    1.0f    /* seconds between two pictures sent to one card, at least */
#define SH4DER_HISCORE_CHECK_S   0.2f    /* seconds between two looks at whether a card's picture changed */

/* where the table is kept: the outcome of the last load or save */
enum { SH4DER_HISCORE_OK, SH4DER_HISCORE_NO_CARD, SH4DER_HISCORE_FULL, SH4DER_HISCORE_FAILED };

typedef struct sh4der_hiscore_row {
    char initials[3];                       /* A to Z or a space; not a string */
    uint8_t extra[SH4DER_HISCORE_EXTRA];    /* the game's */
    uint32_t score;
} sh4der_hiscore_row_t;

typedef struct sh4der_hiscore {
    sh4der_hiscore_row_t row[SH4DER_HISCORE_ROWS_MAX];   /* best first; rows past count are zero */
    uint8_t rows;                           /* the table's size, 1 .. SH4DER_HISCORE_ROWS_MAX */
    uint8_t count;                          /* rows in use */
    int status;                             /* SH4DER_HISCORE_OK, _NO_CARD, _FULL or _FAILED */
} sh4der_hiscore_t;

/* What the card's file list shows for the game, and the mark of its data. The strings are the caller's and must
   outlive the calls. */
typedef struct sh4der_hiscore_file {
    const char *name;                       /* the file's name on the card, 12 characters at most */
    const char *desc_short;                 /* 16 characters at most */
    const char *desc_long;                  /* 32 characters at most */
    const char *app_id;                     /* 16 characters at most */
    char magic[4];                          /* the first four bytes of the data: the game and its version */
    const uint16_t *icon_pal;               /* 16 colours, ARGB4444 */
    const uint8_t *icon;                    /* 32 x 32, 512 bytes, as sh4der_hiscore_icon_pack makes it */
} sh4der_hiscore_file_t;

/* ---- the table ------------------------------------------------------------------------------------------------- */

/* An empty table of `rows` rows (held to 1 .. SH4DER_HISCORE_ROWS_MAX); the status is kept. */
static inline void sh4der_hiscore_init(sh4der_hiscore_t *t, unsigned rows) {
    const int status = t->status;

    KSMA_ZERO_OBJECT(t);
    t->rows = (uint8_t)(rows < 1u ? 1u : rows > SH4DER_HISCORE_ROWS_MAX ? SH4DER_HISCORE_ROWS_MAX : rows);
    t->status = status;
}

/* The row a score would take, 0 for the best, or -1 when it does not enter the table. A score of 0 never enters; a
   score equal to a row's goes under it. */
static inline int sh4der_hiscore_rank(const sh4der_hiscore_t *t, uint32_t score) {
    unsigned i;

    if (!score) return -1;
    for (i = 0; i < t->count; i++) if (score > t->row[i].score) return (int)i;
    return t->count < t->rows ? (int)t->count : -1;
}

/* The score into its row; the rows under it move down and the last falls off a full table. extra: the game's
   SH4DER_HISCORE_EXTRA bytes, or NULL for zeros. Returns the row, or -1 when the score does not enter. */
static inline int sh4der_hiscore_insert(sh4der_hiscore_t *t, const char initials[3], uint32_t score, const uint8_t *extra) {
    const int r = sh4der_hiscore_rank(t, score);
    unsigned i;

    if (r < 0) return -1;
    for (i = t->rows - 1u; i > (unsigned)r; i--) t->row[i] = t->row[i - 1u];
    KSMA_ZERO_OBJECT(&t->row[r]);
    shz_memcpy(t->row[r].initials, initials, 3u);
    if (extra) shz_memcpy(t->row[r].extra, extra, SH4DER_HISCORE_EXTRA);
    t->row[r].score = score;
    if (t->count < t->rows) t->count++;
    return r;
}

/* ---- the table as the file's data ------------------------------------------------------------------------------ */

/* CRC32 in the reflected 0xEDB88320 form (the one zip uses), bit by bit: a table is 132 bytes at most. */
static inline uint32_t sh4der_hiscore_crc32(const uint8_t *p, unsigned n) {
    uint32_t c = 0xffffffffu;
    unsigned i, k;

    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8u; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static inline void sh4der_hiscore_put32_(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static inline uint32_t sh4der_hiscore_get32_(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* The bytes a table of this size takes in the file. */
static inline unsigned sh4der_hiscore_data_len(const sh4der_hiscore_t *t) {
    return SH4DER_HISCORE_HEAD + t->rows * SH4DER_HISCORE_ROW;
}

/* The table into `out` (SH4DER_HISCORE_DATA_MAX bytes of room); returns the bytes written. */
static inline unsigned sh4der_hiscore_encode(const sh4der_hiscore_t *t, const char magic[4], uint8_t *out) {
    const unsigned len = sh4der_hiscore_data_len(t), n = t->count <= t->rows ? t->count : t->rows;
    unsigned i;

    ksma_zero_bytes(out, len);
    shz_memcpy(out, magic, 4u);
    out[4] = (uint8_t)n;
    for (i = 0; i < n; i++) {
        uint8_t *r = out + SH4DER_HISCORE_HEAD + i * SH4DER_HISCORE_ROW;

        shz_memcpy(r, t->row[i].initials, 3u);
        r[3] = t->row[i].extra[0];
        sh4der_hiscore_put32_(r + 4, t->row[i].score);
        shz_memcpy(r + 8, t->row[i].extra + 1, SH4DER_HISCORE_EXTRA - 1u);
    }
    sh4der_hiscore_put32_(out + 8, sh4der_hiscore_crc32(out + SH4DER_HISCORE_HEAD, t->rows * SH4DER_HISCORE_ROW));
    return len;
}

/* The file's data into the table, which keeps its size and status. Returns 1, or 0 with the table untouched when the
   data is too short for a table of this size, the magic is another's, the count is past the size, the head's spare
   bytes are not zero, the checksum is wrong, a row past the count is not zero or a row's initials are not letters. */
static inline int sh4der_hiscore_decode(sh4der_hiscore_t *t, const char magic[4], const uint8_t *d, unsigned len) {
    sh4der_hiscore_t got;
    unsigned i, k, n;

    if (len < sh4der_hiscore_data_len(t) || memcmp(d, magic, 4u) != 0) return 0;
    n = d[4];
    if (n > t->rows || d[5] || d[6] || d[7]) return 0;
    if (sh4der_hiscore_get32_(d + 8) != sh4der_hiscore_crc32(d + SH4DER_HISCORE_HEAD, t->rows * SH4DER_HISCORE_ROW)) return 0;
    for (i = SH4DER_HISCORE_HEAD + n * SH4DER_HISCORE_ROW; i < sh4der_hiscore_data_len(t); i++) if (d[i]) return 0;
    KSMA_ZERO_OBJECT(&got);
    for (i = 0; i < n; i++) {
        const uint8_t *r = d + SH4DER_HISCORE_HEAD + i * SH4DER_HISCORE_ROW;

        for (k = 0; k < 3u; k++) {
            if (!((r[k] >= 'A' && r[k] <= 'Z') || r[k] == ' ')) return 0;
            got.row[i].initials[k] = (char)r[k];
        }
        got.row[i].extra[0] = r[3];
        got.row[i].score = sh4der_hiscore_get32_(r + 4);
        shz_memcpy(got.row[i].extra + 1, r + 8, SH4DER_HISCORE_EXTRA - 1u);
    }
    got.rows = t->rows;
    got.count = (uint8_t)n;
    got.status = t->status;
    *t = got;
    return 1;
}

/* An icon for the card's file list from 32 rows of 32 hexadecimal digits (0-9, a-f), each a palette index, row 0
   the top: 512 bytes, two pixels per byte, the left pixel in the high four bits. */
static inline void sh4der_hiscore_icon_pack(const char *const rows[32], uint8_t out[512]) {
    unsigned x, y;

    for (y = 0; y < 32u; y++)
        for (x = 0; x < 32u; x += 2u) {
            const char a = rows[y][x], b = rows[y][x + 1u];
            const unsigned hi = (unsigned)(a <= '9' ? a - '0' : a - 'a' + 10);
            const unsigned lo = (unsigned)(b <= '9' ? b - '0' : b - 'a' + 10);

            out[y * 16u + x / 2u] = (uint8_t)((hi << 4) | lo);
        }
}

/* ---- a picture for the card's screen: SH4DER_HISCORE_LCD_W x _LCD_H bytes, one per pixel, 0 off ------------------ */

static inline void sh4der_hiscore_lcd_clear(uint8_t *pix) {
    ksma_zero_bytes(pix, (size_t)(SH4DER_HISCORE_LCD_W * SH4DER_HISCORE_LCD_H));
}

/* One pixel on; a place off the screen is ignored. */
static inline void sh4der_hiscore_lcd_dot(uint8_t *pix, int x, int y) {
    if (x >= 0 && x < SH4DER_HISCORE_LCD_W && y >= 0 && y < SH4DER_HISCORE_LCD_H) pix[y * SH4DER_HISCORE_LCD_W + x] = 1u;
}

/* A letter of the 4 x 5 font: five rows of four bits, the top row in the high bits, the left pixel the highest of
   its row. Digits, A to Z (small letters show as capitals, but 'x' is a small cross), - : . ! ? _ ; 0 for the rest. */
static inline uint32_t sh4der_hiscore_glyph(char c) {
    static const struct { char c; uint32_t rows; } font[] = {
        { '0', 0x69996u }, { '1', 0x4c44eu }, { '2', 0xe168fu }, { '3', 0xe161eu }, { '4', 0x99f11u }, { '5', 0xf8e1eu },
        { '6', 0x68e96u }, { '7', 0xf1244u }, { '8', 0x69696u }, { '9', 0x69716u }, { 'A', 0x69f99u }, { 'B', 0xe9e9eu },
        { 'C', 0x78887u }, { 'D', 0xe999eu }, { 'E', 0xf8e8fu }, { 'F', 0xf8e88u }, { 'G', 0x78b97u }, { 'H', 0x99f99u },
        { 'I', 0xe444eu }, { 'J', 0x31196u }, { 'K', 0x9aca9u }, { 'L', 0x8888fu }, { 'M', 0x9ff99u }, { 'N', 0x9db99u },
        { 'O', 0x69996u }, { 'P', 0xe9e88u }, { 'Q', 0x699a5u }, { 'R', 0xe9ea9u }, { 'S', 0x7861eu }, { 'T', 0xe4444u },
        { 'U', 0x99996u }, { 'V', 0x99966u }, { 'W', 0x99ff9u }, { 'X', 0x99699u }, { 'Y', 0xaa444u }, { 'Z', 0xf168fu },
        { '-', 0x00e00u }, { ':', 0x04040u }, { '.', 0x00004u }, { '!', 0x44404u }, { '?', 0xe1604u }, { 'x', 0x09669u },
        { '_', 0x0000fu },
    };
    unsigned i;

    if (c >= 'a' && c <= 'z' && c != 'x') c = (char)(c - 'a' + 'A');
    for (i = 0; i < sizeof font / sizeof font[0]; i++) if (font[i].c == c) return font[i].rows;
    return 0u;
}

/* The width in pixels of a line of text at a whole-number scale: 5 pixels per letter, less the last gap. */
static inline int sh4der_hiscore_lcd_text_w(const char *s, int scale) {
    const int n = (int)strlen(s);

    return n ? (n * 5 - 1) * scale : 0;
}

/* Text with its top left corner at (x, y). */
static inline void sh4der_hiscore_lcd_text(uint8_t *pix, int x, int y, const char *s, int scale) {
    for (; *s; s++, x += 5 * scale) {
        const uint32_t g = sh4der_hiscore_glyph(*s);
        int r, c, i, j;

        for (r = 0; r < 5; r++)
            for (c = 0; c < 4; c++)
                if (g & (1u << (19 - (r * 4 + c))))
                    for (j = 0; j < scale; j++)
                        for (i = 0; i < scale; i++) sh4der_hiscore_lcd_dot(pix, x + c * scale + i, y + r * scale + j);
    }
}

/* Text centred on the screen's width. */
static inline void sh4der_hiscore_lcd_text_mid(uint8_t *pix, int y, const char *s, int scale) {
    sh4der_hiscore_lcd_text(pix, (SH4DER_HISCORE_LCD_W - sh4der_hiscore_lcd_text_w(s, scale)) / 2, y, s, scale);
}

/* A number as text into s (8 bytes of room): at most 7 digits, a larger number shows as 9999999. */
static inline void sh4der_hiscore_number(char *s, uint32_t v) {
    char t[8];
    int n = 0;

    if (v > 9999999u) v = 9999999u;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *s++ = t[--n];
    *s = 0;
}

/* The table's first five rows as "AAA 123456", the score right-aligned in six places (a larger one shows as
   999999). An empty table draws nothing. */
static inline void sh4der_hiscore_lcd_table(uint8_t *pix, const sh4der_hiscore_t *t) {
    unsigned i;

    for (i = 0; i < t->count && i < 5u; i++) {
        char s[12], num[8];
        int k, n;

        shz_memcpy(s, t->row[i].initials, 3u);
        sh4der_hiscore_number(num, t->row[i].score > 999999u ? 999999u : t->row[i].score);
        n = (int)strlen(num);
        for (k = 3; k < 9 - n; k++) s[k] = ' ';
        shz_memcpy(s + 9 - n, num, (size_t)n + 1u);
        sh4der_hiscore_lcd_text(pix, 2, 1 + (int)i * 6, s, 1);
    }
}

/* The picture as the card wants it (SH4DER_HISCORE_LCD_BYTES): 6 bytes per row, the first byte the bottom right
   corner of the screen as a person sees it, the highest bit of a byte the rightmost of its eight. */
static inline void sh4der_hiscore_lcd_pack(const uint8_t *pix, uint8_t *out) {
    int x, y;

    ksma_zero_bytes(out, (size_t)SH4DER_HISCORE_LCD_BYTES);
    for (y = 0; y < SH4DER_HISCORE_LCD_H; y++)
        for (x = 0; x < SH4DER_HISCORE_LCD_W; x++)
            if (pix[y * SH4DER_HISCORE_LCD_W + x]) {
                const int rx = SH4DER_HISCORE_LCD_W - 1 - x, ry = SH4DER_HISCORE_LCD_H - 1 - y;

                out[ry * (SH4DER_HISCORE_LCD_W / 8) + rx / 8] |= (uint8_t)(0x80u >> (rx & 7));
            }
}

/* ---- the memory card (src/sh4der_hiscore.c, Dreamcast only) ------------------------------------------------------ */

#ifdef _arch_dreamcast

/* The caller's drawing of the picture for the card plugged into the pad in `port` (0 to 3): fill pix, which arrives
   cleared. */
typedef void (*sh4der_hiscore_lcd_fn)(unsigned port, uint8_t *pix, void *user);

/* sh4der_hiscore_load: the table from the first memory card. Call sh4der_hiscore_init first: the size is the
     table's. No file, a damaged file or another game's gives an empty table. Sets and returns table->status: _OK,
     _NO_CARD, or _FULL when there is no file yet and no room for one.
   sh4der_hiscore_save: writes the table over the game's file, or as a new one. The frame stalls while the card is
     written. Sets and returns table->status.
   sh4der_hiscore_screens: once per drawn frame. For each card with a screen, in either slot of each pad, it asks
     `draw` for that pad's picture and sends it when it differs from what the card shows, at most once per
     SH4DER_HISCORE_SEND_S; a card plugged in during the game gets its picture at once. It never waits for a card. */
int  sh4der_hiscore_load(sh4der_hiscore_t *table, const sh4der_hiscore_file_t *file);
int  sh4der_hiscore_save(sh4der_hiscore_t *table, const sh4der_hiscore_file_t *file);
void sh4der_hiscore_screens(sh4der_hiscore_lcd_fn draw, void *user, float now_s);

#endif

#endif
