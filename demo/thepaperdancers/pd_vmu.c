/* The Paper Dancers: the high-score table on the memory card, and the VMU screens

   demo/thepaperdancers/pd_vmu.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   THE SAVED TABLE. The top five squadron scores live in one file, PAPERDANCERS, on the first memory card KallistiOS
   finds (maple_enum_type(0, MAPLE_FUNC_MEMCARD)); with several cards plugged in, that one is always used. The file is a
   VMU package, the format the console's own file list reads: a 128-byte header with a short description
   ("PAPER DANCERS"), a long one ("The Paper Dancers high scores") and the application ID, then one 32 x 32 icon of a
   paper plane in 16 colours (512 bytes), then the game's 72 bytes:

     head, 12 bytes    the magic "PDH1" (it is also the version), the number of rows in use, a flags byte (0), two pad
                       bytes, and a CRC32 of the five rows (little-endian)
     five rows, 12 bytes each   three initials, the players (1 to 4), the score (4 bytes, little-endian), the levels
                       cleared, three pad bytes. Rows past the count are zero.

   Every field is written and read one at a time, never as a struct, so the layout does not depend on the compiler. The
   whole file is 712 bytes: 2 blocks of the card.

   Loading (pd_scores_load, at boot) reads the file, checks the package header's sizes against the file before KallistiOS
   parses it, lets KallistiOS check the package's own CRC (vmu_pkg_parse), and then checks the game's data: its length,
   the magic, the count, the CRC32 of the rows, and that each row in use has letters for initials and 1 to 4 players. Any
   failure gives an empty table, and the next save writes a good file over the damaged one.

   Saving (pd_scores_save) is called only after the initials, on a still screen: the card is written block by block and
   the frame stalls while it is. A new file needs 2 free blocks; a card without them leaves the table in memory, and so
   does a console with no card. table->status says which (PD_SAVE_*), for the title's line.

   THE VMU SCREENS. Every VMU plugged into a pad (either slot of ports A to D) shows a 48 x 32 one-bit picture, in a
   4 x 5 pixel font of our own:
     during a run         the pad's player: its player number, its own points (twice the size) and the squadron's
                          lives as little planes; a pad that flies no plane shows PRESS START TO JOIN
     entering initials    NEW HIGH, the three letters with a bar under the one being changed, and the score
     anything else        the high-score table, five rows of "AAA 12345", or the game's name while the table is empty
   A picture is drawn and sent only when that VMU's last send is a second old or more, and only when it differs from what
   the VMU already shows; an unchanged picture is looked at again five times per second. A VMU plugged in during the game
   gets its picture at once. vmu_draw_lcd queues the picture and does not wait for the card. */

#include <kos.h>
#include <dc/maple.h>
#include <dc/maple/vmu.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include <stdlib.h>
#include <string.h>
#include "pd.h"

#define PD_VMU_FILE      "PAPERDANCERS"                   /* 12 characters, the most a VMU file name holds */
#define PD_VMU_SHORT     "PAPER DANCERS"                  /* the file list's short description: 16 characters at most */
#define PD_VMU_LONG      "The Paper Dancers high scores"  /* 32 characters at most */
#define PD_VMU_APP       "PAPERDANCERS"                   /* 16 characters at most */
#define PD_VMU_HEAD      12u                              /* the head of the game's data, bytes */
#define PD_VMU_ROW       12u                              /* one row, bytes */
#define PD_VMU_DATA      (PD_VMU_HEAD + PD_SCORES_ROWS * PD_VMU_ROW)   /* 72 */
#define PD_VMU_DATA_MAX  512u                             /* a longer data part is not ours */
#define PD_VMU_BLOCK     512u                             /* bytes per block of the card */
#define PD_VMU_SEND_S    1.0f                             /* seconds between two pictures sent to one VMU, at least */
#define PD_VMU_CHECK_S   0.2f                             /* seconds between two looks at whether a picture changed */

/* ---- the icon: a paper plane with the four players' streaks behind it ------------------------------------------- */

