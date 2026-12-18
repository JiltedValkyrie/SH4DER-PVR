#!/usr/bin/env python3
"""SH4DER-PVR: make dense test maps from a real map, and a terrain of small triangles.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python tools/apex/densify.py split <in geometry.dcb> <out geometry.dcb> --triangles N
    python tools/apex/densify.py terrain <in geometry.dcb> <out geometry.dcb> --grid N
        [--material M]

`split` cuts every triangle of the map into k x k smaller ones (each edge into k equal parts),
with k = 2 or 3, and picks k per connected piece of the map so the total lands near N
triangles. Two triangles that share an edge with the same vertex records are cut together as
a quad into a k x k grid of squares, each square cut along the quad's own diagonal, so every
small triangle lies inside one of the two. The new corners take the position, texture coordinates and colour interpolated
along the original triangle, so the picture is the original one: the chip interpolates the
same values across the small triangles as across the big one. A point on an edge two
triangles share is worked out from the same two corners in the same order on both sides, so
the pieces meet without cracks. Pieces are whole sets of triangles joined by shared edges, so
two pieces never share an edge and different k on each side cannot open a crack.

`terrain` replaces the map's geometry with an N x N grid of squares (2 N^2 triangles) over
the map's ground plane: rolling hills, the texture of material M repeated every 8 squares,
and a colour baked from the slope towards a fixed light, so the screenshot reads as a lit
landscape. The grid is cut into chunks of 32 x 32 squares. Materials, cells and the tables
after the indices are kept from the input map; every chunk is put in cell 0.

Both write strips through stripify.py's builder (welded vertices, long strips, Morton order).
"""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dcbs  # noqa: E402
import stripify  # noqa: E402

TERRAIN_BLOCK = 32          # squares a chunk spans on each side
TERRAIN_UV_REPEAT = 8.0     # squares one copy of the texture covers
LIGHT_DIR = np.array([0.45, 0.30, 0.84])
TERRAIN_AMBIENT = 0.30      # the colour level of a slope facing away from the light
TERRAIN_TINT = (0.80, 0.85, 0.62)


def _lerp_records(ra, rb, t):
    """Records between ra and rb at fraction t (arrays of records, t a column): position and
    texture coordinates in float64 then rounded to float32 once, colour channels rounded."""
    out = np.zeros(len(ra), dtype=dcbs.VTX_DTYPE)
    tt = t[:, None]
    out["pos"] = (ra["pos"].astype(np.float64)
                  + (rb["pos"].astype(np.float64) - ra["pos"]) * tt).astype(np.float32)
    out["uv"] = (ra["uv"].astype(np.float64)
                 + (rb["uv"].astype(np.float64) - ra["uv"]) * tt).astype(np.float32)
    out["keep"] = ra["keep"]
    ca = stripify.colour_channels(ra["argb"]).astype(np.float64)
    cb = stripify.colour_channels(rb["argb"]).astype(np.float64)
    c = np.clip(np.round(ca + (cb - ca) * tt), 0, 255).astype(np.int64)
    out["argb"] = ((c[:, 0] << 24) | (c[:, 1] << 16) | (c[:, 2] << 8) | c[:, 3]).astype(np.uint32)
    return out


def _canon(ra, rb):
    """The pair ordered by position bytes, so both triangles of a shared edge interpolate from
    the same end."""
    ka = ra["pos"].tobytes()
    kb = rb["pos"].tobytes()
    return (ra, rb, False) if ka <= kb else (rb, ra, True)


def _edge_point(ra, rb, i, k):
    """Point i of k along the edge from ra to rb (0 is ra, k is rb)."""
    if i == 0:
        return ra
    if i == k:
        return rb
    a, b, flipped = _canon(ra, rb)
    j = k - i if flipped else i
    return _lerp_records(np.array([a]), np.array([b]), np.array([j / k]))[0]


