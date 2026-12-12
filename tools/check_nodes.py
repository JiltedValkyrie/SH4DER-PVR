#!/usr/bin/env python3
"""Check the kosmos:node and kosmos:event blocks of include/*.h against the C code under them.

A node block is a comment that starts "/* kosmos:node", an event block one that starts "/* kosmos:event"; one
"key: value" a line, a line that starts with more space than a key continuing the line before. The format is written
in include/sh4der_fxbase.h ("Node blocks").

Reported, each with file:line:
  CALL      no call: line, or the function under the block has another name (or there is none)
  ARGS      the arg: and out: lines (out: return left out) are not the prototype's parameters (name, order, count)
  STAGE     stage is not setup, step, frame or pure (or is missing); a pure block with a list, with no out or with a
            raises
  LIST      list is not TR, PT or OP, or a call with a list does not end on its weight: a last arg
            NAME float "LABEL" min=0 max=1 default=1 (any name and label; the place is the rule)
  ARG       an arg line that cannot be read: an unknown type, an unknown option, a min or max that is no number,
            a default that is no number and no macro or enumerator of the headers, an option on an entity, a pin
            passed through a pointer, a vec3 that is not a shz_vec3_t by value; optional without runtime= (or the
            other way), either on a type other than vec3, a runtime name the runtime does not know, or with a
            min, max or default; an array with no fields= or count=, with min, max, default or unit, a field
            that is not int or float, a C parameter that is not a const pointer to a struct with those fields in
            that order, or a count= that is not the next arg, a runtime arg passed as an int type by value
  OUT       an out line that cannot be read, on a frame block, on a parameter that is not a pointer to its type, or
            a return the function does not give; out: return not after the last arg
  CHOICE    a choice arg or out (of a node or an event) with no choice: line, a choice: line for no choice arg or
            out, or a C name that no header's enum holds
  TUNE      a tune: (or an arg's tune MACRO) that no header defines, or that has no row in README.md or wiki/reference.md
  ID        a missing id, or an id used twice (node and event ids are one set)
  EVENT     an event block with no read:, a read call declared in no header, an out: return, or an out that is not a
            pointer parameter of the read call
  RAISES    a raises: that names no event block of the headers
  SEE       a see: path that does not exist
  KEY       a key this script does not know
  VALUE     needs: that is not texture or is not on a setup block; static_light: that is not yes, is on a block with
            no list, or is on a block with a runtime=sun pin

usage: check_nodes.py [repo]        (default: the repo this script is in)
       check_nodes.py --self-test   the checks of this script, on made-up text (nothing is written)

Exit 0 when nothing is reported, 1 otherwise. Standard library only.
"""
import glob
import os
import re
import sys

KEYS = {"id", "title", "call", "stage", "list", "arg", "out", "choice", "tune", "static_light", "needs", "see", "raises"}
EVENT_KEYS = {"id", "title", "read", "out", "choice", "see"}
STAGES = {"setup", "step", "frame", "pure"}
LISTS = {"TR", "PT", "OP"}
TYPES = {"float", "int", "bool", "vec3", "colour", "choice", "entity", "array"}
OPTS = {"min", "max", "default", "unit", "runtime", "fields", "count"}
FLAGS = {"optional"}
RUNTIME_NAMES = {"sun"}     # the values the runtime supplies to an optional pin left unwired
NEEDS = {"texture"}
STATIC_LIGHT = {"yes"}
WEIGHT = re.compile(r'^\w+ float "[^"]+" min=0 max=1 default=1$')
WEIGHT_TEXT = 'NAME float "LABEL" min=0 max=1 default=1'
# the C types an out (through a pointer, or the return) may have; an entity's is the runtime's and is not checked
INTS = {"int", "unsigned", "unsigned int", "int8_t", "uint8_t", "int16_t", "uint16_t", "int32_t", "uint32_t",
        "int64_t", "uint64_t", "size_t"}
CTYPES = {"float": {"float"}, "int": INTS, "bool": INTS | {"bool", "_Bool"}, "choice": INTS, "vec3": {"shz_vec3_t"}}

BLOCK = re.compile(r"/\*[ \t]*kosmos:(node|event)[ \t]*\n(.*?)\*/", re.S)
ENUM = re.compile(r"\benum\b[^{;]*\{([^{}]*)\}")
DEFINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)", re.M)
STRUCT = re.compile(r"\btypedef\s+struct\s*\w*\s*\{([^{}]*)\}\s*(\w+)\s*;|\bstruct\s+(\w+)\s*\{([^{}]*)\}\s*;")
DECL = re.compile(r"^(?=[A-Za-z_])([\w \t\*]*?)\b([A-Za-z_]\w*)\s*\(([^()]*)\)\s*[{;]", re.M)
ROW = re.compile(r"^\|\s*`?([A-Z][A-Z0-9_]*)`?\s*\|")
NUMBER = re.compile(r"[-+]?(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?[fF]?$")
ARGLINE = re.compile(r'^(\w+)\s+(\w+)(?:\s+"([^"]*)")?(.*)$')
QUALS = {"const", "volatile", "restrict", "__restrict", "__restrict__", "static", "inline", "__inline__", "extern"}


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n") or " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def ctype(text):
    """(base type, pointer depth) of a C type's text: qualifiers and attributes left out."""
    text = re.sub(r"__attribute__\s*\(\(.*?\)\)", " ", text)
    words = [w for w in re.findall(r"[A-Za-z_]\w*", text) if w not in QUALS]
    return " ".join(words), text.count("*")


