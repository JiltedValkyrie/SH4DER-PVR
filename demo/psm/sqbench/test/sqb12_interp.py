#!/usr/bin/env python3
"""SH4DER-PVR: run the u16 angle variants on the SH-4 interpreter.
Copyright (c) 2026 Jilted Valkyrie. See ../../../../LICENSE.

    python -I demo/psm/sqbench/test/sqb12_interp.py [--build <folder>] [--hw-model auto|off|<folder>]

Builds sqb12_sh4_kernels.c with sh-elf-gcc in the four flag sets of third_party/sh4zam-dce/tests/run_checks.py
(-O2 and -O3, strict and -ffast-math with -mfsrra -mfsca), builds sqb12_sh4_check.c for the host with the
interpreter, and runs each ELF. It uses that script's environment (KOS_CC_BASE and MINGW_BIN from the environment or
config/config.local), its flags and its interpreter; nothing of it is changed. Prints "sqb12_interp OK" when every
variant of every set is inside the pass line.
"""
import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(ROOT / "third_party" / "sh4zam-dce" / "tests"))
import run_checks as rc  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=str(ROOT / "build" / "sqb12-interp"))
    ap.add_argument("--hw-model", default="auto")
    a = ap.parse_args()
    args = argparse.Namespace(repo=str(ROOT), build=a.build, only=None, hw_model=a.hw_model)
    env = rc.Env(args)
    if not env.cc:
        print("no host compiler")
        return 2
    if not env.kos_cc or not Path(env.sh("gcc")).is_file():
        print("no SH-4 compiler (KOS_CC_BASE in the environment or config/config.local)")
        return 2
    if not env.interp():
        return 1
    lib = env.sh4zam_lib()
    exe = env.build / "sqb12_sh4_check.exe"
    inc = ["-I" + str(HERE), "-I" + str(HERE.parent)]
    ok, _ = env.must("sqb12_check_cc", [env.cc, *env.host_flags(), "-mfma", *rc.STRICT, *env.hw_flags(), *inc,
                                        str(HERE / "sqb12_sh4_check.c"), str(env.interp()),
                                        str(env.shz / "source" / "sw" / "shz_xmtrx_sw.c"), "-lm", "-o", str(exe)])
    if ok:
        for tag, opt, flags in rc.SH4_SETS:
            obj = env.build / ("sqb12_kernels_%s.o" % tag)
            ok, _ = env.must("sqb12_kernels_%s_cc" % tag,
                             env.sh4_cc(opt, flags) + inc + ["-c", str(HERE / "sqb12_sh4_kernels.c"), "-o", str(obj)])
            elf = env.sh4_link("sqb12_kernels_" + tag, [obj] + lib) if ok else None
            if elf:
                print("== " + tag)
                env.expect("sqb12_check_" + tag, [exe, elf], "sqb12_check OK", timeout=3600)
    if env.failed:
        print("FAILED: " + ", ".join(env.failed))
        return 1
    print("sqb12_interp OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
