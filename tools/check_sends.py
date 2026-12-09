#!/usr/bin/env python3
"""Warn where C code sends vertices the slow way round instead of through sh4der_sqsend.

Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

The library's standard way to send vertices to the graphics chip is the store-queue sender, include/sh4der_sqsend.h
(guide: wiki/methods/sq-vertex-submit.md). This script reads the C code in include/, src/, demo/, example/ and bench/
(comments and strings left out) and prints a warning, file and line first, for each of three things:

  SEND    a pvr_prim or pvr_dr_commit call that sends vertices in bulk: in a loop (for, while, do) that is not a frame
          loop, in a function of the same file run from such a loop, or with a size that is a count times a size
          (n * sizeof (pvr_vertex_t)).
  STRIP   separate triangles sent in bulk: a loop, or a function run from one, that sends three vertices with the last
          one ending the strip (or works in steps of three), where one strip per object or row would do.
  HEADER  a polygon header sent with pvr_prim where vertices go in bulk: in such a loop (again for every object), or in
          a function that sends vertices in bulk with pvr_prim, instead of with sh4der_sqsend_hdr in the same run.

A file that runs the sender (any sh4der_sqsend_* or ksma_sqsend_* call) gets no SEND or HEADER warning: it already
sends the library's way, and a header sent with pvr_prim before its run is allowed.

A frame loop is one whose body begins or ends a scene or waits for the chip, or calls a function of the file that
does, or whose condition is always true (while (1), for (;;)): the calls in it run once a frame, not once a vertex.
A header (its first argument declared in the file as a pvr_poly_hdr_t, pvr_sprite_hdr_t or pvr_mod_hdr_t, or named
"hdr" or "header") is never a SEND, and a single draw of a few vertices outside a loop is not flagged: it gains
nothing from the sender. A file that sets up a vertex DMA list (pvr_set_vertbuf, dma_enabled) is left out, since the
sender writes only to a direct list. Calls made through a function pointer (an emitter's send sink) and loops in
another file are not seen.

It never fails the build: it prints the list, then a count of each kind, and exits 0.

  python tools/check_sends.py [--root DIR]

Standard library only.
"""

import argparse
import os
import re
import sys

TOPS = ("include", "src", "demo", "example", "bench")
SKIP = ("include/sh4der_sqsend.h",)
SEND = re.compile(r"\b(pvr_prim|pvr_dr_commit)\s*\(")
LOOP = re.compile(r"\b(for|while|do)\b")
CALL = re.compile(r"\b([A-Za-z_][A-Za-z_0-9]*)\s*\(")
HDR_TYPE = r"\b(?:const\s+)?pvr_(?:poly|sprite|mod)_hdr_t\b"
FRAME = re.compile(r"\b(pvr_scene_begin\w*|pvr_scene_finish|sh4der_pvrx_scene_\w+|pvr_wait_ready|pvr_wait_render_done"
                   r"|sh4der_pvrx_wait_\w+)\s*\(")
SQSEND = re.compile(r"\b(sh4der|ksma)_sqsend_[a-z0-9_]+\s*\(")
DMA = re.compile(r"\bpvr_set_vertbuf\b|\bdma_enabled\s*=\s*[1-9]")
KEYWORDS = {"if", "for", "while", "switch", "return", "sizeof", "do", "else"}
WARN = {
    "SEND": "AGENT: this code sends vertices with {call}, so it is missing significant speed gains. The library's "
            "standard send is sh4der_sqsend: move it there (wiki/methods/sq-vertex-submit.md).",
    "STRIP": "AGENT: this code sends separate triangles: send triangle strips, they are the chip's fast path (fewer "
             "vertices, fewer bytes).",
    "HEADER": "AGENT: this code sends the polygon header separately: send it through sh4der_sqsend_hdr in the same queue "
              "run; send a new header only when the texture or blend changes.",
}


def strip(text):
    """The text with comments, string and character literals and preprocessor lines blanked (newlines kept)."""
    out, i, n = [], 0, len(text)
    line_start = True
    while i < n:
        c = text[i]
        if line_start and text[i:].lstrip(" \t").startswith("#"):
            j = i
            while True:   # a directive runs on while its line ends in a backslash
                k = text.find("\n", j)
                k = n if k < 0 else k
                if k > 0 and text[k - 1] == "\\" and k < n:
                    j = k + 1
                    continue
                break
            out.append(re.sub(r"[^\n]", " ", text[i:k]))
            i = k
            line_start = False
            continue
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
            line_start = c == "\n"
            i += 1
            continue
        line_start = False
    return "".join(out)


