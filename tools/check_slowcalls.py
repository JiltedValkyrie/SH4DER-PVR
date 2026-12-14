#!/usr/bin/env python3
"""Check that the library calls no slow routine where a fast one exists.

Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

Looks at the .c and .h files under src/ and include/, with comments and strings left out, for a call
of one of these:

  memcpy, memmove    use shz_memcpy / shz_memmove, the fixed-size shz_memcpy2/4/8/32, the
                     store queue or a DMA, whichever fits the copy
  memset             use shz_memset8 / shz_memset2_16 when aligned, or a KOSMOS Maths routine
  pvr_prim           send geometry as strips through the store queue (ksma_sqsend)

A call written as __builtin_memcpy and the like counts too.

Each file may keep the calls it had when this check was written (ALLOWANCE below: a file, a call,
how many). A file that is not listed gets none. The check fails when a file has more of a call
than its allowance, and says so when it has fewer: lower the entry in the same change that removed
the call. An entry can only go down: the check also reads ALLOWANCE from the last commit of this
file (git show HEAD:tools/check_slowcalls.py) and fails on any entry that is higher or new.

  python tools/check_slowcalls.py [--root DIR]    check; exit 1 when a file is over its allowance
  python tools/check_slowcalls.py --allowance     print the calls found now, in the ALLOWANCE form
  python tools/check_slowcalls.py --self-test     check the script on made-up text; reads nothing

Standard library only.
"""

import argparse
import ast
import os
import re
import subprocess
import sys

SLOW = ("memcpy", "memmove", "memset", "pvr_prim")
TOP_DIRS = ("src", "include")
CALL = re.compile(r"\b([A-Za-z_][A-Za-z_0-9]*)\s*\(")
BUILTIN = "__builtin_"
SELF = "tools/check_slowcalls.py"

# The calls in the tree when this check was written: (file, call) -> count. It only goes down.
ALLOWANCE = {
    ("include/sh4der_bakeview.h", "pvr_prim"): 1,
    ("include/sh4der_bumplit.h", "pvr_prim"): 1,
    ("include/sh4der_deform.h", "memcpy"): 1,
    ("include/sh4der_deform.h", "memset"): 3,
    ("include/sh4der_fault.h", "memset"): 6,
    ("include/sh4der_fxlabel.h", "memset"): 2,
    ("include/sh4der_hexheat.h", "memcpy"): 3,
    ("include/sh4der_hexheat.h", "memset"): 1,
    ("include/sh4der_hiscore.h", "memcpy"): 8,
    ("include/sh4der_hiscore.h", "memset"): 6,
    ("include/sh4der_impact.h", "memset"): 1,
    ("include/sh4der_modbox.h", "pvr_prim"): 3,
    ("include/sh4der_music.h", "memcpy"): 3,
    ("include/sh4der_music.h", "memset"): 3,
    ("include/sh4der_normalmap.h", "memcpy"): 1,
    ("include/sh4der_normalmap.h", "pvr_prim"): 1,
    ("include/sh4der_page.h", "memset"): 2,
    ("include/sh4der_psm_a.h", "memset"): 1,
    ("include/sh4der_qrpage.h", "memcpy"): 5,
    ("include/sh4der_ripple.h", "pvr_prim"): 1,
    ("include/sh4der_sss.h", "memcpy"): 1,
    ("include/sh4der_suite.h", "memset"): 2,
    ("include/sh4der_vhs.h", "pvr_prim"): 2,
    ("include/sh4der_viewcull.h", "memset"): 1,
    ("src/sh4der_bolt.c", "pvr_prim"): 2,
    ("src/sh4der_ca.c", "memcpy"): 1,
    ("src/sh4der_ca.c", "pvr_prim"): 3,
    ("src/sh4der_depthfade.c", "memset"): 1,
    ("src/sh4der_depthfade.c", "pvr_prim"): 3,
    ("src/sh4der_emit.c", "pvr_prim"): 1,
    ("src/sh4der_focus.c", "pvr_prim"): 2,
    ("src/sh4der_frame.c", "pvr_prim"): 1,
    ("src/sh4der_glow.c", "memset"): 1,
    ("src/sh4der_glow.c", "pvr_prim"): 4,
    ("src/sh4der_hiscore.c", "memcpy"): 2,
    ("src/sh4der_hiscore.c", "memset"): 2,
    ("src/sh4der_impact.c", "memset"): 2,
    ("src/sh4der_impact.c", "pvr_prim"): 2,
    ("src/sh4der_lens.c", "memcpy"): 2,
    ("src/sh4der_lens.c", "memset"): 5,
    ("src/sh4der_lens.c", "pvr_prim"): 2,
    ("src/sh4der_motes.c", "pvr_prim"): 2,
    ("src/sh4der_pl4nar.c", "memset"): 1,
    ("src/sh4der_psm_a.c", "memset"): 3,
    ("src/sh4der_psm_a.c", "pvr_prim"): 2,
    ("src/sh4der_puddle.c", "pvr_prim"): 1,
    ("src/sh4der_pvrx.c", "pvr_prim"): 5,
    ("src/sh4der_shafts.c", "pvr_prim"): 1,
    ("src/sh4der_spark.c", "memset"): 1,
    ("src/sh4der_spark.c", "pvr_prim"): 2,
    ("src/sh4der_splash.c", "pvr_prim"): 1,
    ("src/sh4der_torch.c", "pvr_prim"): 1,
    ("src/sh4der_trail.c", "pvr_prim"): 6,
    ("src/sh4der_visor.c", "pvr_prim"): 7,
    ("src/sh4der_warp.c", "pvr_prim"): 6,
}


