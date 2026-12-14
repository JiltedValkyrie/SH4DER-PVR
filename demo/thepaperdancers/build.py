#!/usr/bin/env python3
"""The Paper Dancers: build the game's ELF, or stage the files its disc needs.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/thepaperdancers/build.py --tag <new tag> [--out <dir>] [--sh4zam <dir>] [--kosmaths <dir>] [--host-only]
                                         [--no-art] [--art-python <python with Pillow and numpy>]
    python demo/thepaperdancers/build.py --tag <built tag> --stage <new folder> [--out <dir>] [--sfx <dir>] [--music <file>]
                                         [--title-music <file>]

A file the game does not find on the disc is read from build/thepaperdancers/disc on the PC through dcload, so the ELF runs over
dcload-ip with no disc; --stage with no folder fills that folder. --disc-only builds the ELF for a disc: its files are
read from the disc only (SH4DER_ASSET_DISC_ONLY).

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell with LC_ALL=C (on Windows, /mingw64/bin on the PATH: the
toolchain's compiler needs libwinpthread from it).

BUILD. Runs the host tests of the library pieces the game calls (test/*.c on SH4ZAM's software back end) and of the
levels' plain parts (demo/thepaperdancers/test/*.c, the same back end), then compiles every demo/thepaperdancers/*.c with the library sources it needs into
<out>/the-paper-dancers-<tag>.elf. It refuses an ELF that is already there: pick a new tag. --host-only stops after the
host tests and needs no KallistiOS. Before the compile it writes the title picture from art/ (the two pictures as
supplied) into <out>/pd_title_art-<tag>.c through demo/pvrhacks/tools/title_art.py, which needs Pillow and numpy
(--art-python names a Python that has them); --no-art leaves the picture out, and the title card is drawn instead.

STAGE. Copies the disc's files into a new folder, and builds nothing:
  PAPERDAN.BIN    the ELF as a plain binary (sh-elf-objcopy), the way the suite's menu loads a program; staging stops
                  unless it holds the suite's mail exactly once
  SFX/<name>.WAV  every sound effect, under the 8.3 names in pd.h's PD_SFX_LIST, from --sfx (sfx/)
  MUSIC3.ADP      the level song, from --music (music/MUSIC3.ADP), under the name pd_audio.c opens
  TITLE.ADP       the title song, from --title-music (music/TITLE.ADP), under the name pd_audio.c opens
For a disc of the game's own, give mkdcdisc the ELF as the boot program and the staged folder's files. This script never
runs mkdcdisc and never makes a disc image.
"""
import argparse
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
NAME = "the-paper-dancers"
DISC_BIN = "PAPERDAN.BIN"
SONG = "MUSIC3.ADP"                     # the level song's name on the disc: PD_SONG_FILE in pd_audio.c
TITLE_SONG = "TITLE.ADP"                # the title song's name on the disc: PD_TITLE_FILE in pd_audio.c
SCRATCH = "J:/dev/kosmos-scratch"
# the folder --stage fills when given no folder: the one the ELF reads its files from over dcload when they are not on
# a disc (tools/netload/sh4der_assetopen.h). Staging into it again replaces its files.
STAGE_DIR = os.path.join(ROOT, "build", "thepaperdancers", "disc")

# the library archive the game links (Dreamcast), made by the top Makefile, so a new library file needs no change here;
# every test below links all of src/ on the host, as the Makefile does
CORE = os.path.join(ROOT, "build", "libsh4der_core.a")
# these stay explicit sources, built with the game's own flags: the wait layer takes the render-to-texture
# option (-DSH4DER_PVRX_HAVE_RTT) that the archive is built without, and the two wrap files are where the link
# flag below (--wrap) points the scene calls
WRAP_SRC = ["sh4der_pvrx.c", "sh4der_pvrx_wrap.c", "sh4der_pvrx_wrap_begin.c"]
WRAP = ["-Wl,--wrap=pvr_scene_begin,--wrap=pvr_scene_begin_txr,--wrap=pvr_scene_begin_rtt,--wrap=pvr_scene_finish"]   # the wait guard sees every scene

