#!/usr/bin/env python3
"""Check how C code in src/ and demo/ waits for the PVR.

Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

Two checks, on .c and .h files under src/ and demo/ (comments and strings left out):

  IN SCENE   a wait for the PVR to be ready (pvr_wait_ready, sh4der_pvrx_wait_ready_poll, sh4der_pvrx_wait_idle)
             written after a scene begin and before that scene's finish, in the same function. KallistiOS reports
             ready only once every list that pvr_init gave room to has arrived, and pvr_scene_finish sends the ones
             a program left out, so inside a scene that wait can run out its whole timeout every frame. Finish the
             scene first. This check has no baseline: it always fails.
  DIRECT     a direct call of pvr_wait_ready, pvr_wait_render_done or pvr_scene_finish outside src/sh4der_pvrx*.c.
             Code goes through pvrx (sh4der_pvrx_wait_idle, sh4der_pvrx_wait_render_done_poll,
             sh4der_pvrx_scene_finish), which counts scenes and guards the waits. The calls that were there when
             the check was written are in BASELINE below (a file, a call, how many); the check fails when a file
             has more of a call than its baseline, and says so when it has fewer (the baseline can shrink).

The scan follows the order of the text inside one function: it does not follow calls into other functions or
branches. The run-time guard in include/sh4der_pvrx.h catches the rest.

  python tools/check_waits.py [--root DIR]     check; exit 1 on any IN SCENE or a DIRECT over its baseline
  python tools/check_waits.py --baseline       print the direct calls found now, in the BASELINE form
  python tools/check_waits.py --self-test      check the script on made-up text; reads and writes nothing

Standard library only.
"""

import argparse
import os
import re
import sys

BEGINS = ("pvr_scene_begin", "pvr_scene_begin_txr", "pvr_scene_begin_rtt",
          "sh4der_pvrx_scene_begin", "sh4der_pvrx_scene_begin_rtt")
FINISHES = ("pvr_scene_finish", "sh4der_pvrx_scene_finish")
READY_WAITS = ("pvr_wait_ready", "sh4der_pvrx_wait_ready_poll", "sh4der_pvrx_wait_idle")
DIRECT = ("pvr_wait_ready", "pvr_wait_render_done", "pvr_scene_finish")
ALLOWED_DIRECT = re.compile(r"^src/sh4der_pvrx[^/]*\.c$")

