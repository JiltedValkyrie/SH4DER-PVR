#!/usr/bin/env python3
"""SH4DER-PVR: rebuild a test map's triangle strips so fewer vertices are sent per triangle.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python tools/apex/stripify.py <in geometry.dcb> <out geometry.dcb> [--merge] [--swaps]
        [--max-strip N]

What it does, chunk by chunk:

1. Takes every triangle out of the chunk's strips, wound as the tile accelerator draws it, and
   drops the zero-area ones.
2. Welds vertices whose 32-byte records are equal, so triangles that touch share vertices.
3. Grows strips greedily: it starts from the unused triangle with the fewest unused neighbours,
   tries all three first edges, grows each forward, then turns the strip round and grows it
   from the other end, and keeps the longest. A strip only continues across an edge where the
   two triangles are wound the same way, so every triangle keeps its winding as drawn.
4. Orders the strips along a space-filling curve (Morton order of their centres), so strips
   that follow each other are near each other on screen.

Options:

    --merge        Joins chunks of the same cell and material into one chunk (up to the chunk
                   limit of 4096 vertices), so strips can cross the old chunk edges.
    --swaps        Lets a strip continue across the other open edge of its last triangle, or
                   turn round a strip with an odd vertex count, by sending one vertex again.
                   Each costs one sent vertex and one triangle the chip drops (a repeat wound
                   backwards, or a zero-area one), against two vertices for a new strip.
    --colour-tol N Welds vertices at the same position and texture coordinates whose colours
                   differ by at most N (0 to 255) in every channel from the first of them,
                   giving them that vertex's colour. The map's lighting is baked per face, so most shared corners differ
                   by a few levels. 0, the default, keeps every colour as it is.
    --max-strip N  The most vertices in one strip (default 256: a reader cuts chunks into
                   batches of at most 256 vertices and keeps whole strips in one batch).

Strips hold at least three vertices. The chunk records, materials, cells and the tables after
the indices are kept, so a reader of the old map reads the new one unchanged.
"""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dcbs  # noqa: E402

MAX_STRIP_DEFAULT = 256
EXACT_COMPONENT_MAX = 12     # components this small get the fewest strips by search


def colour_channels(argb):
    a = argb.astype(np.int64)
    return np.stack([(a >> s) & 255 for s in (24, 16, 8, 0)], axis=1)


def merge_close_colours(vtx, tol):
    """Gives vertices at the same position and texture coordinates one colour when their
    colours differ by at most `tol` in every channel from the first of them: each such group
    takes that first vertex's colour. Returns a copy."""
    out = vtx.copy()
    if tol <= 0:
        return out
    key = np.ascontiguousarray(np.column_stack([vtx["pos"].view("<u4").reshape(-1, 3),
                                                vtx["uv"].view("<u4").reshape(-1, 2)]))
    _, group = np.unique(key, axis=0, return_inverse=True)
    group = group.reshape(-1)
    ch = colour_channels(vtx["argb"])
    order = np.argsort(group, kind="stable")
    start = 0
    n = len(order)
    while start < n:
        end = start
        while end < n and group[order[end]] == group[order[start]]:
            end += 1
        members = list(order[start:end])
        while members:
            seed = members[0]
            near = [i for i in members if np.abs(ch[i] - ch[seed]).max() <= tol]
            out["argb"][near] = vtx["argb"][seed]
            members = [i for i in members if i not in near]
        start = end
    return out


def weld(vtx, tris):
    """Merges vertices whose position, texture coordinates and colour are equal (the two
    unused words are not compared; the first vertex's are kept). Returns the kept records and
    the triangles over them."""
    cmp = vtx.copy()
    cmp["keep"] = 0
    raw = cmp.view(np.dtype((np.void, cmp.dtype.itemsize)))
    _, first, inverse = np.unique(raw, return_index=True, return_inverse=True)
    order = np.argsort(first)
    rank = np.empty_like(order)
    rank[order] = np.arange(len(order))
    remap = rank[inverse.reshape(-1)]
    kept = vtx[first[order]]
    return kept, remap[tris]


