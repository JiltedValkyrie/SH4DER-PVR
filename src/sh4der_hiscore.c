/* SH4DER-PVR: the high-score table's file on the memory card, and the cards' small screens

   src/sh4der_hiscore.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   The Dreamcast part of include/sh4der_hiscore.h, through KallistiOS's memory card calls. The file is a VMU package:
   a 128-byte header with the game's descriptions, one 32 x 32 icon in 16 colours (512 bytes), then the table's data
   as sh4der_hiscore_encode writes it. The card used is the first one KallistiOS finds
   (maple_enum_type(0, MAPLE_FUNC_MEMCARD)); with several plugged in, that one is always used.

   Loading checks the package header's sizes against the file before KallistiOS parses it, lets KallistiOS check the
   package's own CRC, and then checks the table's data (sh4der_hiscore_decode).

   Maturity: wiki/features.md */

#ifdef _arch_dreamcast

#include <kos.h>
#include <dc/maple.h>
#include <dc/maple/vmu.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include <stdlib.h>
#include <string.h>
#include "sh4der_hiscore.h"
#include <ksma_fill.h>

#define HISCORE_BLOCK 512u      /* bytes per block of the card */

/* the package header's sizes against the file, before vmu_pkg_parse reads past them: the file must hold the header,
   its icons and the data it claims, with no eyecatch (a file with one is not a score file) */
static int pkg_fits(const uint8_t *buf, int size) {
    const vmu_hdr_t *h = (const vmu_hdr_t *)(const void *)buf;

    if (size < (int)sizeof(vmu_hdr_t)) return 0;
    if (h->eyecatch_type != VMUPKG_EC_NONE || h->icon_cnt > 3u) return 0;
    if (h->data_len > SH4DER_HISCORE_DATA_MAX) return 0;
    return (uint32_t)sizeof(vmu_hdr_t) + 512u * h->icon_cnt + h->data_len <= (uint32_t)size;
}

/* 1 when the card already holds the file (its blocks are freed by the overwrite) */
static int file_there(maple_device_t *dev, const char *name) {
    vmu_dir_t *dir = NULL;
    int n = 0, i, found = 0;

    if (vmufs_readdir(dev, &dir, &n) < 0 || !dir) return 0;
    for (i = 0; i < n; i++)
        if (dir[i].filetype != 0u && !strncmp(dir[i].filename, name, 12u)) found = 1;
    free(dir);
    return found;
}

int sh4der_hiscore_load(sh4der_hiscore_t *table, const sh4der_hiscore_file_t *file) {
    maple_device_t *dev;
    vmu_pkg_t pkg;
    void *buf = NULL;
    int size = 0;

    sh4der_hiscore_init(table, table->rows);
    dev = maple_enum_type(0, MAPLE_FUNC_MEMCARD);
    if (!dev) return table->status = SH4DER_HISCORE_NO_CARD;
    table->status = SH4DER_HISCORE_OK;
    if (vmufs_read(dev, file->name, &buf, &size) < 0 || !buf) {
        const unsigned need = (unsigned)sizeof(vmu_hdr_t) + 512u + sh4der_hiscore_data_len(table);

        if (vmufs_free_blocks(dev) < (int)((need + HISCORE_BLOCK - 1u) / HISCORE_BLOCK)) table->status = SH4DER_HISCORE_FULL;
        return table->status;
    }
    KSMA_ZERO_OBJECT(&pkg);
    if (pkg_fits(buf, size) && vmu_pkg_parse(buf, (size_t)size, &pkg) == 0 && pkg.data && pkg.data_len >= 0)
        sh4der_hiscore_decode(table, file->magic, pkg.data, (unsigned)pkg.data_len);
    free(buf);
    return table->status;
}