# The direct calls in the tree when this check was written: (file, call) -> count. Shrink it as call sites move to pvrx.
BASELINE = {
    ("demo/fur/catmouse.c", "pvr_wait_ready"): 1,
    ("demo/fur/fur.c", "pvr_wait_ready"): 1,
    ("demo/main.c", "pvr_scene_finish"): 2,
    ("demo/main.c", "pvr_wait_ready"): 2,
    ("demo/matchlight/matchlight.c", "pvr_wait_ready"): 2,
    ("demo/pl4nar/src/gfx_pvr.c", "pvr_scene_finish"): 1,
    ("demo/pl4nar/src/gfx_pvr.c", "pvr_wait_render_done"): 1,
    ("demo/probe/probe.c", "pvr_scene_finish"): 1,
    ("demo/probe/probe.c", "pvr_wait_ready"): 1,
    ("demo/psm/ao/ao0_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/ao/ao0_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/ao/ao4_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/ao/ao4_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/ao/d1_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/ao/d1_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/ao/hen_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/ao/hen_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/ao/lamp_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/ao/lamp_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/ao/mip_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/ao/mip_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/bench/bench_h1.c", "pvr_scene_finish"): 2,
    ("demo/psm/bench/bench_h1.c", "pvr_wait_ready"): 6,
    ("demo/psm/bench/bench_h1.c", "pvr_wait_render_done"): 2,
    ("demo/psm/bench/bench_h2.c", "pvr_scene_finish"): 1,
    ("demo/psm/bench/bench_h2.c", "pvr_wait_ready"): 3,
    ("demo/psm/bench/bench_h2.c", "pvr_wait_render_done"): 1,
    ("demo/psm/compare/c4_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/compare/c4_spike.c", "pvr_wait_ready"): 1,
    ("demo/psm/compare/c4_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/compare/cmp_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/compare/cmp_spike.c", "pvr_wait_ready"): 2,
    ("demo/psm/compare/cmp_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/compare/r3_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/compare/r3_spike.c", "pvr_wait_ready"): 1,
    ("demo/psm/compare/r3_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/compare/sub_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/compare/sub_spike.c", "pvr_wait_ready"): 2,
    ("demo/psm/compare/sub_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/compare/vol_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/compare/vol_spike.c", "pvr_wait_ready"): 2,
    ("demo/psm/compare/vol_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/corr/corr_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/corr/corr_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/fault/psm_fault_f1.c", "pvr_scene_finish"): 1,
    ("demo/psm/fault/psm_fault_f1.c", "pvr_wait_ready"): 1,
    ("demo/psm/hero/hero_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/hero/hero_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/psm_dc.c", "pvr_wait_ready"): 2,
    ("demo/psm/routea/routea_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/routea/routea_spike.c", "pvr_wait_ready"): 6,
    ("demo/psm/routea/routea_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/spike/ab_spike.c", "pvr_scene_finish"): 1,
    ("demo/psm/spike/ab_spike.c", "pvr_wait_ready"): 2,
    ("demo/psm/spike/ab_spike.c", "pvr_wait_render_done"): 1,
    ("demo/psm/waitpoll/waitpoll_spike.c", "pvr_wait_ready"): 2,
    ("demo/psm/waitpoll/waitpoll_spike.c", "pvr_wait_render_done"): 1,
    ("demo/pvrhacks/ph_s10.c", "pvr_wait_render_done"): 1,
    ("demo/pvrhacks/ph_s11.c", "pvr_wait_render_done"): 1,
    ("demo/pvrhacks/ph_s12.c", "pvr_wait_render_done"): 1,
    ("demo/pvrhacks/ph_s6.c", "pvr_wait_render_done"): 1,
    ("demo/pvrhacks/ph_s7.c", "pvr_wait_render_done"): 1,
    ("demo/pvrhacks/ph_s8.c", "pvr_wait_render_done"): 1,
    ("demo/pvrhacks/ph_s9.c", "pvr_wait_render_done"): 1,
    ("demo/skater/skater.c", "pvr_wait_ready"): 1,
    ("demo/torchwalk_ab.c", "pvr_wait_ready"): 1,
    ("demo/weather/weather.c", "pvr_wait_ready"): 1,
    ("src/sh4der_psm_a.c", "pvr_wait_ready"): 2,
    ("src/sh4der_psm_a.c", "pvr_wait_render_done"): 2,
}

CALL = re.compile(r"\b([A-Za-z_][A-Za-z_0-9]*)\s*\(")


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


def functions(code):
    """(first line, body text) of each top-level brace block: a function body, or a struct or table at file level."""
    depth, start = 0, None
    for i, c in enumerate(code):
        if c == "{":
            if depth == 0:
                start = i
            depth += 1
        elif c == "}" and depth:
            depth -= 1
            if depth == 0 and start is not None:
                yield code.count("\n", 0, start) + 1, code[start:i + 1]
                start = None


def in_scene(code):
    """(line, wait) for each ready wait written between a begin and a finish in one function."""
    found = []
    for first, body in functions(code):
        open_at = None
        for m in CALL.finditer(body):
            name = m.group(1)
            if name in BEGINS:
                open_at = m.start()
            elif name in FINISHES:
                open_at = None
            elif name in READY_WAITS and open_at is not None:
                found.append((first + body.count("\n", 0, m.start()), name))
    return found


def direct(code):
    """{call: count} of the direct KallistiOS waits and finishes."""
    counts = {}
    for m in CALL.finditer(code):
        if m.group(1) in DIRECT:
            counts[m.group(1)] = counts.get(m.group(1), 0) + 1
    return counts


def scan(root):
    """IN SCENE list [(file, line, wait)] and DIRECT counts {(file, call): n}."""
    scene, calls = [], {}
    for top in ("src", "demo"):
        for dirpath, dirnames, files in os.walk(os.path.join(root, top)):
            dirnames.sort()
            for f in sorted(files):
                if not f.endswith((".c", ".h")):
                    continue
                path = os.path.join(dirpath, f)
                rel = os.path.relpath(path, root).replace(os.sep, "/")
                with open(path, encoding="utf-8", errors="replace") as fh:
                    code = strip(fh.read())
                scene += [(rel, line, name) for line, name in in_scene(code)]
                if not ALLOWED_DIRECT.match(rel):
                    for name, n in direct(code).items():
                        calls[(rel, name)] = n
    return scene, calls