def params_of(body):
    """[(name, base type, pointer depth, const)] of a parameter list's text."""
    out = []
    body = body.strip()
    if not body or body == "void":
        return out
    for p in body.split(","):
        arrays = p.count("[")
        p = re.sub(r"\[[^\]]*\]", "", p).strip()
        pm = re.search(r"([A-Za-z_]\w*)\s*$", p)
        head = p[:pm.start()] if pm else p
        base, ptr = ctype(head)
        out.append((pm.group(1) if pm else "?", base, ptr + arrays, "const" in re.findall(r"\w+", head)))
    return out


def fields_of(body):
    """[(name, base type, pointer depth)] of a struct body's declarations."""
    out = []
    for decl in body.split(";"):
        decl = re.sub(r"\[[^\]]*\]", "", decl).strip()
        m = re.match(r"([A-Za-z_][\w \t]*?)\s+([\*\s]*[A-Za-z_]\w*(?:\s*,\s*[\*\s]*[A-Za-z_]\w*)*)$", decl)
        if not m:
            continue
        base, _ = ctype(m.group(1))
        for name in m.group(2).split(","):
            out.append((name.replace("*", "").strip(), base, name.count("*")))
    return out


def names_of(texts):
    """(every enumerator, every #define name, {function: (return (base, depth), params)}, {struct: fields}) of the
    header texts."""
    enums, defines, funcs, structs = set(), set(), {}, {}
    for text in texts:
        bare = strip_comments(text)
        for body in ENUM.findall(bare):
            for item in body.split(","):
                m = re.match(r"\s*([A-Za-z_]\w*)", item)
                if m:
                    enums.add(m.group(1))
        defines.update(DEFINE.findall(bare))
        for m in STRUCT.finditer(bare):
            if m.group(2):
                structs[m.group(2)] = fields_of(m.group(1))
            else:
                structs[m.group(3)] = fields_of(m.group(4))
        for m in DECL.finditer(bare):
            if m.group(2) not in ("if", "while", "for", "switch", "return", "sizeof"):
                funcs.setdefault(m.group(2), (ctype(m.group(1)), params_of(m.group(3))))
    return enums, defines, funcs, structs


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
    """(name, return (base, depth), [(name, base, depth)]) of the first function declared after pos, or Nones."""
    rest = strip_comments(text[pos:])
    m = re.search(r"([A-Za-z_]\w*)\s*\(([^()]*)\)\s*[{;]", rest)
    if not m:
        return None, None, None
    head = re.split(r"[;{}]|\n[ \t]*#[^\n]*", rest[:m.start()])[-1]
    return m.group(1), ctype(head), params_of(m.group(2))


