#!/usr/bin/env python3
"""SH4DER-PVR: read and write a test map's geometry file (geometry.dcb, magic DCBS).
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

The layout, little-endian, 32-bit words unless noted:

    header      128 bytes: magic, counts, the map's box, the offset of each table
    materials   16 bytes each: word 2 texture tag (0xffffffff none), u16 at 12 kind
                (0 opaque, 1 blended, 3 punch-through), u16 at 14 two-sided
    cells       32 bytes each: word 0 first chunk, word 1 chunk count, the rest kept as read
    chunks      48 bytes each: u16 at 0 the chunk's cell, u16 at 2 material, word 1 first index, word 2 index count,
                word 3 first vertex, word 4 vertex count, words 5..10 the box (lo xyz, hi xyz),
                word 11 kept as read
    vertices    32 bytes each: x y z u v, two words kept as read, argb
    indices     16-bit strips: a count, then that many vertex numbers local to the chunk
    tail        the tables after the indices (portal cells and the like), copied unchanged

Header words used here: 2 materials, 3 cells, 4 chunks, 5 vertices, 6 indices, 9..14 the map's box,
16 materials offset, 17 cells offset, 18 chunks offset, 19 vertices offset, 20 indices offset. Words 21, 22,
27 and 29 are tail offsets; they move with the tail when the sizes before it change. Every
other header word is copied unchanged. A cell's first chunk and chunk count are written from
the chunks' cell numbers, so the chunks must be in cell order.

A chunk's strips address at most CHUNK_VERTS_MAX vertices, the most a reader's 16-bit local
table is sized for.
"""
import struct

import numpy as np

GEO_MAGIC = 0x53424344          # "DCBS"
HEADER_BYTES = 128
MAT_BYTES = 16
CELL_BYTES = 32
CHUNK_BYTES = 48
VTX_BYTES = 32
CHUNK_VERTS_MAX = 4096
TAIL_OFFSET_WORDS = (21, 22, 27, 29)
ALIGN = 32

# One vertex as numpy reads it: position, texture, the two kept words, colour.
VTX_DTYPE = np.dtype([("pos", "<f4", 3), ("uv", "<f4", 2), ("keep", "<u4", 2),
                      ("argb", "<u4")])


class Chunk:
    """One chunk: a material, its own vertices and its strips (lists of local indices)."""

    def __init__(self, material, vtx, strips, flags=0, extra=0):
        self.material = material
        self.vtx = vtx              # numpy array of VTX_DTYPE
        self.strips = strips        # list of lists of local vertex numbers
        self.flags = flags          # u16 at byte 0: the cell the chunk belongs to
        self.extra = extra          # word 11, kept as read

    def box(self):
        p = self.vtx["pos"]
        return p.min(axis=0), p.max(axis=0)

    def triangles(self):
        """Every triangle that draws, in strip order, wound as the tile accelerator draws it
        (odd triangles of a strip swapped), as an (n, 3) array of local indices. Zero-area
        triangles are left out. A triangle that repeats the one before it with the other
        parity is the same face wound backwards: it is kept, and the chip drops it when the
        material culls back faces."""
        out = []
        for s in self.strips:
            for k in range(len(s) - 2):
                a, b, c = s[k], s[k + 1], s[k + 2]
                if a == b or b == c or a == c:
                    continue
                out.append((b, a, c) if k & 1 else (a, b, c))
        return np.array(out, dtype=np.int64).reshape(-1, 3)


class Map:
    def __init__(self, header, materials, cells, chunks, tail):
        self.header = header        # 32 words
        self.materials = materials  # raw 16-byte records
        self.cells = cells          # raw 32-byte records
        self.chunks = chunks
        self.tail = tail            # bytes after the indices, from the first tail table

    def material_kind(self, m):
        return struct.unpack_from("<H", self.materials[m], 12)[0]

    def material_two_sided(self, m):
        return struct.unpack_from("<H", self.materials[m], 14)[0]

    def material_tag(self, m):
        return struct.unpack_from("<I", self.materials[m], 8)[0]

    def counts(self):
        tris = sum(len(c.triangles()) for c in self.chunks)
        sent = sum(len(s) for c in self.chunks for s in c.strips)
        nstrips = sum(len(c.strips) for c in self.chunks)
        nverts = sum(len(c.vtx) for c in self.chunks)
        return {"chunks": len(self.chunks), "vertices": nverts, "strips": nstrips,
                "sent": sent, "triangles": tris}


def _align(n):
    return (n + ALIGN - 1) // ALIGN * ALIGN