def split_triangle(ra, rb, rc, k):
    """k x k triangles over corners ra rb rc, wound as the input. Returns records and
    triangles over them."""
    # Grid point (i, j): i steps from a towards b, j from a towards c, i + j <= k.
    pts = {}
    for i in range(k + 1):
        for j in range(k + 1 - i):
            if j == 0:
                pts[(i, j)] = _edge_point(ra, rb, i, k)
            elif i == 0:
                pts[(i, j)] = _edge_point(ra, rc, j, k)
            elif i + j == k:
                pts[(i, j)] = _edge_point(rb, rc, j, k)
            else:
                w = np.array([k - i - j, i, j], dtype=np.float64) / k
                rec = np.zeros(1, dtype=dcbs.VTX_DTYPE)[0]
                pos = (ra["pos"].astype(np.float64) * w[0] + rb["pos"] * w[1]
                       + rc["pos"] * w[2])
                uv = ra["uv"].astype(np.float64) * w[0] + rb["uv"] * w[1] + rc["uv"] * w[2]
                ch = (stripify.colour_channels(np.array([ra["argb"], rb["argb"], rc["argb"]]))
                      .astype(np.float64).T @ w)
                ch = np.clip(np.round(ch), 0, 255).astype(np.int64)
                rec["pos"] = pos.astype(np.float32)
                rec["uv"] = uv.astype(np.float32)
                rec["keep"] = ra["keep"]
                rec["argb"] = (int(ch[0]) << 24) | (int(ch[1]) << 16) | (int(ch[2]) << 8) | \
                    int(ch[3])
                pts[(i, j)] = rec
    keys = list(pts)
    num = {key: n for n, key in enumerate(keys)}
    tris = []
    for i in range(k):
        for j in range(k - i):
            tris.append((num[(i, j)], num[(i + 1, j)], num[(i, j + 1)]))
            if i + j + 1 < k:
                tris.append((num[(i + 1, j)], num[(i + 1, j + 1)], num[(i, j + 1)]))
    return np.array([pts[key] for key in keys], dtype=dcbs.VTX_DTYPE), tris


def _blend(recs, w):
    """One record from records `recs` with weights `w` (summing to 1)."""
    rec = np.zeros(1, dtype=dcbs.VTX_DTYPE)[0]
    pos = sum(r["pos"].astype(np.float64) * x for r, x in zip(recs, w))
    uv = sum(r["uv"].astype(np.float64) * x for r, x in zip(recs, w))
    ch = stripify.colour_channels(np.array([r["argb"] for r in recs])).astype(np.float64).T @ \
        np.array(w, dtype=np.float64)
    ch = np.clip(np.round(ch), 0, 255).astype(np.int64)
    rec["pos"] = pos.astype(np.float32)
    rec["uv"] = uv.astype(np.float32)
    rec["keep"] = recs[0]["keep"]
    rec["argb"] = (int(ch[0]) << 24) | (int(ch[1]) << 16) | (int(ch[2]) << 8) | int(ch[3])
    return rec


def split_quad(ra, rb, rc, rd, k):
    """k x k squares over the quad a b c d, made of triangles (a, b, d) and (d, b, c) as the
    input winds them. Each small triangle lies inside one of the two, and takes its values
    from that one, so the surface, texture and colour are the input's. Returns records and
    triangles over them."""
    pts = {}
    for i in range(k + 1):          # i: from a towards b; j: from a towards d
        for j in range(k + 1):
            if j == 0:
                pts[(i, j)] = _edge_point(ra, rb, i, k)
            elif j == k:
                pts[(i, j)] = _edge_point(rd, rc, i, k)
            elif i == 0:
                pts[(i, j)] = _edge_point(ra, rd, j, k)
            elif i == k:
                pts[(i, j)] = _edge_point(rb, rc, j, k)
            elif i + j == k:
                pts[(i, j)] = _edge_point(rb, rd, j, k)
            elif i + j < k:
                pts[(i, j)] = _blend((ra, rb, rd), ((k - i - j) / k, i / k, j / k))
            else:
                pts[(i, j)] = _blend((rb, rc, rd), ((k - j) / k, (i + j - k) / k, (k - i) / k))
    keys = list(pts)
    num = {key: n for n, key in enumerate(keys)}
    tris = []
    for j in range(k):
        for i in range(k):
            # Each square is cut along the same direction as the quad's own diagonal (b to d).
            tris.append((num[(i, j)], num[(i + 1, j)], num[(i, j + 1)]))
            tris.append((num[(i + 1, j)], num[(i + 1, j + 1)], num[(i, j + 1)]))
    return np.array([pts[key] for key in keys], dtype=dcbs.VTX_DTYPE), tris