def check_text(files, readme, exists):
    """files: [(rel, text)] of the headers. readme: README.md's text. exists(path) says whether a repo path exists.
    Returns [(code, rel, line, message)] and the number of blocks read."""
    out = []
    enums, defines, funcs, structs = names_of(t for _, t in files)
    rows = readme_rows(readme)
    seen_ids = {}
    events, raised = set(), []
    blocks = 0

    def tune_ok(rel, line, macro):
        if macro not in defines:
            out.append(("TUNE", rel, line, "%s is defined in no header" % macro))
        elif macro not in rows:
            out.append(("TUNE", rel, line, "%s has no row in README.md or wiki/reference.md" % macro))

    def id_ok(rel, at, ident):
        if not ident or not ident[0]:
            out.append(("ID", rel, at, "no id"))
            return None
        if ident[0] in seen_ids:
            out.append(("ID", rel, ident[1], "id %s is also %s:%d" % ((ident[0],) + seen_ids[ident[0]])))
            return None
        seen_ids[ident[0]] = (rel, ident[1])
        return ident[0]

    def opts_ok(rel, ln, name, typ, opts, choices, code):
        """reads the min=, max=, default=, unit= options of an arg or out line"""
        vals, flags = {}, set()
        for opt in opts.split():
            k, eq, v = opt.partition("=")
            if not eq and k in FLAGS and code == "ARG":
                flags.add(k)
                continue
            if not eq or k not in OPTS or (k in ("runtime", "fields", "count") and code != "ARG"):
                out.append((code, rel, ln, "%s: unknown option %r" % (name, opt)))
                continue
            vals[k] = v
        if ("optional" in flags) != ("runtime" in vals):
            out.append((code, rel, ln, "%s: optional and runtime= come together" % name))
        if flags or "runtime" in vals:
            if typ != "vec3":
                out.append((code, rel, ln, "%s: only a vec3 pin is optional with a runtime value" % name))
            if "runtime" in vals and vals["runtime"] not in RUNTIME_NAMES:
                out.append((code, rel, ln, "%s: runtime=%s is no name the runtime knows (%s)" %
                            (name, vals["runtime"], ", ".join(sorted(RUNTIME_NAMES)))))
            for k in ("min", "max", "default"):
                if k in vals:
                    out.append((code, rel, ln, "%s: an optional pin takes no %s=" % (name, k)))
        if typ == "array":
            for k in ("fields", "count"):
                if k not in vals:
                    out.append((code, rel, ln, "%s: an array needs %s=" % (name, k)))
            for k in ("min", "max", "default", "unit"):
                if k in vals:
                    out.append((code, rel, ln, "%s: an array takes no %s=" % (name, k)))
            return vals
        for k in ("fields", "count"):
            if k in vals:
                out.append((code, rel, ln, "%s: %s= is for an array" % (name, k)))
        if typ == "entity" and vals:
            out.append((code, rel, ln, "%s: an entity takes no %s" % (name, ", ".join(sorted(vals)))))
            return vals
        for k in ("min", "max"):
            if k in vals and not NUMBER.match(vals[k]):
                out.append((code, rel, ln, "%s: %s=%s is no number" % (name, k, vals[k])))
        if "default" in vals:
            d = vals["default"]
            if not (NUMBER.match(d) or d in defines or d in enums):
                out.append((code, rel, ln, "%s: default=%s is no number, macro or enumerator" % (name, d)))
            elif typ == "choice" and name in choices and d not in [p.partition("=")[2] for p in choices[name][0]]:
                out.append(("CHOICE", rel, ln, "%s: default %s is not one of its choice: values" % (name, d)))
        return vals

    def array_ok(rel, ln, name, vals, param, after):
        """an array arg: its fields= against the struct its C parameter points at, its count= against the next arg"""
        fields = []
        for f in vals["fields"].split(",") if "fields" in vals else []:
            fname, colon, ftyp = f.partition(":")
            if not colon or not fname or ftyp not in ("int", "float"):
                out.append(("ARG", rel, ln, "%s: field %r is not name:int or name:float" % (name, f)))
                return
            fields.append((fname, ftyp))
        if param is not None:
            base, ptr, const = param[1], param[2], param[3]
            if ptr != 1 or not const:
                out.append(("ARG", rel, ln, "%s: an array is a const pointer to its struct, not %s%s%s" %
                            (name, "const " if const else "", base, " *" * ptr)))
            elif base not in structs:
                out.append(("ARG", rel, ln, "%s: %s is no struct of the headers" % (name, base)))
            elif fields:
                have = structs[base]
                same = len(have) == len(fields) and all(
                    h[0] == f[0] and h[2] == 0 and (h[1] == "float" if f[1] == "float" else h[1] in INTS)
                    for h, f in zip(have, fields))
                if not same:
                    out.append(("ARG", rel, ln, "%s: fields= (%s) is not %s's fields (%s)" %
                                (name, vals["fields"], base, ", ".join("%s:%s" % (h[0], h[1]) for h in have))))
        if "count" in vals:
            count = vals["count"]
            if after is None or after[0] != count or after[1] != "runtime":
                out.append(("ARG", rel, ln, "%s: count=%s is not the next arg, as %s runtime" % (name, count, count)))
            elif after[2] is not None and (after[2][1] not in INTS or after[2][2]):
                out.append(("ARG", rel, ln, "%s: the count %s is an int type by value, not %s%s" %
                            (name, count, after[2][1], " *" * after[2][2])))

    def out_line(rel, ln, val, choices):
        """(name, type) of an out line, or None when it cannot be read"""
        m = ARGLINE.match(val)
        if not m:
            out.append(("OUT", rel, ln, "cannot read %r" % val))
            return None
        name, typ, label, opts = m.groups()
        if typ not in TYPES:
            out.append(("OUT", rel, ln, "%s: unknown type %s" % (name, typ)))
            return None
        if label is None:
            out.append(("OUT", rel, ln, "%s: no label" % name))
        opts_ok(rel, ln, name, typ, opts, choices, "OUT")
        return name, typ

    def choice_line(rel, ln, val, choices):
        """reads a choice: line into choices"""
        parts = val.split()
        if not parts:
            out.append(("CHOICE", rel, ln, "an empty choice: line"))
            return
        choices[parts[0]] = (parts[1:], ln)

    def choices_ok(rel, at, choices, choice_pins):
        """each choice pin has its choice: line, each line a choice pin, each C name an enumerator"""
        for name in sorted(choice_pins - set(choices)):
            out.append(("CHOICE", rel, at, "choice pin %s has no choice: line" % name))
        for name, (vals, ln) in choices.items():
            if name not in choice_pins:
                out.append(("CHOICE", rel, ln, "choice: %s names no choice arg or out" % name))
            for v in vals:
                label, eq, cname = v.partition("=")
                if not eq or not label or not cname:
                    out.append(("CHOICE", rel, ln, "cannot read %r (VALUE=C_NAME)" % v))
                elif cname not in enums:
                    out.append(("CHOICE", rel, ln, "%s is no enumerator of a header" % cname))

    def out_type_ok(rel, ln, name, typ, base, ptr, want_ptr):
        if typ == "entity":
            return
        if ptr != want_ptr or base not in CTYPES.get(typ, ()):
            how = "a pointer to" if want_ptr else "returned as"
            out.append(("OUT", rel, ln, "%s: a %s out is %s %s, not %s%s" %
                        (name, typ, how, " or ".join(sorted(CTYPES.get(typ, {"?"}))), base, " *" * ptr)))

    for rel, text in files:
        for bm in BLOCK.finditer(text):
            blocks += 1
            at = text.count("\n", 0, bm.start()) + 2                  # the block's first key line
            items = parse_block(bm.group(2))

            if bm.group(1) == "event":
                one, outs, choices, choice_outs = {}, [], {}, set()
                for key, val, off in items:
                    ln = at + off
                    if key not in EVENT_KEYS:
                        out.append(("KEY", rel, ln, "unknown key %s in an event block" % key))
                    elif key == "out":
                        outs.append((val, ln))
                    elif key == "choice":
                        choice_line(rel, ln, val, choices)
                    elif key == "see":
                        if not exists(val):
                            out.append(("SEE", rel, ln, "%s does not exist" % val))
                    else:
                        one.setdefault(key, (val, ln))
                ident = id_ok(rel, at, one.get("id"))
                if ident:
                    events.add(ident)
                read = one.get("read")
                params = None
                if not read or not read[0]:
                    out.append(("EVENT", rel, at, "no read"))
                elif read[0] not in funcs:
                    out.append(("EVENT", rel, read[1], "read %s is declared in no header" % read[0]))
                else:
                    params = {p[0]: p for p in funcs[read[0]][1]}
                for val, ln in outs:
                    o = out_line(rel, ln, val, choices)
                    if o and o[1] == "choice":
                        choice_outs.add(o[0])
                    if not o or params is None:
                        continue
                    name, typ = o
                    if name == "return":
                        out.append(("EVENT", rel, ln, "an event's values come through the read call's pointers, not its return"))
                    elif name not in params:
                        out.append(("EVENT", rel, ln, "%s is no parameter of %s" % (name, read[0])))
                    else:
                        out_type_ok(rel, ln, name, typ, params[name][1], params[name][2], 1)
                choices_ok(rel, at, choices, choice_outs)
                continue

            one, needs = {}, []
            pins, choices = [], {}                                     # pins: (key, value, line) of arg and out
            for key, val, off in items:
                ln = at + off
                if key not in KEYS:
                    out.append(("KEY", rel, ln, "unknown key %s" % key))
                elif key in ("arg", "out"):
                    pins.append((key, val, ln))
                elif key == "choice":
                    choice_line(rel, ln, val, choices)
                elif key == "tune":
                    tune_ok(rel, ln, val)
                elif key == "see":
                    if not exists(val):
                        out.append(("SEE", rel, ln, "%s does not exist" % val))
                elif key == "raises":
                    raised.append((rel, ln, val))
                elif key == "needs":
                    needs.append((val, ln))
                else:
                    one.setdefault(key, (val, ln))
            id_ok(rel, at, one.get("id"))
            stage = one.get("stage")
            if not stage or stage[0] not in STAGES:
                out.append(("STAGE", rel, stage[1] if stage else at, "stage %r" % (stage[0] if stage else None)))
            for val, ln in needs:
                if val not in NEEDS:
                    out.append(("VALUE", rel, ln, "needs: %s is not one of %s" % (val, ", ".join(sorted(NEEDS)))))
                elif not stage or stage[0] != "setup":
                    out.append(("VALUE", rel, ln, "needs: goes on the setup block that puts it there"))
            light = one.get("static_light")
            if light:
                if light[0] not in STATIC_LIGHT:
                    out.append(("VALUE", rel, light[1], "static_light: %s is not one of %s" % (light[0], ", ".join(sorted(STATIC_LIGHT)))))
                elif not one.get("list"):
                    out.append(("VALUE", rel, light[1], "static_light: goes on a call that draws (one with a list)"))
                elif any(re.search(r"\bruntime=sun\b", v) for k, v, _ in pins if k == "arg"):
                    out.append(("VALUE", rel, light[1], "static_light: yes says no light is read, but the block takes the sun"))
            args = [(v, ln) for k, v, ln in pins if k == "arg"]
            outs = [(v, ln) for k, v, ln in pins if k == "out"]
            lst = one.get("list")
            if lst:
                if lst[0] not in LISTS:
                    out.append(("LIST", rel, lst[1], "list %r" % lst[0]))
                if not args or not WEIGHT.match(re.sub(r"\s+", " ", args[-1][0]).strip()):
                    out.append(("LIST", rel, lst[1], "a call with a list ends on its weight: %s" % WEIGHT_TEXT))
            if stage and stage[0] == "frame":
                for _, ln in outs:
                    out.append(("OUT", rel, ln, "a frame block has no out (the runtime makes the call, nothing comes back)"))
            if stage and stage[0] == "pure":
                if lst:
                    out.append(("STAGE", rel, lst[1], "a pure block has no list"))
                if not outs:
                    out.append(("STAGE", rel, stage[1], "a pure block gives an out"))
                for r in raised:
                    if r[0] == rel and at <= r[1] <= at + len(bm.group(2).split("\n")):
                        out.append(("STAGE", rel, r[1], "a pure block raises nothing"))

            call = one.get("call")
            fname, ret, params = prototype(text, bm.end())
            byname = {p[0]: p for p in params or []}
            names, choice_args, returned = [], set(), False
            for i, (key, val, ln) in enumerate(pins):
                if returned:
                    out.append(("OUT", rel, ln, "out: return comes after the last arg"))
                if key == "out":
                    o = out_line(rel, ln, val, choices)
                    if not o:
                        names.append("?")
                        continue
                    name, typ = o
                    if typ == "choice":
                        choice_args.add(name)
                    if name == "return":
                        returned = True
                        if ret is not None and (stage is None or stage[0] != "frame"):
                            out_type_ok(rel, ln, "return", typ, ret[0], ret[1], 0)
                        continue
                    names.append(name)
                    if name in byname and (stage is None or stage[0] != "frame"):
                        out_type_ok(rel, ln, name, typ, byname[name][1], byname[name][2], 1)
                    continue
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
                if typ == "choice":
                    choice_args.add(name)
                if name in byname and typ not in ("entity", "array"):
                    base, ptr = byname[name][1], byname[name][2]
                    if typ == "vec3" and (base != "shz_vec3_t" or ptr):
                        out.append(("ARG", rel, ln, "%s: a vec3 arg is a shz_vec3_t by value, not %s%s" % (name, base, " *" * ptr)))
                    elif ptr:
                        out.append(("ARG", rel, ln, "%s: a pin arg is passed by value (an output is an out: line)" % name))
                vals = opts_ok(rel, ln, name, typ, opts, choices, "ARG")
                if typ == "array":
                    after = None
                    if i + 1 < len(pins) and pins[i + 1][0] == "arg":
                        nm = ARGLINE.match(pins[i + 1][1])
                        if nm:
                            after = (nm.group(1), nm.group(2), byname.get(nm.group(1)))
                    array_ok(rel, ln, name, vals, byname.get(name), after)
            choices_ok(rel, at, choices, choice_args)

            if not call:
                out.append(("CALL", rel, at, "no call"))
            elif fname != call[0]:
                out.append(("CALL", rel, call[1], "call %s, but the function under the block is %s" % (call[0], fname)))
            elif names != [p[0] for p in params]:
                out.append(("ARGS", rel, call[1], "args and outs (%s), prototype (%s)" %
                            (", ".join(names), ", ".join(p[0] for p in params))))
    for rel, ln, val in raised:
        if val not in events:
            out.append(("RAISES", rel, ln, "%s is no event block of the headers" % val))
    return out, blocks


