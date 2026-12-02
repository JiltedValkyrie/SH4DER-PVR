#!/usr/bin/env python3
"""SH4DER-PVR: the camera-turn cost test (the turn plan's step 0), build script.  Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/psm/turncost/build.py --tag <new tag> [--pad 0|8192] [--pad-mn 0|4096|8192] [--pad-lut 0|256|8192] [--t14] [--sphere] [--split] [--cground] [--uniform] [--no-gtex] [--fade] [--ship] [--keep] [--sink-inline] [--out <dir>] [--cdi-dir <dir>] [--mkdcdisc <exe>]
                                      [--sh4zam <dir>] [--sh4zam-dce <dir>] [--host-only] [--elf-only]

The program is the walled square (demo/psm/psm_dc.c, SQUARE=square) built with PSM_VIEWCOST and VC_PART 8: it boots into
the script of demo/psm/psm_viewcost.h (36 stages: routes B and A; the sky, the boot view, down; still, still with the
placement forced every frame, turning; the plain placement f0 and all three options f7), times p0 in its three steps,
and ends on two text pages and the graphs (Start on the last page runs it again). --pad puts that many bytes between
mclip and mscr in psm_frame_t (PSM_PAD_MCLIP, the plan's 2a); build one image with 0 and one with 8192 for the A/B.
8192 is psm_scene.h's default since the A/B of 2026-11-28; --pad always passes the value, so an image says what it has.

Run it in an MSYS2 shell where the KallistiOS environment is sourced (kos-cc on the PATH, KOS_BASE set). It fetches
nothing and touches no file outside --out (default build/psm_turncost) and --cdi-dir (default out/cdi). Steps, each
refusing to go on when it fails:

  1 host tests  demo/psm/test/psm_viewcost_test.c with VC_PART 8, and test/viewcull_test.c, with the host compiler
  2 inputs      pvr_scene_begin_rtt declared under KOS_BASE; the Fantasy Town Kit zip for the square (no stand-in boxes)
  3 elf         make in a build folder of its own, <out>/<tag>, then a copy to <out>/psm-turncost-<tag>.elf. A tag whose
                folder or ELF is there is refused: pick a new --tag
  4 image       mkdcdisc -> <cdi-dir>/psm-turncost-<tag>.cdi and the build note .txt beside it; never overwritten

--host-only stops after step 1, --elf-only after step 3 (no mkdcdisc needed).

--short builds the short run instead (VC_PART 9: 18 stages, 1,980 frames): the boot view on routes B and A,
still and turning 90 degrees a second, at f7 and at four ground sizes (the full lattice, about 2,300, 1,200 and 400
triangles), then route A's full ground turning with f0 and the sky once; and it turns every switch of the turn plan on
(--ship --keep --bound --ground --vis --cast --fast --sq, and --gtex --ckeep --sink-inline --cold). Its pages
add the rs split and the parts no step timed.

The --t14 set (a read of a build's ELF's operand cache sets): --t14 is the cache layout alone, --pad-mv 2720 --pad-mn
4096 --pad-mkind 4096 --pad-mt 2048 --pad-mscr 4096 --pad-mcol 2048 --pad-lut 256 --align16k (psm_dc.c's frame, scene and
occlusion on 16 KB, so each array's set is its offset); --sphere (every stage +262144, PSM_PLACE_SPHERE), --split
(SH4DER_PSM_RASTER_SPLIT 1) and --cground (every stage +524288, PSM_COLOUR_GROUND) are the other three switches, one each
for an A/B; --t14-all is all four. --uniform (SH4DER_PSM_RASTER_UNIFORM 1) compares route B's ground on a uniform map
through one matrix straight into texels (SH4ZAM-DCE's shz_dce_shadow_compare_uniform); it acts only where route B compares
the ground a vertex, so it is not in --t14-all, and with --short it needs --no-gtex (the short run's ground picture, every
stage +65536, takes that compare away: host count, no ground vertex is compared a frame with it).

--fade builds the shadow fade test instead of the script (PSM_FADESWEEP, with --short's switches): route A on the closed
square, the full ground, the movers frozen, the sun fixed; ten settings (OFF: the map pass and no layer, the reference;
FULL: the layer with no fade; the layer faded over 5 m to D 8, 10, 12, 15, 20, 25, 30 m; D75, which leaves no cell out)
over three camera moves (forward 20 m and back, a full turn on the spot, a circle of 5 m), each twice: once for the frame
time, once waiting for every render for the PVR's time. The tables are demo/psm/psm_fade_sweep.h; the routines
include/sh4der_distfade.h, sh4der_campath.h and sh4der_costsweep.h. 14,600 frames, about 6 to 7 minutes (ESTIMATE); it
ends on two text pages, Start on the last page runs it again. Its host test is demo/psm/test/psm_fade_test.c.
"""
import argparse
import hashlib
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
ZIP = os.path.join(ROOT, "demo", "psm", "assets", "_dl", "kenney_fantasy-town-kit_2.0.zip")