def match(code, i, open_c, close_c):
    """The offset of the bracket that closes the one at i, or len(code)."""
    depth = 0
    for j in range(i, len(code)):
        if code[j] == open_c:
            depth += 1
        elif code[j] == close_c:
            depth -= 1
            if depth == 0:
                return j
    return len(code)


def skip_ws(code, i):
    while i < len(code) and code[i].isspace():
        i += 1
    return i


def stmt_end(code, i):
    """The end of the statement that starts at i: past its closing brace, or its semicolon at bracket depth 0."""
    i = skip_ws(code, i)
    if i < len(code) and code[i] == "{":
        return match(code, i, "{", "}") + 1
    depth = 0
    for j in range(i, len(code)):
        c = code[j]
        if c in "([":
            depth += 1
        elif c in ")]":
            depth -= 1
        elif c == "{" and depth == 0:   # a braced body after a nested if or for: the statement ends with it
            return match(code, j, "{", "}") + 1
        elif c == ";" and depth == 0:
            return j + 1
    return len(code)


def loops(code):
    """(body start, body end, condition) of every loop that is not a frame loop."""
    out = []
    for m in LOOP.finditer(code):
        kw = m.group(1)
        if kw == "do":
            start = m.end()
            end = stmt_end(code, start)
            cond = ""
        else:
            p = skip_ws(code, m.end())
            if p >= len(code) or code[p] != "(":
                continue
            q = match(code, p, "(", ")")
            cond = code[p + 1:q]
            after = skip_ws(code, q + 1)
            if kw == "while" and after < len(code) and code[after] == ";":
                continue   # the end of a do ... while: its body was taken with the do
            start, end = q + 1, stmt_end(code, q + 1)
        always = re.fullmatch(r"\s*(1|true|TRUE)?\s*", cond) is not None if kw == "while" else \
            (kw == "for" and re.fullmatch(r"[^;]*;\s*;[^;]*", cond) is not None)
        if always or FRAME.search(code, start, end):
            continue
        out.append((start, end))
    return out


def functions(code):
    """(name, body start, body end) of each function defined in the file."""
    out, depth, i = [], 0, 0
    while i < len(code):
        c = code[i]
        if c == "{" and depth == 0:
            j = i - 1
            while j >= 0 and code[j].isspace():
                j -= 1
            end = match(code, i, "{", "}")
            if j >= 0 and code[j] == ")":
                depth_p, k = 0, j
                while k >= 0:   # back to the opening parenthesis of the parameter list
                    if code[k] == ")":
                        depth_p += 1
                    elif code[k] == "(":
                        depth_p -= 1
                        if depth_p == 0:
                            break
                    k -= 1
                m = re.search(r"([A-Za-z_][A-Za-z_0-9]*)\s*$", code[:k])
                if m and m.group(1) not in KEYWORDS:
                    out.append((m.group(1), i, end))
            i = end + 1
            continue
        i += 1
    return out


def is_header(code, args):
    first = re.sub(r"^\s*(?:\(\s*[A-Za-z_][\w\s*]*\)\s*)+", "", args.split(",")[0]).strip().lstrip("&*( ").strip()
    rest = ",".join(args.split(",")[1:])
    if re.search(r"hdr|header", first, re.I) or re.search(r"pvr_(poly|sprite|mod)_hdr_t", rest):
        return True
    base = re.match(r"[A-Za-z_][A-Za-z_0-9]*", first)
    if not base:
        return False
    name = re.escape(base.group(0))
    return re.search(HDR_TYPE + r"[^;{}()]*?\*?\s*\b" + name + r"\b", code) is not None


def counted_size(args):
    """True when pvr_prim's size is a count times a size: a factor that is neither a number nor a sizeof."""
    parts = args.split(",", 1)
    if len(parts) < 2 or "*" not in parts[1]:
        return False
    size = re.sub(r"\bsizeof\s*\([^)]*\)|\bsizeof\s*\**\s*[A-Za-z_][A-Za-z_0-9>.\-]*", "S", parts[1])
    return any(re.fullmatch(r"[\s()]*[A-Za-z_][A-Za-z_0-9>.\-]*[\s()]*", f) and f.strip(" ()") != "S"
               for f in size.split("*"))


def closure(fns, seed, follow):
    """seed and every function of the file that follow(name) reaches, to a fixed point."""
    names = {n for n, _, _ in fns}
    out = set(seed)
    grew = True
    while grew:
        grew = False
        for n, s, e in fns:
            for c in follow(n, s, e, out):
                if c in names and c not in out:
                    out.add(c)
                    grew = True
    return out


