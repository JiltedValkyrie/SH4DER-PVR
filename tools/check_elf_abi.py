#!/usr/bin/env python3
"""SH4DER-PVR: which float mode a Dreamcast ELF was built with, read from its code

   check_elf_abi.py
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.

KallistiOS's library is built -m4-single. A program built in a shell where environ.sh fell back to -m4-single-only
(tools/check_kos_abi.py) passes float arguments to it in other FPU registers. The two modes differ only in where an
odd float goes: -m4-single puts float arguments in the pairs fr5 fr4, fr7 fr6, fr9 fr8 (so one float is in fr5, three are
fr5 fr4 fr7), -m4-single-only puts them in fr4, fr5, fr6 ... in order (one float in fr4, three in fr4 fr5 fr6). The ELF
header does not say which (both read "0xc, sh4a").

So this reads the program's own calls to the KallistiOS functions that take an odd number of floats (pvr_set_bg_color,
pvr_fog_far_depth, mat_rotate_x, mat_translate, ... in CALLS below) and looks at which of fr4 .. fr9 are written between
the previous branch and the call (its delay slot included):
    GOOD  every such call writes the -m4-single register and not the -m4-single-only one
    BAD   every such call writes the -m4-single-only register and not the other
    MIXED both kinds of call (look at it by hand)
    UNKNOWN  no call that tells (the program never calls such a function, or the arguments were set too far from the
             call to see, or both registers were written): this is not a verdict
Calls made from inside libkallisti itself are left out (they are always -m4-single), by the caller's name against
libkallisti.a's own symbols when --kos is given, else by a name prefix list.

    python3 tools/check_elf_abi.py [--kos <KallistiOS tree>] [--out <file>] <elf or folder> ...
    python3 tools/check_elf_abi.py --self-test       (no toolchain needed: runs on built-in disassembly)
Needs sh-elf-objdump (on the PATH, or under KOS_CC_BASE/bin) and sh-elf-nm with --kos. Standard library only; no maths.

Wiki: wiki/methods/host-build-shells.md
"""

import os
import re
import shutil
import subprocess
import sys

# Function name -> how many float arguments it takes (odd counts only: an even count fills the same registers either way).
CALLS = {
    "pvr_set_bg_color": 3, "pvr_fog_vertex_color": 3, "pvr_fog_far_depth": 1, "pvr_fog_table_exp": 1,
    "pvr_fog_table_exp2": 1, "pvr_set_shadow_scale": 1, "pvr_set_vertical_scale": 1, "pvr_set_zclip": 1,
    "mat_rotate_x": 1, "mat_rotate_y": 1, "mat_rotate_z": 1, "mat_rotate": 3, "mat_scale": 3, "mat_translate": 3,
    "mat_perspective": 5,
}
# The last float's register in each mode: (-m4-single, -m4-single-only). The earlier ones are the same set in both.
LAST = {1: (5, 4), 3: (7, 6), 5: (9, 8)}
KOS_PREFIXES = ("pvr_", "mat_", "arch_", "thd_", "irq_", "vid_", "fs_", "maple_", "snd_", "spu_", "g2_", "asic_", "timer_",
                "dbglog", "dbgio", "cont_", "kbd_", "vmu", "net_", "sem_", "mutex_", "cond_", "genwait", "kthread", "_impure")

INSN = re.compile(r"^\s*([0-9a-f]+):\s+(?:[0-9a-f]{2} )+\s*\t?(\S+)\s*(.*)$")
FUNC = re.compile(r"^[0-9a-f]+ <(_?[\w.$]+)>:$")
FR = re.compile(r"\b(fr|dr|xd)(\d+)\b")
BRANCH = {"bra", "bsr", "braf", "bsrf", "bt", "bf", "bt/s", "bf/s", "rts", "rte", "jmp", "jsr"}


def bare(sym):
    return sym[1:] if sym.startswith("_") else sym


def written(op, args):
    """The fr registers an instruction writes (its last operand, or its only one), as a set of numbers."""
    if not op.startswith("f") or op.startswith("fcmp"):
        return set()
    a = args.split("!")[0].strip()
    if not a:
        return set()
    dst = a.split(",")[-1].strip()
    m = FR.fullmatch(dst)
    if not m:
        return set()
    n = int(m.group(2))
    if m.group(1) == "fr":
        return {n}
    if m.group(1) == "dr":
        return {n, n + 1}
    return set()