# the host tests of the library pieces the game calls
TESTS = ["bakeview_test", "bumplit_test", "cells_test", "mipmask_test", "blobs_test", "ripple_test", "negative_test",
         "psm_test", "psm_raster_test", "tilecut_test", "motes_test", "spark_test", "fxbase_test",
         "emit_test", "splash_test", "mist_test", "water_test", "sss_test", "guard_test", "pvrx_test", "chase_test",
         "music_test", "suite_test", "menu_test", "core_test", "shake_test", "sqsend_test"]
# the host tests of the levels' plain parts, in demo/thepaperdancers/test/
LEVEL_TESTS = ["pd_world_fog_test"]


def find_tool(name):
    for d in os.environ.get("PATH", "").split(os.pathsep):
        for p in (os.path.join(d, name), os.path.join(d, name + ".exe")):
            if os.path.isfile(p):
                return p
    return None


def find_kos_cc():
    p = find_tool("kos-cc")
    if not p:
        return None
    return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]


def host_check(cc, sh4zam, kosmaths, out, name, test_dir=None):
    exe = ".exe" if os.name == "nt" else ""
    path = os.path.join(out, "host", name + exe)
    src = sorted(f for f in glob.glob(os.path.join(ROOT, "src", "*.c")) if not f.endswith("sh4der_pvrx_wrap.c"))
    sw = sorted(glob.glob(os.path.join(sh4zam, "source", "sw", "*.c")))
    argv = [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-DSH4DER_TEST_TOL=0.0005f", "-DSH4DOW_TEST_TOL=0.0005f",
            "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(sh4zam, "include"), "-I" + os.path.join(kosmaths, "include"),
            "-I" + HERE, os.path.join(test_dir or os.path.join(ROOT, "test"), name + ".c")] + src + sw + ["-lm", "-o", path]
    if subprocess.run(argv, cwd=ROOT).returncode:
        raise SystemExit("host test did not build: " + name)
    r = subprocess.run([path], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    last = (r.stdout.strip().splitlines() or ["(no output)"])[-1]
    print("   %-14s %s" % (name, last), flush=True)
    if r.returncode:
        print(r.stdout)
        raise SystemExit("host test failed: " + name)


def sfx_table():
    """(8.3 name, source name) for every effect, read from pd.h's PD_SFX_LIST"""
    with open(os.path.join(HERE, "pd.h"), encoding="utf-8") as f:
        text = f.read()
    rows = re.findall(r'X\((PD_SFX_\w+),\s*"([A-Z0-9_]{1,8})",\s*"([a-z0-9_]+)"\)', text)
    if not rows:
        raise SystemExit("pd.h: no PD_SFX_LIST rows found")
    names = [r[1] for r in rows]
    if len(set(names)) != len(names):
        raise SystemExit("pd.h: an 8.3 name is used twice in PD_SFX_LIST")
    return [(r[1], r[2]) for r in rows]


def disc_names_check():
    """pd_audio.c opens the effects from /cd/SFX/<8.3 name>.WAV and the songs from /cd/<SONG> and /cd/<TITLE_SONG>: the
    staging must match"""
    with open(os.path.join(HERE, "pd_audio.c"), encoding="utf-8") as f:
        text = f.read()
    for macro, name in (("PD_SONG_FILE", SONG), ("PD_TITLE_FILE", TITLE_SONG)):
        song = re.search(r'#define\s+%s\s+"/cd/([^"]+)"' % macro, text)
        if not song or song.group(1) != name:
            raise SystemExit("pd_audio.c opens %s as %s, the staging writes %s" % (macro, song.group(1) if song else "?", name))
    sfx_dir = re.search(r'#define\s+PD_SFX_DIR\s+"/cd/([^"]*)"', text)
    if not sfx_dir or sfx_dir.group(1) != "SFX/":
        raise SystemExit("pd_audio.c reads the effects from /cd/%s, the staging writes SFX/" % (sfx_dir.group(1) if sfx_dir else "?"))


def mail_check(path):
    """the staged binary is a plain binary, not an ELF, and holds the suite's mail mark exactly once, on a 4-byte
    boundary (include/sh4der_suite.h: the menu writes into the one it finds, and finds none when there are two); the
    music mail's mark is checked the same way, as a warning, because a menu goes on without it"""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] == b"\x7fELF":
        raise SystemExit("%s is an ELF, not a plain binary" % path)
    for mark, needed in ((b"PSM-SUITE-MAIL-1", True), (b"PSM-MUSIC-MAIL-1", False)):
        at = [m.start() for m in re.finditer(re.escape(mark), data)]
        ok = len(at) == 1 and at[0] % 4 == 0
        print("   %-14s %s at %s" % (mark.decode(), "once" if ok else "NOT once", ", ".join("0x%x" % a for a in at) or "nowhere"))
        if not ok and needed:
            raise SystemExit("the suite's mail must be in %s exactly once: include sh4der_suite.h in one file only" % path)


