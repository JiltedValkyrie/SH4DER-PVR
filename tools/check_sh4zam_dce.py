#!/usr/bin/env python3
"""Fail, with how to get it, when third_party/sh4zam-dce is empty or incomplete.

SH4ZAM-DCE (https://github.com/JiltedValkyrie/sh4zam-dce) is its own repository, a git submodule of this one
pinned to one commit. A plain `git clone` leaves the folder empty; `git submodule update --init` fills it.

usage: check_sh4zam_dce.py [folder]    (default: third_party/sh4zam-dce next to this repo)
       check_sh4zam_dce.py --self-test the checks of this script, against made-up folders

Exit 0 when the folder is usable, 1 otherwise (the reason and the fix on stderr).
"""
import os
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REQUIRED = [
    "include/sh4zam_dce/shz_dce_cdefs.h",
    "include/sh4zam_dce/shz_dce_sqsend.h",
    "LICENSE",
]


def missing(folder):
    return [r for r in REQUIRED if not os.path.isfile(os.path.join(folder, r))]


def check(folder):
    gone = missing(folder)
    if not gone:
        print("SH4ZAM-DCE at %s" % folder)
        return 0
    sys.stderr.write("SH4ZAM-DCE is missing or incomplete at %s (no %s).\n"
                     "It is a git submodule: run  git submodule update --init third_party/sh4zam-dce\n"
                     "(or clone this repository with --recurse-submodules).\n" % (folder, ", ".join(gone)))
    return 1


def self_test():
    with tempfile.TemporaryDirectory() as d:
        if check(d) != 1:
            return "an empty folder must fail"
        for r in REQUIRED:
            p = os.path.join(d, r)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, "w").close()
        if check(d) != 0:
            return "a complete folder must pass"
        os.remove(os.path.join(d, REQUIRED[1]))
        if check(d) != 1:
            return "a folder with a file gone must fail"
    return None


def main(argv):
    if argv[1:2] == ["--self-test"]:
        err = self_test()
        print("check_sh4zam_dce self-test: %s" % ("ok" if err is None else "FAILED: " + err))
        return 0 if err is None else 1
    return check(argv[1] if len(argv) > 1 else os.path.join(ROOT, "third_party", "sh4zam-dce"))


if __name__ == "__main__":
    sys.exit(main(sys.argv))