class Stripper:
    """Greedy strip builder over one consistently wound triangle set."""

    def __init__(self, tris, swaps, max_strip):
        self.tris = [tuple(int(x) for x in t) for t in tris]
        self.swaps = swaps
        self.max_strip = max_strip
        self.used = [False] * len(self.tris)
        # directed edge (a, b) -> triangles that hold a then b in their winding
        self.by_edge = {}
        for i, (a, b, c) in enumerate(self.tris):
            for e in ((a, b), (b, c), (c, a)):
                self.by_edge.setdefault(e, []).append(i)
        self.neigh = []
        for i, (a, b, c) in enumerate(self.tris):
            n = set()
            for u, v in ((a, b), (b, c), (c, a)):
                n.update(self.by_edge.get((v, u), ()))
            n.discard(i)
            self.neigh.append(list(n))

    def _next_tri(self, u, v, taken):
        """An unused triangle holding the directed edge u -> v, and its third corner."""
        for t in self.by_edge.get((u, v), ()):
            if not self.used[t] and t not in taken:
                a, b, c = self.tris[t]
                if (a, b) == (u, v):
                    return t, c
                if (b, c) == (u, v):
                    return t, a
                return t, b
        return None, None

    def _grow(self, strip, taken):
        """Grows `strip` (a vertex list whose triangles are in `taken`) forward. With swaps on,
        repeats a vertex to follow a turn the strip cannot take as it is."""
        while len(strip) < self.max_strip:
            k = len(strip) - 2                       # the index the next triangle gets
            p, q = strip[-2], strip[-1]
            u, v = (p, q) if k % 2 == 0 else (q, p)
            t, x = self._next_tri(u, v, taken)
            if t is not None:
                strip.append(x)
                taken.add(t)
                continue
            if not self.swaps or k % 2 or len(strip) < 3 or len(strip) + 2 > self.max_strip:
                break
            # The last triangle is (r, p, q). Sending r again repeats that triangle with the
            # other parity (wound backwards, so the chip drops it as a back face), and the
            # strip then continues across its other open edge (r, q).
            r = strip[-3]
            t, x = self._next_tri(r, q, taken)
            if t is None:
                break
            strip.append(r)
            strip.append(x)
            taken.add(t)
        return strip

    def _reverse(self, strip):
        """The same triangles in the opposite order, wound the same, or None. A strip with an
        even vertex count reverses as it is; an odd one needs a repeated first vertex."""
        r = strip[::-1]
        if len(r) % 2 == 0:
            return r
        if not self.swaps:
            return None
        return [r[0]] + r

    def _try(self, start, rot):
        a, b, c = self.tris[start]
        first = [(a, b, c), (b, c, a), (c, a, b)][rot]
        strip = list(first)
        taken = {start}
        self._grow(strip, taken)
        rev = self._reverse(strip)
        if rev is not None and len(rev) < self.max_strip:
            taken2 = set(taken)
            strip2 = self._grow(rev, taken2)
            if len(taken2) > len(taken):
                return strip2, taken2
        return strip, taken

    def _components(self):
        """Sets of triangles joined by edges they can strip across."""
        seen = [False] * len(self.tris)
        out = []
        for i in range(len(self.tris)):
            if seen[i]:
                continue
            seen[i] = True
            comp = [i]
            stack = [i]
            while stack:
                j = stack.pop()
                for k in self.neigh[j]:
                    if not seen[k]:
                        seen[k] = True
                        comp.append(k)
                        stack.append(k)
            out.append(comp)
        return out

    def _strips_within(self, allowed):
        """Every strip that runs forward from any triangle of `allowed` in any of its three
        first edges, and every shorter piece of it: (vertices, triangles) pairs."""
        out = []
        for start in allowed:
            a, b, c = self.tris[start]
            for first in ((a, b, c), (b, c, a), (c, a, b)):
                strip = list(first)
                taken = {start}
                out.append((list(strip), frozenset(taken)))
                while len(strip) < self.max_strip:
                    k = len(strip) - 2
                    p, q = strip[-2], strip[-1]
                    u, v = (p, q) if k % 2 == 0 else (q, p)
                    t, x = self._next_tri(u, v, taken)
                    if t is None or t not in allowed:
                        break
                    strip.append(x)
                    taken.add(t)
                    out.append((list(strip), frozenset(taken)))
        return out

    def _exact_cover(self, comp):
        """The fewest strips that hold every triangle of a small component, by search."""
        cands = self._strips_within(set(comp))
        best = [None]

        def search(left, chosen):
            if best[0] is not None and len(chosen) >= len(best[0]):
                return
            if not left:
                best[0] = list(chosen)
                return
            pick = min(left)
            for strip, tris in cands:
                if pick in tris and tris <= left:
                    chosen.append(strip)
                    search(left - tris, chosen)
                    chosen.pop()
        search(frozenset(comp), [])
        return best[0]

    def run(self):
        strips = []
        for comp in self._components():
            if 1 < len(comp) <= EXACT_COMPONENT_MAX:
                for s in self._exact_cover(comp):
                    strips.append(s)
                for t in comp:
                    self.used[t] = True
        return strips + self._run_greedy()

    def _run_greedy(self):
        n = len(self.tris)
        free_n = [len(x) for x in self.neigh]
        # Buckets by unused-neighbour count, so the next start is found quickly.
        buckets = [set() for _ in range(4)]
        for i in range(n):
            buckets[min(free_n[i], 3)].add(i)
        strips = []
        while True:
            start = None
            for bset in buckets:
                while bset:
                    cand = bset.pop()
                    if not self.used[cand]:
                        start = cand
                        break
                if start is not None:
                    break
            if start is None:
                break
            best = None
            for rot in range(3):
                s, taken = self._try(start, rot)
                score = (len(taken), -len(s))
                if best is None or score > best[0]:
                    best = (score, s, taken)
            _, s, taken = best
            for t in taken:
                self.used[t] = True
            for t in taken:
                for m in self.neigh[t]:
                    if not self.used[m]:
                        old = min(free_n[m], 3)
                        free_n[m] -= 1
                        new = min(free_n[m], 3)
                        if new != old:
                            buckets[old].discard(m)
                            buckets[new].add(m)
            strips.append(s)
        return strips