def wav_note(path):
    """a word about a WAV that snd_sfx_load would not take as it is, or None"""
    try:
        with wave.open(path, "rb") as w:
            ch, bits, rate, n = w.getnchannels(), 8 * w.getsampwidth(), w.getframerate(), w.getnframes()
    except (wave.Error, EOFError) as e:
        return "not a PCM WAV (%s)" % e
    if bits not in (8, 16) or ch not in (1, 2):
        return "%d channels of %d bits" % (ch, bits)
    if n > 65534:
        return "%d samples, over the loader's 65,534" % n
    return None


def stage(a, out):
    elf = os.path.join(out, "%s-%s.elf" % (NAME, a.tag))
    if not os.path.isfile(elf):
        raise SystemExit("no ELF for tag %s: %s (build it first)" % (a.tag, elf))
    dst = os.path.abspath(a.stage)
    if os.path.exists(dst) and os.listdir(dst) and os.path.normcase(dst) != os.path.normcase(STAGE_DIR):
        raise SystemExit("refuse a folder that is not empty: %s (pick a new --stage)" % dst)
    disc_names_check()
    objcopy = find_tool("sh-elf-objcopy")
    if not objcopy:
        raise SystemExit("sh-elf-objcopy is not on the PATH: source the KallistiOS environment first")
    os.makedirs(os.path.join(dst, "SFX"), exist_ok=True)
    if subprocess.run([objcopy, "-R", ".stack", "-O", "binary", elf, os.path.join(dst, DISC_BIN)]).returncode:
        raise SystemExit("objcopy failed")
    mail_check(os.path.join(dst, DISC_BIN))
    print("   %-14s %9d B  from %s" % (DISC_BIN, os.path.getsize(os.path.join(dst, DISC_BIN)), os.path.basename(elf)))
    missing = 0
    for short, source in sfx_table():
        src = os.path.join(a.sfx, source + ".wav")
        if not os.path.isfile(src):
            print("   SFX/%-10s missing: %s" % (short + ".WAV", src))
            missing += 1
            continue
        shutil.copyfile(src, os.path.join(dst, "SFX", short + ".WAV"))
        note = wav_note(src)
        print("   SFX/%-10s %9d B  %s%s" % (short + ".WAV", os.path.getsize(src), source, ("  (" + note + ")") if note else ""))
    for name, src, what in ((SONG, a.music, "the level song"), (TITLE_SONG, a.title_music, "the title song")):
        if os.path.isfile(src):
            shutil.copyfile(src, os.path.join(dst, name))
            print("   %-14s %9d B  from %s" % (name, os.path.getsize(src), src))
        else:
            print("   %-14s missing: %s (the game runs without %s)" % (name, src, what))
    print("staged: %s" % dst)
    print("boot program for a disc of the game's own: %s" % elf)
    if missing:
        print("%d sound effects missing: they stay silent" % missing)
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(SCRATCH, "thepaperdancers", "elf"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--host-only", action="store_true")
    ap.add_argument("--disc-only", action="store_true", help="read the files from the disc only (a release disc)")
    ap.add_argument("--stage", nargs="?", const=STAGE_DIR, help="a new folder: copy the disc's files into it and build nothing")
    ap.add_argument("--sfx", default=os.path.join(HERE, "sfx"))
    ap.add_argument("--music", default=os.path.join(HERE, "music", SONG))
    ap.add_argument("--title-music", default=os.path.join(HERE, "music", TITLE_SONG))
    ap.add_argument("--no-art", action="store_true", help="leave the title picture out: the title card is drawn")
    ap.add_argument("--art-python", default=sys.executable, help="the Python with Pillow and numpy that runs title_art.py")
    a = ap.parse_args()

    if not re.match(r"^[A-Za-z0-9_-]+$", a.tag):
        raise SystemExit("--tag: letters, digits, - and _ only")
    if os.name == "nt" and os.path.isdir("C:/msys64/mingw64/bin"):
        os.environ["PATH"] = "C:/msys64/mingw64/bin" + os.pathsep + os.environ["PATH"]
    out = os.path.abspath(a.out)
    if a.stage:
        return stage(a, out)

    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    if not os.path.isfile(os.path.join(a.kosmaths, "include", "ksma_sqsend.h")):
        raise SystemExit("no KOSMOS Maths at %s (git submodule update --init)" % a.kosmaths)
    os.makedirs(os.path.join(out, "host"), exist_ok=True)
    elf = os.path.join(out, "%s-%s.elf" % (NAME, a.tag))
    if not a.host_only and os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    print("== host tests of the library pieces the game calls", flush=True)
    for name in TESTS:
        host_check(a.host_cc, a.sh4zam, a.kosmaths, out, name)
    print("== host tests of the levels' plain parts", flush=True)
    for name in LEVEL_TESTS:
        host_check(a.host_cc, a.sh4zam, a.kosmaths, out, name, os.path.join(HERE, "test"))
    if a.host_only:
        return 0

    kos_cc = find_kos_cc()
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    __import__("check_kos_abi").require()   # refuses a shell where environ.sh fell back to -m4-single-only
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = (["-DSH4DER_ASSET_DISC_ONLY"] if a.disc_only else []) + \
          ["-I" + os.path.join(ROOT, "tools", "netload"), "-I" + os.path.join(ROOT, "include"), "-I" + HERE, "-I" + os.path.join(ROOT, "demo", "pvrhacks"),
           "-I" + os.path.join(a.sh4zam, "include"), "-I" + os.path.join(a.kosmaths, "include")]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-ffast-math", "-mfsrra", "-mfsca", "-std=gnu11",
             "-DSH4DER_PVRX_HAVE_RTT"] + inc   # the library's headers are inline: what the game does not call is left unused
    art = []
    if not a.no_art:                    # the title picture: art/ through the PVR hacks disc's converter, made at build time
        art_c = os.path.join(out, "pd_title_art-%s.c" % a.tag)
        if os.path.exists(art_c):
            raise SystemExit("refuse existing title picture: %s (pick a new --tag)" % art_c)
        print("== title picture %s" % os.path.basename(art_c), flush=True)
        if subprocess.run([a.art_python, os.path.join(ROOT, "demo", "pvrhacks", "tools", "title_art.py"),
                           "--art-dir", os.path.join(HERE, "art"), "--back", "the-paper-dancers-art.png",
                           "--logo", "the-paper-dancers-title.png", "--symbol", "pd_title_art", "--logo-w", "380",
                           "--logo-y", "6", "--logo-bottom", "230", "--key-fit", "--out", art_c], cwd=ROOT).returncode:
            raise SystemExit("title picture failed (title_art.py needs Pillow and numpy; --no-art builds without it)")
        art = ["-DPD_TITLE_ART", art_c]
    print("== the library archive", flush=True)
    shz = os.path.relpath(a.sh4zam, ROOT).replace("\\", "/")   # make wants forward slashes
    if subprocess.run(["make", "build/libsh4der_core.a", "SH4ZAM=" + shz],
                      cwd=ROOT).returncode:
        raise SystemExit("the library archive did not build")
    game = sorted(glob.glob(os.path.join(HERE, "*.c")))
    argv = kos_cc + flags + game + [os.path.join(ROOT, "src", f) for f in WRAP_SRC] + [os.path.join(ROOT, "tools", "netload", "sh4der_assetopen.c")] + art + [CORE] + \
        ([lib] if os.path.isfile(lib) else []) + WRAP + ["-o", elf]
    print("== build %s (%d game files, the library archive)" % (os.path.basename(elf), len(game)), flush=True)
    r = subprocess.run(argv, cwd=ROOT)
    if r.returncode:
        raise SystemExit("build failed (rc %d)" % r.returncode)
    with open(elf, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    print("ELF:    %s (%d B)" % (elf, os.path.getsize(elf)))
    print("SHA256: %s" % sha)
    return 0


if __name__ == "__main__":
    sys.exit(main())
