/* SH4DER-PVR: open a program's files from the disc, or from the PC while developing.
   tools/netload/sh4der_assetopen.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: KallistiOS (its file calls).
   How to use it: tools/netload/sh4der_assetopen.h. */

#include <stdio.h>
#include <string.h>
#include <kos/fs.h>
#include "sh4der_assetopen.h"

#ifdef SH4DER_ASSET_PC_ROOT
static const char *asset_pc_root = SH4DER_ASSET_PC_ROOT;
#else
static const char *asset_pc_root = NULL;
#endif

static sh4der_asset_source_t asset_last = SH4DER_ASSET_NONE;
static int asset_said_cd = 0;
static int asset_said_pc = 0;

void sh4der_asset_pc_root(const char *root) {
    asset_pc_root = root;
}

sh4der_asset_source_t sh4der_asset_last(void) {
    return asset_last;
}

/* The PC folder a failed read may fall back to, or NULL when there is none. */
static const char *asset_fallback_root(void) {
#ifdef SH4DER_ASSET_DISC_ONLY
    return NULL;
#else
    return asset_pc_root;
#endif
}

/* Records where a file came from, and says so the first time each source is used. */
static void asset_note(sh4der_asset_source_t source, const char *root) {
    asset_last = source;
    if (source == SH4DER_ASSET_CD && !asset_said_cd) {
        asset_said_cd = 1;
        printf("files: reading from the disc (%s)\n", root);
    }
    if (source == SH4DER_ASSET_PC && !asset_said_pc) {
        asset_said_pc = 1;
        printf("files: not on the disc, reading from the PC (%s)\n", root);
    }
}

file_t sh4der_asset_open(const char *path, int mode) {
    char full[SH4DER_ASSET_PATH_MAX];
    const char *pc_root = asset_fallback_root();
    const char *disc = sh4der_asset_disc_part(path);
    file_t f = FILEHND_INVALID;

    if (disc == NULL) {
        asset_last = SH4DER_ASSET_NONE;
        return fs_open(path, mode);
    }
    path = disc;
    if (sh4der_asset_join(full, sizeof full, SH4DER_ASSET_CD_ROOT, path) >= 0) {
        f = fs_open(full, mode);
    }
    if (f != FILEHND_INVALID) {
        asset_note(SH4DER_ASSET_CD, SH4DER_ASSET_CD_ROOT);
        return f;
    }
    if ((mode & O_MODE_MASK) != O_RDONLY || pc_root == NULL) {
        asset_last = SH4DER_ASSET_NONE;
        return FILEHND_INVALID;
    }
    if (sh4der_asset_join(full, sizeof full, pc_root, path) >= 0) {
        f = fs_open(full, mode);
    }
    if (f == FILEHND_INVALID) {
        asset_last = SH4DER_ASSET_NONE;
        return FILEHND_INVALID;
    }
    asset_note(SH4DER_ASSET_PC, pc_root);
    return f;
}

FILE *sh4der_asset_fopen(const char *path, const char *mode) {
    char full[SH4DER_ASSET_PATH_MAX];
    const char *pc_root = asset_fallback_root();
    const char *disc = sh4der_asset_disc_part(path);
    FILE *f = NULL;

    if (disc == NULL) {
        asset_last = SH4DER_ASSET_NONE;
        return fopen(path, mode);
    }
    path = disc;
    if (sh4der_asset_join(full, sizeof full, SH4DER_ASSET_CD_ROOT, path) >= 0) {
        f = fopen(full, mode);
    }
    if (f != NULL) {
        asset_note(SH4DER_ASSET_CD, SH4DER_ASSET_CD_ROOT);
        return f;
    }
    if (mode[0] != 'r' || strchr(mode, '+') != NULL || pc_root == NULL) {
        asset_last = SH4DER_ASSET_NONE;
        return NULL;
    }
    if (sh4der_asset_join(full, sizeof full, pc_root, path) >= 0) {
        f = fopen(full, mode);
    }
    if (f == NULL) {
        asset_last = SH4DER_ASSET_NONE;
        return NULL;
    }
    asset_note(SH4DER_ASSET_PC, pc_root);
    return f;
}

/* 1 when the file opens for reading. */
static int asset_exists(const char *full, void *ctx) {
    const file_t f = fs_open(full, O_RDONLY);

    (void)ctx;
    if (f == FILEHND_INVALID) {
        return 0;
    }
    fs_close(f);
    return 1;
}

int sh4der_asset_path(const char *path, char *out, uint32_t size) {
    const char *pc_root = asset_fallback_root();
    const int source = sh4der_asset_resolve(out, size, path, pc_root, asset_exists, NULL);

    if (source < 0) {
        asset_last = SH4DER_ASSET_NONE;
        return -1;
    }
    if (source == SH4DER_ASSET_NONE) {
        asset_last = SH4DER_ASSET_NONE;
        return 0;
    }
    asset_note((sh4der_asset_source_t)source,
               source == SH4DER_ASSET_CD ? SH4DER_ASSET_CD_ROOT : pc_root);
    return 0;
}
