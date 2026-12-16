#!/usr/bin/env python3
"""Check that the library calls no slow routine where a fast one exists.

Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

Looks at the .c and .h files under src/, include/ and demo/movebench/, with comments and strings left out, for a call
of one of these:

  memcpy, memmove    use shz_memcpy / shz_memmove, the fixed-size shz_memcpy2/4/8/32, the
                     store queue or a DMA, whichever fits the copy
  memset             use shz_memset8 / shz_memset2_16 when aligned, or a KOSMOS Maths routine
  pvr_prim           send geometry as strips through the store queue (ksma_sqsend)
  pvr_txr_load, pvr_txr_load_ex, pvr_txr_load_kimg, pvr_sq_load, pvr_sq_set16, pvr_sq_set32,
  sq_cpy, sq_set, sq_set16, sq_set32
                     every KallistiOS copy or fill into video memory by the CPU: move the data
                     by PVR DMA (sh4der_pvrx_*), or fill a texture with sh4der_pvrx_txr_clear
                     (pvr_txr_load_dma is DMA and is allowed)
  sinf, cosf, sqrtf, powf, expf, logf, floorf and the rest of <math.h> (float and double forms)
                     use the shz_ function of the same name
  sh4der_<name>_exp / _pow / _sqrt / _sin / _cos / _log / _atan, a private maths helper
                     use the shz_ function, or a KOSMOS Maths routine

A call written as __builtin_memcpy and the like counts too, and so does the definition of a
private helper.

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

SLOW = frozenset((
    "memcpy", "memmove", "memset", "pvr_prim",
    "pvr_txr_load", "pvr_txr_load_ex", "pvr_txr_load_kimg", "pvr_sq_load",
    "pvr_sq_set16", "pvr_sq_set32", "sq_cpy", "sq_set", "sq_set16", "sq_set32",
    "sinf", "cosf", "tanf", "asinf", "acosf", "atanf", "atan2f", "sqrtf", "powf", "expf",
    "exp2f", "ldexpf", "hypotf", "cbrtf", "logf", "log2f", "log10f", "floorf", "ceilf", "fabsf",
    "fmodf", "roundf", "truncf",
    "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "sqrt", "pow", "exp", "exp2", "log",
    "log2", "log10", "ldexp", "hypot", "cbrt", "floor", "ceil", "fabs", "fmod", "round", "trunc",
))
PRIVATE_MATHS = re.compile(r"^sh4der_[a-z0-9_]*?_(exp|pow|sqrt|sin|cos|log|atan)f?(_|[0-9]|$)")
TOP_DIRS = ("src", "include", "demo/movebench")
CALL = re.compile(r"\b([A-Za-z_][A-Za-z_0-9]*)\s*\(")
BUILTIN = "__builtin_"
SELF = "tools/check_slowcalls.py"

# A fill of video memory through the store queues is allowed in one place only: the body of the
# named function. (file, call) -> function. Every other use of the call is counted.
EXEMPT_IN = {
    ("src/sh4der_pvrx.c", "pvr_sq_set32"): "sh4der_pvrx_txr_clear",
    # the move bench's texture uploads at load time, before any frame is drawn
    ("demo/movebench/mb_scene.h", "pvr_txr_load"): "mb_texture_make",
}

# The calls in the tree when this check was written: (file, call) -> count. It only goes down.
ALLOWANCE = {
    ("include/sh4der_cloudvolume.h", "sh4der_cloudvolume_sqrt_"): 3,
    ("include/sh4der_dofmip.h", "sh4der_dofmip_pow_"): 3,
    ("include/sh4der_look.h", "sh4der_look_log_average"): 1,
    ("include/sh4der_modbox.h", "pvr_prim"): 3,
    ("include/sh4der_normalmap.h", "sh4der_normalmap_atan2_"): 3,
    ("include/sh4der_normalmap.h", "sh4der_normalmap_pow16_"): 3,
    ("include/sh4der_shafts.h", "sh4der_shafts_sqrt_pos_"): 2,
    ("include/sh4der_torch.h", "sh4der_torch_tan_of_cos2"): 1,
    ("include/sh4der_water.h", "sh4der_water_pow5"): 2,
    ("src/sh4der_bolt.c", "pvr_prim"): 2,
    ("src/sh4der_ca.c", "pvr_prim"): 3,
    ("src/sh4der_depthfade.c", "pvr_prim"): 3,
    ("src/sh4der_emit.c", "pvr_prim"): 1,
    ("src/sh4der_impact.c", "pvr_prim"): 2,
    ("src/sh4der_lens.c", "memcpy"): 1,
    ("src/sh4der_lens.c", "pvr_prim"): 2,
    ("src/sh4der_motes.c", "pvr_prim"): 2,
    ("src/sh4der_psm_a.c", "pvr_prim"): 2,
    ("src/sh4der_puddle.c", "pvr_prim"): 1,
    ("src/sh4der_spark.c", "pvr_prim"): 2,
    ("src/sh4der_splash.c", "pvr_prim"): 1,
    ("src/sh4der_torch.c", "pvr_prim"): 1,
    ("src/sh4der_trail.c", "pvr_prim"): 6,
    ("src/sh4der_visor.c", "pvr_prim"): 7,
    ("src/sh4der_warp.c", "pvr_prim"): 6,
    ("src/sh4der_warp.c", "pvr_sq_load"): 1,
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
        if name in SLOW or PRIVATE_MATHS.match(name):
            counts[name] = counts.get(name, 0) + 1
    return counts


def function_span(code, name):
    """(start, end) of the body of function `name` in code, or None when it is not defined."""
    m = re.search(r"(?<![A-Za-z0-9_])" + re.escape(name) + r"\s*\([^;{]*\)\s*\{", code)
    if not m:
        return None
    depth, i = 0, m.end() - 1
    while i < len(code):
        if code[i] == "{":
            depth += 1
        elif code[i] == "}":
            depth -= 1
            if depth == 0:
                return m.end() - 1, i
        i += 1
    return None


def without_exempt(rel, code):
    """code with the exempt call blanked out of the function that may make it. Any other call in
    that function is still counted."""
    for (file, call), func in EXEMPT_IN.items():
        span = function_span(code, func) if file == rel else None
        if span:
            body = code[span[0]:span[1]]
            pattern = r"(?<![A-Za-z0-9_])(?:__builtin_)?" + re.escape(call) + r"(?=\s*\()"
            body = re.sub(pattern, lambda m: " " * len(m.group(0)), body)
            code = code[:span[0]] + body + code[span[1]:]
    return code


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
                    code = without_exempt(rel, strip(fh.read()))
                for name, n in slow_calls(code).items():
                    found[(rel, name)] = n
    return found


def committed_allowance(root):
    """(ALLOWANCE, the text of the check) as the last commit has them, or None when git or the
    file is not there."""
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
    return ast.literal_eval(m.group(1)), r.stdout


def was_checked(call, text):
    """True when the check in `text` (the last commit's copy) already looked for `call`."""
    block = re.search(r"^SLOW = .*?\)\)?$", text, re.S | re.M)
    if block and '"%s"' % call in block.group(0):
        return True
    return "PRIVATE_MATHS" in text and bool(PRIVATE_MATHS.match(call))


def raised(allowance, committed, text=""):
    """Lines for each entry that is higher than the last commit has it, or new. A call the last
    commit's check did not look for yet is new to the check, not a raise."""
    out = []
    for key in sorted(allowance):
        if text and not was_checked(key[1], text):
            continue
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
    maths = ("float f(float x) { return sqrtf(x) + shz_sqrtf(x) + sh4der_water_pow5(x) "
             "+ sh4der_sss_exp_(x) + sh4der_film_exposure(x) + sh4der_emit_sink(x); }")
    counts = slow_calls(strip(maths))
    check(counts == {"sqrtf": 1, "sh4der_water_pow5": 1, "sh4der_sss_exp_": 1},
          "maths calls: %r" % counts)
    helpers = ("float f(float x) { return sh4der_water_expf(x) + sh4der_a_powf_(x) "
               "+ sh4der_b_sinf(x); }")
    counts = slow_calls(strip(helpers))
    check(len(counts) == 3, "f-suffixed helpers count: %r" % counts)
    other = "void f(void) { pvr_txr_load(a, b, n); sq_cpy(a, b, n); }"
    counts = slow_calls(strip(other))
    check(counts == {"pvr_txr_load": 1, "sq_cpy": 1}, "transfer calls: %r" % counts)
    inside = ("void other(void) { pvr_sq_set32(a, 0, n, 0); }\n"
              "int sh4der_pvrx_txr_clear(void *d, int b) "
              "{ if (!d) return -1; pvr_sq_set32(d, 0, b, 0); return 0; }")
    blanked = without_exempt("src/sh4der_pvrx.c", strip(inside))
    check(slow_calls(blanked) == {"pvr_sq_set32": 1},
          "only the named function may fill: %r" % slow_calls(blanked))
    check(slow_calls(without_exempt("src/other.c", strip(inside))) == {"pvr_sq_set32": 2},
          "another file gets no exemption")
    added = ("int sh4der_pvrx_txr_clear(void *d, int b) "
             "{ pvr_sq_set32(d, 0, b, 0); memcpy(d, d, b); return 0; }")
    check(slow_calls(without_exempt("src/sh4der_pvrx.c", strip(added))) == {"memcpy": 1},
          "only the exempt call is blanked; memcpy in the same function still counts")
    loads = ("void f(void) { pvr_txr_load_ex(a, b, w, h, 0); pvr_txr_load_kimg(k, b, 0); "
             "pvr_sq_set32(a, 0, n, 0); sq_set32(a, 0, n); pvr_txr_load_dma(a, b, n, 1, f, 0); }")
    counts = slow_calls(strip(loads))
    check(counts == {"pvr_txr_load_ex": 1, "pvr_txr_load_kimg": 1, "pvr_sq_set32": 1,
                     "sq_set32": 1}, "video memory CPU copies and fills: %r" % counts)
    builtin = "void f(void) { __builtin_memcpy(a, b, 4); __builtin_memset(a, 0, 4); }"
    counts = slow_calls(strip(builtin))
    check(counts == {"memcpy": 1, "memset": 1}, "builtin forms count: %r" % counts)
    up = raised({("a.c", "memcpy"): 3, ("b.c", "memset"): 1, ("c.c", "memcpy"): 1},
                {("a.c", "memcpy"): 2, ("b.c", "memset"): 1})
    check(len(up) == 2, "a higher or a new entry is caught: %r" % up)
    check(raised({("a.c", "memcpy"): 1}, {("a.c", "memcpy"): 2}) == [], "a lower entry passes")
    old = 'SLOW = ("memcpy", "memmove", "memset", "pvr_prim")'
    check(raised({("a.c", "sinf"): 1}, {}, old) == [], "a call the old check did not know passes")
    check(len(raised({("a.c", "memset"): 1}, {}, old)) == 1, "a call it knew is held")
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
        fails += raised(ALLOWANCE, before[0], before[1])
    for line in fails + notes:
        print(line)
    print("check_slowcalls: %d over the allowance, %d calls allowed (%d files): %s"
          % (len(fails), sum(ALLOWANCE.values()), len({f for f, _ in ALLOWANCE}),
             "FAILED" if fails else "OK"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