def check(root):
    files = []
    for path in sorted(glob.glob(os.path.join(root, "include", "*.h"))):
        with open(path, encoding="utf-8", errors="replace") as f:
            files.append(("include/" + os.path.basename(path), f.read()))
    readme = ""
    for rel in ("README.md", "wiki/reference.md"):
        if os.path.exists(os.path.join(root, rel)):
            with open(os.path.join(root, rel), encoding="utf-8", errors="replace") as f:
                readme += f.read()
    out, blocks = check_text(files, readme, lambda p: os.path.exists(os.path.join(root, p)))
    for code, rel, line, msg in out:
        print("%-6s %s:%d: %s" % (code, rel, line, msg))
    print("check_nodes: %d blocks, %d reported" % (blocks, len(out)))
    return 1 if out else 0


GOOD = '''
enum { T_A, T_B };
#define T_TUNE 2.0f
#define T_LIM 3
typedef struct { float x, y, z; } shz_vec3_t;
/* kosmos:node
   id: t.one
   title: One
   call: t_one
   stage: frame
   list: TR
   arg: w runtime
   arg: n int "Count" min=0 max=8 default=T_LIM
   arg: k choice "Choice" default=T_A
   arg: q tune T_TUNE
   arg: weight float "Weight" min=0 max=1 default=1
   choice: k A=T_A B=T_B
   tune: T_TUNE
   see: wiki/x.md
*/
/** \\brief A doc comment between the block and the call (int skipped(int a);). */
static inline unsigned t_one(void *w, int n, int k, float q, float weight) { return 0u; }

/* kosmos:node
   id: t.push
   title: Push
   call: t_push
   stage: step
   arg: body entity "Target"
   arg: dir vec3 "Direction" unit=m/s
   arg: s float "Strength" min=0 max=1 default=1
   out: at vec3 "Where" unit=m
   out: n int "Touches" default=0
   out: return bool "Ok"
   raises: t.hit
   see: wiki/x.md
*/
int t_push(int body, shz_vec3_t dir, float s, shz_vec3_t *at, unsigned *n);

/* kosmos:node
   id: t.level
   title: Level
   call: t_level
   stage: pure
   arg: w runtime
   out: return float "Level" min=0 max=1
*/
static inline float t_level(const void *w) { return 0.0f; }

/* kosmos:event
   id: t.hit
   title: Hit
   read: t_hit_next
   out: p vec3 "Point" unit=m
   out: k float "Strength" min=0 max=1
   see: wiki/x.md
*/
int t_hit_next(void *it, shz_vec3_t *p, float *k);

typedef struct t_fade { int32_t layer; float distance, feather; } t_fade_t;
/* kosmos:node
   id: t.wet
   title: Wet
   call: t_wet
   stage: frame
   list: TR
   arg: light vec3 "Light Vector" optional runtime=sun
   arg: overrides array "Layer overrides" fields=layer:int,distance:float,feather:float count=override_count
   arg: override_count runtime
   arg: wetness float "Wetness" min=0 max=1 default=1
*/
void t_wet(shz_vec3_t light, const t_fade_t *overrides, int override_count, float wetness);
'''
# an out that carries a choice, through a pointer and as the return
OUTCHOICE = '''
enum { T_MAT_METAL, T_MAT_WOOD };
/* kosmos:node
   id: t.contact
   title: Contact
   call: t_contact
   stage: step
   arg: body entity "Body"
   out: material choice "Material" default=T_MAT_METAL
   out: return choice "Last material"
   choice: material METAL=T_MAT_METAL WOOD=T_MAT_WOOD
   choice: return METAL=T_MAT_METAL WOOD=T_MAT_WOOD
*/
int t_contact(int body, int *material);
'''
# a setup that needs a texture, and a draw that reads no light
NEEDS_TEXT = '''
/* kosmos:node
   id: t.setup
   title: Setup
   call: t_setup
   stage: setup
   arg: r runtime
   needs: texture
*/
int t_setup(void *r);

/* kosmos:node
   id: t.draw
   title: Draw
   call: t_draw
   stage: frame
   list: TR
   arg: r runtime
   arg: weight float "Weight" min=0 max=1 default=1
   static_light: yes
*/
unsigned t_draw(void *r, float weight);
'''
# an event whose out carries a choice
EVENTCHOICE = '''
enum { T_KIND_HARD, T_KIND_SOFT };
/* kosmos:event
   id: t.bump
   title: Bump
   read: t_bump_next
   out: at vec3 "Point" unit=m
   out: kind choice "Kind" default=T_KIND_HARD
   choice: kind HARD=T_KIND_HARD SOFT=T_KIND_SOFT
*/
int t_bump_next(void *it, shz_vec3_t *at, int *kind);
'''
README = "| `T_TUNE` | 2.0 | x |\n| T_LIM | 3 | y |\n"


