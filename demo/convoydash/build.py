#!/usr/bin/env python3
"""Convoy Dash: build the game's ELF, or stage the file its disc needs.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/convoydash/build.py --tag <new tag> [--out <dir>] [--sh4zam <dir>] [--kosmaths <dir>] [--host-only]
    python demo/convoydash/build.py --tag <built tag> --stage <new folder> [--out <dir>] [--music <file>]

A file the game does not find on the disc is read from build/convoydash/disc on the PC through dcload, so the ELF runs over
dcload-ip with no disc; --stage with no folder fills that folder. --disc-only builds the ELF for a disc: its files are
read from the disc only (SH4DER_ASSET_DISC_ONLY).

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell with LC_ALL=C (on Windows, /mingw64/bin on the PATH
before environ.sh is sourced: the toolchain's compiler needs libwinpthread from it).

BUILD.
  1. The host tests: the library pieces the game calls (test/*.c) and the game's own rules
     (demo/convoydash/test/cv_rules_test.c), on SH4ZAM's software back end.
  2. The art: demo/convoydash/art/convoy-dash-art.png (the title picture) and convoy-dash-title.png (the logo, a
     photograph on a grey ground) are turned into two textures in <out>/gen/cv_art.h: the title screen's 640 x 480
     picture with the logo on it, for the tape wobble, and the logo alone. The originals are never changed. Needs
     Pillow. <out>/gen/logo-check.png is the logo as cut out and title-check.png the title picture, to look at.
  3. Every demo/convoydash/*.c with the library sources it needs into <out>/convoy-dash-<tag>.elf. It refuses an ELF
     that is already there: pick a new tag.
--host-only stops after step 1 and needs no KallistiOS.

STAGE. Copies the disc's files into a new folder, and builds nothing:
  CONVOYD.BIN       the ELF as a plain binary (sh-elf-objcopy), the way the suite's menu loads a program; staging
                    stops unless it holds the suite's mail exactly once
  CVSFX/<NAME>.WAV  every sound effect in demo/convoydash/sfx/ (made by tools/sfxgen.py), under the names
                    cv_audio.c loads
  CVDASH.ADP        the run's song, from --music (by default the one .adp file in demo/convoydash/music/)
The song is a 44,100 Hz file made by tools/music_adpcm.py. The game runs without it. For a disc of the game's own,
give mkdcdisc the ELF as the boot program and the staged folder's files. This script never makes a disc image.
"""
import argparse
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
NAME = "convoy-dash"
DISC_BIN = "CONVOYD.BIN"
SFX_DIR = "CVSFX"                   # the effects' folder on the disc: CV_SFX_DIR in cv_audio.c
SONGS = (("CVDASH.ADP", "CV_SONG_FILE", "music"),)   # the disc name, cv_audio.c's macro, the argument
SCRATCH = "J:/dev/kosmos-scratch"
# the folder --stage fills when given no folder: the one the ELF reads its files from over dcload when they are not on
# a disc (tools/netload/sh4der_assetopen.h). Staging into it again replaces its files.
STAGE_DIR = os.path.join(ROOT, "build", "convoydash", "disc")

# the library archive the game links (Dreamcast), made by the top Makefile, so a new library file needs no change here
CORE = os.path.join(ROOT, "build", "libsh4der_core.a")

# the host tests of the library pieces the game calls
TESTS = ["mipmask_test", "fogcurve_test", "hiscore_test", "negative_test", "guard_test", "pvrx_test", "chase_test",
         "music_test", "suite_test", "core_test", "sqsend_test", "vhs_test"]

TITLE_W, TITLE_ROWS = 640, 480  # the title screen's picture, a frame texture (include/sh4der_ca.h)
TITLE_H = 351                   # the picture's rows on screen; the dark band is under it
BG_ROWS = 656                   # the original's rows above its dark band, of 896
OVERSCAN = 24                   # pixels past each side the tape wobble draws (SH4DER_VHS_OVERSCAN)
LOGO_W, LOGO_H = 512, 256       # the logo's texture; the logo fills its width
LOGO_ON_W, LOGO_AT = 372, (18, 22)   # the logo's width and top left corner on the title picture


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