/* palette ARGB4444, alpha nibble 0xf: opaque */
static const uint16_t vmu_icon_pal[16] = {
    0xf125, 0xf237, 0xf349, 0xf45b,     /* the night sky, dark at the top */
    0xf012,                             /* the outline */
    0xfffe, 0xfddb, 0xfa98,             /* the paper: lit, in shade, the fold underneath */
    0xff36, 0xf2df, 0xffd3, 0xf7f4,     /* the four players' paints */
    0xffff, 0xf000, 0xf000, 0xf000,     /* white stars; three unused */
};

/* one hexadecimal digit per pixel, a palette index; row 0 is the top */
static const char vmu_icon_rows[32][33] = {
    "00000000000000000000000000000000",
    "00000000000000000000000000000000",
    "00000000000000000000000000004440",
    "000c0000000000000000000004444540",
    "00000000000000000000004444556440",
    "00000000000000000004444555564400",
    "00000000c00000004444555555644000",
    "00000000000004444555555556440000",
    "11111111114444555555555566411111",
    "11111114444555555555555664411111",
    "11114444555555555555556644111111",
    "14444555555555555555566441111111",
    "14555555555555555556666411111111",
    "14444455555555555566664411111111",
    "11188444455555555666644111111111",
    "11888119444455556666441111111111",
    "28822299922444466666422222222222",
    "88222999222224477664422222222222",
    "22229992222224777774222222222222",
    "22299922aa2244777744222222222222",
    "2299222aaa2246777442222222222222",
    "229222aaa22246774422222222222222",
    "22222aaa22b447744222222222222222",
    "2222aa222bb467442222222222222222",
    "333aa333bbb466433333333c33333333",
    "3333333bbb4474433333333333333333",
    "333333bb334644333333333333333333",
    "33333bb3344443333333333333c33333",
    "33333b33346433333333333333333333",
    "33333333344433333333333333333333",
    "33333333333333333333333333333333",
    "33333333333333333333333333333333",
};

/* the icon as the package wants it: 32 rows of 16 bytes, two pixels per byte, the left pixel in the high nibble */
static void icon_pack(uint8_t out[512]) {
    unsigned x, y;

    for (y = 0; y < 32u; y++)
        for (x = 0; x < 32u; x += 2u) {
            const char a = vmu_icon_rows[y][x], b = vmu_icon_rows[y][x + 1u];
            const unsigned hi = (unsigned)(a <= '9' ? a - '0' : a - 'a' + 10);
            const unsigned lo = (unsigned)(b <= '9' ? b - '0' : b - 'a' + 10);

            out[y * 16u + x / 2u] = (uint8_t)((hi << 4) | lo);
        }
}

/* ---- the game's data ------------------------------------------------------------------------------------------------ */

