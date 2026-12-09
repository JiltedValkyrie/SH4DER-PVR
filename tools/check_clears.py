#!/usr/bin/env python3
"""Check how C code in include/, src/ and demo/ clears a picture.

Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

A picture (a render target, or part of the screen) is cleared by a flat quad drawn first. If that quad writes depth,
a shape drawn over it at the same depth wins or loses each of its triangles on its own (the chip works out a flat
triangle's depth a unit above or below its corners' value), and shows cut along its triangles' edges. The one way to
clear is sh4der_pvrx_clear_hdr and sh4der_pvrx_clear (include/sh4der_pvrx.h, section 1c), whose quad never writes
depth. A clear header is a polygon header whose name holds "clear" (hdr_clear, h_clear, f->h_clear). Two checks, on
.c and .h files (comments and strings left out):

  WRITES DEPTH  a clear header compiled with pvr_poly_compile where the context it is compiled from does not turn the
                depth write off (PVR_DEPTHWRITE_DISABLE, set in the same function before the compile, or in a function
                of the same file that the function calls first), or turns it on.
  BY HAND       an opaque or punch-through clear header (compiled by sh4der_pvrx_clear_hdr, or from a context for
                PVR_LIST_OP_POLY or PVR_LIST_PT_POLY) passed to any call but sh4der_pvrx_clear, sh4der_pvrx_clear_hdr,
                pvr_poly_compile and the header checks: its quad is sent another way. Send it with sh4der_pvrx_clear.

A translucent clear header that only blends (a layer that sets the alpha a later layer reads) passes when its depth
write is off. There is no baseline: every finding fails. include/sh4der_pvrx.h and src/sh4der_pvrx.c, which hold the helper, are not scanned.
The run-time guard in include/sh4der_pvrx.h (section 1c) catches what a scan of names cannot.

  python tools/check_clears.py [--root DIR]    check; exit 1 on any finding
  python tools/check_clears.py --self-test     check the script on made-up text; reads and writes nothing

Standard library only.
"""

import argparse
import os
import re
import sys

TOPS = ("include", "src", "demo")
SKIP = ("src/sh4der_pvrx.c", "include/sh4der_pvrx.h")
ALLOWED = {"sh4der_pvrx_clear", "sh4der_pvrx_clear_hdr", "pvr_poly_compile", "sh4der_poly_hdr_ok",
           "sh4der_pvrx_clear_hdr_ok", "sizeof",
           "if", "while", "for", "switch", "return"}   # C words, not calls: the calls inside them are judged on their own

CALL = re.compile(r"\b([A-Za-z_][A-Za-z_0-9]*)\s*\(")
COMPILE = re.compile(r"\bpvr_poly_compile\s*\(\s*&?\s*([A-Za-z_][A-Za-z_0-9]*(?:\s*(?:->|\.)\s*[A-Za-z_][A-Za-z_0-9]*|\s*\[[^\]]*\])*)")
CLEAR_HDR = re.compile(r"\bsh4der_pvrx_clear_hdr\s*\(\s*&?\s*([A-Za-z_][A-Za-z_0-9]*(?:\s*(?:->|\.)\s*[A-Za-z_][A-Za-z_0-9]*|\s*\[[^\]]*\])*)")
CXT_START = re.compile(r"\bpvr_poly_cxt_[a-z_]+\s*\(")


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
    """(start offset, name, body text) of each top-level brace block; name is the identifier called just before it."""
    depth, start = 0, None
    for i, c in enumerate(code):
        if c == "{":
            if depth == 0:
                start = i
            depth += 1
        elif c == "}" and depth:
            depth -= 1
            if depth == 0 and start is not None:
                head = code[max(0, start - 400):start]
                names = CALL.findall(head)
                yield start, (names[-1] if names else ""), code[start:i + 1]
                start = None


def base(name):
    """The last part of a header expression: f->h_clear -> h_clear, hdr[1] -> hdr."""
    name = re.sub(r"\[[^\]]*\]", "", name)
    return re.split(r"->|\.", name.replace(" ", ""))[-1]


