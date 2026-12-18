#!/usr/bin/env python3
"""SH4DER-PVR: what one view of a test map costs the PowerVR, worked out on the PC.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python tools/apex/apex_report.py <geometry.dcb> [--frames 0,120,240 | --orbit N]
        [--eye x,y,z --at x,y,z] [--budget <apex_budget.py>] [--uv16] [--offset]
        [--strip-len 1|2|4|6] [--csv out.csv]

The camera is the one the submit-path bench uses: it circles the map's centre at 0.95 of the
map's largest half-extent, 0.55 of it above the centre, turning 0.0065 radians a frame, with
world z up, a focal length of 420 pixels on a 640 x 480 screen and the near plane at 0.0625.
`--frames` picks bench frames, `--orbit N` takes N frames spread round the whole circle, and
`--eye` with `--at` gives a camera of your own.

For each view it draws nothing; it counts what the tile accelerator (TA) and the pixel stages
would get when every chunk whose box is in view is sent whole, as the fast mesh path sends it:

    sent triangles       triangles in the chunks whose box is in view (back faces included,
                         since the chip culls them)
    on screen            sent triangles in front of the near plane whose box touches the screen
    vertices per tri     vertices sent over triangles sent (each strip costs its length)
    tiles per triangle   32 x 32 tiles in each on-screen triangle's box: the TA lists a strip
                         in every tile its box touches, and the pixel stages set up each
                         triangle once in each tile it is listed in
    object list words    one 32-bit word per piece of strip (the TA cuts strips into pieces
                         of at most --strip-len triangles, 6 by default) per tile any of its
                         triangles touches
    parameter bytes      what the TA stores: each piece of strip keeps three header words
                         and its own vertices (pieces next to each other both keep the two
                         vertices they share); a vertex is 6 words textured, 5 with 16-bit
                         texture coordinates (--uv16), one more with the offset colour
                         (--offset), and 4 words for a material with no texture
    band split           the same counts for the three screen bands of five tile rows each
                         (rows 0-4, 5-9, 10-14); a triangle whose box crosses a band edge is
                         counted in each band it touches

With `--budget` it also feeds the measured vertices per triangle, tiles per triangle and band
duplication into the budget model (`apex_budget.py`, scheme C: three bands, two parameter
sets, tuned object bins) and prints the parameter-buffer bytes the model gives and the largest
triangle count each part of the chain allows.

The strip length is set by each polygon header: the group bit (bit 23 of the command word)
and the strip length (bits 18-19). A header with the group bit clear keeps the length the TA
last had, which is two triangles after start-up; KallistiOS's pvr_poly_compile in the copy
used here sets neither, so a program that does not set them gets pieces of two. Measured on the
console, the bytes stored match `--strip-len 2` within 1% for headers built that way.

Triangles that cross the near plane go to the clipping path in a real program; here they are
counted, then left out of the tile and byte counts.
"""
import argparse
import importlib.util
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dcbs  # noqa: E402

SCREEN_W = 640
SCREEN_H = 480
TILE = 32
TILES_X = SCREEN_W // TILE
TILES_Y = SCREEN_H // TILE
FOCAL = 420.0
NEAR_Z = 0.0625
FAR_Z = 1000.0
ORBIT_RADIUS_K = 0.95
ORBIT_HEIGHT_K = 0.55
ORBIT_TURN = 0.0065
STRIP_PIECE = 6                 # strip length the headers ask for (--strip-len)
PIECE_HEADER_WORDS = 3          # ISP/TSP word, TSP word, texture word
VTX_WORDS_TEX = 6               # x y z u v base colour (32-bit u and v)
VTX_WORDS_PLAIN = 4             # x y z base colour, for a material with no texture
NO_TEXTURE = 0xffffffff
BAND_ROWS = ((0, 4), (5, 9), (10, 14))
DEFAULT_BUDGET = r"J:\dev\kosmos-scratch\apex\apex_budget.py"