def morton(p, lo, span):
    """A 30-bit Morton code of a position inside the box lo .. lo + span."""
    q = np.clip(((p - lo) / span * 1023.0).astype(np.int64), 0, 1023)
    code = 0
    for bit in range(10):
        for axis in range(3):
            code |= ((int(q[axis]) >> bit) & 1) << (3 * bit + axis)
    return code


def order_strips(strips, pos):
    lo = pos.min(axis=0)
    span = np.maximum(pos.max(axis=0) - lo, 1e-6)
    keyed = [(morton(pos[s].mean(axis=0), lo, span), s) for s in strips]
    keyed.sort(key=lambda x: x[0])
    return [s for _, s in keyed]


def split_by_vertices(vtx, strips, limit):
    """Cuts a strip list into groups whose vertices fit in `limit`, each with its own
    renumbered records. Strips stay whole."""
    groups = []
    cur = []
    used = {}
    for s in strips:
        fresh = len({v for v in s if v not in used})
        if cur and len(used) + fresh > limit:
            groups.append((cur, used))
            cur, used = [], {}
        for v in s:
            if v not in used:
                used[v] = len(used)
        cur.append(s)
    if cur:
        groups.append((cur, used))
    out = []
    for g, used in groups:
        inv = np.empty(len(used), dtype=np.int64)
        for v, k in used.items():
            inv[k] = v
        out.append((vtx[inv], [[used[v] for v in s] for s in g]))
    return out


def restrip_group(vtx, tris, swaps, max_strip, colour_tol):
    kept, wt = weld(merge_close_colours(vtx, colour_tol), tris)
    strips = Stripper(wt, swaps, max_strip).run()
    strips = order_strips(strips, kept["pos"].astype(np.float64))
    return split_by_vertices(kept, strips, dcbs.CHUNK_VERTS_MAX)