def judge(scene, calls, baseline):
    """(failures, notes): lines to print."""
    fails, notes = [], []
    for rel, line, name in scene:
        fails.append("IN SCENE  %s:%d: %s() between a scene begin and its finish: finish the scene first" % (rel, line, name))
    for key in sorted(set(calls) | set(baseline)):
        now, was = calls.get(key, 0), baseline.get(key, 0)
        if now > was:
            fails.append("DIRECT    %s: %d x %s() (baseline %d): call it through pvrx" % (key[0], now, key[1], was))
        elif now < was:
            notes.append("SHRINK    %s: %d x %s() (baseline %d): lower its BASELINE entry" % (key[0], now, key[1], was))
    return fails, notes


def self_test():
    bad = []

    def check(cond, what):
        if not cond:
            bad.append(what)

    text = '''
    /* pvr_wait_ready(); in a comment */
    static void frame(void) {
        pvr_scene_begin();
        const char *s = "pvr_wait_ready()";
        draw();
        sh4der_pvrx_wait_idle();          // inside: wrong
        sh4der_pvrx_scene_finish();
        sh4der_pvrx_wait_idle();          // after the finish: right
    }
    static void other(void) {
        sh4der_pvrx_wait_ready_poll(1000);
        sh4der_pvrx_scene_begin();
        if (x) { y(); }
        pvr_wait_ready();
        pvr_scene_finish();
    }
    static void plain(void) { pvr_wait_render_done(); pvr_wait_render_done(); }
    '''
    code = strip(text)
    check("in a comment" not in code and "pvr_wait_ready()\"" not in code, "comments and strings are left out")
    check(code.count("\n") == text.count("\n"), "lines are kept")
    found = in_scene(code)
    check([n for _, n in found] == ["sh4der_pvrx_wait_idle", "pvr_wait_ready"], "the two waits inside a scene: %r" % found)
    check(found and found[0][0] == 7, "the line of the first: %r" % found)
    counts = direct(code)
    check(counts == {"pvr_wait_ready": 1, "pvr_scene_finish": 1, "pvr_wait_render_done": 2}, "direct counts: %r" % counts)
    fails, notes = judge([], {("a.c", "pvr_wait_ready"): 2, ("b.c", "pvr_scene_finish"): 1},
                         {("a.c", "pvr_wait_ready"): 2, ("b.c", "pvr_scene_finish"): 2, ("c.c", "pvr_wait_ready"): 1})
    check(fails == [], "at or under the baseline passes: %r" % fails)
    check(len(notes) == 2, "fewer than the baseline is a note: %r" % notes)
    fails, _ = judge([("d.c", 3, "pvr_wait_ready")], {("a.c", "pvr_wait_render_done"): 1}, {})
    check(len(fails) == 2 and fails[0].startswith("IN SCENE") and fails[1].startswith("DIRECT"), "new ones fail: %r" % fails)
    check(ALLOWED_DIRECT.match("src/sh4der_pvrx.c") and ALLOWED_DIRECT.match("src/sh4der_pvrx_wrap_begin.c")
          and not ALLOWED_DIRECT.match("src/sh4der_psm_a.c") and not ALLOWED_DIRECT.match("demo/src/sh4der_pvrx.c"),
          "only pvrx's own sources call KallistiOS directly")
    for b in bad:
        print("SELF-TEST FAIL: " + b)
    print("check_waits self-test: " + ("FAILED" if bad else "OK"))
    return 1 if bad else 0


def main(argv):
    ap = argparse.ArgumentParser(description="Check how src/ and demo/ wait for the PVR.")
    ap.add_argument("--root", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir))
    ap.add_argument("--baseline", action="store_true", help="print the direct calls found now, in the BASELINE form")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    scene, calls = scan(os.path.abspath(a.root))
    if a.baseline:
        for (rel, name), n in sorted(calls.items()):
            print('    ("%s", "%s"): %d,' % (rel, name, n))
        return 0
    fails, notes = judge(scene, calls, BASELINE)
    for line in fails + notes:
        print(line)
    print("check_waits: %d in a scene, %d direct over the baseline, %d direct calls in the baseline (%d files): %s"
          % (len(scene), len(fails) - len(scene), sum(BASELINE.values()), len({f for f, _ in BASELINE}),
             "FAILED" if fails else "OK"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