def run(step, argv):
    print("== %s: %s" % (step, " ".join(argv)), flush=True)
    r = subprocess.run(argv, cwd=ROOT)
    if r.returncode:
        raise SystemExit("%s failed (rc %d)" % (step, r.returncode))


def git(*args):
    return subprocess.run(["git"] + list(args), cwd=ROOT, stdout=subprocess.PIPE, check=True).stdout


def tree_state():
    """(HEAD, branch, sha256 of the working tree against HEAD, [changed files]) for the library."""
    head = git("rev-parse", "HEAD").decode().strip()
    branch = git("rev-parse", "--abbrev-ref", "HEAD").decode().strip()
    h = hashlib.sha256()
    h.update(git("diff", "HEAD"))
    files = [l[3:].strip().strip('"') for l in git("status", "--porcelain").decode().splitlines()]
    for f in sorted(l for l in git("ls-files", "--others", "--exclude-standard").decode().splitlines()):
        h.update(b"\0untracked\0" + f.encode())
        try:
            with open(os.path.join(ROOT, f), "rb") as fh:
                h.update(fh.read())
        except OSError:
            pass
    return head, branch, h.hexdigest(), files


def has_rtt(kos_base):
    try:
        with open(os.path.join(kos_base, "kernel", "arch", "dreamcast", "include", "dc", "pvr.h"), encoding="utf-8", errors="replace") as f:
            return "pvr_scene_begin_rtt" in f.read()
    except OSError:
        return False


