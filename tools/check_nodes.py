#!/usr/bin/env python3
"""Check the kosmos:node blocks of include/*.h against the C code under them.

A node block is a comment that starts "/* kosmos:node", one "key: value" a line, a line that starts with more
space than a key continuing the line before. The format is written in include/sh4der_fxbase.h ("Node blocks").

Reported, each with file:line:
  CALL      no call: line, or the function under the block has another name (or there is none)
  ARGS      the arg: lines are not the prototype's parameters (name, order, count)
  STAGE     stage is not setup, step or frame (or is missing)
  LIST      list is not TR, PT or OP, or a call with a list does not take weight last as
            weight float "Weight" min=0 max=1 default=1
  ARG       an arg line that cannot be read: an unknown type, an unknown option, a min or max that is no number,
            a default that is no number and no macro or enumerator of the headers
  KIND      a kind arg with no kind: line, a kind: line for no kind arg, or a C name that no header's enum holds
  TUNE      a tune: (or an arg's tune MACRO) that no header defines, or that has no row in README.md
  ID        a missing id, or an id used twice
  SEE       a see: path that does not exist
  KEY       a key this script does not know

usage: check_nodes.py [repo]        (default: the repo this script is in)
       check_nodes.py --self-test   the checks of this script, on made-up text (nothing is written)

Exit 0 when nothing is reported, 1 otherwise. Standard library only.
"""
import glob
import os
import re
import sys

KEYS = {"id", "title", "call", "stage", "list", "arg", "kind", "tune", "static_light", "needs", "see"}
STAGES = {"setup", "step", "frame"}
LISTS = {"TR", "PT", "OP"}
TYPES = {"float", "int", "bool", "vec3", "colour", "kind"}
OPTS = {"min", "max", "default", "unit"}
WEIGHT = 'weight float "Weight" min=0 max=1 default=1'

BLOCK = re.compile(r"/\*[ \t]*kosmos:node[ \t]*\n(.*?)\*/", re.S)
ENUM = re.compile(r"\benum\b[^{;]*\{([^{}]*)\}")
DEFINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)", re.M)
ROW = re.compile(r"^\|\s*`?([A-Z][A-Z0-9_]*)`?\s*\|")
NUMBER = re.compile(r"[-+]?(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?[fF]?$")
ARGLINE = re.compile(r'^(\w+)\s+(\w+)(?:\s+"([^"]*)")?(.*)$')


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n") or " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def names_of(texts):
    """(every enumerator, every #define name) of the given header texts."""
    enums, defines = set(), set()
    for text in texts:
        bare = strip_comments(text)
        for body in ENUM.findall(bare):
            for item in body.split(","):
                m = re.match(r"\s*([A-Za-z_]\w*)", item)
                if m:
                    enums.add(m.group(1))
        defines.update(DEFINE.findall(bare))
    return enums, defines


def readme_rows(text):
    rows = set()
    for line in text.split("\n"):
        m = ROW.match(line)
        if m:
            rows.add(m.group(1))
    return rows


def parse_block(body):
    """[(key, value, line offset)] of a block's body."""
    items = []
    for n, raw in enumerate(body.split("\n")):
        line = raw.rstrip()
        if not line.strip():
            continue
        m = re.match(r"^(\s*)([a-z_]+):\s?(.*)$", line)
        if m and (not items or len(m.group(1)) <= 4):
            items.append([m.group(2), m.group(3).strip(), n])
        elif items:
            items[-1][1] += " " + line.strip()
    return [tuple(i) for i in items]


def prototype(text, pos):
    """(name, [parameter names]) of the first function declared after pos, or (None, None)."""
    rest = strip_comments(text[pos:])
    m = re.search(r"([A-Za-z_]\w*)\s*\(([^()]*)\)\s*[{;]", rest)
    if not m:
        return None, None
    params = []
    body = m.group(2).strip()
    if body and body != "void":
        for p in body.split(","):
            p = re.sub(r"\[[^\]]*\]", "", p).strip()
            pm = re.search(r"([A-Za-z_]\w*)\s*$", p)
            params.append(pm.group(1) if pm else "?")
    return m.group(1), params