int sh4der_hiscore_save(sh4der_hiscore_t *table, const sh4der_hiscore_file_t *file) {
    uint8_t data[SH4DER_HISCORE_DATA_MAX];
    maple_device_t *dev;
    vmu_pkg_t pkg;
    uint8_t *out = NULL;
    int out_size = 0, blocks, rc;

    dev = maple_enum_type(0, MAPLE_FUNC_MEMCARD);
    if (!dev) return table->status = SH4DER_HISCORE_NO_CARD;

    KSMA_ZERO_OBJECT(&pkg);
    strncpy(pkg.desc_short, file->desc_short, sizeof pkg.desc_short - 1u);
    strncpy(pkg.desc_long, file->desc_long, sizeof pkg.desc_long - 1u);
    strncpy(pkg.app_id, file->app_id, sizeof pkg.app_id - 1u);
    pkg.icon_cnt = 1;
    pkg.icon_anim_speed = 0;
    pkg.eyecatch_type = VMUPKG_EC_NONE;
    shz_memcpy2(pkg.icon_pal, file->icon_pal, sizeof pkg.icon_pal);
    pkg.icon_data = (uint8_t *)file->icon;
    pkg.eyecatch_data = NULL;
    pkg.data_len = (int)sh4der_hiscore_encode(table, file->magic, data);
    pkg.data = data;
    if (vmu_pkg_build(&pkg, &out, &out_size) < 0 || !out) return table->status = SH4DER_HISCORE_FAILED;

    blocks = (out_size + (int)HISCORE_BLOCK - 1) / (int)HISCORE_BLOCK;
    if (vmufs_free_blocks(dev) < blocks && !file_there(dev, file->name)) {
        free(out);
        return table->status = SH4DER_HISCORE_FULL;
    }
    rc = vmufs_write(dev, file->name, out, out_size, VMUFS_OVERWRITE);
    free(out);
    return table->status = rc < 0 ? SH4DER_HISCORE_FAILED : SH4DER_HISCORE_OK;
}

/* one card slot: ports A to D, the pad's two slots */
typedef struct hiscore_screen {
    maple_device_t *dev;                        /* the card in this slot last frame, or NULL */
    uint8_t shown[SH4DER_HISCORE_LCD_BYTES];    /* what it shows, as sent */
    float sent_s;                               /* when the last picture was sent */
    float checked_s;                            /* when the picture was last drawn to see whether it changed */
    int fresh;                                  /* 1: plugged in since the last send; send now, whatever it shows */
} hiscore_screen_t;

void sh4der_hiscore_screens(sh4der_hiscore_lcd_fn draw, void *user, float now_s) {
    static hiscore_screen_t screens[MAPLE_PORT_COUNT][2];
    static uint8_t pix[SH4DER_HISCORE_LCD_W * SH4DER_HISCORE_LCD_H];
    static uint8_t raw[SH4DER_HISCORE_LCD_BYTES] __attribute__((aligned(4)));
    unsigned port, unit;

    for (port = 0; port < MAPLE_PORT_COUNT; port++)
        for (unit = 0; unit < 2u; unit++) {
            hiscore_screen_t *v = &screens[port][unit];
            maple_device_t *dev = maple_enum_dev((int)port, (int)unit + 1);

            if (!dev || !(dev->info.functions & MAPLE_FUNC_LCD)) { v->dev = NULL; continue; }
            if (dev != v->dev) { v->dev = dev; v->fresh = 1; }
            if (!v->fresh && (now_s - v->sent_s < SH4DER_HISCORE_SEND_S || now_s - v->checked_s < SH4DER_HISCORE_CHECK_S)) continue;
            v->checked_s = now_s;
            sh4der_hiscore_lcd_clear(pix);
            draw(port, pix, user);
            sh4der_hiscore_lcd_pack(pix, raw);
            if (!v->fresh && !memcmp(raw, v->shown, sizeof raw)) continue;
            if (vmu_draw_lcd(dev, raw) != MAPLE_EOK) continue;     /* busy: tried again next frame */
            shz_memcpy(v->shown, raw, sizeof raw);
            v->sent_s = now_s;
            v->fresh = 0;
        }
}

#endif /* _arch_dreamcast */
