#!/usr/bin/env python3
"""SH4DER-PVR: build the sqb11 ELF (the senders' bytes on the PVR and the stamp A/B).
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/psm/sqbench/build_sqb11.py --tag <new tag> [--lib <label>] [--sh4zam <dir>] [--out <dir>]

Source KallistiOS's environ.sh first. Compiles sqb11_spike.c, sqb11_stamp1.c (the defaults with
SHZ_DCE_SQSEND_STAMP 1) and src/sh4der_pvrx.c with the sqbench flags into
<out>/psm-sqb11-<tag>.elf, and refuses an ELF that is already there. No git: --lib is the label
the first page prints (default "local"). The host checks of the same senders are
third_party/sh4zam-dce/tests/run_checks.py --only sqsend,sqsendnd. The disc is the lead's.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--lib", default="local")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "psm_sqbench"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    a = ap.parse_args()

    kos_cc = find_kos_cc()
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    elf = os.path.join(out, "psm-sqb11-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = ["-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
           "-I" + os.path.join(ROOT, "third_party", "sh4zam-dce", "include")]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-ffast-math", "-ffp-contract=fast", "-mfsrra", "-mfsca",
             "-fno-math-errno"] + inc
    argv = kos_cc + flags + ["-DSQ11_TAG=" + a.tag, "-DSQ11_LIB=" + a.lib,
                             os.path.join(HERE, "sqb11_spike.c"), os.path.join(HERE, "sqb11_stamp1.c"),
                             os.path.join(ROOT, "src", "sh4der_pvrx.c")] + \
        ([lib] if os.path.isfile(lib) else []) + ["-o", elf]
    print("== build %s" % os.path.basename(elf), flush=True)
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