def pair_quads(vtx, tris):
    """Pairs triangles that share an edge with the same two vertex records into quads. Each
    triangle (p0, p1, p2) is paired across its longest edge when the triangle on the other
    side is free. Returns quads as (a, b, c, d) record numbers and the lone triangles."""
    kept, wt = stripify.weld(vtx, tris)
    # Map the welded numbers back to one source record each.
    src_of = {}
    for t, w in zip(tris, wt):
        for x, y in zip(t, w):
            src_of.setdefault(int(y), int(x))
    by_edge = {}
    for n, (a, b, c) in enumerate(wt):
        for e in ((a, b), (b, c), (c, a)):
            by_edge[(int(e[0]), int(e[1]))] = n
    pos = kept["pos"].astype(np.float64)
    used = [False] * len(wt)
    quads = []
    lone = []
    for n, t in enumerate(wt):
        if used[n]:
            continue
        a, b, c = (int(x) for x in t)
        edges = [((a, b), c), ((b, c), a), ((c, a), b)]
        edges.sort(key=lambda e: -np.linalg.norm(pos[e[0][0]] - pos[e[0][1]]))
        done = False
        for (u, v), opp in edges[:1]:
            m = by_edge.get((v, u))
            if m is None or used[m] or m == n:
                continue
            q = [int(x) for x in wt[m] if int(x) not in (u, v)]
            if len(q) != 1:
                continue
            # Triangle (opp, u, v) and its neighbour (v, u, q): quad opp, u, q, v.
            used[n] = used[m] = True
            quads.append(tuple(src_of[x] for x in (opp, u, q[0], v)))
            done = True
        if not done:
            used[n] = True
            lone.append(tuple(src_of[int(x)] for x in t))
    return quads, lone


def edge_pieces(m):
    """Labels every triangle of the map with the piece it belongs to: triangles joined by an
    edge whose two end positions they share, across chunks too."""
    tri_list = []
    for ci, c in enumerate(m.chunks):
        for t in c.triangles():
            tri_list.append((ci, t))
    pos_key = {}
    vid = []
    for ci, t in tri_list:
        c = m.chunks[ci]
        vid.append([pos_key.setdefault(c.vtx[x]["pos"].tobytes(), len(pos_key)) for x in t])
    parent = list(range(len(tri_list)))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x
    seen = {}
    for n, (a, b, c) in enumerate(vid):
        for e in ((a, b), (b, c), (c, a)):
            key = (min(e), max(e))
            if key in seen:
                ra, rb = find(n), find(seen[key])
                if ra != rb:
                    parent[ra] = rb
            else:
                seen[key] = n
    return tri_list, [find(n) for n in range(len(tri_list))]