def check_text(files, readme, exists):
    """files: [(rel, text)] of the headers. readme: README.md's text. exists(path) says whether a repo path exists.
    Returns [(code, rel, line, message)] and the number of blocks read."""
    out = []
    enums, defines = names_of(t for _, t in files)
    rows = readme_rows(readme)
    seen_ids = {}
    blocks = 0

    def tune_ok(rel, line, macro):
        if macro not in defines:
            out.append(("TUNE", rel, line, "%s is defined in no header" % macro))
        elif macro not in rows:
            out.append(("TUNE", rel, line, "%s has no row in README.md" % macro))

    for rel, text in files:
        for bm in BLOCK.finditer(text):
            blocks += 1
            at = text.count("\n", 0, bm.start()) + 2                  # the block's first key line
            items = parse_block(bm.group(1))
            one = {}
            args, kinds = [], {}
            for key, val, off in items:
                ln = at + off
                if key not in KEYS:
                    out.append(("KEY", rel, ln, "unknown key %s" % key))
                elif key == "arg":
                    args.append((val, ln))
                elif key == "kind":
                    parts = val.split()
                    if not parts:
                        out.append(("KIND", rel, ln, "an empty kind: line"))
                        continue
                    kinds[parts[0]] = (parts[1:], ln)
                elif key == "tune":
                    tune_ok(rel, ln, val)
                elif key == "see":
                    if not exists(val):
                        out.append(("SEE", rel, ln, "%s does not exist" % val))
                else:
                    one.setdefault(key, (val, ln))
            ident = one.get("id")
            if not ident or not ident[0]:
                out.append(("ID", rel, at, "no id"))
            elif ident[0] in seen_ids:
                out.append(("ID", rel, ident[1], "id %s is also %s:%d" % ((ident[0],) + seen_ids[ident[0]])))
            else:
                seen_ids[ident[0]] = (rel, ident[1])
            stage = one.get("stage")
            if not stage or stage[0] not in STAGES:
                out.append(("STAGE", rel, stage[1] if stage else at, "stage %r" % (stage[0] if stage else None)))
            lst = one.get("list")
            if lst:
                if lst[0] not in LISTS:
                    out.append(("LIST", rel, lst[1], "list %r" % lst[0]))
                if not args or re.sub(r"\s+", " ", args[-1][0]) != WEIGHT:
                    out.append(("LIST", rel, lst[1], "a call with a list takes %s last" % WEIGHT))

            names, kind_args = [], set()
            for val, ln in args:
                m = ARGLINE.match(val)
                if not m:
                    out.append(("ARG", rel, ln, "cannot read %r" % val))
                    names.append("?")
                    continue
                name, typ, label, opts = m.groups()
                names.append(name)
                if typ == "runtime":
                    continue
                if typ == "tune":
                    macro = opts.strip()
                    if not re.fullmatch(r"\w+", macro):
                        out.append(("ARG", rel, ln, "%s: tune takes one macro" % name))
                    else:
                        tune_ok(rel, ln, macro)
                    continue
                if typ not in TYPES:
                    out.append(("ARG", rel, ln, "%s: unknown type %s" % (name, typ)))
                    continue
                if label is None:
                    out.append(("ARG", rel, ln, "%s: no label" % name))
                if typ == "kind":
                    kind_args.add(name)
                vals = {}
                for opt in opts.split():
                    k, eq, v = opt.partition("=")
                    if not eq or k not in OPTS:
                        out.append(("ARG", rel, ln, "%s: unknown option %r" % (name, opt)))
                        continue
                    vals[k] = v
                for k in ("min", "max"):
                    if k in vals and not NUMBER.match(vals[k]):
                        out.append(("ARG", rel, ln, "%s: %s=%s is no number" % (name, k, vals[k])))
                if "default" in vals:
                    d = vals["default"]
                    if not (NUMBER.match(d) or d in defines or d in enums):
                        out.append(("ARG", rel, ln, "%s: default=%s is no number, macro or enumerator" % (name, d)))
                    elif typ == "kind" and name in kinds and d not in [p.partition("=")[2] for p in kinds[name][0]]:
                        out.append(("KIND", rel, ln, "%s: default %s is not one of its kind: values" % (name, d)))
            for name in kind_args - set(kinds):
                out.append(("KIND", rel, at, "kind arg %s has no kind: line" % name))
            for name, (vals, ln) in kinds.items():
                if name not in kind_args:
                    out.append(("KIND", rel, ln, "kind: %s names no kind arg" % name))
                for v in vals:
                    label, eq, cname = v.partition("=")
                    if not eq or not label or not cname:
                        out.append(("KIND", rel, ln, "cannot read %r (VALUE=C_NAME)" % v))
                    elif cname not in enums:
                        out.append(("KIND", rel, ln, "%s is no enumerator of a header" % cname))

            call = one.get("call")
            fname, params = prototype(text, bm.end())
            if not call:
                out.append(("CALL", rel, at, "no call"))
            elif fname != call[0]:
                out.append(("CALL", rel, call[1], "call %s, but the function under the block is %s" % (call[0], fname)))
            elif names != params:
                out.append(("ARGS", rel, call[1], "args (%s), prototype (%s)" % (", ".join(names), ", ".join(params))))
    return out, blocks