def scan(lines, kos_funcs=None):
    """Each call that tells: (caller, callee, verdict 'GOOD' / 'BAD' / 'UNDECIDED')."""
    out = []
    func = "?"
    wr = set()
    reg_sym = {}
    pending = None                       # a call whose delay slot is next: (callee)
    for line in lines:
        m = FUNC.match(line.strip())
        if m:
            func, wr, reg_sym, pending = bare(m.group(1)), set(), {}, None
            continue
        m = INSN.match(line)
        if not m:
            continue
        op, args = m.group(2), m.group(3)
        if pending is not None:
            wr |= written(op, args)
            callee = pending
            pending = None
            n = CALLS.get(callee)
            in_kos = (func in kos_funcs) if kos_funcs is not None else func.startswith(KOS_PREFIXES)
            if n and not in_kos:
                good, bad = LAST[n]
                if good in wr and bad not in wr:
                    out.append((func, callee, "GOOD"))
                elif bad in wr and good not in wr:
                    out.append((func, callee, "BAD"))
                else:
                    out.append((func, callee, "UNDECIDED"))
            wr, reg_sym = set(), {}
            continue
        if op in ("jsr", "jmp"):
            r = args.strip().lstrip("@").split()[0] if args.strip() else ""
            pending = reg_sym.get(r, "")
            continue
        if op == "bsr":
            t = re.search(r"<(_?[\w.$]+)>", args)
            pending = bare(t.group(1)) if t else ""
            continue
        if op in BRANCH:
            wr, reg_sym = set(), {}
            continue
        if op == "mov.l":
            t = re.search(r",(r\d+)\s*!\s*[0-9a-f]+ <(_?[\w.$]+)>", args)
            if t:
                reg_sym[t.group(1)] = bare(t.group(2))
                continue
        if op in ("mov", "mov.l", "mov.w", "mova"):
            t = re.search(r",(r\d+)\b", args.split("!")[0])
            if t and t.group(1) in reg_sym and op != "mov.l":
                del reg_sym[t.group(1)]
            continue
        wr |= written(op, args)
    return out


def verdict(calls):
    g = sum(1 for c in calls if c[2] == "GOOD")
    b = sum(1 for c in calls if c[2] == "BAD")
    if g and b:
        return "MIXED", g, b
    if g:
        return "GOOD", g, b
    if b:
        return "BAD", g, b
    return "UNKNOWN", g, b


def tool(name):
    p = shutil.which(name)
    if p:
        return p
    base = os.environ.get("KOS_CC_BASE")
    if base:
        for c in (os.path.join(base, "bin", name), os.path.join(base, "bin", name + ".exe")):
            if os.path.isfile(c):
                return c
    raise SystemExit("check_elf_abi: %s not found (PATH or KOS_CC_BASE)" % name)


def kos_symbols(kos):
    lib = os.path.join(kos, "lib", "dreamcast", "libkallisti.a")
    if not os.path.isfile(lib):
        raise SystemExit("check_elf_abi: no %s" % lib)
    r = subprocess.run([tool("sh-elf-nm"), "--defined-only", lib], capture_output=True, text=True, errors="replace")
    return {bare(l.split()[-1]) for l in r.stdout.splitlines() if len(l.split()) == 3 and l.split()[1] in "TtWw"}


def classify(path, objdump, kos_funcs):
    try:
        r = subprocess.run([objdump, "-d", path], capture_output=True, text=True, errors="replace", stdin=subprocess.DEVNULL,
                           timeout=120)
    except subprocess.TimeoutExpired:
        return "UNREADABLE", 0, 0, []
    if r.returncode:
        return "UNREADABLE", 0, 0, []
    calls = scan(r.stdout.splitlines(), kos_funcs)
    v, g, b = verdict(calls)
    return v, g, b, calls


def elfs(paths):
    for p in paths:
        if os.path.isdir(p):
            for root, _, files in os.walk(p):
                for f in sorted(files):
                    if f.endswith(".elf"):
                        yield os.path.join(root, f)
        else:
            yield p


