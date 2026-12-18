#!/usr/bin/env python3
"""SH4DER-PVR: build the Apex test maps from the bench map, one folder each.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python tools/apex/make_maps.py <bench map folder> <out folder>

The bench map folder holds geometry.dcb and textures.pak. Each map goes in its own folder
under <out folder>, with a copy of textures.pak, so a program built with --map-dir pointing
at that folder reads it unchanged:

    real-restrip   the bench map with new strips, chunks of one cell and material joined;
                   the same triangles, vertex records and colours
    dense-090k     the bench map cut into about 90,000 triangles (densify.py split), then
    dense-120k     strips rebuilt across chunk edges as above; the picture is the bench
    dense-150k     map's
    dense-200k
    terrain-200k   rolling hills of 2 x 384 x 384 small triangles over the map's ground
                   plane (densify.py terrain)

It prints each map's counts and a cost report for bench frame 0 (apex_report.py), and writes
the same to <out folder>/maps.txt.
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TERRAIN_GRID = 384
DENSE = (("dense-090k", 90000), ("dense-120k", 120000), ("dense-150k", 150000),
         ("dense-200k", 200000))


def run(args, log):
    r = subprocess.run([sys.executable, "-B"] + args, capture_output=True, text=True)
    log.write(r.stdout)
    sys.stdout.write(r.stdout)
    if r.returncode:
        sys.stderr.write(r.stderr)
        raise SystemExit("failed: %s" % " ".join(args))


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    src, out = sys.argv[1], sys.argv[2]
    geo = os.path.join(src, "geometry.dcb")
    pak = os.path.join(src, "textures.pak")
    strip = os.path.join(HERE, "stripify.py")
    dens = os.path.join(HERE, "densify.py")
    report = os.path.join(HERE, "apex_report.py")
    os.makedirs(out, exist_ok=True)
    tmp = os.path.join(out, "_split.dcb")
    with open(os.path.join(out, "maps.txt"), "w") as log:
        jobs = [("real-restrip", [[strip, geo, "{dst}", "--merge"]])]
        for name, n in DENSE:
            jobs.append((name, [[dens, "split", geo, tmp, "--triangles", str(n)],
                                [strip, tmp, "{dst}", "--merge"]]))
        jobs.append(("terrain-200k", [[dens, "terrain", geo, "{dst}", "--grid",
                                       str(TERRAIN_GRID)]]))
        for name, steps in jobs:
            folder = os.path.join(out, name)
            os.makedirs(folder, exist_ok=True)
            dst = os.path.join(folder, "geometry.dcb")
            log.write("== %s\n" % name)
            print("== %s" % name, flush=True)
            for step in steps:
                run([x.replace("{dst}", dst) for x in step], log)
            shutil.copyfile(pak, os.path.join(folder, "textures.pak"))
            run([report, dst, "--frames", "0"], log)
    return 0


if __name__ == "__main__":
    sys.exit(main())
