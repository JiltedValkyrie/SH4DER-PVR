/* SH4DER-PVR: open a program's files from the disc, or from the PC while developing.
   tools/netload/sh4der_assetopen.h, tools/netload/sh4der_assetopen.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: KallistiOS (its file calls). The path joining below is plain C and runs on a host.
   Wiki: wiki/methods/network-test-kit.md

   What it is. One open call for every file a program reads. It tries the disc first
   ("/cd/<path>"). When that fails and a PC folder is set, it tries "<PC folder>/<path>"
   through dcload instead, without an error. The same build then runs from a disc, or over
   dcload-ip with its files still on the PC, with no rebuild.

   How to use it.
   1. Send every file open through sh4der_asset_open (KallistiOS's fs_open) or
      sh4der_asset_fopen (stdio). A path is on the disc when it starts with "/cd/" or has no
      leading '/': "/cd/maps/a10.bin" and "maps/a10.bin" are the same file. Any other path
      ("/pc/...", "/rd/...") is opened as it is, with no fallback.
   2. Set the PC folder once at start-up with sh4der_asset_pc_root("/pc/j/dev/game/disc"), or
      build with -DSH4DER_ASSET_PC_ROOT='"/pc/j/dev/game/disc"' (under MSYS2, use the call:
      MSYS2 rewrites a /pc path in a define into C:/msys64/pc/...). Write it as /pc/ plus a
      lower-case drive letter with no colon. A Windows dc-tool-ip opens a /pc path on the drive
      it was started from, so start it from a drive where "j" links to J:
      (wiki/methods/network-test-kit.md).
   3. A release build defines SH4DER_ASSET_DISC_ONLY. The PC side is then left out, so a disc
      never touches the network, and the PC folder is ignored.

   Only reads fall back to the PC; a file opened for writing is opened where its path says.
   The first file read from each source prints one line saying which source it is, so the log
   shows whether the program reads its disc or the PC. No other line is printed. */

#ifndef SH4DER_ASSETOPEN_H
#define SH4DER_ASSETOPEN_H

#include <stddef.h>
#include <stdint.h>

#define SH4DER_ASSET_PATH_MAX 256u         /* longest full path, with its ending zero */
#define SH4DER_ASSET_CD_ROOT  "/cd"        /* the disc */

/* Where the last file opened came from. */
typedef enum {
    SH4DER_ASSET_NONE = 0,  /* nothing opened yet, a path off the disc, or every try failed */
    SH4DER_ASSET_CD = 1,    /* the disc */
    SH4DER_ASSET_PC = 2     /* the PC, through dcload */
} sh4der_asset_source_t;

/* Writes root, one '/', then path into out: "/cd" and "maps/a.bin" give "/cd/maps/a.bin".
   A '/' at the end of root or the start of path is not doubled. Returns the length written,
   or -1 when it does not fit in size bytes (out then holds an empty string). */
static inline int sh4der_asset_join(char *out, uint32_t size, const char *root, const char *path) {
    uint32_t n = 0;

    if (size == 0u) {
        return -1;
    }
    while (*root != '\0') {
        if (n + 1u >= size) {
            out[0] = '\0';
            return -1;
        }
        out[n] = *root;
        n++;
        root++;
    }
    while (n > 0u && out[n - 1u] == '/') {
        n--;
    }
    while (*path == '/') {
        path++;
    }
    if (n + 1u >= size) {
        out[0] = '\0';
        return -1;
    }
    out[n] = '/';
    n++;
    while (*path != '\0') {
        if (n + 1u >= size) {
            out[0] = '\0';
            return -1;
        }
        out[n] = *path;
        n++;
        path++;
    }
    out[n] = '\0';
    return (int)n;
}

/* The part of path below the disc's root, or NULL when path names somewhere else.
   "/cd/maps/a.bin" and "maps/a.bin" both give "maps/a.bin". "/cd" alone gives "".
   "/pc/x", "/rd/x" or "/cdx" give NULL: such a path is opened as it is, with no fallback. */
static inline const char *sh4der_asset_disc_part(const char *path) {
    const char *cd = SH4DER_ASSET_CD_ROOT;
    const char *p = path;

    if (*p != '/') {
        return p;
    }
    while (*cd != '\0') {
        if (*p != *cd) {
            return NULL;
        }
        p++;
        cd++;
    }
    if (*p != '\0' && *p != '/') {
        return NULL;
    }
    while (*p == '/') {
        p++;
    }
    return p;
}

/* Answers whether the file at full path exists and can be read: 1 yes, 0 no. On the console
   sh4der_asset_path asks the file system; a host test passes its own. */
typedef int (*sh4der_asset_exists_fn)(const char *full, void *ctx);

/* The full path a read of path should use, written into out: "/cd/<path>" when the disc has
   it, else "<pc_root>/<path>" when pc_root is set and the PC has it. A path off the disc is
   copied unchanged. Returns SH4DER_ASSET_CD or SH4DER_ASSET_PC for the source that has the
   file, SH4DER_ASSET_NONE for a path off the disc, or -1 when neither has it or the path does
   not fit (out then holds an empty string). */
static inline int sh4der_asset_resolve(char *out, uint32_t size, const char *path,
                                       const char *pc_root, sh4der_asset_exists_fn exists,
                                       void *ctx) {
    const char *disc = sh4der_asset_disc_part(path);

    if (size == 0u) {
        return -1;
    }
    if (disc == NULL) {
        if (sh4der_asset_join(out, size, "", path) < 0) {
            return -1;
        }
        return SH4DER_ASSET_NONE;
    }
    if (sh4der_asset_join(out, size, SH4DER_ASSET_CD_ROOT, disc) >= 0 && exists(out, ctx)) {
        return SH4DER_ASSET_CD;
    }
    if (pc_root != NULL && sh4der_asset_join(out, size, pc_root, disc) >= 0 &&
        exists(out, ctx)) {
        return SH4DER_ASSET_PC;
    }
    out[0] = '\0';
    return -1;
}

#ifdef _arch_dreamcast
#include <stdio.h>
#include <kos/fs.h>

/* Sets the PC folder that reads fall back to. NULL turns the fallback off. The string must
   outlive every open. Ignored in a build with SH4DER_ASSET_DISC_ONLY. */
void sh4der_asset_pc_root(const char *root);

/* fs_open of "/cd/<path>", then of "<PC folder>/<path>" for a read that failed on the disc.
   A path off the disc is opened as it is. Returns the handle, or -1 when every try failed. */
file_t sh4der_asset_open(const char *path, int mode);

/* The same as sh4der_asset_open, through fopen. Returns NULL when both failed. */
FILE *sh4der_asset_fopen(const char *path, const char *mode);

/* The full path to read path from, for a call that opens the file itself from a path (a
   sound or music loader, arch_exec's loader): "/cd/<path>" when the disc has it, else the
   same file in the PC folder. A path off the disc is copied unchanged. Returns 0, or -1 when
   neither has the file or the path does not fit in size bytes. */
int sh4der_asset_path(const char *path, char *out, uint32_t size);

/* Where the last file opened came from. */
sh4der_asset_source_t sh4der_asset_last(void);
#endif

#endif /* SH4DER_ASSETOPEN_H */
