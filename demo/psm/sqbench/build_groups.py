#!/usr/bin/env python3
"""SH4DER-PVR: build Groups 1, 2, 3 SQ bench ELFs (sqg1, sqg2, sqg3). Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/psm/sqbench/build_groups.py --tag <suffix> [--elf-only]

Refuses to overwrite any existing ELF. Runs host tests first (check_tuning --strict,
sh4zam-dce sqsend_test strict & fast-math, test/sqsend_test on SH4ZAM's software backend).
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))


def run(step, argv):
    print("== %s" % step, flush=True)
    r = subprocess.run(argv, cwd=ROOT)
    if r.returncode:
        raise SystemExit("%s failed (rc %d)" % (step, r.returncode))


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", default="a")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "psm_sqbench"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    a = ap.parse_args()

    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    exe = ".exe" if os.name == "nt" else ""

    run("check_tuning --strict", [sys.executable, os.path.join(ROOT, "tools", "check_tuning.py"), "--strict"])

    dce_inc = [
        "-I" + os.path.join(a.sh4zam, "include"),
        "-I" + os.path.join(ROOT, "third_party", "sh4zam-dce", "include"),
        "-I" + os.path.join(ROOT, "third_party", "sh4zam-dce", "tests"),
    ]
    for mode, extra in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"])):
        t = os.path.join(out, "dce_sqsend_%s%s" % (mode, exe))
        run("sh4zam-dce sqsend_test (%s)" % mode, [a.host_cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror"] + extra + dce_inc +
            [os.path.join(ROOT, "third_party", "sh4zam-dce", "tests", "host", "sqsend_test.c"), "-o", t, "-lm"])
        run("run dce_sqsend_%s" % mode, [t])

    t_fwd = os.path.join(out, "sqsend_shz_fwd" + exe)
    run("test/sqsend_test (SH4ZAM forward)", [a.host_cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
        "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
        "-I" + os.path.join(ROOT, "third_party", "sh4zam-dce", "include"),
        os.path.join(ROOT, "test", "sqsend_test.c"), "-o", t_fwd, "-lm"])
    run("run sqsend_shz_fwd", [t_fwd])

    kos_cc = find_kos_cc()
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KOS environ.sh first")

    head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT).decode().strip()[:12]
    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = ["-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
           "-I" + os.path.join(ROOT, "third_party", "sh4zam-dce", "include")]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-ffast-math", "-ffp-contract=fast", "-mfsrra", "-mfsca", "-fno-math-errno"] + inc

    for g in ("sqg1", "sqg2", "sqg3"):
        tag = "%s%s" % (g, a.tag)
        elf = os.path.join(out, "psm-%s-%s.elf" % (g, tag))
        if os.path.exists(elf):
            raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)
        run("build %s" % os.path.basename(elf), kos_cc + flags +
            ["-DSQG_TAG=" + tag, "-DSQG_LIB=" + head, "-DSQG_DIFF=local",
             os.path.join(HERE, "%s_spike.c" % g), os.path.join(ROOT, "src", "sh4der_pvrx.c")] +
            ([lib] if os.path.isfile(lib) else []) + ["-o", elf])
        sha = hashlib.sha256(open(elf, "rb").read()).hexdigest()
        print("ELF:    %s (%d B)" % (elf, os.path.getsize(elf)))
        print("SHA256: %s" % sha)
    return 0


if __name__ == "__main__":
    sys.exit(main())