def is_clear(name):
    return "clear" in base(name).lower()


DECL = re.compile(r"\bpvr_poly_hdr_t\s+([^;(){}]*);")


def headers(code):
    """Names of the polygon headers in this text: declared as pvr_poly_hdr_t, or compiled here."""
    names = set()
    for m in DECL.finditer(code):
        for part in m.group(1).split(","):
            ids = re.findall(r"[A-Za-z_][A-Za-z_0-9]*", part.split("=")[0])
            if ids:
                names.add(ids[0])
    for rx in (COMPILE, CLEAR_HDR):
        names |= {base(m.group(1)) for m in rx.finditer(code)}
    return names


def scan_text(code):
    """(writes, by_hand): lists of (line, header, why)."""
    writes, by_hand, blend = [], [], set()
    funcs = list(functions(code))
    off_helpers = {n for _, n, b in funcs if n and "PVR_DEPTHWRITE_DISABLE" in b and "PVR_DEPTHWRITE_ENABLE" not in b}
    makers = {n: b for _, n, b in funcs if n and CXT_START.search(b)}      # functions of this file that make a context
    for start, fname, body in funcs:
        for m in COMPILE.finditer(body):
            name = m.group(1)
            if not is_clear(name) and "clear" not in fname.lower():
                continue
            # from where the context was made (pvr_poly_cxt_*, or a function of this file that makes one): a header
            # compiled again from the same context keeps its settings
            begins = [(c.start(), "") for c in CXT_START.finditer(body, 0, m.start())]
            begins += [(c.start(), makers[c.group(1)]) for c in CALL.finditer(body, 0, m.start()) if c.group(1) in makers]
            at, made = max(begins) if begins else (0, "")
            region = made + body[at:m.start()]
            off = "PVR_DEPTHWRITE_DISABLE" in region or any(n in off_helpers for n in CALL.findall(body[at:m.start()]))
            line = code.count("\n", 0, start + m.start()) + 1
            who = base(name) if is_clear(name) else "%s (in %s)" % (base(name), fname)
            if "PVR_DEPTHWRITE_ENABLE" in region:
                writes.append((line, who, "its context turns the depth write on"))
            elif not off:
                writes.append((line, who, "its context leaves the depth write on (the default)"))
            elif "PVR_LIST_TR_POLY" in region and "PVR_LIST_OP_POLY" not in region and "PVR_LIST_PT_POLY" not in region:
                blend.add(base(name))          # a translucent layer that only blends: sent its own way
    clears = {h for h in headers(code) if is_clear(h)} - blend
    for start, _, body in funcs:
        for m in CALL.finditer(body):
            if m.group(1) in ALLOWED:
                continue
            depth, j = 1, m.end()
            while j < len(body) and depth:
                depth += {"(": 1, ")": -1}.get(body[j], 0)
                j += 1
            own = re.sub(r"\b[A-Za-z_][A-Za-z_0-9]*\s*\([^()]*\)", " ", body[m.end():j - 1])   # nested calls are judged on their own
            for h in sorted(clears):
                if re.search(r"(?<![A-Za-z_0-9])" + re.escape(h) + r"(?![A-Za-z_0-9])", own):
                    line = code.count("\n", 0, start + m.start()) + 1
                    by_hand.append((line, h, "sent through %s()" % m.group(1)))
    return writes, by_hand


def scan(root):
    found = []
    for top in TOPS:
        for dirpath, dirnames, files in os.walk(os.path.join(root, top)):
            dirnames.sort()
            for f in sorted(files):
                if not f.endswith((".c", ".h")):
                    continue
                path = os.path.join(dirpath, f)
                rel = os.path.relpath(path, root).replace(os.sep, "/")
                if rel in SKIP:
                    continue
                with open(path, encoding="utf-8", errors="replace") as fh:
                    code = strip(fh.read())
                if "clear" not in code.lower():
                    continue
                writes, by_hand = scan_text(code)
                found += [("WRITES DEPTH", rel, l, h, w) for l, h, w in writes]
                found += [("BY HAND", rel, l, h, w) for l, h, w in by_hand]
    return found