def host_check(cc, sh4zam, kosmaths, out, src_file, extra_inc=()):
    name = os.path.splitext(os.path.basename(src_file))[0]
    exe = ".exe" if os.name == "nt" else ""
    path = os.path.join(out, "host", name + exe)
    # the memory card's source is KallistiOS calls only and has no host part
    src = sorted(f for f in glob.glob(os.path.join(ROOT, "src", "*.c")) if not f.endswith(("sh4der_pvrx_wrap.c", "sh4der_hiscore.c")))
    sw = sorted(glob.glob(os.path.join(sh4zam, "source", "sw", "*.c")))
    argv = [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-DSH4DER_TEST_TOL=0.0005f", "-DSH4DOW_TEST_TOL=0.0005f",
            "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(sh4zam, "include"), "-I" + os.path.join(kosmaths, "include")]
    argv += ["-I" + d for d in extra_inc] + [src_file] + src + sw + ["-lm", "-o", path]
    if subprocess.run(argv, cwd=ROOT).returncode:
        raise SystemExit("host test did not build: " + name)
    r = subprocess.run([path], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    last = (r.stdout.strip().splitlines() or ["(no output)"])[-1]
    print("   %-14s %s" % (name, last), flush=True)
    if r.returncode:
        print(r.stdout)
        raise SystemExit("host test failed: " + name)


def words(vals):
    return ",\n".join("    " + ", ".join("0x%04x" % v for v in vals[i:i + 16]) for i in range(0, len(vals), 16))


def pixels(im):
    """an RGB picture's pixels as (r, g, b), or an L picture's as numbers, row by row"""
    raw = im.tobytes()
    return list(raw) if im.mode == "L" else [tuple(raw[i:i + 3]) for i in range(0, len(raw), 3)]


def make_art(gen):
    """the two originals into <gen>/cv_art.h: the title picture as RGB565, the logo cut from its grey ground as ARGB4444"""
    try:
        from PIL import Image
    except ImportError:
        raise SystemExit("the art needs Pillow (pip install pillow)")
    os.makedirs(gen, exist_ok=True)

    art = Image.open(os.path.join(HERE, "art", "convoy-dash-art.png")).convert("RGB")
    band = art.getpixel((art.width // 2, art.height - 40))

    # the logo: what is strongly coloured is the logo, the grey round it is not
    title = Image.open(os.path.join(HERE, "art", "convoy-dash-title.png")).convert("RGB")

    def cover(px):
        r, g, b = px
        hi, lo = max(px), min(px)
        sat = (hi - lo) / hi if hi else 0.0
        return max(0.0, min(1.0, (sat - 0.30) / 0.25))

    alpha = Image.new("L", title.size)
    alpha.putdata([int(255 * cover(p)) for p in pixels(title)])
    box = alpha.point(lambda a: 255 if a > 128 else 0).getbbox()
    if not box:
        raise SystemExit("convoy-dash-title.png: no logo found")
    box = (max(0, box[0] - 6), max(0, box[1] - 6), min(title.width, box[2] + 6), min(title.height, box[3] + 6))
    rows = min(LOGO_H, round((box[3] - box[1]) * LOGO_W / (box[2] - box[0])))
    rgb = title.crop(box).resize((LOGO_W, rows), Image.LANCZOS)
    a = alpha.crop(box).resize((LOGO_W, rows), Image.LANCZOS)
    logo = [0] * (LOGO_W * LOGO_H)
    cut = list(zip(pixels(rgb), pixels(a)))
    for i, ((r, g, b), al) in enumerate(cut):
        logo[i] = ((al >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4)
    check = Image.new("RGBA", (LOGO_W, rows))
    check.putdata([(r, g, b, al) for (r, g, b), al in cut])
    check.save(os.path.join(gen, "logo-check.png"))

    # the title screen as the tape wobble plays it (include/sh4der_vhs.h): the picture over the top TITLE_H rows, the
    # dark band under it, the logo on the picture; then OVERSCAN mirrored columns each side, squeezed back to 640 wide
    screen = Image.new("RGB", (TITLE_W, TITLE_ROWS), band)
    screen.paste(art.crop((0, 0, art.width, BG_ROWS * art.height // 896)).resize((TITLE_W, TITLE_H), Image.LANCZOS), (0, 0))
    lw = LOGO_ON_W
    lh = round(lw * rows / LOGO_W)
    screen.paste(rgb.resize((lw, lh), Image.LANCZOS), LOGO_AT, a.resize((lw, lh), Image.LANCZOS))
    wide = Image.new("RGB", (TITLE_W + 2 * OVERSCAN, TITLE_ROWS))
    wide.paste(screen, (OVERSCAN, 0))
    wide.paste(screen.crop((0, 0, OVERSCAN, TITLE_ROWS)).transpose(Image.FLIP_LEFT_RIGHT), (0, 0))
    wide.paste(screen.crop((TITLE_W - OVERSCAN, 0, TITLE_W, TITLE_ROWS)).transpose(Image.FLIP_LEFT_RIGHT), (TITLE_W + OVERSCAN, 0))
    title = wide.resize((TITLE_W, TITLE_ROWS), Image.LANCZOS)
    title565 = [((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3) for r, g, b in pixels(title)]
    screen.save(os.path.join(gen, "title-check.png"))

    with open(os.path.join(gen, "cv_art.h"), "w", encoding="utf-8", newline="\n") as f:
        f.write("/* Convoy Dash: the title picture and the logo as textures. Written by demo/convoydash/build.py from\n"
                "   demo/convoydash/art/; do not edit. */\n#ifndef CV_ART_H\n#define CV_ART_H\n#include <stdint.h>\n")
        f.write("#define CV_ART_TITLE_W %du\n#define CV_ART_TITLE_H %du\n" % (TITLE_W, TITLE_ROWS))
        f.write("#define CV_ART_LOGO_W %du\n#define CV_ART_LOGO_H %du\n#define CV_ART_LOGO_ROWS %du   /* the rows the logo fills */\n" % (LOGO_W, LOGO_H, rows))
        f.write("#define CV_ART_BAND 0x%02x%02x%02xu   /* the dark band under the title picture */\n" % band)
        f.write("static const uint16_t cv_art_title[CV_ART_TITLE_W * CV_ART_TITLE_H] __attribute__((aligned(32))) = {\n%s\n};\n" % words(title565))
        f.write("static const uint16_t cv_art_logo[CV_ART_LOGO_W * CV_ART_LOGO_H] __attribute__((aligned(32))) = {\n%s\n};\n" % words(logo))
        f.write("#endif\n")
    print("   art            title picture %d x %d, logo %d x %d (%d rows), band #%02x%02x%02x" % ((TITLE_W, TITLE_ROWS, LOGO_W, LOGO_H, rows) + band))


def mail_check(path):
    """the staged binary is a plain binary, not an ELF, and holds the suite's mail mark exactly once, on a 4-byte
    boundary (include/sh4der_suite.h: the menu writes into the one it finds, and finds none when there are two)"""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] == b"\x7fELF":
        raise SystemExit("%s is an ELF, not a plain binary" % path)
    at = [m.start() for m in re.finditer(re.escape(b"PSM-SUITE-MAIL-1"), data)]
    ok = len(at) == 1 and at[0] % 4 == 0
    print("   %-14s %s at %s" % ("PSM-SUITE-MAIL-1", "once" if ok else "NOT once", ", ".join("0x%x" % a for a in at) or "nowhere"))
    if not ok:
        raise SystemExit("the suite's mail must be in %s exactly once: include sh4der_suite.h in one file only" % path)


def disc_names():
    """the effects cv_audio.c loads, after checking that it reads them and the songs from where the staging writes"""
    with open(os.path.join(HERE, "cv_audio.c"), encoding="utf-8") as f:
        text = f.read()
    for name, macro, _ in SONGS:
        m = re.search(r'#define\s+%s\s+"/cd/([^"]+)"' % macro, text)
        if not m or m.group(1) != name:
            raise SystemExit("cv_audio.c opens %s as %s, the staging writes %s" % (macro, m.group(1) if m else "?", name))
    m = re.search(r'#define\s+CV_SFX_DIR\s+"/cd/([^"]*)"', text)
    if not m or m.group(1) != SFX_DIR + "/":
        raise SystemExit("cv_audio.c reads the effects from /cd/%s, the staging writes %s/" % (m.group(1) if m else "?", SFX_DIR))
    table = re.search(r"sfx_kind\[SFX_N\] = \{(.*?)\};", text, re.S)
    names = re.findall(r'\{ "([A-Z0-9]{1,8})",', table.group(1)) if table else []
    if not names:
        raise SystemExit("cv_audio.c: no effect names found")
    return names


def stage(a, out):
    elf = os.path.join(out, "%s-%s.elf" % (NAME, a.tag))
    if not os.path.isfile(elf):
        raise SystemExit("no ELF for tag %s: %s (build it first)" % (a.tag, elf))
    dst = os.path.abspath(a.stage)
    if os.path.exists(dst) and os.listdir(dst) and os.path.normcase(dst) != os.path.normcase(STAGE_DIR):
        raise SystemExit("refuse a folder that is not empty: %s (pick a new --stage)" % dst)
    objcopy = find_tool("sh-elf-objcopy")
    if not objcopy:
        raise SystemExit("sh-elf-objcopy is not on the PATH: source the KallistiOS environment first")
    names = disc_names()
    os.makedirs(os.path.join(dst, SFX_DIR), exist_ok=True)
    if subprocess.run([objcopy, "-R", ".stack", "-O", "binary", elf, os.path.join(dst, DISC_BIN)]).returncode:
        raise SystemExit("objcopy failed")
    mail_check(os.path.join(dst, DISC_BIN))
    print("   %-14s %9d B  from %s" % (DISC_BIN, os.path.getsize(os.path.join(dst, DISC_BIN)), os.path.basename(elf)))
    for n in names:
        src = os.path.join(HERE, "sfx", n.lower() + ".wav")
        if not os.path.isfile(src):
            print("   %s/%-10s missing: %s (run tools/sfxgen.py; the effect stays silent)" % (SFX_DIR, n + ".WAV", src))
            continue
        shutil.copyfile(src, os.path.join(dst, SFX_DIR, n + ".WAV"))
        print("   %s/%-10s %9d B" % (SFX_DIR, n + ".WAV", os.path.getsize(src)))
    for name, _, arg in SONGS:
        src = getattr(a, arg)
        if src and os.path.isfile(src):
            shutil.copyfile(src, os.path.join(dst, name))
            print("   %-16s %9d B  from %s" % (name, os.path.getsize(src), src))
        else:
            print("   %-16s not staged%s (the game runs without it)" % (name, (": no file " + src) if src else ""))
    print("staged: %s" % dst)
    print("boot program for a disc of the game's own: %s" % elf)
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(SCRATCH, "convoydash", "elf"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--host-only", action="store_true")
    ap.add_argument("--disc-only", action="store_true", help="read the files from the disc only (a release disc)")
    ap.add_argument("--stage", nargs="?", const=STAGE_DIR, help="a new folder: copy the disc's files into it and build nothing")
    ap.add_argument("--music", help="the run's song, a 44,100 Hz file from tools/music_adpcm.py")
    a = ap.parse_args()

    if not re.match(r"^[A-Za-z0-9_-]+$", a.tag):
        raise SystemExit("--tag: letters, digits, - and _ only")
    if os.name == "nt" and os.path.isdir("C:/msys64/mingw64/bin"):
        os.environ["PATH"] = "C:/msys64/mingw64/bin" + os.pathsep + os.environ["PATH"]
    out = os.path.abspath(a.out)
    if not a.music:
        found = sorted(glob.glob(os.path.join(HERE, "music", "*.adp")) + glob.glob(os.path.join(HERE, "music", "*.ADP")))
        a.music = found[0] if len(set(os.path.normcase(f) for f in found)) == 1 else None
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

    print("== host tests: the library pieces the game calls, and the game's rules", flush=True)
    for name in TESTS:
        host_check(a.host_cc, a.sh4zam, a.kosmaths, out, os.path.join(ROOT, "test", name + ".c"))
    host_check(a.host_cc, a.sh4zam, a.kosmaths, out, os.path.join(HERE, "test", "cv_rules_test.c"), extra_inc=(HERE,))
    if a.host_only:
        return 0

    print("== art", flush=True)
    gen = os.path.join(out, "gen")
    make_art(gen)

    kos_cc = find_kos_cc()
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    __import__("check_kos_abi").require()   # refuses a shell where environ.sh fell back to -m4-single-only
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = (["-DSH4DER_ASSET_DISC_ONLY"] if a.disc_only else []) + \
          ["-I" + os.path.join(ROOT, "tools", "netload"), "-I" + os.path.join(ROOT, "include"), "-I" + HERE, "-I" + gen, "-I" + os.path.join(ROOT, "demo", "pvrhacks"),
           "-I" + os.path.join(a.sh4zam, "include"), "-I" + os.path.join(a.kosmaths, "include")]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-ffast-math", "-mfsrra", "-mfsca", "-std=gnu11"] + inc   # the library's headers are inline: what the game does not call is left unused
    print("== the library archive", flush=True)
    shz = os.path.relpath(a.sh4zam, ROOT).replace("\\", "/")   # make wants forward slashes
    if subprocess.run(["make", "build/libsh4der_core.a", "SH4ZAM=" + shz],
                      cwd=ROOT).returncode:
        raise SystemExit("the library archive did not build")
    game = sorted(glob.glob(os.path.join(HERE, "*.c")))
    argv = kos_cc + flags + game + [os.path.join(ROOT, "tools", "netload", "sh4der_assetopen.c")] + [CORE] + \
        ([lib] if os.path.isfile(lib) else []) + ["-o", elf]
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