def read(path):
    with open(path, "rb") as f:
        d = f.read()
    header = list(struct.unpack_from("<32I", d, 0))
    if header[0] != GEO_MAGIC:
        raise ValueError("%s: not a DCBS geometry file" % path)
    nmat, nchunk = header[2], header[4]
    mat_off, chunk_off, vtx_off, idx_off = header[16], header[18], header[19], header[20]
    nidx = header[6]
    materials = [d[mat_off + i * MAT_BYTES: mat_off + (i + 1) * MAT_BYTES] for i in range(nmat)]
    cells = [d[header[17] + i * CELL_BYTES: header[17] + (i + 1) * CELL_BYTES]
             for i in range(header[3])]
    vtx_all = np.frombuffer(d, dtype=VTX_DTYPE, count=header[5], offset=vtx_off)
    idx_all = np.frombuffer(d, dtype="<u2", count=nidx, offset=idx_off)
    chunks = []
    for c in range(nchunk):
        w = struct.unpack_from("<12I", d, chunk_off + c * CHUNK_BYTES)
        flags = w[0] & 0xffff
        mat = w[0] >> 16
        fi, ic, fv, vc = w[1], w[2], w[3], w[4]
        strips = []
        j = fi
        while j < fi + ic:
            n = int(idx_all[j])
            strips.append([int(x) for x in idx_all[j + 1: j + 1 + n]])
            j += n + 1
        chunks.append(Chunk(mat, vtx_all[fv: fv + vc].copy(), strips, flags, w[11]))
    tail_start = min(header[k] for k in TAIL_OFFSET_WORDS if header[k])
    return Map(header, materials, cells, chunks, d[tail_start:])


def _cells_from_chunks(m):
    """The cell records with each cell's first chunk and chunk count taken from the chunks."""
    cells = [bytearray(r) for r in m.cells]
    first = {}
    count = {}
    last = -1
    for i, c in enumerate(m.chunks):
        if c.flags < last:
            raise ValueError("the chunks are not in cell order")
        last = c.flags
        first.setdefault(c.flags, i)
        count[c.flags] = count.get(c.flags, 0) + 1
    for k, r in enumerate(cells):
        struct.pack_into("<2I", r, 0, first.get(k, 0), count.get(k, 0))
    return [bytes(r) for r in cells]


def write(m, path):
    """Writes the map. Every chunk keeps at most CHUNK_VERTS_MAX vertices."""
    for c in m.chunks:
        if len(c.vtx) > CHUNK_VERTS_MAX:
            raise ValueError("a chunk holds %d vertices, more than %d"
                             % (len(c.vtx), CHUNK_VERTS_MAX))
        for s in c.strips:
            if len(s) < 3 or max(s) >= len(c.vtx):
                raise ValueError("a strip is short or indexes past its chunk")
    nmat = len(m.materials)
    nchunk = len(m.chunks)
    nverts = sum(len(c.vtx) for c in m.chunks)
    idx = []
    chunk_recs = []
    fv = 0
    for c in m.chunks:
        fi = len(idx)
        for s in c.strips:
            idx.append(len(s))
            idx.extend(s)
        lo, hi = c.box()
        rec = struct.pack("<5I6fI", (c.material << 16) | c.flags, fi, len(idx) - fi, fv,
                          len(c.vtx), *[float(x) for x in lo], *[float(x) for x in hi], c.extra)
        chunk_recs.append(rec)
        fv += len(c.vtx)
    cells = _cells_from_chunks(m)
    mat_off = HEADER_BYTES
    cell_off = mat_off + nmat * MAT_BYTES
    chunk_off = _align(cell_off + len(cells) * CELL_BYTES)
    vtx_off = _align(chunk_off + nchunk * CHUNK_BYTES)
    idx_off = _align(vtx_off + nverts * VTX_BYTES)
    tail_off = _align(idx_off + len(idx) * 2)
    h = list(m.header)
    old_tail = min(h[k] for k in TAIL_OFFSET_WORDS if h[k])
    for k in TAIL_OFFSET_WORDS:
        if h[k]:
            h[k] = h[k] - old_tail + tail_off
    h[2], h[4], h[5], h[6] = nmat, nchunk, nverts, len(idx)
    h[3] = len(cells)
    h[16], h[17], h[18], h[19], h[20] = mat_off, cell_off, chunk_off, vtx_off, idx_off
    allpos = np.concatenate([c.vtx["pos"] for c in m.chunks])
    lo, hi = allpos.min(axis=0), allpos.max(axis=0)
    box = struct.unpack("<6I", struct.pack("<6f", *[float(x) for x in lo],
                                           *[float(x) for x in hi]))
    h[9:15] = box
    out = bytearray(tail_off + len(m.tail))
    struct.pack_into("<32I", out, 0, *h)
    for i, r in enumerate(m.materials):
        out[mat_off + i * MAT_BYTES: mat_off + (i + 1) * MAT_BYTES] = r
    for i, r in enumerate(cells):
        out[cell_off + i * CELL_BYTES: cell_off + (i + 1) * CELL_BYTES] = r
    for i, r in enumerate(chunk_recs):
        out[chunk_off + i * CHUNK_BYTES: chunk_off + (i + 1) * CHUNK_BYTES] = r
    vbytes = np.concatenate([c.vtx for c in m.chunks]).astype(VTX_DTYPE).tobytes()
    out[vtx_off: vtx_off + len(vbytes)] = vbytes
    ib = np.array(idx, dtype="<u2").tobytes()
    out[idx_off: idx_off + len(ib)] = ib
    out[tail_off:] = m.tail
    with open(path, "wb") as f:
        f.write(out)
    return len(out)
