/* Host test for the path handling in tools/netload/sh4der_assetopen.h.
   The disc and PC roots join a relative path with exactly one '/', a '/' at either side is
   not doubled, and a path that does not fit gives -1 and an empty string. A path under /cd/
   or with no leading '/' is on the disc; /pc/, /rd/ and /cdx are not. */
#include <stdio.h>
#include <string.h>
#include "../tools/netload/sh4der_assetopen.h"

/* 1 when joining root and path into a buffer of size bytes gives want (NULL: does not fit). */
static int join_is(uint32_t size, const char *root, const char *path, const char *want) {
    char out[SH4DER_ASSET_PATH_MAX];
    const int got = sh4der_asset_join(out, size, root, path);

    if (want == NULL) {
        if (got == -1 && out[0] == '\0') {
            return 1;
        }
        printf("join \"%s\" + \"%s\" in %u bytes: wanted no fit, got %d \"%s\"\n",
               root, path, size, got, out);
        return 0;
    }
    if (got == (int)strlen(want) && strcmp(out, want) == 0) {
        return 1;
    }
    printf("join \"%s\" + \"%s\": wanted \"%s\", got %d \"%s\"\n", root, path, want, got, out);
    return 0;
}

/* 1 when sh4der_asset_disc_part(path) gives want (NULL: the path is off the disc). */
static int disc_part_is(const char *path, const char *want) {
    const char *got = sh4der_asset_disc_part(path);

    if (want == NULL && got == NULL) {
        return 1;
    }
    if (want != NULL && got != NULL && strcmp(got, want) == 0) {
        return 1;
    }
    printf("disc part of \"%s\": wanted %s%s%s, got %s%s%s\n", path,
           want ? "\"" : "", want ? want : "off the disc", want ? "\"" : "",
           got ? "\"" : "", got ? got : "off the disc", got ? "\"" : "");
    return 0;
}

/* A stand-in file system for sh4der_asset_resolve: the files named in a list exist. */
static int fake_exists(const char *full, void *ctx) {
    const char *const *files = (const char *const *)ctx;

    for (; *files != NULL; files++) {
        if (strcmp(*files, full) == 0) {
            return 1;
        }
    }
    return 0;
}

/* 1 when resolving path against the list gives the source want_src and the path want. */
static int resolve_is(const char *path, const char *pc_root, const char *const *files,
                      int want_src, const char *want) {
    char out[SH4DER_ASSET_PATH_MAX];
    const int got = sh4der_asset_resolve(out, sizeof out, path, pc_root, fake_exists,
                                         (void *)files);

    if (got == want_src && strcmp(out, want) == 0) {
        return 1;
    }
    printf("resolve \"%s\": wanted %d \"%s\", got %d \"%s\"\n", path, want_src, want, got, out);
    return 0;
}

static int resolve_cases(void) {
    static const char *const both[] = { "/cd/A.WAV", "/pc/b/A.WAV", "/pc/b/B.WAV", NULL };
    static const char *const none[] = { NULL };
    char small[6];
    int ok = 1;

    ok &= resolve_is("A.WAV", "/pc/b", both, SH4DER_ASSET_CD, "/cd/A.WAV");
    ok &= resolve_is("/cd/A.WAV", "/pc/b", both, SH4DER_ASSET_CD, "/cd/A.WAV");
    ok &= resolve_is("/cd/B.WAV", "/pc/b", both, SH4DER_ASSET_PC, "/pc/b/B.WAV");
    ok &= resolve_is("/cd/B.WAV", NULL, both, -1, "");
    ok &= resolve_is("/cd/C.WAV", "/pc/b", both, -1, "");
    ok &= resolve_is("/rd/A.WAV", "/pc/b", none, SH4DER_ASSET_NONE, "/rd/A.WAV");
    ok &= resolve_is("/pc/x/A.WAV", "/pc/b", none, SH4DER_ASSET_NONE, "/pc/x/A.WAV");
    if (sh4der_asset_resolve(small, sizeof small, "/cd/A.WAV", "/pc/b", fake_exists,
                             (void *)both) != -1 || small[0] != '\0') {
        printf("resolve into 6 bytes: wanted no fit\n");
        ok = 0;
    }
    return ok;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    const uint32_t full = SH4DER_ASSET_PATH_MAX;
    int ok = 1;

    ok &= join_is(full, SH4DER_ASSET_CD_ROOT, "maps/a.bin", "/cd/maps/a.bin");
    ok &= join_is(full, "/cd/", "maps/a.bin", "/cd/maps/a.bin");
    ok &= join_is(full, "/cd", "/maps/a.bin", "/cd/maps/a.bin");
    ok &= join_is(full, "/pc/j/dev/game/disc", "SCENE.BIN", "/pc/j/dev/game/disc/SCENE.BIN");
    ok &= join_is(full, "/pc/j/dev/game/disc//", "//SCENE.BIN", "/pc/j/dev/game/disc/SCENE.BIN");

    /* "/cd/ab" is 6 characters: it needs 7 bytes with its ending zero. */
    ok &= join_is(7u, "/cd", "ab", "/cd/ab");
    ok &= join_is(6u, "/cd", "ab", NULL);
    ok &= join_is(3u, "/cd", "ab", NULL);
    ok &= join_is(4u, "/cd", "ab", NULL);
    ok &= join_is(1u, "/cd", "ab", NULL);

    ok &= disc_part_is("/cd/maps/a.bin", "maps/a.bin");
    ok &= disc_part_is("maps/a.bin", "maps/a.bin");
    ok &= disc_part_is("/cd//maps/a.bin", "maps/a.bin");
    ok &= disc_part_is("/cd", "");
    ok &= disc_part_is("/cd/", "");
    ok &= disc_part_is("/pc/j/dev/a.bin", NULL);
    ok &= disc_part_is("/rd/a.bin", NULL);
    ok &= disc_part_is("/cdx/a.bin", NULL);
    ok &= disc_part_is("/c", NULL);

    ok &= resolve_cases();

    if (!ok) {
        printf("assetopen_test FAILED\n");
        return 1;
    }
    printf("assetopen_test ok\n");
    return 0;
}