class Flat:
    """The map flattened once: every triangle slot of every strip, in the order sent."""

    def __init__(self, m, strip_piece=STRIP_PIECE):
        pos = []
        slots = []      # (a, b, c) global vertex numbers, as drawn
        strip_of = []
        piece_of = []
        chunk_of = []
        strip_len = []
        strip_chunk = []
        strip_tex = []
        npiece = 0
        base = 0
        for ci, c in enumerate(m.chunks):
            pos.append(c.vtx["pos"].astype(np.float64))
            for s in c.strips:
                sid = len(strip_len)
                strip_len.append(len(s))
                strip_chunk.append(ci)
                strip_tex.append(m.material_tag(c.material) != NO_TEXTURE)
                for k in range(len(s) - 2):
                    a, b, cc = s[k] + base, s[k + 1] + base, s[k + 2] + base
                    slots.append((b, a, cc) if k & 1 else (a, b, cc))
                    strip_of.append(sid)
                    piece_of.append(npiece + k // strip_piece)
                    chunk_of.append(ci)
                npiece += (len(s) - 2 + strip_piece - 1) // strip_piece
            base += len(c.vtx)
        self.pos = np.concatenate(pos)
        self.slots = np.array(slots, dtype=np.int64)
        self.strip_of = np.array(strip_of, dtype=np.int64)
        self.piece_of = np.array(piece_of, dtype=np.int64)
        self.chunk_of = np.array(chunk_of, dtype=np.int64)
        self.strip_len = np.array(strip_len, dtype=np.int64)
        self.strip_chunk = np.array(strip_chunk, dtype=np.int64)
        self.strip_tex = np.array(strip_tex, dtype=bool)
        self.npiece = npiece
        self.strip_piece = strip_piece
        a, b, c = (self.pos[self.slots[:, i]] for i in range(3))
        self.zero_area = np.linalg.norm(np.cross(b - a, c - a), axis=1) == 0.0
        self.box_lo = np.array([c.box()[0] for c in m.chunks], dtype=np.float64)
        self.box_hi = np.array([c.box()[1] for c in m.chunks], dtype=np.float64)
        allp = self.pos
        self.map_lo = allp.min(axis=0)
        self.map_hi = allp.max(axis=0)


def orbit_camera(flat, frame):
    centre = 0.5 * (flat.map_lo + flat.map_hi)
    half = float((0.5 * (flat.map_hi - flat.map_lo)).max())
    a = frame * ORBIT_TURN
    eye = centre + np.array([half * ORBIT_RADIUS_K * np.cos(a),
                             half * ORBIT_RADIUS_K * np.sin(a),
                             half * ORBIT_HEIGHT_K])
    return eye, centre


def view_basis(eye, at):
    fw = at - eye
    fw = fw / np.linalg.norm(fw)
    rt = np.array([fw[1], -fw[0], 0.0])
    rt = rt / np.linalg.norm(rt)
    up = np.cross(rt, fw)
    return rt, up, fw


def to_view(p, eye, basis):
    rt, up, fw = basis
    d = p - eye
    return np.stack([d @ rt, d @ up, d @ fw], axis=-1)


def chunk_visible(flat, eye, basis):
    """The bench's box test: a chunk is culled when all eight corners of its box are outside
    one plane of the view (near, far, the four screen sides)."""
    kx = SCREEN_W * 0.5 / FOCAL
    ky = SCREEN_H * 0.5 / FOCAL
    corners = []
    for c in range(8):
        corners.append(np.stack([flat.box_hi[:, 0] if c & 1 else flat.box_lo[:, 0],
                                 flat.box_hi[:, 1] if c & 2 else flat.box_lo[:, 1],
                                 flat.box_hi[:, 2] if c & 4 else flat.box_lo[:, 2]], axis=1))
    v = np.stack([to_view(c, eye, basis) for c in corners], axis=1)   # chunks x 8 x 3
    x, y, z = v[..., 0], v[..., 1], v[..., 2]
    outside = [z < NEAR_Z, z > FAR_Z, x > kx * z, x < -kx * z, y > ky * z, y < -ky * z]
    culled = np.zeros(len(flat.box_lo), dtype=bool)
    for o in outside:
        culled |= o.all(axis=1)
    return ~culled


def measure(flat, eye, at, vtx_words):
    basis = view_basis(eye, at)
    vis_chunk = chunk_visible(flat, eye, basis)
    sent = vis_chunk[flat.chunk_of]
    sent_strips = vis_chunk[flat.strip_chunk]
    v = to_view(flat.pos, eye, basis)
    z = v[:, 2]
    zs = np.where(z > NEAR_Z, z, 1.0)
    sx = SCREEN_W * 0.5 + FOCAL * v[:, 0] / zs
    sy = SCREEN_H * 0.5 - FOCAL * v[:, 1] / zs
    tri = flat.slots
    near_cut = (z[tri] <= NEAR_Z).any(axis=1)
    tx = sx[tri]
    ty = sy[tri]
    x0, x1 = np.floor(tx.min(axis=1)), np.floor(tx.max(axis=1))
    y0, y1 = np.floor(ty.min(axis=1)), np.floor(ty.max(axis=1))
    on = sent & ~near_cut & (x1 >= 0) & (y1 >= 0) & (x0 < SCREEN_W) & (y0 < SCREEN_H)
    t0x = np.clip(x0 // TILE, 0, TILES_X - 1).astype(np.int64)
    t1x = np.clip(x1 // TILE, 0, TILES_X - 1).astype(np.int64)
    t0y = np.clip(y0 // TILE, 0, TILES_Y - 1).astype(np.int64)
    t1y = np.clip(y1 // TILE, 0, TILES_Y - 1).astype(np.int64)
    ntiles = np.where(on, (t1x - t0x + 1) * (t1y - t0y + 1), 0)
    # Picture winding: x right, y up. Counter-clockwise faces the eye (PVR_CULLING_CW).
    px, py = tx, -ty
    area2 = (px[:, 1] - px[:, 0]) * (py[:, 2] - py[:, 0]) - \
            (px[:, 2] - px[:, 0]) * (py[:, 1] - py[:, 0])
    front = on & (area2 > 0) & ~flat.zero_area

    real = ~flat.zero_area
    n_sent_slots = int(sent.sum())
    n_sent = int((sent & real).sum())
    n_on = int((on & real).sum())
    verts_sent = int(flat.strip_len[sent_strips].sum())

    # (piece, tile) pairs: one object list word each.
    idx = np.nonzero(on)[0]
    w = (t1x - t0x + 1)[idx]
    h = (t1y - t0y + 1)[idx]
    cnt = w * h
    rep = np.repeat(np.arange(len(idx)), cnt)
    first = np.repeat(np.cumsum(cnt) - cnt, cnt)
    k = np.arange(len(rep)) - first
    tile_x = t0x[idx][rep] + k % w[rep]
    tile_y = t0y[idx][rep] + k // w[rep]
    tile_id = tile_y * TILES_X + tile_x
    piece = flat.piece_of[idx][rep]
    ol_words = len(np.unique(piece * (TILES_X * TILES_Y) + tile_id))

    # Stored parameters: per piece, the header and (slots in it + 2) vertices.
    sent_slot_strips = flat.strip_len[sent_strips] - 2
    pieces = (sent_slot_strips + flat.strip_piece - 1) // flat.strip_piece
    stored_vtx = sent_slot_strips + 2 * pieces
    words = np.where(flat.strip_tex[sent_strips], vtx_words, VTX_WORDS_PLAIN)
    param_bytes = 4 * (PIECE_HEADER_WORDS * int(pieces.sum()) + int((words * stored_vtx).sum()))

    bands = []
    for r0, r1 in BAND_ROWS:
        inb = on & (t1y >= r0) & (t0y <= r1)
        bt = np.where(inb, (t1x - t0x + 1) * (np.minimum(t1y, r1) - np.maximum(t0y, r0) + 1), 0)
        bands.append((int((inb & real).sum()), int(bt.sum())))
    band_tris = sum(b[0] for b in bands)

    return {
        "chunks_sent": int(vis_chunk.sum()),
        "slots_sent": n_sent_slots,
        "tris_sent": n_sent,
        "tris_on": n_on,
        "tris_front": int(front.sum()),
        "near_cut": int((sent & near_cut & real).sum()),
        "verts_sent": verts_sent,
        "vt": verts_sent / max(n_sent, 1),
        "tiles_per_tri": float(ntiles[on & real].sum()) / max(n_on, 1),
        "setups": int(ntiles.sum()),
        "ol_words": ol_words,
        "pieces": int(pieces.sum()),
        "param_bytes": param_bytes,
        "bands": bands,
        "band_dup": band_tris / max(n_on, 1),
        "tile_hist": np.bincount(np.minimum(ntiles[on & real], 9), minlength=10)[1:],
    }


def load_budget(path):
    spec = importlib.util.spec_from_file_location("apex_budget", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def budget_lines(bm, r):
    """Scheme C of the budget model with this view's measured figures put in."""
    s = bm.base(name="C measured", bands=3, sets=2, dup=r["band_dup"], bin_words=32, ovf=8,
                tris=r["tris_on"], vt=r["vt"], setups=r["tiles_per_tri"])
    tex = 3.0e6
    used = bm.vram_used(s)
    param_frame = r["tris_on"] * r["vt"] * r["band_dup"] * bm.PARAM_MEAS_TEX
    cpu, pvr, frame = bm.times_ms(s)
    limits, limiting = bm.max_tris(s, tex)
    return [
        "  budget model, scheme C (3 bands, 2 sets, 32-word bins, overflow 8, 3 MB textures):",
        "    parameter bytes a frame (tris x V/T x band dup x %.1f B): %.0f KB"
        % (bm.PARAM_MEAS_TEX, param_frame / 1024.0),
        "    video memory used beside textures: %.2f MB, free for textures %.2f MB"
        % (used / 1e6, (bm.VRAM_BYTES - used) / 1e6),
        "    CPU %.1f ms, PVR %.1f ms, frame %.1f ms at this triangle count" % (cpu, pvr, frame),
        "    largest triangle count: CPU %d, PVR %d, video memory %d (first limit: %s)"
        % (limits["CPU"], limits["PVR"], limits["VRAM"], limiting),
    ]


def report_lines(name, r, bm):
    kb = 1.0 / 1024.0
    out = [
        "%s" % name,
        "  chunks sent %d, triangles sent %d (on screen %d, facing the eye %d, cut by the "
        "near plane %d)" % (r["chunks_sent"], r["tris_sent"], r["tris_on"], r["tris_front"],
                            r["near_cut"]),
        "  vertices sent %d: %.3f a triangle" % (r["verts_sent"], r["vt"]),
        "  tiles per on-screen triangle %.3f (ISP setups %d); by tile count 1..9+: %s"
        % (r["tiles_per_tri"], r["setups"], " ".join(str(int(x)) for x in r["tile_hist"])),
        "  strip pieces %d, object list words %d (%.0f KB)"
        % (r["pieces"], r["ol_words"], 4 * r["ol_words"] * kb),
        "  parameter bytes stored by the TA: %.0f KB (%.1f B a sent triangle)"
        % (r["param_bytes"] * kb, r["param_bytes"] / max(r["tris_sent"], 1)),
        "  bands (triangles, ISP setups): %s; band duplication %.3f"
        % (", ".join("%d/%d" % b for b in r["bands"]), r["band_dup"]),
    ]
    if bm is not None:
        out += budget_lines(bm, r)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("map")
    ap.add_argument("--frames", default="0")
    ap.add_argument("--orbit", type=int, default=0)
    ap.add_argument("--eye")
    ap.add_argument("--at")
    ap.add_argument("--budget", default=DEFAULT_BUDGET)
    ap.add_argument("--no-budget", action="store_true")
    ap.add_argument("--uv16", action="store_true")
    ap.add_argument("--offset", action="store_true")
    ap.add_argument("--strip-len", type=int, default=STRIP_PIECE, choices=(1, 2, 4, 6))
    ap.add_argument("--csv")
    a = ap.parse_args()
    m = dcbs.read(a.map)
    flat = Flat(m, a.strip_len)
    vw = VTX_WORDS_TEX - (1 if a.uv16 else 0) + (1 if a.offset else 0)
    bm = None if a.no_budget or not os.path.isfile(a.budget) else load_budget(a.budget)
    views = []
    if a.eye and a.at:
        views.append(("camera eye %s at %s" % (a.eye, a.at),
                      np.array([float(x) for x in a.eye.split(",")]),
                      np.array([float(x) for x in a.at.split(",")])))
    else:
        if a.orbit:
            step = 2 * np.pi / ORBIT_TURN / a.orbit
            frames = [int(round(i * step)) for i in range(a.orbit)]
        else:
            frames = [int(x) for x in a.frames.split(",")]
        for f in frames:
            eye, at = orbit_camera(flat, f)
            views.append(("bench frame %d" % f, eye, at))
    c = m.counts()
    print("%s: %d chunks, %d vertices, %d strips, %d triangles, %.3f vertices sent a "
          "triangle over the whole map" % (a.map, c["chunks"], c["vertices"], c["strips"],
                                           c["triangles"], c["sent"] / max(c["triangles"], 1)))
    rows = []
    for name, eye, at in views:
        r = measure(flat, eye, at, vw)
        print("\n".join(report_lines(name, r, bm)))
        rows.append((name, r))
    if len(rows) > 1:
        on = [r["tris_on"] for _, r in rows]
        print("over %d views: on-screen triangles min %d, mean %d, max %d"
              % (len(rows), min(on), int(np.mean(on)), max(on)))
    if a.csv:
        with open(a.csv, "w") as f:
            f.write("view,tris_sent,tris_on,tris_front,verts_sent,vt,tiles_per_tri,setups,"
                    "ol_words,param_bytes,band_dup\n")
            for name, r in rows:
                f.write("%s,%d,%d,%d,%d,%.4f,%.4f,%d,%d,%d,%.4f\n"
                        % (name, r["tris_sent"], r["tris_on"], r["tris_front"], r["verts_sent"],
                           r["vt"], r["tiles_per_tri"], r["setups"], r["ol_words"],
                           r["param_bytes"], r["band_dup"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