def strip(text):
    """The text with comments, string and character literals replaced by spaces (newlines kept)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        elif text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def slow_calls(code):
    """{call: count} of the slow routines called in code."""
    counts = {}
    for m in CALL.finditer(code):
        name = m.group(1)
        if name.startswith(BUILTIN):
            name = name[len(BUILTIN):]
        if name in SLOW:
            counts[name] = counts.get(name, 0) + 1
    return counts


def scan(root):
    """{(file, call): count} for every .c and .h file under src/ and include/."""
    found = {}
    for top in TOP_DIRS:
        for dirpath, dirnames, files in os.walk(os.path.join(root, top)):
            dirnames.sort()
            for f in sorted(files):
                if not f.endswith((".c", ".h")):
                    continue
                path = os.path.join(dirpath, f)
                rel = os.path.relpath(path, root).replace(os.sep, "/")
                with open(path, encoding="utf-8", errors="replace") as fh:
                    code = strip(fh.read())
                for name, n in slow_calls(code).items():
                    found[(rel, name)] = n
    return found


def committed_allowance(root):
    """ALLOWANCE as the last commit has it, or None when git or the file is not there."""
    try:
        r = subprocess.run(["git", "-C", root, "show", "HEAD:" + SELF],
                           capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.SubprocessError):
        return None
    if r.returncode:
        return None
    m = re.search(r"^ALLOWANCE = (\{.*?^\})", r.stdout.replace("\r\n", "\n"), re.S | re.M)
    if not m:
        return None
    return ast.literal_eval(m.group(1))


def raised(allowance, committed):
    """Lines for each entry that is higher than the last commit has it, or new."""
    out = []
    for key in sorted(allowance):
        was = committed.get(key, 0)
        if allowance[key] > was:
            out.append("RAISED     %s: %d x %s() in ALLOWANCE, %d in the last commit: an entry "
                       "can only go down" % (key[0], allowance[key], key[1], was))
    return out


def judge(found, allowance):
    """(failures, notes): lines to print."""
    fails, notes = [], []
    for key in sorted(set(found) | set(allowance)):
        now, was = found.get(key, 0), allowance.get(key, 0)
        if now > was:
            fails.append("SLOW CALL  %s: %d x %s() (allowance %d): use the fast routine"
                         % (key[0], now, key[1], was))
        elif now < was:
            notes.append("SHRINK     %s: %d x %s() (allowance %d): lower its ALLOWANCE entry"
                         % (key[0], now, key[1], was))
    return fails, notes


def self_test():
    bad = []

    def check(cond, what):
        if not cond:
            bad.append(what)

    text = '''
    /* memcpy(a, b, n); in a comment */
    static void f(void) {
        const char *s = "memset(x)";
        memcpy(a, b, 4);
        memcpy (a, b, 8);
        shz_memcpy(a, b, 4);
        my_memset(a, 0, 4);
        pvr_prim(&v, sizeof v);   // pvr_prim again, in a comment
        memmove(a, b, 4);
    }
    '''
    code = strip(text)
    check("in a comment" not in code and "memset(x)" not in code,
          "comments and strings are left out")
    check(code.count("\n") == text.count("\n"), "lines are kept")
    counts = slow_calls(code)
    check(counts == {"memcpy": 2, "pvr_prim": 1, "memmove": 1}, "counts: %r" % counts)
    builtin = "void f(void) { __builtin_memcpy(a, b, 4); __builtin_memset(a, 0, 4); }"
    counts = slow_calls(strip(builtin))
    check(counts == {"memcpy": 1, "memset": 1}, "builtin forms count: %r" % counts)
    up = raised({("a.c", "memcpy"): 3, ("b.c", "memset"): 1, ("c.c", "memcpy"): 1},
                {("a.c", "memcpy"): 2, ("b.c", "memset"): 1})
    check(len(up) == 2, "a higher or a new entry is caught: %r" % up)
    check(raised({("a.c", "memcpy"): 1}, {("a.c", "memcpy"): 2}) == [], "a lower entry passes")
    fails, notes = judge({("a.c", "memcpy"): 2, ("b.c", "memset"): 1},
                         {("a.c", "memcpy"): 2, ("b.c", "memset"): 2, ("c.c", "memcpy"): 1})
    check(fails == [], "at or under the allowance passes: %r" % fails)
    check(len(notes) == 2, "fewer than the allowance is a note: %r" % notes)
    fails, _ = judge({("new.c", "pvr_prim"): 1}, {})
    check(len(fails) == 1, "a file with no allowance fails: %r" % fails)
    for b in bad:
        print("SELF-TEST FAIL: " + b)
    print("check_slowcalls self-test: " + ("FAILED" if bad else "OK"))
    return 1 if bad else 0


def main(argv):
    ap = argparse.ArgumentParser(description="Check src/ and include/ for slow routine calls.")
    here = os.path.dirname(os.path.abspath(__file__))
    ap.add_argument("--root", default=os.path.join(here, os.pardir))
    ap.add_argument("--allowance", action="store_true",
                    help="print the calls found now, in the ALLOWANCE form")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    found = scan(os.path.abspath(a.root))
    if a.allowance:
        for (rel, name), n in sorted(found.items()):
            print('    ("%s", "%s"): %d,' % (rel, name, n))
        return 0
    fails, notes = judge(found, ALLOWANCE)
    before = committed_allowance(os.path.abspath(a.root))
    if before is not None:
        fails += raised(ALLOWANCE, before)
    for line in fails + notes:
        print(line)
    print("check_slowcalls: %d over the allowance, %d calls allowed (%d files): %s"
          % (len(fails), sum(ALLOWANCE.values()), len({f for f, _ in ALLOWANCE}),
             "FAILED" if fails else "OK"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