/* CRC32 (the reflected 0xEDB88320 form, the one zip uses), bit by bit: 60 bytes, twice per session at most */
static uint32_t crc32_of(const uint8_t *p, unsigned n) {
    uint32_t c = 0xffffffffu;
    unsigned i, k;

    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8u; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* the table into the 72 bytes of the file, field by field */
static void table_write(const pd_scores_t *t, uint8_t d[PD_VMU_DATA]) {
    const unsigned n = t->count <= PD_SCORES_ROWS ? t->count : PD_SCORES_ROWS;
    unsigned i;

    memset(d, 0, PD_VMU_DATA);
    memcpy(d, "PDH1", 4u);
    d[4] = (uint8_t)n;
    for (i = 0; i < n; i++) {
        uint8_t *r = d + PD_VMU_HEAD + i * PD_VMU_ROW;

        r[0] = (uint8_t)t->row[i].initials[0];
        r[1] = (uint8_t)t->row[i].initials[1];
        r[2] = (uint8_t)t->row[i].initials[2];
        r[3] = t->row[i].players;
        put32(r + 4, t->row[i].score);
        r[8] = t->row[i].levels;
    }
    put32(d + 8, crc32_of(d + PD_VMU_HEAD, PD_SCORES_ROWS * PD_VMU_ROW));
}

/* the 72 bytes into the table; 0 (and the table untouched) when anything is wrong */
static int table_read(pd_scores_t *t, const uint8_t *d, unsigned len) {
    pd_scores_t got;
    unsigned i, n;

    if (len < PD_VMU_DATA || len > PD_VMU_DATA_MAX || memcmp(d, "PDH1", 4u) != 0) return 0;
    n = d[4];
    if (n > PD_SCORES_ROWS) return 0;
    if (get32(d + 8) != crc32_of(d + PD_VMU_HEAD, PD_SCORES_ROWS * PD_VMU_ROW)) return 0;
    memset(&got, 0, sizeof got);
    for (i = 0; i < n; i++) {
        const uint8_t *r = d + PD_VMU_HEAD + i * PD_VMU_ROW;
        unsigned k;

        for (k = 0; k < 3u; k++) {
            if (!((r[k] >= 'A' && r[k] <= 'Z') || r[k] == ' ')) return 0;
            got.row[i].initials[k] = (char)r[k];
        }
        if (r[3] < 1u || r[3] > PD_PLAYERS) return 0;
        got.row[i].players = r[3];
        got.row[i].score = get32(r + 4);
        got.row[i].levels = r[8];
    }
    got.count = (uint8_t)n;
    got.status = t->status;
    *t = got;
    return 1;
}

/* the package header's sizes against the file, before vmu_pkg_parse reads past them: the file must hold the header, its
   icons and the data it claims, with no eyecatch (a file with one is not ours) */
static int pkg_fits(const uint8_t *buf, int size) {
    const vmu_hdr_t *h = (const vmu_hdr_t *)(const void *)buf;

    if (size < (int)sizeof(vmu_hdr_t)) return 0;
    if (h->eyecatch_type != VMUPKG_EC_NONE || h->icon_cnt > 3u) return 0;
    if (h->data_len > PD_VMU_DATA_MAX) return 0;
    return (uint32_t)sizeof(vmu_hdr_t) + 512u * h->icon_cnt + h->data_len <= (uint32_t)size;
}

/* 1 when the card already holds our file (its blocks are freed by the overwrite) */
static int file_there(maple_device_t *dev) {
    vmu_dir_t *dir = NULL;
    int n = 0, i, found = 0;

    if (vmufs_readdir(dev, &dir, &n) < 0 || !dir) return 0;
    for (i = 0; i < n; i++)
        if (dir[i].filetype != 0u && !memcmp(dir[i].filename, PD_VMU_FILE, 12u)) found = 1;
    free(dir);
    return found;
}

void pd_scores_load(pd_scores_t *table) {
    maple_device_t *dev;
    vmu_pkg_t pkg;
    void *buf = NULL;
    int size = 0;

    memset(table, 0, sizeof *table);
    dev = maple_enum_type(0, MAPLE_FUNC_MEMCARD);
    if (!dev) { table->status = PD_SAVE_NO_VMU; return; }
    table->status = PD_SAVE_OK;
    if (vmufs_read(dev, PD_VMU_FILE, &buf, &size) < 0 || !buf) {
        const int free_blocks = vmufs_free_blocks(dev);   /* no file yet: will a save find room? */

        if (free_blocks < (int)((sizeof(vmu_hdr_t) + 512u + PD_VMU_DATA + PD_VMU_BLOCK - 1u) / PD_VMU_BLOCK))
            table->status = PD_SAVE_FULL;
        return;
    }
    memset(&pkg, 0, sizeof pkg);
    if (pkg_fits(buf, size) && vmu_pkg_parse(buf, (size_t)size, &pkg) == 0 && pkg.data && pkg.data_len >= 0 &&
        !table_read(table, pkg.data, (unsigned)pkg.data_len))
        printf("paperdancers: the saved table is damaged; starting with an empty one\n");
    free(buf);
}

int pd_scores_save(pd_scores_t *table) {
    static uint8_t icon[512];
    uint8_t data[PD_VMU_DATA];
    maple_device_t *dev;
    vmu_pkg_t pkg;
    uint8_t *out = NULL;
    int out_size = 0, blocks, free_blocks, rc;

    dev = maple_enum_type(0, MAPLE_FUNC_MEMCARD);
    if (!dev) return table->status = PD_SAVE_NO_VMU;

    table_write(table, data);
    icon_pack(icon);
    memset(&pkg, 0, sizeof pkg);
    strcpy(pkg.desc_short, PD_VMU_SHORT);
    strcpy(pkg.desc_long, PD_VMU_LONG);
    strcpy(pkg.app_id, PD_VMU_APP);
    pkg.icon_cnt = 1;
    pkg.icon_anim_speed = 0;
    pkg.eyecatch_type = VMUPKG_EC_NONE;
    memcpy(pkg.icon_pal, vmu_icon_pal, sizeof pkg.icon_pal);
    pkg.icon_data = icon;
    pkg.eyecatch_data = NULL;
    pkg.data_len = (int)PD_VMU_DATA;
    pkg.data = data;
    if (vmu_pkg_build(&pkg, &out, &out_size) < 0 || !out) return table->status = PD_SAVE_FAILED;

    blocks = (out_size + (int)PD_VMU_BLOCK - 1) / (int)PD_VMU_BLOCK;
    free_blocks = vmufs_free_blocks(dev);
    if (free_blocks < blocks && !file_there(dev)) { free(out); return table->status = PD_SAVE_FULL; }
    rc = vmufs_write(dev, PD_VMU_FILE, out, out_size, VMUFS_OVERWRITE);
    free(out);
    return table->status = rc < 0 ? PD_SAVE_FAILED : PD_SAVE_OK;
}

int pd_scores_rank(const pd_scores_t *table, uint32_t score) {
    unsigned i;

    if (!score) return -1;
    for (i = 0; i < table->count; i++) if (score > table->row[i].score) return (int)i;
    return table->count < PD_SCORES_ROWS ? (int)table->count : -1;
}

int pd_scores_insert(pd_scores_t *table, const char initials[3], uint32_t score, unsigned players, unsigned levels) {
    const int r = pd_scores_rank(table, score);
    unsigned i;

    if (r < 0) return -1;
    for (i = PD_SCORES_ROWS - 1u; i > (unsigned)r; i--) table->row[i] = table->row[i - 1u];
    memcpy(table->row[r].initials, initials, 3u);
    table->row[r].players = (uint8_t)(players < 1u ? 1u : players > PD_PLAYERS ? PD_PLAYERS : players);
    table->row[r].score = score;
    table->row[r].levels = (uint8_t)levels;
    if (table->count < PD_SCORES_ROWS) table->count++;
    return r;
}

/* ---- the VMU screens -------------------------------------------------------------------------------------------- */

#define LCD_W 48
#define LCD_H 32

/* the 4 x 5 font: five rows of four bits, the top row in the high bits, the left pixel the highest of its row */
static const struct { char c; uint32_t rows; } vmu_font[] = {
    { '0', 0x69996u }, { '1', 0x4c44eu }, { '2', 0xe168fu }, { '3', 0xe161eu }, { '4', 0x99f11u }, { '5', 0xf8e1eu },
    { '6', 0x68e96u }, { '7', 0xf1244u }, { '8', 0x69696u }, { '9', 0x69716u }, { 'A', 0x69f99u }, { 'B', 0xe9e9eu },
    { 'C', 0x78887u }, { 'D', 0xe999eu }, { 'E', 0xf8e8fu }, { 'F', 0xf8e88u }, { 'G', 0x78b97u }, { 'H', 0x99f99u },
    { 'I', 0xe444eu }, { 'J', 0x31196u }, { 'K', 0x9aca9u }, { 'L', 0x8888fu }, { 'M', 0x9ff99u }, { 'N', 0x9db99u },
    { 'O', 0x69996u }, { 'P', 0xe9e88u }, { 'Q', 0x699a5u }, { 'R', 0xe9ea9u }, { 'S', 0x7861eu }, { 'T', 0xe4444u },
    { 'U', 0x99996u }, { 'V', 0x99966u }, { 'W', 0x99ff9u }, { 'X', 0x99699u }, { 'Y', 0xaa444u }, { 'Z', 0xf168fu },
    { '-', 0x00e00u }, { ':', 0x04040u }, { '.', 0x00004u }, { '!', 0x44404u }, { '?', 0xe1604u }, { 'x', 0x09669u },
    { '_', 0x0000fu },
};

/* one VMU slot: ports A to D, the pad's two slots */
typedef struct vmu_screen {
    maple_device_t *dev;                    /* the VMU in this slot last frame, or NULL */
    uint8_t shown[LCD_W * LCD_H / 8];       /* what it shows, as sent */
    float sent_s;                           /* when the last picture was sent */
    float checked_s;                        /* when the picture was last drawn to see whether it changed */
    int fresh;                              /* 1: plugged in since the last send; send now, whatever it shows */
} vmu_screen_t;

static vmu_screen_t screens[MAPLE_PORT_COUNT][2];
static uint8_t lcd[LCD_H][LCD_W];           /* the picture being drawn, one byte per pixel, row 0 the top */

static uint32_t glyph(char c) {
    unsigned i;

    if (c >= 'a' && c <= 'z' && c != 'x') c = (char)(c - 'a' + 'A');
    for (i = 0; i < sizeof vmu_font / sizeof vmu_font[0]; i++) if (vmu_font[i].c == c) return vmu_font[i].rows;
    return 0u;                              /* a space, or a letter the font does not have */
}

static void dot(int x, int y) {
    if (x >= 0 && x < LCD_W && y >= 0 && y < LCD_H) lcd[y][x] = 1u;
}

/* the width of a line of text at a scale: 5 pixels per letter, less the last gap */
static int text_w(const char *s, int scale) {
    const int n = (int)strlen(s);

    return n ? (n * 5 - 1) * scale : 0;
}

static void text(int x, int y, const char *s, int scale) {
    for (; *s; s++, x += 5 * scale) {
        const uint32_t g = glyph(*s);
        int r, c, i, j;

        for (r = 0; r < 5; r++)
            for (c = 0; c < 4; c++)
                if (g & (1u << (19 - (r * 4 + c))))
                    for (j = 0; j < scale; j++) for (i = 0; i < scale; i++) dot(x + c * scale + i, y + r * scale + j);
    }
}

static void text_mid(int y, const char *s, int scale) {
    text((LCD_W - text_w(s, scale)) / 2, y, s, scale);
}

/* a number into s, at most 7 digits (99,999,999 and up show as 9999999) */
static void number(char *s, uint32_t v) {
    char t[8];
    int n = 0;

    if (v > 9999999u) v = 9999999u;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *s++ = t[--n];
    *s = 0;
}

/* a small paper dart pointing right, 7 x 5: one per life */
static void life(int x, int y) {
    static const char *const art[5] = { "#......", "###....", "#######", "###....", "#......" };
    int r, c;

    for (r = 0; r < 5; r++) for (c = 0; c < 7; c++) if (art[r][c] == '#') dot(x + c, y + r);
}

static void draw_lives(int y, int lives) {
    char s[12];

    if (lives <= 0) return;
    if (lives <= 5) {
        const int w = lives * 9 - 2;
        int i;

        for (i = 0; i < lives; i++) life((LCD_W - w) / 2 + i * 9, y);
        return;
    }
    s[0] = 'x';
    number(s + 1, (uint32_t)lives);
    life((LCD_W - 9 - text_w(s, 1)) / 2, y);
    text((LCD_W - 9 - text_w(s, 1)) / 2 + 9, y, s, 1);
}

/* the high-score table, or the game's name while it is empty */
static void draw_table(const pd_scores_t *t) {
    unsigned i;

    if (!t->count) {
        text_mid(2, "THE", 1);
        text_mid(9, "PAPER", 2);
        text_mid(22, "DANCERS", 1);
        return;
    }
    for (i = 0; i < t->count && i < PD_SCORES_ROWS; i++) {
        char s[12], num[8];
        int k, n;

        s[0] = t->row[i].initials[0];
        s[1] = t->row[i].initials[1];
        s[2] = t->row[i].initials[2];
        number(num, t->row[i].score > 999999u ? 999999u : t->row[i].score);
        n = (int)strlen(num);
        for (k = 3; k < 9 - n; k++) s[k] = ' ';    /* the score right-aligned in six places */
        memcpy(s + 9 - n, num, (size_t)n + 1u);
        text(2, 1 + (int)i * 6, s, 1);
    }
}

/* one pad's player during a run */
static void draw_player(const pd_game_t *g, unsigned seat) {
    char s[12];

    memcpy(s, "PLAYER ", 7u);
    s[7] = (char)('1' + seat);
    s[8] = 0;
    text_mid(1, s, 1);
    number(s, g->plane[seat].points);
    text_mid(9, s, strlen(s) <= 5u ? 2 : 1);
    if (g->state == PD_ST_PAUSE) text_mid(25, "PAUSED", 1);
    else if (g->state == PD_ST_OVER && g->lives <= 0) text_mid(25, "GAME OVER", 1);
    else draw_lives(25, g->lives);
}

static void draw_join(void) {
    text_mid(2, "PRESS", 2);
    text_mid(14, "START", 2);
    text_mid(26, "TO JOIN", 1);
}

static void draw_initials(const pd_game_t *g) {
    char s[12];
    unsigned i;

    text_mid(1, "NEW HIGH", 1);
    for (i = 0; i < 3u; i++) {
        const char c = g->entry[i] >= 'A' && g->entry[i] <= 'Z' ? g->entry[i] : '_';

        s[0] = c;
        s[1] = 0;
        text(8 + (int)i * 12, 9, s, 2);
        if (i == g->entry_at) {
            int x;

            for (x = 0; x < 8; x++) { dot(8 + (int)i * 12 + x, 20); dot(8 + (int)i * 12 + x, 21); }
        }
    }
    number(s, g->score);
    text_mid(25, s, 1);
}

/* the picture for the pad in `port` */
static void draw_for(const pd_game_t *g, unsigned port) {
    const int run = !g->attract && (g->state == PD_ST_PLAY || g->state == PD_ST_PAUSE || g->state == PD_ST_GUARD_DOWN ||
                                    g->state == PD_ST_CLEAR || g->state == PD_ST_OVER || g->state == PD_ST_RESULTS);
    unsigned seat;

    memset(lcd, 0, sizeof lcd);
    if (g->state == PD_ST_INITIALS) { draw_initials(g); return; }
    if (run) {
        for (seat = 0; seat < PD_PLAYERS; seat++)
            if (g->plane[seat].pad == (int)port) { draw_player(g, seat); return; }
        if (g->state != PD_ST_RESULTS) { draw_join(); return; }
    }
    draw_table(&g->scores);
}

/* the picture as vmu_draw_lcd wants it: 6 bytes per row, the first byte the bottom-right corner of the screen as a
   person sees it, the highest bit of a byte the rightmost of its eight */
static void lcd_pack(uint8_t out[LCD_W * LCD_H / 8]) {
    int x, y;

    memset(out, 0, LCD_W * LCD_H / 8);
    for (y = 0; y < LCD_H; y++)
        for (x = 0; x < LCD_W; x++)
            if (lcd[y][x]) {
                const int rx = LCD_W - 1 - x, ry = LCD_H - 1 - y;

                out[ry * (LCD_W / 8) + rx / 8] |= (uint8_t)(0x80u >> (rx & 7));
            }
}

void pd_vmu_screens(const pd_game_t *g, float now_s) {
    static uint8_t raw[LCD_W * LCD_H / 8] __attribute__((aligned(4)));
    unsigned port, unit;

    for (port = 0; port < MAPLE_PORT_COUNT; port++)
        for (unit = 0; unit < 2u; unit++) {
            vmu_screen_t *v = &screens[port][unit];
            maple_device_t *dev = maple_enum_dev((int)port, (int)unit + 1);

            if (!dev || !(dev->info.functions & MAPLE_FUNC_LCD)) { v->dev = NULL; continue; }
            if (dev != v->dev) { v->dev = dev; v->fresh = 1; }
            if (!v->fresh && (now_s - v->sent_s < PD_VMU_SEND_S || now_s - v->checked_s < PD_VMU_CHECK_S)) continue;
            v->checked_s = now_s;
            draw_for(g, port);
            lcd_pack(raw);
            if (!v->fresh && !memcmp(raw, v->shown, sizeof raw)) continue;
            if (vmu_draw_lcd(dev, raw) != MAPLE_EOK) continue;     /* busy: tried again next frame */
            memcpy(v->shown, raw, sizeof raw);
            v->sent_s = now_s;
            v->fresh = 0;
        }
}
