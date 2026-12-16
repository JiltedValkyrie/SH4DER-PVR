#!/usr/bin/env python3
"""SH4DER-PVR: build one moving-object bench.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/movebench/build.py --spike <1..3> --tag <new tag> [--overlap] [--debug]
        [--strip-len 2|6] [--vertex-buf-kb <n>] [--cull-cw] [--sh4zam <dir>] [--kosmaths <dir>]
        [--out <dir>] --shot-dir <dcload path>

Source KallistiOS's environ.sh first (PATH with /mingw64/bin and the toolchain before it).
Compiles demo/movebench/spike<N>_*.c with src/sh4der_pvrx.c and the network loader's file
screenshots into <out>/sh4der-movebench-s<N>-<tag>.elf. It refuses an ELF that is already
there. It builds no disc: the program is sent by dc-tool-ip and gives the console back to
dcload-ip when it ends. --shot-dir is the folder the screenshots go to, as dcload sees it
(for example /pc/<drive>/<folder>/), ending in a slash. It is written to mb_shot_dir.h in
gen-<tag> beside the ELF.

The flags are a game build's: KallistiOS's (kos-cc: -O2, -m4-single, -mfsrra, -mfsca)
and its maths flags (MATH_FLAGS). Each source is compiled to its own object in gen-<tag>, so the
link map names the object that pulls each symbol in. The build stops when any of our objects
has memcpy, memset, memmove, bzero or pvr_prim among its undefined symbols (sh-elf-nm -u), and
prints every library object that references them (the map's cross reference table). The link
wraps pvr_prim as a game build does; mb_prim_wrap.c passes KallistiOS's own calls on.
"""
import argparse
import glob
import hashlib
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SPIKES = (1, 2, 3)

# A game build's maths flags.
MATH_FLAGS = ["-ffast-math", "-ffp-contract=fast", "-mfsrra", "-mfsca", "-fno-math-errno"]
# Calls our code may not make: the compiler can add the first four for a struct copy or a
# zeroed local, so the check reads the link map, not the source.
BANNED = ("memcpy", "memset", "memmove", "bzero", "pvr_prim")
PRIM_WRAP = os.path.join(HERE, "mb_prim_wrap.c")   # the one object that names __real_pvr_prim


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def spike_source(spike):
    found = glob.glob(os.path.join(HERE, "spike%d_*.c" % spike))
    if len(found) != 1:
        raise SystemExit("spike %d: expected one demo/movebench/spike%d_*.c, found %d"
                         % (spike, spike, len(found)))
    return found[0]


def map_references(map_path):
    """{symbol: [files that reference it]} for BANNED, from the link map's cross reference
    table. A symbol's line names it and the file that defines it; each indented line after it
    is a file that references it. The table's heading is in the linker's language, so the
    lines are found by their shape: a banned name in the first column, then a file."""
    refs = {}
    with open(map_path, encoding="utf-8", errors="replace") as f:
        lines = f.read().splitlines()
    symbol = None
    for line in lines:
        if not line.strip():
            symbol = None
            continue
        if not line[0].isspace():
            parts = line.split()
            symbol = parts[0] if len(parts) == 2 and parts[0] in BANNED else None
            if symbol:
                refs.setdefault(symbol, [])
            continue
        if symbol:
            refs[symbol].append(line.strip())
    return refs