SELF_GOOD = """\
8c0100e0 <_main>:
8c0100e8:\t09 d1       \tmov.l\t8c010110 <_main+0x30>,r1\t! 8c03b2d0 <_vr>
8c0100ea:\t18 f5       \tfmov\t@r1,fr5
8c0100ec:\t09 d1       \tmov.l\t8c010114 <_main+0x34>,r1\t! 8c03b2cc <_vg>
8c0100ee:\t18 f4       \tfmov\t@r1,fr4
8c0100f0:\t09 d1       \tmov.l\t8c010118 <_main+0x38>,r1\t! 8c03b2c8 <_vb>
8c0100f2:\t18 f7       \tfmov\t@r1,fr7
8c0100f4:\t09 d1       \tmov.l\t8c01011c <_main+0x3c>,r1\t! 8c013c48 <_pvr_set_bg_color>
8c0100f6:\t0b 41       \tjsr\t@r1
8c0100f8:\t09 00       \tnop\t
8c0100fa:\t09 d1       \tmov.l\t8c010120 <_main+0x40>,r1\t! 8c03b2c4 <_vd>
8c0100fe:\t09 d1       \tmov.l\t8c010124 <_main+0x44>,r1\t! 8c01368c <_pvr_fog_far_depth>
8c010100:\t0b 41       \tjsr\t@r1
8c0100fc:\t18 f5       \tfmov\t@r1,fr5
"""


def self_test():
    bad_text = SELF_GOOD.replace("fr5\n8c0100ec", "fr4\n8c0100ec").replace("@r1,fr4\n", "@r1,fr5\n", 1) \
                        .replace("fr7", "fr6").replace("8c0100fc:\t18 f5       \tfmov\t@r1,fr5", "8c0100fc:\t18 f4       \tfmov\t@r1,fr4")
    fails = 0
    g = scan(SELF_GOOD.splitlines())
    b = scan(bad_text.splitlines())
    if [c[2] for c in g] != ["GOOD", "GOOD"] or verdict(g)[0] != "GOOD":
        print("check_elf_abi self-test: good code read as %r" % g); fails += 1
    if [c[2] for c in b] != ["BAD", "BAD"] or verdict(b)[0] != "BAD":
        print("check_elf_abi self-test: bad code read as %r" % b); fails += 1
    inside = SELF_GOOD.replace("<_main>:", "<_pvr_init>:")
    if scan(inside.splitlines()):
        print("check_elf_abi self-test: a call from inside KallistiOS was counted"); fails += 1
    if verdict([])[0] != "UNKNOWN" or verdict(g + b)[0] != "MIXED":
        print("check_elf_abi self-test: verdict rules"); fails += 1
    both = SELF_GOOD.replace("\tfmov\t@r1,fr7", "\tfmov\tdr6,dr6")
    if scan(both.splitlines())[0][2] != "UNDECIDED":
        print("check_elf_abi self-test: a pair write was not undecided"); fails += 1
    print("check_elf_abi self-test: %s" % ("ok" if not fails else "%d failed" % fails))
    return 1 if fails else 0


def main(argv):
    if argv == ["--self-test"]:
        return self_test()
    kos, out, paths = None, None, []
    i = 0
    while i < len(argv):
        if argv[i] == "--kos":
            kos = argv[i + 1]; i += 2
        elif argv[i] == "--list":
            with open(argv[i + 1], encoding="utf-8") as f:
                paths += [l.strip() for l in f if l.strip()]
            i += 2
        elif argv[i] == "--out":
            out = argv[i + 1]; i += 2
        else:
            paths.append(argv[i]); i += 1
    if not paths:
        print(__doc__)
        return 2
    objdump = tool("sh-elf-objdump")
    kos_funcs = kos_symbols(kos) if kos else None
    if out and os.path.exists(out):
        raise SystemExit("check_elf_abi: %s exists; give a new file" % out)
    rows, counts = [], {}
    for p in elfs(paths):
        v, g, b, calls = classify(p, objdump, kos_funcs)
        counts[v] = counts.get(v, 0) + 1
        seen = sorted({c[1] for c in calls})
        rows.append("%-10s good %3d bad %3d  %s  [%s]" % (v, g, b, p.replace("\\", "/"), ", ".join(seen)))
        if out:
            sys.stderr.write(rows[-1] + "\n")
            sys.stderr.flush()
    text = "\n".join(rows) + "\n"
    if out:
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    else:
        sys.stdout.write(text)
    print("check_elf_abi: " + ", ".join("%s %d" % (k, counts[k]) for k in sorted(counts)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