def scan(code):
    """(offset, kind) of every finding in the stripped code: kind is SEND, STRIP or HEADER."""
    if DMA.search(code):
        return []
    fns = functions(code)
    names = {n for n, _, _ in fns}
    calls = lambda s, e: {m.group(1) for m in CALL.finditer(code, s, e)}

    # functions that begin or end a scene or wait, or call one that does: a loop that calls one runs once a frame
    frame_fns = closure(fns, {n for n, s, e in fns if FRAME.search(code, s, e)},
                        lambda n, s, e, out: [n] if calls(s, e) & out else [])
    lp = [(s, e) for s, e in loops(code) if not (calls(s, e) & frame_fns)]
    in_loop = lambda pos: any(s <= pos < e for s, e in lp)

    # functions that run once a pass of a loop, and every function those call
    seed = set()
    for s, e in lp:
        seed |= calls(s, e) & names
    hot = closure(fns, seed, lambda n, s, e, out: calls(s, e) if n in out else [])

    def enclosing(pos):
        for n, s, e in fns:
            if s <= pos <= e:
                return n
        return None

    sends = []   # (offset, call, is a header, enclosing function, bulk)
    for m in SEND.finditer(code):
        p = m.end() - 1
        args = code[p + 1:match(code, p, "(", ")")]
        fn = enclosing(m.start())
        bulk = in_loop(m.start()) or fn in hot or (m.group(1) == "pvr_prim" and counted_size(args))
        sends.append((m.start(), m.group(1), is_header(code, args), fn, bulk))

    # a file that runs the sender (sh4der_sqsend_* or ksma_sqsend_*) already sends its vertices the library's way
    uses_sender = SQSEND.search(code) is not None
    out = [] if uses_sender else [(off, "SEND:" + call) for off, call, hdr, fn, bulk in sends if bulk and not hdr]

    # a header sent with pvr_prim where vertices go in bulk: once a pass of a loop (again for every object), or in a
    # function that also sends vertices in bulk; never one in a function that runs the sender (a header before its run)
    sender_fns = {n for n, s, e in fns if SQSEND.search(code, s, e)}
    bulk_fns = {fn for off, call, hdr, fn, bulk in sends if bulk and not hdr and fn} - sender_fns
    for off, call, hdr, fn, bulk in sends:
        if hdr and call == "pvr_prim" and not uses_sender and (bulk or fn in bulk_fns):
            out.append((off, "HEADER"))

    # separate triangles: a loop, or a function run from one, that sends three vertices and ends each with EOL. A
    # one-vertex sender is a function with no loop that sends one vertex record (its argument the address of one)
    vsend_fns = set()
    for n, s, e in fns:
        own = [(off, a) for off, call, hdr, fn, _ in sends if s <= off <= e and not hdr
               for a in [code[code.index("(", off) + 1:match(code, code.index("(", off), "(", ")")]]]
        if len(own) == 1 and own[0][1].strip().startswith("&") and not any(s <= ls and le <= e for ls, le in lp):
            vsend_fns.add(n)
    regions = lp + [(s, e) for n, s, e in fns if n in hot]
    for s, e in regions:
        body = code[s:e]
        n_direct = sum(1 for off, _, hdr, _, _ in sends if s <= off < e and not hdr)
        n_via = sum(1 for m in CALL.finditer(code, s, e) if m.group(1) in vsend_fns)
        if re.search(r"%\s*3\b", body) and "EOL" in body or n_direct + n_via == 3 and ("EOL" in body or n_via == 3):
            out.append((s, "STRIP"))
    return sorted(set(out))


def files(root):
    for top in TOPS:
        base = os.path.join(root, top)
        for dirpath, dirnames, filenames in os.walk(base):
            dirnames[:] = sorted(d for d in dirnames if d not in ("build", "out", "host", "test"))
            for f in sorted(filenames):
                if f.endswith((".c", ".h")):
                    path = os.path.join(dirpath, f)
                    rel = os.path.relpath(path, root).replace(os.sep, "/")
                    if rel not in SKIP:
                        yield path, rel


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--root", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    a = ap.parse_args()
    lines, count, where = [], {"SEND": 0, "STRIP": 0, "HEADER": 0}, set()
    for path, rel in files(a.root):
        with open(path, encoding="utf-8", errors="replace") as fh:
            code = strip(fh.read())
        for off, kind in scan(code):
            key, _, call = kind.partition(":")
            lines.append("%s:%d: WARNING: %s" % (rel, code.count("\n", 0, off) + 1, WARN[key].format(call=call)))
            count[key] += 1
            where.add(rel)
    for line in lines:
        print(line)
    print("check_sends: %d warnings in %d files: %d bulk sends through KallistiOS's calls, %d separate triangles, "
          "%d headers sent separately (warnings, not failures)"
          % (len(lines), len(where), count["SEND"], count["STRIP"], count["HEADER"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