def split_map(m, target, seed=1):
    tri_list, piece = edge_pieces(m)
    total = len(tri_list)
    size = {}
    for p in piece:
        size[p] = size.get(p, 0) + 1
    # k = 2 everywhere gives 4x; each triangle moved to k = 3 adds 5 more.
    need3 = max(0, (target - 4 * total) // 5)
    rng = np.random.default_rng(seed)
    order = list(size)
    rng.shuffle(order)
    k_of = {}
    got = 0
    for p in order:
        if got < need3 and got + size[p] <= need3 + size[p] // 2:
            k_of[p] = 3
            got += size[p]
        else:
            k_of[p] = 2
    per_chunk = [[] for _ in m.chunks]
    for (ci, t), p in zip(tri_list, piece):
        per_chunk[ci].append((t, k_of[p]))
    chunks = []
    for ci, c in enumerate(m.chunks):
        recs = []
        tris = []
        base = 0
        for k in (2, 3):
            mine = [t for t, kk in per_chunk[ci] if kk == k]
            if not mine:
                continue
            quads, lone = pair_quads(c.vtx, np.array(mine))
            pieces = [split_quad(c.vtx[a], c.vtx[b], c.vtx[cc], c.vtx[d], k)
                      for a, b, cc, d in quads]
            pieces += [split_triangle(c.vtx[a], c.vtx[b], c.vtx[cc], k) for a, b, cc in lone]
            for r, tt in pieces:
                recs.append(r)
                tris.extend((a + base, b + base, cc + base) for a, b, cc in tt)
                base += len(r)
        if not tris:
            continue
        vtx = np.concatenate(recs)
        for kv, ks in stripify.restrip_group(vtx, np.array(tris), False,
                                             stripify.MAX_STRIP_DEFAULT, 0):
            chunks.append(dcbs.Chunk(c.material, kv, ks, c.flags, c.extra))
    chunks.sort(key=lambda x: x.flags)
    return dcbs.Map(m.header, m.materials, m.cells, chunks, m.tail)


def terrain_height(x, y, span):
    """Rolling hills: a few smooth waves, about 6% of the span high."""
    f = 2.0 * np.pi / span
    h = (0.030 * np.sin(1.7 * f * x + 0.4) * np.cos(1.3 * f * y)
         + 0.020 * np.sin(3.1 * f * (x + 0.6 * y) + 1.1)
         + 0.008 * np.sin(9.0 * f * x - 7.0 * f * y))
    return h * span


def terrain_map(m, grid, material):
    allpos = np.concatenate([c.vtx["pos"] for c in m.chunks]).astype(np.float64)
    lo = allpos.min(axis=0)
    hi = allpos.max(axis=0)
    span = float(max(hi[0] - lo[0], hi[1] - lo[1]))
    cx, cy = 0.5 * (lo[0] + hi[0]), 0.5 * (lo[1] + hi[1])
    base_z = 0.5 * (lo[2] + hi[2])
    step = span / grid
    light = LIGHT_DIR / np.linalg.norm(LIGHT_DIR)
    chunks = []
    for by in range(0, grid, TERRAIN_BLOCK):
        for bx in range(0, grid, TERRAIN_BLOCK):
            nx = min(TERRAIN_BLOCK, grid - bx)
            ny = min(TERRAIN_BLOCK, grid - by)
            gi, gj = np.meshgrid(np.arange(bx, bx + nx + 1), np.arange(by, by + ny + 1))
            gi = gi.reshape(-1).astype(np.float64)
            gj = gj.reshape(-1).astype(np.float64)
            x = cx - 0.5 * span + gi * step
            y = cy - 0.5 * span + gj * step
            z = base_z + terrain_height(x, y, span)
            d = 0.5 * step
            dzdx = (terrain_height(x + d, y, span) - terrain_height(x - d, y, span)) / (2 * d)
            dzdy = (terrain_height(x, y + d, span) - terrain_height(x, y - d, span)) / (2 * d)
            nrm = np.stack([-dzdx, -dzdy, np.ones_like(x)], axis=1)
            nrm /= np.linalg.norm(nrm, axis=1)[:, None]
            lit = np.clip(nrm @ light, 0.0, 1.0)
            level = np.clip(TERRAIN_AMBIENT + (1.0 - TERRAIN_AMBIENT) * lit, 0.0, 1.0)
            r = np.clip(np.round(255 * level * TERRAIN_TINT[0]), 0, 255).astype(np.int64)
            g = np.clip(np.round(255 * level * TERRAIN_TINT[1]), 0, 255).astype(np.int64)
            b = np.clip(np.round(255 * level * TERRAIN_TINT[2]), 0, 255).astype(np.int64)
            vtx = np.zeros(len(x), dtype=dcbs.VTX_DTYPE)
            vtx["pos"] = np.stack([x, y, z], axis=1).astype(np.float32)
            vtx["uv"] = np.stack([gi / TERRAIN_UV_REPEAT, gj / TERRAIN_UV_REPEAT],
                                 axis=1).astype(np.float32)
            vtx["argb"] = ((255 << 24) | (r << 16) | (g << 8) | b).astype(np.uint32)
            w = nx + 1
            tris = []
            for j in range(ny):
                for i in range(nx):
                    a = j * w + i
                    # Counter-clockwise seen from above (z up): the face looks at the sky.
                    tris.append((a, a + 1, a + w))
                    tris.append((a + 1, a + w + 1, a + w))
            for kv, ks in stripify.restrip_group(vtx, np.array(tris), False,
                                                 stripify.MAX_STRIP_DEFAULT, 0):
                chunks.append(dcbs.Chunk(material, kv, ks, 0, 0))
    return dcbs.Map(m.header, m.materials, m.cells, chunks, m.tail)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=("split", "terrain"))
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--triangles", type=int, default=90000)
    ap.add_argument("--grid", type=int, default=256)
    ap.add_argument("--material", type=int, default=5)
    a = ap.parse_args()
    m = dcbs.read(a.src)
    out = split_map(m, a.triangles) if a.mode == "split" else terrain_map(m, a.grid, a.material)
    size = dcbs.write(out, a.dst)
    c = out.counts()
    print("%s: %d chunks, %d vertices, %d strips, %d triangles, %.3f sent a triangle, %d bytes"
          % (a.dst, c["chunks"], c["vertices"], c["strips"], c["triangles"],
             c["sent"] / max(c["triangles"], 1), size))
    return 0


if __name__ == "__main__":
    sys.exit(main())