def self_test():
    bad = []

    def check(cond, what):
        if not cond:
            bad.append(what)

    text = '''
    /* pvr_poly_compile(&hdr_clear, &c); in a comment */
    static void off_cxt(pvr_poly_cxt_t *c) { pvr_poly_cxt_col(c, PVR_LIST_TR_POLY); c->depth.write = PVR_DEPTHWRITE_DISABLE; }
    static void init(void) {
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY);
        pvr_poly_compile(&hdr_clear, &c);
        pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&h_clear, &c);
        off_cxt(&c);
        pvr_poly_compile(&f->h_clear2, &c);
        pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY);
        pvr_poly_compile(&hdr_op, &c);
        sh4der_pvrx_clear_hdr(&hdr_wipe_clear, PVR_LIST_OP_POLY);
    }
    static void frame(void) {
        ph_rect(&hdr_clear, 0.0f, 0.0f, 64.0f, 64.0f, 1.0f, 0u);
        sh4der_pvrx_clear(&hdr_wipe_clear, 0.0f, 0.0f, 64.0f, 64.0f, 0u);
        quad_tex(&hdr_wipe_clear, 0.0f, 0.0f, 64.0f, 64.0f, 1.0f, 0u);
        layer(&h_clear, 0.0f, 0.0f, 1.0f, 1.0f);
        if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_wipe_clear)) return;
    }
    '''
    code = strip(text)
    check(code.count("\n") == text.count("\n"), "lines are kept")
    writes, by_hand = scan_text(code)
    check([h for _, h, _ in writes] == ["hdr_clear"], "only the opaque clear left writing depth: %r" % writes)
    check(writes and writes[0][0] == 7, "the line of the compile: %r" % writes)
    hand = sorted((h, w) for _, h, w in by_hand)
    check(hand == [("hdr_clear", "sent through ph_rect()"), ("hdr_wipe_clear", "sent through quad_tex()")],
          "the two opaque clears sent by hand, not the helper's, not the translucent layer: %r" % hand)
    writes, by_hand = scan_text(strip('''
    static inline void fx_hdr_clear(pvr_poly_hdr_t *hd) { pvr_poly_cxt_t c; pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY); pvr_poly_compile(hd, &c); }
    static pvr_poly_hdr_t hdr_op, hdr_clear;
    static void init(void) { fx_hdr_clear(&hdr_clear); if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr_clear)) return; }
    '''))
    check([w for _, w, _ in writes] == ["hd (in fx_hdr_clear)"], "a clear helper of its own that writes depth: %r" % writes)
    check([(h, w) for _, h, w in by_hand] == [("hdr_clear", "sent through fx_hdr_clear()")],
          "a clear header made by a helper of its own: %r" % by_hand)
    check(base("f->h_clear") == "h_clear" and base("hdr[1]") == "hdr" and is_clear("s.hdr_clear"), "header names")
    for b in bad:
        print("SELF-TEST FAIL: " + b)
    print("check_clears self-test: " + ("FAILED" if bad else "OK"))
    return 1 if bad else 0


def main(argv):
    ap = argparse.ArgumentParser(description="Check how include/, src/ and demo/ clear a picture.")
    ap.add_argument("--root", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir))
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    found = scan(os.path.abspath(a.root))
    for kind, rel, line, h, why in found:
        if kind == "WRITES DEPTH":
            print("WRITES DEPTH  %s:%d: %s: %s; compile it with sh4der_pvrx_clear_hdr" % (rel, line, h, why))
        else:
            print("BY HAND       %s:%d: %s %s; send it with sh4der_pvrx_clear" % (rel, line, h, why))
    print("check_clears: %d found: %s" % (len(found), "FAILED" if found else "OK"))
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