def restrip_map(m, merge=False, swaps=False, max_strip=MAX_STRIP_DEFAULT, colour_tol=0):
    groups = []
    if merge:
        key_of = {}
        for c in m.chunks:
            key = (c.flags, c.material)
            if key not in key_of:
                key_of[key] = len(groups)
                groups.append([])
            groups[key_of[key]].append(c)
    else:
        groups = [[c] for c in m.chunks]
    chunks = []
    for g in groups:
        vtx = np.concatenate([c.vtx for c in g])
        tris = []
        base = 0
        for c in g:
            t = c.triangles()
            if len(t):
                tris.append(t + base)
            base += len(c.vtx)
        if not tris:
            continue
        tris = np.concatenate(tris)
        for kv, ks in restrip_group(vtx, tris, swaps, max_strip, colour_tol):
            chunks.append(dcbs.Chunk(g[0].material, kv, ks, g[0].flags, g[0].extra))
    chunks.sort(key=lambda c: c.flags)
    return dcbs.Map(m.header, m.materials, m.cells, chunks, m.tail)


def _corner_key(geo, t):
    k = [geo[t[0]], geo[t[1]], geo[t[2]]]
    j = k.index(min(k))
    return tuple(k[j:] + k[:j]), [int(t[(j + i) % 3]) for i in range(3)]


def check_same_triangles(a, b, colour_tol=0):
    """1 when map b draws what map a draws: every triangle of a is in b with the same positions
    and texture coordinates at each corner, wound the same, with colours that differ by at most
    `colour_tol` in every channel; and every extra triangle of b is a triangle of a wound
    backwards (a strip swap's repeat, which the chip drops on a culled material and draws over
    itself on a two-sided one)."""
    def tri_set(m):
        out = {}
        for c in m.chunks:
            geo = [r["pos"].tobytes() + r["uv"].tobytes() for r in c.vtx]
            ch = colour_channels(c.vtx["argb"])
            for t in c.triangles():
                key, rot = _corner_key(geo, t)
                out.setdefault(key, []).append(np.concatenate([ch[r] for r in rot]))
        return out
    sa, sb = tri_set(a), tri_set(b)
    for key, ca in sa.items():
        cb = sb.get(key, [])
        if len(cb) < len(ca):
            return False
        for x in ca:
            if min(np.abs(x - y).max() for y in cb) > colour_tol:
                return False
    for key, cb in sb.items():
        extra = len(cb) - len(sa.get(key, []))
        if extra <= 0:
            continue
        back = (key[0], key[2], key[1])
        j = back.index(min(back))
        if back[j:] + back[:j] not in sa:
            return False
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--merge", action="store_true")
    ap.add_argument("--swaps", action="store_true")
    ap.add_argument("--max-strip", type=int, default=MAX_STRIP_DEFAULT)
    ap.add_argument("--colour-tol", type=int, default=0,
                    help="weld vertices whose colours differ by at most this per channel")
    ap.add_argument("--no-check", action="store_true", help="skip the same-triangles check")
    a = ap.parse_args()
    m = dcbs.read(a.src)
    out = restrip_map(m, a.merge, a.swaps, a.max_strip, a.colour_tol)
    before, after = m.counts(), out.counts()
    after["repeats"] = after["triangles"] - before["triangles"]
    after["triangles"] = before["triangles"]
    if not a.no_check and not check_same_triangles(m, out, a.colour_tol):
        raise SystemExit("the new strips do not draw the same triangles")
    size = dcbs.write(out, a.dst)
    for name, c in (("in", before), ("out", after)):
        print("%-4s chunks %5d  vertices %7d  strips %6d  sent %7d  triangles %7d  "
              "sent per triangle %.3f" % (name, c["chunks"], c["vertices"], c["strips"],
                                          c["sent"], c["triangles"],
                                          c["sent"] / max(c["triangles"], 1)))
    print("swap repeats (dropped by the chip on culled materials): %d" % after["repeats"])
    print("wrote %s (%d bytes)" % (a.dst, size))
    return 0


if __name__ == "__main__":
    sys.exit(main())