def main():
    ap = argparse.ArgumentParser(description="Build the camera-turn cost test image (vc-g).")
    ap.add_argument("--tag", required=True)
    ap.add_argument("--pad", type=int, default=8192, choices=(0, 8192))
    ap.add_argument("--pad-mn", type=int, default=0, choices=(0, 4096, 8192), help="PSM_PAD_MN, the turn plan's 2b (t14: 4096)")
    ap.add_argument("--pad-mv", type=int, default=0, choices=(0, 2720), help="t14: PSM_PAD_MV, bytes before the scene's mv")
    ap.add_argument("--pad-mkind", type=int, default=0, choices=(0, 4096), help="t14: PSM_PAD_MKIND, between mn and mkind")
    ap.add_argument("--pad-mt", type=int, default=0, choices=(0, 2048), help="t14: PSM_PAD_MT, between mt and mstart")
    ap.add_argument("--pad-mscr", type=int, default=0, choices=(0, 4096), help="t14: PSM_PAD_MSCR, between the frame's mscr and mcol")
    ap.add_argument("--pad-mcol", type=int, default=0, choices=(0, 2048), help="t14: PSM_PAD_MCOL, between mcol and mtri")
    ap.add_argument("--align16k", action="store_true", help="t14: PSM_ALIGN_16K=1, the frame, scene and occlusion on 16 KB")
    ap.add_argument("--t14", action="store_true", help="t14's cache layout: every pad above at its value, --pad-lut 256 and --align16k")
    ap.add_argument("--sphere", action="store_true", help="t14: every stage +262144, PSM_PLACE_SPHERE (the blocks as spheres, one batch)")
    ap.add_argument("--split", action="store_true", help="t14: SH4DER_PSM_RASTER_SPLIT=1, route B's raster clip out of line, a short path inside")
    ap.add_argument("--cground", action="store_true", help="t14: every stage +524288, PSM_COLOUR_GROUND (the ground's colours, sh4der_colour_ground)")
    ap.add_argument("--t14-all", action="store_true", help="--t14 --sphere --split --cground")
    ap.add_argument("--uniform", action="store_true", help="t14: SH4DER_PSM_RASTER_UNIFORM=1, route B's ground compare on a uniform map in one matrix (with --short: --no-gtex)")
    ap.add_argument("--no-gtex", action="store_true", help="after --short: no ground picture (PSM_GTEX_B off), so route B compares the ground a vertex")
    ap.add_argument("--ship", action="store_true", help="every stage with the lazy plan and the colour table + seen only (VC_SHIP_OPT 56)")
    ap.add_argument("--keep", action="store_true", help="every stage +256: PSM_KEEP_SUN and the sun stepped a clock minute (the turn plan's step 2)")
    ap.add_argument("--sink-inline", action="store_true", help="PSM_SINK_INLINE=1: the sink's hot path inline (step 2 b)")
    ap.add_argument("--bound", action="store_true", help="the closed square (SQUARE=closed) and every stage +512: PSM_WORLD_BOUND and its fog (the world step)")
    ap.add_argument("--ground", action="store_true", help="every stage +128: PSM_PLACE_GROUND, the ground window culled a block at a time (step 4)")
    ap.add_argument("--vis", action="store_true", help="every stage +1024: PSM_PLACE_VIS, the models' seen marks kept on a still camera (step 4)")
    ap.add_argument("--cast", action="store_true", help="every stage +2048: PSM_KEEP_CAST, route B's static casters' map kept between sun steps (needs --bound)")
    ap.add_argument("--fast", action="store_true", help="every stage +4096: route A's map pass in its fast form (psm_send_map_fast, the store queue direct)")
    ap.add_argument("--sq", action="store_true", help="every stage +8192: the screen's ground and model strips straight to the store queue (psm_sink_t.fast)")
    ap.add_argument("--gtex", action="store_true", help="every stage +65536: PSM_GTEX_B, route B's ground shadow as a picture (needs --cast)")
    ap.add_argument("--ckeep", action="store_true", help="every stage +131072: PSM_KEEP_COLOUR, the colours kept on a still camera (needs --keep)")
    ap.add_argument("--cold", action="store_true", help="PSM_COLD=1: load, text and page code marked cold, out of the frame's code (step 4 c)")
    ap.add_argument("--short", action="store_true", help="VC_PART 9, the short run (vc-h): the boot view at four ground sizes, every switch on")
    ap.add_argument("--fade", action="store_true", help="the shadow fade test (PSM_FADESWEEP, psm_fade_sweep.h) with --short's switches, in place of the script")
    ap.add_argument("--pad-lut", type=int, default=0, choices=(0, 256, 8192), help="PSM_PAD_LUT, 2d (t14: 256)")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "psm_turncost"))
    ap.add_argument("--cdi-dir", default=os.path.join(ROOT, "out", "cdi"))
    ap.add_argument("--mkdcdisc", default=os.environ.get("MKDCDISC", "mkdcdisc"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--make", default=os.environ.get("MAKE", "make"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--sh4zam-dce", default=os.path.join(ROOT, "third_party", "sh4zam-dce"))
    ap.add_argument("--host-only", action="store_true")
    ap.add_argument("--elf-only", action="store_true")
    a = ap.parse_args()
    if a.fade:
        a.short = True
    if a.short:
        a.ship = a.keep = a.bound = a.ground = a.vis = a.cast = a.fast = a.sq = a.gtex = a.ckeep = a.sink_inline = a.cold = True
    if a.no_gtex:
        a.gtex = False
    if a.t14_all:
        a.t14 = a.sphere = a.split = a.cground = True
    if a.t14:
        a.pad_mv, a.pad_mn, a.pad_mkind, a.pad_mt, a.pad_mscr, a.pad_mcol, a.pad_lut, a.align16k = 2720, 4096, 4096, 2048, 4096, 2048, 256, True
    part = 9 if a.short else 8

    out = os.path.abspath(a.out)
    bdir = os.path.join(out, a.tag)
    elf = os.path.join(out, "psm-turncost-%s.elf" % a.tag)
    image = os.path.join(os.path.abspath(a.cdi_dir), "psm-turncost-%s.cdi" % a.tag)
    note = os.path.join(os.path.abspath(a.cdi_dir), "psm-turncost-%s.txt" % a.tag)
    if not a.host_only and (os.path.exists(bdir) or os.path.exists(elf)):
        raise SystemExit("refuse existing build folder or ELF for tag %s: %s (pick a new --tag)" % (a.tag, bdir))
    if not a.host_only and not a.elf_only and (os.path.exists(image) or os.path.exists(note)):
        raise SystemExit("refuse existing image or note: %s (pick a new --tag)" % image)

    os.makedirs(out, exist_ok=True)
    exe = ".exe" if os.name == "nt" else ""
    host = [a.host_cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I" + os.path.join(ROOT, "include"),
            "-I" + os.path.join(a.sh4zam, "include"), "-I" + os.path.join(a.sh4zam_dce, "include")]
    t1 = os.path.join(out, "psm_viewcost%d_test" % part + exe)
    add = (56 if a.ship else 0) | (256 if a.keep else 0) | (512 if a.bound else 0) | (128 if a.ground else 0) | (1024 if a.vis else 0) | (2048 if a.cast else 0) | (4096 if a.fast else 0) | (8192 if a.sq else 0) | (65536 if a.gtex else 0) | (131072 if a.ckeep else 0) \
        | (262144 if a.sphere else 0) | (524288 if a.cground else 0)
    if a.gtex and not a.cast:
        raise SystemExit("--gtex needs --cast: the picture is written from PSM_KEEP_CAST's boxes")
    if a.ckeep and not a.keep:
        raise SystemExit("--ckeep needs --keep: PSM_KEEP_COLOUR keys on PSM_KEEP_SUN's tables")
    if a.cast and not a.bound:
        raise SystemExit("--cast needs --bound: PSM_KEEP_CAST acts only with the closed square's fit")
    square = "closed" if a.bound else "square"
    ship = ["-DVC_SHIP_OPT=%du" % add] if add else []
    run("1 host test psm_viewcost_test VC_PART %d (compile)" % part, host + ["-DVC_PART=%d" % part] + ship + [ "-I" + os.path.join(ROOT, "demo", "psm"),
                                                                   os.path.join(ROOT, "demo", "psm", "test", "psm_viewcost_test.c"), os.path.join(a.sh4zam, "source", "sw", "shz_xmtrx_sw.c"), "-o", t1, "-lm"])
    run("1 host test psm_viewcost_test VC_PART %d (run)" % part, [t1])
    t2 = os.path.join(out, "viewcull_test" + exe)
    run("1 host test viewcull_test (compile)", host + [os.path.join(ROOT, "test", "viewcull_test.c"), os.path.join(a.sh4zam, "source", "sw", "shz_xmtrx_sw.c"), "-o", t2, "-lm"])
    run("1 host test viewcull_test (run)", [t2])
    if a.fade:                                 # the fade test's tables on the closed square (make bakes its header)
        t3 = os.path.join("build", "demo_test", "psm_fade_test")
        run("1 host test psm_fade_test (make)", [a.make, t3])
        run("1 host test psm_fade_test (run)", [os.path.join(ROOT, t3 + exe)])
    if a.host_only:
        return 0

    kos_base = os.environ.get("KOS_BASE", "")
    sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../tools")))
    __import__("check_kos_abi").require()   # refuses a shell where environ.sh fell back to -m4-single-only
    if not kos_base or not any(os.path.isfile(os.path.join(d, "kos-cc")) for d in os.environ.get("PATH", "").split(os.pathsep)):
        raise SystemExit("kos-cc is not on the PATH or KOS_BASE is not set: source the KallistiOS environment first")
    if not has_rtt(kos_base):
        raise SystemExit("this KallistiOS (%s) does not declare pvr_scene_begin_rtt: route A needs it, stopping" % kos_base)
    if not os.path.isfile(ZIP):
        raise SystemExit("no %s: the square would bake as stand-in boxes, stopping (demo/psm/fetch_table.json)" % ZIP)
    print("== 2 inputs: rtt declared in %s; the square's zip is there" % kos_base)

    if os.path.exists(bdir) or os.path.exists(elf):
        raise SystemExit("refuse existing build folder or ELF: %s" % bdir)
    head, branch, tree, files = tree_state()
    extra = "-DPSM_VIEWCOST -DVC_PART=%d -DPSM_PAD_MCLIP=%du -DPSM_PAD_MN=%du -DPSM_PAD_LUT=%du" % (part, a.pad, a.pad_mn, a.pad_lut) + (" -DVC_SHIP_OPT=%du" % add if add else "") + (" -DPSM_SINK_INLINE=1" if a.sink_inline else "") + (" -DPSM_COLD=1" if a.cold else "")
    extra += " -DPSM_PAD_MV=%du -DPSM_PAD_MKIND=%du -DPSM_PAD_MT=%du -DPSM_PAD_MSCR=%du -DPSM_PAD_MCOL=%du" % (a.pad_mv, a.pad_mkind, a.pad_mt, a.pad_mscr, a.pad_mcol) \
        + (" -DPSM_ALIGN_16K=1" if a.align16k else "") + (" -DSH4DER_PSM_RASTER_SPLIT=1" if a.split else "") + (" -DSH4DER_PSM_RASTER_UNIFORM=1" if a.uniform else "") \
        + (" -DPSM_FADESWEEP=1" if a.fade else "")
    pads = "clip %d mn %d lut %d mv %d mkind %d mt %d mscr %d mcol %d B%s%s%s%s" % (a.pad, a.pad_mn, a.pad_lut, a.pad_mv, a.pad_mkind, a.pad_mt, a.pad_mscr, a.pad_mcol,
                                                                         ", 16 KB aligned" if a.align16k else "", ", raster split" if a.split else "",
                                                                         ", uniform compare" if a.uniform else "", ", no ground picture" if a.short and not a.gtex else "") \
        + (", shadow fade test" if a.fade else "")
    made = os.path.join(bdir, "psm_dc", "sh4der-psm-ab.elf")
    run("3 elf", [a.make, "BUILD=" + bdir, "SQUARE=" + square, "SH4ZAM=" + a.sh4zam, "SH4ZAM_DCE=" + a.sh4zam_dce, "PSM_DC_EXTRA=" + extra, made])
    with open(made, "rb") as f:
        data = f.read()
    with open(elf, "xb") as f:                 # never over an ELF that is there
        f.write(data)
    print("ELF: %s (pads %s, SQUARE=%s)" % (elf, pads, square))
    if a.elf_only:
        return 0

    if os.path.exists(image) or os.path.exists(note):
        raise SystemExit("refuse existing image or note: %s" % image)
    os.makedirs(os.path.dirname(image), exist_ok=True)
    run("4 image", [a.mkdcdisc, "-e", elf, "-o", image, "-N", "-n", "PSM-TURNCOST"])
    with open(note, "x", encoding="utf-8", newline="\n") as f:
        f.write(("shadow fade test (route A, psm_fade_sweep.h)" if a.fade else "camera-turn cost test (vc-h, the short run)" if a.short else "camera-turn cost test (vc-g)") + ", build %s, pads %s\nimage: %s\nelf sha256: %s\n"
                % (a.tag, pads, os.path.basename(image), hashlib.sha256(data).hexdigest()))
        f.write("library: branch %s, HEAD %s\nworking tree sha256 (git diff HEAD + untracked files): %s\n" % (branch, head, tree))
        f.write("flags: SQUARE=%s PSM_DC_EXTRA=%s\nfiles that differ from HEAD (%d):\n" % (square, extra, len(files)))
        for p in files:
            f.write("  %s\n" % p)
        f.write("KOS_BASE: %s\nSH4ZAM: %s\n" % (kos_base, a.sh4zam))
    print("IMAGE: %s" % image)
    print("NOTE:  %s" % note)
    return 0


if __name__ == "__main__":
    sys.exit(main())
