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

int main(void) {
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

    if (!ok) {
        printf("assetopen_test FAILED\n");
        return 1;
    }
    printf("assetopen_test ok\n");
    return 0;
}