def check(root):
    files = []
    for path in sorted(glob.glob(os.path.join(root, "include", "*.h"))):
        with open(path, encoding="utf-8", errors="replace") as f:
            files.append(("include/" + os.path.basename(path), f.read()))
    with open(os.path.join(root, "README.md"), encoding="utf-8", errors="replace") as f:
        readme = f.read()
    out, blocks = check_text(files, readme, lambda p: os.path.exists(os.path.join(root, p)))
    for code, rel, line, msg in out:
        print("%-6s %s:%d: %s" % (code, rel, line, msg))
    print("check_nodes: %d blocks, %d reported" % (blocks, len(out)))
    return 1 if out else 0


GOOD = '''
enum { T_A, T_B };
#define T_TUNE 2.0f
#define T_LIM 3
/* kosmos:node
   id: t.one
   title: One
   call: t_one
   stage: frame
   list: TR
   arg: w runtime
   arg: n int "Count" min=0 max=8 default=T_LIM
   arg: k kind "Kind" default=T_A
   arg: q tune T_TUNE
   arg: weight float "Weight" min=0 max=1 default=1
   kind: k A=T_A B=T_B
   tune: T_TUNE
   see: wiki/x.md
*/
/** \\brief A doc comment between the block and the call (int skipped(int a);). */
static inline unsigned t_one(void *w, int n, int k, float q, float weight) { return 0u; }
'''
README = "| `T_TUNE` | 2.0 | x |\n| T_LIM | 3 | y |\n"


def self_test():
    fails = []

    def run(text, readme=README, exists=lambda p: p == "wiki/x.md"):
        out, n = check_text([("include/t.h", text)], readme, exists)
        return [o[0] for o in out], n

    def expect(name, text, codes, **kw):
        got, _ = run(text, **kw)
        if sorted(got) != sorted(codes):
            fails.append("%s: got %s, want %s" % (name, got, codes))

    expect("good", GOOD, [])
    got, n = run(GOOD)
    if n != 1:
        fails.append("good: %d blocks read" % n)
    expect("prose mention", "the line kosmos:node in a sentence\n" + GOOD, [])
    expect("call name", GOOD.replace("call: t_one", "call: t_two"), ["CALL"])
    expect("no call", GOOD.replace("   call: t_one\n", ""), ["CALL"])
    expect("arg order", GOOD.replace("int n, int k", "int k, int n"), ["ARGS"])
    expect("arg count", GOOD.replace("   arg: q tune T_TUNE\n", ""), ["ARGS"])
    expect("stage", GOOD.replace("stage: frame", "stage: draw"), ["STAGE"])
    expect("list", GOOD.replace("list: TR", "list: XX"), ["LIST"])
    expect("weight last", GOOD.replace('default=1\n   kind', 'default=0.5\n   kind'), ["LIST"])
    expect("type", GOOD.replace('n int "Count"', 'n integer "Count"'), ["ARG"])
    expect("option", GOOD.replace("max=8", "most=8"), ["ARG"])
    expect("min", GOOD.replace("min=0 max=8", "min=low max=8"), ["ARG"])
    expect("default", GOOD.replace("default=T_LIM", "default=T_NONE"), ["ARG"])
    expect("kind name", GOOD.replace("B=T_B", "B=T_C"), ["KIND"])
    expect("kind default", GOOD.replace("default=T_A", "default=T_LIM"), ["KIND"])
    expect("kind line", GOOD.replace("   kind: k A=T_A B=T_B\n", ""), ["KIND"])
    expect("tune define", GOOD.replace("tune: T_TUNE", "tune: T_GONE"), ["TUNE"])
    expect("tune row", GOOD, ["TUNE", "TUNE"], readme="| T_LIM | 3 |\n")
    expect("see", GOOD, ["SEE"], exists=lambda p: False)
    expect("key", GOOD.replace("   see:", "   colour: x\n   see:"), ["KEY"])
    expect("id twice", GOOD + GOOD.replace("t_one", "t_two").replace("enum { T_A, T_B };", ""), ["ID"])
    expect("continued line", GOOD.replace('arg: n int "Count" min=0 max=8 default=T_LIM',
                                          'arg: n int "Count" min=0\n          max=8 default=T_LIM'), [])
    for f in fails:
        print("FAIL " + f)
    print("check_nodes self-test: %s" % ("ok" if not fails else "%d failed" % len(fails)))
    return 1 if fails else 0


def main(argv):
    if argv[1:2] == ["--self-test"]:
        return self_test()
    root = argv[1] if len(argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    return check(root)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