def self_test():
    fails = []

    def run(text, readme=README, exists=lambda p: p == "wiki/x.md"):
        out, n = check_text([("include/t.h", text)], readme, exists)
        return [o[0] for o in out], n

    def expect(name, text, codes, **kw):
        if text == GOOD and name != "good" and not kw:
            fails.append("%s: the change did not apply" % name)
            return
        got, _ = run(text, **kw)
        if sorted(got) != sorted(codes):
            fails.append("%s: got %s, want %s" % (name, got, codes))

    expect("good", GOOD, [])
    got, n = run(GOOD)
    if n != 5:
        fails.append("good: %d blocks read" % n)
    expect("prose mention", "the line kosmos:node in a sentence\n" + GOOD, [])
    expect("call name", GOOD.replace("call: t_one", "call: t_two"), ["CALL"])
    expect("no call", GOOD.replace("   call: t_one\n", ""), ["CALL"])
    expect("arg order", GOOD.replace("int n, int k", "int k, int n"), ["ARGS"])
    expect("arg count", GOOD.replace("   arg: q tune T_TUNE\n", ""), ["ARGS"])
    expect("stage", GOOD.replace("stage: frame", "stage: draw", 1), ["STAGE"])
    expect("list", GOOD.replace("list: TR", "list: XX", 1), ["LIST"])
    expect("weight last", GOOD.replace('default=1\n   choice', 'default=0.5\n   choice'), ["LIST"])
    expect("type", GOOD.replace('n int "Count"', 'n integer "Count"'), ["ARG"])
    expect("option", GOOD.replace("max=8", "most=8"), ["ARG"])
    expect("min", GOOD.replace("min=0 max=8", "min=low max=8"), ["ARG"])
    expect("default", GOOD.replace("default=T_LIM", "default=T_NONE"), ["ARG"])
    expect("choice name", GOOD.replace("B=T_B", "B=T_C"), ["CHOICE"])
    expect("choice default", GOOD.replace("default=T_A", "default=T_LIM"), ["CHOICE"])
    expect("choice line", GOOD.replace("   choice: k A=T_A B=T_B\n", ""), ["CHOICE"])
    expect("old kind word", GOOD.replace("   choice: k A=T_A", "   kind: k A=T_A").replace('k choice "Choice"', 'k kind "Choice"'),
           ["KEY", "ARG"])
    expect("tune define", GOOD.replace("tune: T_TUNE", "tune: T_GONE"), ["TUNE"])
    expect("tune row", GOOD, ["TUNE", "TUNE"], readme="| T_LIM | 3 |\n")
    expect("see", GOOD, ["SEE", "SEE", "SEE"], exists=lambda p: False)
    expect("key", GOOD.replace("   see: wiki/x.md\n*/\n/**", "   colour: x\n   see: wiki/x.md\n*/\n/**"), ["KEY"])
    expect("id twice", GOOD.replace("id: t.level", "id: t.one"), ["ID"])
    expect("continued line", GOOD.replace('arg: n int "Count" min=0 max=8 default=T_LIM',
                                          'arg: n int "Count" min=0\n          max=8 default=T_LIM'), [])
    # entity, out, vec3, pure
    expect("entity with min", GOOD.replace('body entity "Target"', 'body entity "Target" min=0'), ["ARG"])
    expect("out on frame", GOOD.replace("   choice: k A=T_A", '   out: return int "Sent"\n   choice: k A=T_A'), ["OUT"])
    expect("pointer-out type", GOOD.replace("shz_vec3_t *at, unsigned *n", "shz_vec3_t *at, float *n"), ["OUT"])
    expect("out not a pointer", GOOD.replace("shz_vec3_t *at, unsigned *n", "shz_vec3_t *at, unsigned n"), ["OUT"])
    expect("return type", GOOD.replace("int t_push(", "float t_push("), ["OUT"])
    expect("return not last", GOOD.replace('   out: n int "Touches" default=0\n   out: return bool "Ok"\n',
                                           '   out: return bool "Ok"\n   out: n int "Touches" default=0\n'), ["OUT"])
    expect("out missing", GOOD.replace('   out: n int "Touches" default=0\n', ""), ["ARGS"])
    expect("vec3 by pointer", GOOD.replace("shz_vec3_t dir,", "shz_vec3_t *dir,"), ["ARG"])
    expect("pin by pointer", GOOD.replace("float s, shz_vec3_t", "float *s, shz_vec3_t"), ["ARG"])
    expect("stage pure with list", GOOD.replace("   stage: pure\n", "   stage: pure\n   list: TR\n"), ["STAGE", "LIST"])
    expect("stage pure no out", GOOD.replace('   out: return float "Level" min=0 max=1\n', ""), ["STAGE"])
    expect("stage pure raises", GOOD.replace("   stage: pure\n", "   stage: pure\n   raises: t.hit\n"), ["STAGE"])
    # events
    expect("event read missing", GOOD.replace("read: t_hit_next", "read: t_hit_gone"), ["EVENT"])
    expect("event no read", GOOD.replace("   read: t_hit_next\n", ""), ["EVENT"])
    expect("event out name", GOOD.replace('out: k float "Strength"', 'out: s float "Strength"'), ["EVENT"])
    expect("event out type", GOOD.replace("shz_vec3_t *p, float *k", "shz_vec3_t *p, int *k"), ["OUT"])
    expect("event return", GOOD.replace('   out: k float "Strength" min=0 max=1\n',
                                        '   out: k float "Strength" min=0 max=1\n   out: return int "Fired"\n'), ["EVENT"])
    expect("event key", GOOD.replace("   read: t_hit_next\n", "   read: t_hit_next\n   stage: step\n"), ["KEY"])
    expect("duplicate event id", GOOD + GOOD[GOOD.index("/* kosmos:event"):GOOD.index("typedef struct t_fade")].replace("int t_hit_next", "int t_hit_next2"), ["ID"])
    expect("raises unknown", GOOD.replace("raises: t.hit", "raises: t.miss"), ["RAISES"])
    # the weight by its place, an optional runtime vec3, an array with its count
    expect("weight label", GOOD.replace('"Wetness" min=0 max=1 default=1', '"Wetness" min=0 max=1 default=0.5'), ["LIST"])
    expect("weight not float", GOOD.replace('wetness float "Wetness"', 'wetness int "Wetness"'), ["LIST"])
    expect("optional alone", GOOD.replace(" optional runtime=sun", " optional"), ["ARG"])
    expect("runtime alone", GOOD.replace(" optional runtime=sun", " runtime=sun"), ["ARG"])
    expect("runtime name", GOOD.replace("runtime=sun", "runtime=moon"), ["ARG"])
    expect("optional float", GOOD.replace('"Strength" min=0 max=1 default=1\n   out: at',
                                          '"Strength" optional runtime=sun\n   out: at'), ["ARG"])
    expect("optional default", GOOD.replace("optional runtime=sun", "optional runtime=sun default=0"), ["ARG"])
    expect("array no fields", GOOD.replace(" fields=layer:int,distance:float,feather:float", ""), ["ARG"])
    expect("array no count", GOOD.replace(" count=override_count", ""), ["ARG"])
    expect("array unit", GOOD.replace("count=override_count", "count=override_count unit=m"), ["ARG"])
    expect("array field type", GOOD.replace("layer:int,", "layer:double,"), ["ARG"])
    expect("array field order", GOOD.replace("distance:float,feather:float", "feather:float,distance:float"), ["ARG"])
    expect("array field kind", GOOD.replace("int32_t layer;", "float layer;"), ["ARG"])
    expect("array field count", GOOD.replace(",feather:float count", " count"), ["ARG"])
    expect("array not const", GOOD.replace("const t_fade_t *overrides", "t_fade_t *overrides"), ["ARG"])
    expect("array by value", GOOD.replace("const t_fade_t *overrides", "const t_fade_t overrides"), ["ARG"])
    expect("array no struct", GOOD.replace("} t_fade_t;", "} t_fade2_t;"), ["ARG"])
    expect("count name", GOOD.replace("count=override_count", "count=n_overrides"), ["ARG"])
    expect("count not runtime", GOOD.replace("arg: override_count runtime", 'arg: override_count int "Count"'), ["ARG"])
    expect("count type", GOOD.replace("int override_count", "float override_count"), ["ARG"])
    expect("fields on a float", GOOD.replace('"Wetness" min=0', '"Wetness" fields=a:int min=0'), ["ARG", "LIST"])
    # an out that carries a choice
    oc = GOOD + OUTCHOICE

    def ocx(name, a, b, codes):
        if oc.count(a) != 1:
            fails.append("%s: the change did not apply" % name)
            return
        expect(name, oc.replace(a, b), codes)

    expect("out choice", oc, [])
    got, n = run(oc)
    if n != 6:
        fails.append("out choice: %d blocks read" % n)
    ocx("out choice name", "WOOD=T_MAT_WOOD\n   choice: return", "WOOD=T_MAT_GLASS\n   choice: return", ["CHOICE"])
    ocx("out choice C type", "int *material", "float *material", ["OUT"])
    ocx("return choice C type", "int t_contact(", "float t_contact(", ["OUT"])
    ocx("out choice no line", "   choice: material METAL=T_MAT_METAL WOOD=T_MAT_WOOD\n", "", ["CHOICE"])
    ocx("choice line for nothing", "   choice: return METAL", "   choice: colour METAL=T_MAT_METAL\n   choice: return METAL", ["CHOICE"])
    ocx("out choice on frame", '   stage: step\n   arg: body entity "Body"', '   stage: frame\n   arg: body entity "Body"', ["OUT", "OUT"])
    ocx("out choice default", "default=T_MAT_METAL", "default=T_LIM", ["CHOICE"])
    # an event's choice out
    ec = GOOD + EVENTCHOICE

    def ecx(name, a, b, codes):
        if ec.count(a) != 1:
            fails.append("%s: the change did not apply" % name)
            return
        expect(name, ec.replace(a, b), codes)

    expect("event choice", ec, [])
    ecx("event choice name", "SOFT=T_KIND_SOFT", "SOFT=T_KIND_WET", ["CHOICE"])
    ecx("event choice C type", "int *kind", "float *kind", ["OUT"])
    ecx("event choice not a pointer", "int *kind", "int kind", ["OUT"])
    ecx("event choice no line", "   choice: kind HARD=T_KIND_HARD SOFT=T_KIND_SOFT\n", "", ["CHOICE"])
    ecx("event choice line for nothing", "   choice: kind", "   choice: at HARD=T_KIND_HARD\n   choice: kind", ["CHOICE"])
    ecx("event choice line for no out", "   choice: kind", "   choice: weight HARD=T_KIND_HARD\n   choice: kind", ["CHOICE"])
    ecx("event choice default", "default=T_KIND_HARD", "default=T_LIM", ["CHOICE"])
    ecx("event choice bad pair", "SOFT=T_KIND_SOFT", "SOFT", ["CHOICE"])

    # needs: and static_light:
    nt = GOOD + NEEDS_TEXT

    def ntx(name, a, b, codes):
        if nt.count(a) != 1:
            fails.append("%s: the change did not apply" % name)
            return
        expect(name, nt.replace(a, b), codes)

    expect("needs and static light", nt, [])
    ntx("needs value", "needs: texture", "needs: sound", ["VALUE"])
    ntx("needs on a draw", "   needs: texture\n", "", [])
    ntx("needs not on setup", "   static_light: yes\n", "   static_light: yes\n   needs: texture\n", ["VALUE"])
    ntx("static light value", "static_light: yes", "static_light: no", ["VALUE"])
    ntx("static light no list", "   needs: texture\n", "   static_light: yes\n", ["VALUE"])
    expect("static light with the sun", GOOD.replace("   see: wiki/x.md\n*/\nvoid t_wet", "   static_light: yes\n*/\nvoid t_wet")
           if "   see: wiki/x.md\n*/\nvoid t_wet" in GOOD else GOOD.replace("default=1\n*/\nvoid t_wet", "default=1\n   static_light: yes\n*/\nvoid t_wet"),
           ["VALUE"])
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
