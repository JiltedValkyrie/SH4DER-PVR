/* SH4DER-PVR probe: host test of the tile accelerator probe's streams

   demo/apexprobe/apexprobe_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   Builds every case of apexprobe_cases.h with made-up headers and checks the stream: whole
   records, a header first, a TA command word on every vertex, an end-of-strip on the last
   vertex of every strip and nowhere else, a hot block of whole strips, and no stream larger
   than the console's buffer. Prints one line a case with the counts the console reports, so
   the console's figures can be divided by them.

   cc -O2 -Wall -Wextra -o apexprobe_test apexprobe_test.c && ./apexprobe_test
*/

#include <stdio.h>
#include <stdlib.h>

#include "apexprobe_cases.h"

#define MAX_WORDS   (2400u * 1024u / 4u)
#define HDR_MARK    0x82000000u    /* a polygon header word 0, strip length bits clear */

static uint32_t stream[MAX_WORDS];

/* Walks a stream: headers, vertices and strip ends. Returns the problems found. */
static unsigned check(const apx_case_t *c, const uint32_t *w, uint32_t words,
                      const apx_info_t *in) {
    const uint32_t vtx_words = c->fmt == APX_FMT_SPRITE ? 16u : 8u;
    uint32_t i = c->cover ? 3u * APX_RECORD_WORDS : 0u;
    uint32_t hdrs = 0u;
    uint32_t verts = 0u;
    uint32_t ends = 0u;
    unsigned bad = 0u;

    if (words % APX_RECORD_WORDS != 0u || words / APX_RECORD_WORDS != in->records)
        bad++;
    if (w[0] < HDR_MARK || w[0] >= APX_CMD_VERTEX)
        bad++;
    while (i < words) {
        const uint32_t cmd = w[i] & 0xf0000000u;

        if (cmd == APX_CMD_VERTEX || cmd == APX_CMD_VERTEX_EOL) {
            verts++;
            ends += cmd == APX_CMD_VERTEX_EOL;
            i += vtx_words;
        } else {
            hdrs++;
            i += APX_RECORD_WORDS;
        }
    }
    if (hdrs != in->hdrs || ends != in->strips)
        bad++;
    if (c->fmt == APX_FMT_SPRITE && verts * 4u != in->verts)
        bad++;
    if (c->fmt != APX_FMT_SPRITE && verts != in->verts)
        bad++;
    if (c->hot && (in->hot_records == 0u || in->hot_records > APX_HOT_RECORDS
                   || in->hot_verts == 0u))
        bad++;
    if (c->hot && c->hdr_every == 1u && w[in->hot_records * APX_RECORD_WORDS] != w[0])
        bad++;
    if (c->hot && c->hdr_every == 0u && c->fmt != APX_FMT_SPRITE
        && (w[in->hot_records * APX_RECORD_WORDS - APX_RECORD_WORDS] & 0xf0000000u)
           != APX_CMD_VERTEX_EOL)
        bad++;
    if (c->strip_len && (w[c->cover ? 3u * APX_RECORD_WORDS : 0u] & APX_GROUP_EN) == 0u)
        bad++;
    return bad;
}

int main(void) {
    uint32_t hdr[APX_FMTS][APX_RECORD_WORDS];
    unsigned f;
    unsigned k;
    unsigned fails = 0u;

    for (f = 0u; f < APX_FMTS; f++)
        for (k = 0u; k < APX_RECORD_WORDS; k++)
            hdr[f][k] = k == 0u ? HDR_MARK + f : 0x1000u * f + k;
    for (k = 0u; k < APX_CASES_SET1 + APX_CASES_SET2; k++) {
        const apx_case_t *c = k < APX_CASES_SET1 ? &apx_cases_set1[k]
                                                 : &apx_cases_set2[k - APX_CASES_SET1];
        apx_info_t in;
        const uint32_t words = apx_build(c, hdr, stream, MAX_WORDS, &in);
        unsigned bad = words ? check(c, stream, words, &in) : 1u;

        printf("%-12s bytes %8lu rec %6lu verts %6lu strips %5lu hdrs %5lu tris %6lu "
               "degen %5lu bbox %6lu hot %3lu/%4lu %s\n", c->name,
               (unsigned long)(words * 4u), (unsigned long)in.records,
               (unsigned long)in.verts, (unsigned long)in.strips, (unsigned long)in.hdrs,
               (unsigned long)in.tris, (unsigned long)in.degen, (unsigned long)in.bbox_tiles,
               (unsigned long)in.hot_records, (unsigned long)in.hot_verts, bad ? "FAILED" : "ok");
        fails += bad;
    }
    printf("apexprobe stream test: %u cases, %u failed\n",
           (unsigned)(APX_CASES_SET1 + APX_CASES_SET2), fails);
    return fails != 0u;
}