def undefined_symbols(obj):
    """The undefined symbols of one object, by sh-elf-nm -u."""
    nm = shutil.which("sh-elf-nm") or shutil.which("sh-elf-nm.exe")
    if not nm:
        raise SystemExit("no sh-elf-nm on PATH")
    r = subprocess.run([nm, "-u", obj], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit("sh-elf-nm failed on %s" % obj)
    # sh-elf puts an underscore before every C name
    names = {line.split()[-1] for line in r.stdout.splitlines() if line.strip()}
    return {n[1:] if n.startswith("_") else n for n in names}


def banned_check(map_path, ours, theirs):
    """Stops the build when one of our objects calls a banned routine. Prints the library
    objects the link map says reference each one."""
    bad = []
    for obj in ours:
        hits = sorted(undefined_symbols(obj) & set(BANNED + ("__real_pvr_prim",)))
        if os.path.basename(obj) == "mb_prim_wrap.o":
            hits = [h for h in hits if h != "__real_pvr_prim"]
        print("  ours  %-28s %s" % (os.path.basename(obj), ", ".join(hits) if hits else "none"))
        bad += [(h, obj) for h in hits]
    for obj in theirs:
        hits = sorted(undefined_symbols(obj) & set(BANNED))
        print("  game  %-28s %s" % (os.path.basename(obj), ", ".join(hits) if hits else "none"))
    refs = map_references(map_path)
    for sym in BANNED:
        users = refs.get(sym, [])
        print("  link map: %s referenced by %d objects" % (sym, len(users)))
        for u in users:
            print("      %s" % u)
    if bad:
        raise SystemExit("banned call in our code: %s" % ", ".join("%s (%s)" % b for b in bad))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--spike", type=int, choices=SPIKES, required=True)
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "movebench"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--overlap", action="store_true",
                    help="start each frame once the PVR takes the last scene, as a game does; "
                         "without it each frame waits for the last render to finish")
    ap.add_argument("--debug", action="store_true", help="keep the asserts (no NDEBUG)")
    ap.add_argument("--strip-len", type=int, choices=(2, 6), default=2,
                    help="the strip length written into every polygon header")
    ap.add_argument("--shot-dir", required=True,
                    help="the screenshots' folder as dcload sees it, ending in /")
    ap.add_argument("--cull-cw", action="store_true",
                    help="headers drop clockwise triangles (the winding test)")
    ap.add_argument("--vertex-buf-kb", type=int, default=2560,
                    help="the PVR vertex buffer, in KiB, for each of its two halves")
    a = ap.parse_args()

    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)

    sys.path.insert(0, os.path.join(ROOT, "tools"))
    # refuses a shell where environ.sh fell back to -m4-single-only
    __import__("check_kos_abi").require()
    kos_cc = find_kos_cc()
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    if not os.path.isfile(os.path.join(a.kosmaths, "include", "ksma_mesh.h")):
        raise SystemExit("no KOSMOS Maths at %s (git submodule update --init)" % a.kosmaths)
    elf = os.path.join(out, "sh4der-movebench-s%d-%s.elf" % (a.spike, a.tag))
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    # The folder goes in a header of its own, beside the ELF: a quoted /path in an argument is
    # rewritten on its way to the compiler on Windows, a file's text is not.
    gen_dir = os.path.join(out, "gen-%s" % a.tag)
    os.makedirs(gen_dir, exist_ok=True)
    with open(os.path.join(gen_dir, "mb_shot_dir.h"), "w", newline="\n") as f:
        f.write('#define MB_SHOT_DIR "%s"\n' % a.shot_dir)
    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    if not os.path.isfile(lib):
        raise SystemExit("SH4ZAM library missing: %s (build SH4ZAM first)" % lib)
    flags = ["-O2"] + MATH_FLAGS + ["-Wall", "-Wextra", "-Werror", "-std=gnu17",
             "-DMB_TAG=%s" % a.tag,
             "-DMB_OVERLAP=%d" % (1 if a.overlap else 0),
             "-DMB_STRIP_LEN=%d" % a.strip_len,
             "-DMB_VERTEX_BUF_KB=%d" % a.vertex_buf_kb,
             "-I" + gen_dir,
             "-DMB_CULL_CW=%d" % (1 if a.cull_cw else 0),
             "-I" + HERE,
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(a.kosmaths, "include")]
    # KallistiOS's environ.sh may put -DNDEBUG in KOS_CFLAGS, which kos-cc passes before these
    # flags, so a debug build takes it back out.
    flags.append("-UNDEBUG" if a.debug else "-DNDEBUG")
    srcs = [spike_source(a.spike), os.path.join(ROOT, "src", "sh4der_pvrx.c"),
            os.path.join(ROOT, "tools", "netload", "sh4der_netload.c"), PRIM_WRAP]
    print("== build %s" % os.path.basename(elf), flush=True)
    print("KOS_CFLAGS: %s" % os.environ.get("KOS_CFLAGS", ""))
    objs = []
    for src in srcs:
        obj = os.path.join(gen_dir, os.path.splitext(os.path.basename(src))[0] + ".o")
        argv = kos_cc + flags + ["-c", src, "-o", obj]
        # Spike 2 only: its functions start on 32-byte boundaries, so each row's code sits at
        # its own place in the instruction cache.
        if a.spike == 2 and src == spike_source(a.spike):
            argv.append("-falign-functions=32")
        if not objs:
            print("compile: %s" % " ".join(argv[1:] if os.name == "nt" else argv), flush=True)
        r = subprocess.run(argv, cwd=ROOT)
        if r.returncode:
            raise SystemExit("compile failed: %s (rc %d)" % (src, r.returncode))
        objs.append(obj)
    map_path = elf[:-4] + ".map"
    # linked under another name, renamed only when the check passes, so a failed build leaves
    # nothing that could be sent by its ELF name
    unchecked = elf + ".unchecked"
    argv = (kos_cc + objs + [lib] +
            ["-Wl,--wrap=pvr_prim", "-Wl,-Map=%s" % map_path, "-Wl,--cref", "-o", unchecked])
    r = subprocess.run(argv, cwd=ROOT)
    if r.returncode:
        raise SystemExit("link failed (rc %d)" % r.returncode)
    print("calls our code may not make (link map %s):" % map_path)
    banned_check(map_path, objs, [])
    os.replace(unchecked, elf)
    with open(elf, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    print("ELF:    %s (%d B)" % (elf, os.path.getsize(elf)))
    print("SHA256: %s" % sha)
    return 0


if __name__ == "__main__":
    sys.exit(main())
