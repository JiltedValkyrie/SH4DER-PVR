#!/usr/bin/env python3
"""SH4DER-PVR: the disc's credits text (demo/psm/psm_credits.h), written from the licences themselves.
Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

    python tools/make_credits.py --kos <KallistiOS tree> [--sh4zam third_party/sh4zam] [--kosmaths third_party/kosmaths]
                                 [--check] [--out <file>]
    python tools/make_credits.py --self-test     (fixture licences in a temporary folder; writes nothing)

Every third-party notice on the disc's CREDITS screen is taken from its source's own file, word for word, and only
re-wrapped to the screen's 64 columns:
  SH4ZAM       <sh4zam>/LICENSE, the whole file (MIT)
  KOSMOS Maths <kosmaths>/LICENSE, the whole file (MIT)
  KallistiOS   <kos>/doc/license/LICENSE.KOS from "All of the documentation" to the end (the KOS License), and the
               contributors' names of <kos>/AUTHORS (their years are left out and the text says so)
What this script writes itself (our own notice, the list of what is linked in, the art of the street demo) is in
OWN below; change it there. The street demo's art list is a copy of demo/pl4nar/CREDITS.md's table: when that table
changes, change it here.

Without --check it writes demo/psm/psm_credits.h, or the file given by --out (a client that must not touch this tree
writes its own copy). With --check it writes nothing and fails when the file on disk is
not what it would write (the suite's build runs this when it can find the trees), or when a line is over 64 columns.
No game or engine name goes into the text: SH4DER-PVR's own LICENSE file is named, not copied.
"""
import argparse
import os
import re
import sys
import textwrap

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))          # the repository root (this script lives in tools/)
OUT = os.path.join(ROOT, "demo", "psm", "psm_credits.h")
KSMA_URL = "https://github.com/JiltedValkyrie/kosmaths"
COLS = 64
PAGE = "\f"                                  # a new page starts here

FOOT = ["SH4DER-PVR Copyright (c) 2026 Jilted Valkyrie",
        "Uses SH4ZAM (MIT) and KallistiOS (KOS License). Y: CREDITS"]


def wrap(text):
    """Paragraphs (blank-line separated) re-wrapped to COLS; the words and their order untouched."""
    out = []
    for para in re.split(r"\n\s*\n", text.strip("\n")):
        out += textwrap.wrap(" ".join(para.split()), COLS, break_long_words=False, break_on_hyphens=False) + [""]
    return out[:-1]


def numbered(text):
    """The KOS License's numbered conditions keep their numbers at the line's start."""
    out = []
    for para in re.split(r"\n\s*\n", text.strip("\n")):
        items = re.split(r"\n(?=\d\. )", para)
        for it in items:
            out += textwrap.wrap(" ".join(it.split()), COLS, subsequent_indent="   " if re.match(r"\d\. ", it) else "", break_long_words=False, break_on_hyphens=False)
        out.append("")
    return out[:-1]


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read().replace("\r\n", "\n")


def mit_of(path, who):
    """(the copyright line, the terms) of an MIT LICENSE file"""
    m = re.match(r"MIT License\s+(Copyright \(c\) [^\n]+)\n(.*)", read(path), re.S)
    if not m:
        raise SystemExit("%s's LICENSE does not start as expected" % who)
    return m.group(1).strip(), m.group(2)


def build(kos, sh4zam, kosmaths=None, bios_font=True):
    """The credits' parts: (main text, street art, walled square, menu, space street, music), each a list of lines.
    bios_font False leaves out the sentence that says the text on screen is the BIOS font (for a disc that draws its
    own font)."""
    mit_notice, mit_terms = mit_of(os.path.join(sh4zam, "LICENSE"), "SH4ZAM")
    ksma_notice, ksma_terms = mit_of(os.path.join(kosmaths or os.path.join(ROOT, "third_party", "kosmaths"), "LICENSE"), "KOSMOS Maths")
    koslic = read(os.path.join(kos, "doc", "license", "LICENSE.KOS"))
    at = koslic.find("All of the documentation and software")
    if at < 0:
        raise SystemExit("LICENSE.KOS: its terms were not found")
    kos_terms = koslic[at:]
    authors = read(os.path.join(kos, "AUTHORS"))
    at = authors.find("Contributors list")
    names = [ln.split(":")[0].strip() for ln in authors[at:].split("\n")[2:] if ":" in ln]
    if len(names) < 20:
        raise SystemExit("AUTHORS: the contributors were not found")

    t = []
    t += ["SH4DER-PVR", "Copyright (c) 2026 Jilted Valkyrie", ""]
    t += wrap("Every program on this disc is part of SH4DER-PVR and is under the licence in the LICENSE file of its source. "
              "Wherever SH4DER-PVR is used, attribution to its author is required in a credits or notices section such as this one.")
    t += [""] + wrap("SH4DER-PVR, Copyright (c) 2026 Jilted Valkyrie, under the terms of its LICENSE file. SH4DER-PVR is not MIT. "
                     "The original implementation, or substantially similar derivatives, may not be sold as standalone shading "
                     "or effect source code, libraries, plugins, or software packages.")
    t += [PAGE, "THIRD-PARTY SOFTWARE IN THE PROGRAMS", ""]
    t += ["SH4ZAM (the SH-4 maths), by Falco Girgis, MIT License", mit_notice, ""]
    t += wrap("SH4ZAM, by Falco Girgis, is a separate project that SH4DER-PVR depends on.")
    t += ["", "KOSMOS Maths (SH-4 kernels over SH4ZAM), by Jilted Valkyrie,", "MIT License", ksma_notice, ""]
    t += wrap("KOSMOS Maths is its own repository: " + KSMA_URL)
    t += [PAGE, "SH4ZAM: MIT License", mit_notice]              # no blank lines to spare: the terms fill the page
    t += wrap(mit_terms)
    t += [PAGE, "KOSMOS Maths: MIT License", ksma_notice]
    t += wrap(ksma_terms)
    cut = kos_terms.find("THIS SOFTWARE IS PROVIDED")
    if cut < 0:
        raise SystemExit("LICENSE.KOS: its disclaimer was not found")
    t += [PAGE, "KallistiOS (the Dreamcast system library): KOS License"]
    t += numbered(kos_terms[:cut])
    t += [PAGE, "KallistiOS: KOS License, the rest", ""]
    t += wrap(kos_terms[cut:])
    t += [PAGE, "KallistiOS's contributors, from its AUTHORS file (the years of", "each are in that file):", ""]
    t += textwrap.wrap(", ".join(names) + ".", COLS, break_long_words=False, break_on_hyphens=False)
    t += ["", "ALSO"]
    t += wrap("The C library (Newlib) and the compiler's runtime library (libgcc) are linked into the programs by the toolchain. "
              "Their own licences apply; KallistiOS's AUTHORS file names them as outside its own.")
    if bios_font:
        t += wrap("The text on screen is drawn from the console's own BIOS font, read when a program runs. No font is on this disc.")
    t += wrap("The disc image was written by mkdcdisc, Copyright (C) 2022-2026 Simulant and contributors. It is a tool: none of it is in the programs.")
    art = [PAGE, "ART IN THE STREET DEMO"]
    art += wrap("All of it is CC0 1.0, a public domain dedication. Credit is not required; it is given gladly.")
    art += [""] + wrap("Kenney (kenney.nl): Car Kit, Modular Buildings, City Kit Commercial, City Kit Suburban.")
    art += wrap("ambientCG (ambientcg.com): Asphalt025A, Bricks075A, Concrete034, PaintedPlaster017.")
    art += wrap("The numbers on that demo's own screen are Pillow's built-in bitmap font, drawn into a texture when the demo is built (Pillow: MIT-CMU licence).")
    art += [""] + wrap("The car, the street's props and structures, the map, the sky and the code of that demo are SH4DER-PVR's own work.")
    square = [PAGE, "WALLED SQUARE"]
    square += wrap("Fantasy Town Kit (2.0) by Kenney (www.kenney.nl), CC0 1.0.")
    square += wrap("Sky: Kloofendal 48d Partly Cloudy (Pure Sky) by Greg Zaal (original) and Jarod Guest (sky edits), Poly Haven (polyhaven.com), CC0 1.0.")
    ui = [PAGE, "MENU"]
    ui += wrap("UI panels: UI Pack (2.0) by Kenney (www.kenney.nl), CC0 1.0.")
    space = [PAGE, "SPACE STREET"]
    space += wrap("Space Kit (2.0) by Kenney (www.kenney.nl), CC0 1.0.")
    music = [PAGE, "MUSIC"]
    music += wrap("Music: Jilted Valkyrie. The menu's music is the author's own work: Showcase Wave A, Showcase Wave B, "
                  "Showcase Wave C - Come Around Tonight.")
    return t, art, square, ui, space, music


def c_str(s):
    return '"%s"' % s.replace("\\", "\\\\").replace('"', '\\"').replace("\f", "\\f")


def render(t, art, square, ui, space, music):
    for ln in FOOT + t + art + square + ui + space + music:
        if len(ln) > COLS:
            raise SystemExit("over %u columns: %r" % (COLS, ln))
        if any(ord(c) < 32 and c != PAGE or ord(c) > 126 for c in ln):
            raise SystemExit("not plain ASCII: %r" % ln)
    o = ["/* SH4DER-PVR: the disc's copyright footer and CREDITS text. WRITTEN BY demo/psm/tools/make_credits.py from the",
         "   licences' own files: do not edit; change the script and run it.",
         "",
         "   demo/psm/psm_credits.h",
         "   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE. The third-party notices below are their owners'.",
         "",
         "   psm_credits_foot   two lines for the foot of every menu screen",
         "   psm_credits_text   the CREDITS screen's lines, 64 columns; \"\\f\" alone starts a new page",
         "   PSM_CREDITS_PL4NAR defined: the disc carries the street demo, and its art's page is in.",
         "   PSM_CREDITS_SQUARE defined: the disc carries the walled square, and its art's page is in.",
         "   PSM_CREDITS_UI defined: the menu is drawn with the UI panels, and their page is in.",
         "   PSM_CREDITS_SPACE defined: the disc carries the space street (hero1), and its art's page is in.",
         "   PSM_CREDITS_MUSIC defined: the disc's menu plays the author's music, and its credit is in. */",
         "",
         "#ifndef PSM_CREDITS_H",
         "#define PSM_CREDITS_H",
         "",
         "static const char *const psm_credits_foot[2] = {"]
    o += ["    %s," % c_str(ln) for ln in FOOT]
    o += ["};", "", "static const char *const psm_credits_text[] = {"]
    o += ["    %s," % c_str(ln) for ln in t]
    o += ["#ifdef PSM_CREDITS_PL4NAR"]
    o += ["    %s," % c_str(ln) for ln in art]
    o += ["#endif", "#ifdef PSM_CREDITS_SQUARE"]
    o += ["    %s," % c_str(ln) for ln in square]
    o += ["#endif", "#ifdef PSM_CREDITS_UI"]
    o += ["    %s," % c_str(ln) for ln in ui]
    o += ["#endif", "#ifdef PSM_CREDITS_SPACE"]
    o += ["    %s," % c_str(ln) for ln in space]
    o += ["#endif", "#ifdef PSM_CREDITS_MUSIC"]
    o += ["    %s," % c_str(ln) for ln in music]
    o += ["#endif", "};", "#define PSM_CREDITS_N ((unsigned)(sizeof psm_credits_text / sizeof psm_credits_text[0]))", "", "#endif /* PSM_CREDITS_H */", ""]
    return "\n".join(o)


def self_test():
    """Fixture licences in a temporary folder: the wrap, the escapes and the render, with the columns and the pages
    checked. Writes nothing to the repository."""
    import tempfile
    fails = []

    def check(cond, what):
        if not cond:
            fails.append(what)

    check(c_str(r'a"b\c') == r'"a\"b\\c"', "c_str escapes")
    check(all(len(ln) <= COLS for ln in wrap("word " * 40)), "wrap is 64 columns or less")
    with tempfile.TemporaryDirectory() as d:
        sh = os.path.join(d, "sh4zam")
        km = os.path.join(d, "kosmaths")
        kos = os.path.join(d, "kos")
        os.makedirs(sh)
        os.makedirs(km)
        with open(os.path.join(km, "LICENSE"), "w", encoding="utf-8", newline="\n") as f:
            f.write("MIT License\n\nCopyright (c) 2021 Bridge Author\n\nPermission is hereby granted, free of charge.\n")
        os.makedirs(os.path.join(kos, "doc", "license"))
        with open(os.path.join(sh, "LICENSE"), "w", encoding="utf-8", newline="\n") as f:
            f.write("MIT License\n\nCopyright (c) 2020 Fixture Author\n\nPermission is hereby granted, free of charge.\n")
        with open(os.path.join(kos, "doc", "license", "LICENSE.KOS"), "w", encoding="utf-8", newline="\n") as f:
            f.write("Intro text.\n\nAll of the documentation and software included in the KallistiOS Operating System\n"
                    "1. Redistributions of source code must retain the notice.\n\n2. Redistributions in binary form must reproduce it.\n\n"
                    "THIS SOFTWARE IS PROVIDED BY THE AUTHORS AS IS.\n")
        with open(os.path.join(kos, "AUTHORS"), "w", encoding="utf-8", newline="\n") as f:
            f.write("Header\n\nContributors list\n-----------------\n" + "".join("Name %02d: 2001-2020\n" % i for i in range(22)))
        text = render(*build(kos, sh, km))
        check("SH4ZAM (the SH-4 maths), by Falco Girgis, MIT License" in text, "render names SH4ZAM")
        check("Copyright (c) 2021 Bridge Author" in text, "render carries KOSMOS Maths's own notice")
        words = " ".join(" ".join(part) for part in build(kos, sh, km))     # the screen's words, the wrap undone
        check("SH4DER-PVR is not MIT" in words, "the text says SH4DER-PVR is not MIT")
        check("may not be sold as standalone shading or effect source code" in words, "the text carries the no-sale line")
        check("KOSMOS Maths is its own repository: " + KSMA_URL in words, "the text gives KOSMOS Maths's repository")
        check("affiliated" not in words, "the disc's text carries no disclaimer about KOSMOS Maths")
        check("part of SH4DER-PVR under" not in words, "the text does not put KOSMOS Maths under SH4DER-PVR's LICENSE")
        check("Name 21" in text, "render lists the contributors")
        check(text.count("\\f") >= 5, "page breaks present (written as the escape \\f in the C text)")
        check(text == render(*build(kos, sh, km)), "render is deterministic")
        check("BIOS font" in words, "the text names the BIOS font by default")
        check("BIOS font" not in " ".join(build(kos, sh, km, bios_font=False)[0]), "bios_font=False leaves the BIOS font out")
    if fails:
        print("make_credits --self-test: FAILED: " + "; ".join(fails))
        return 1
    print("make_credits --self-test: ok")
    return 0


def main():
    if "--self-test" in sys.argv[1:]:
        return self_test()
    ap = argparse.ArgumentParser(description="Write or check demo/psm/psm_credits.h.")
    ap.add_argument("--kos", default=os.environ.get("KOS_BASE"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--out", default=OUT, help="the file to write or check (default demo/psm/psm_credits.h)")
    a = ap.parse_args()
    if not a.kos or not os.path.isfile(os.path.join(a.kos, "doc", "license", "LICENSE.KOS")):
        raise SystemExit("no KallistiOS tree (--kos or KOS_BASE) with doc/license/LICENSE.KOS")
    if not os.path.isfile(os.path.join(a.sh4zam, "LICENSE")):
        raise SystemExit("no SH4ZAM LICENSE at %s (--sh4zam)" % a.sh4zam)
    if not os.path.isfile(os.path.join(a.kosmaths, "LICENSE")):
        raise SystemExit("no KOSMOS Maths LICENSE at %s (--kosmaths)" % a.kosmaths)
    text = render(*build(a.kos, a.sh4zam, a.kosmaths))
    if a.check:
        have = read(a.out) if os.path.isfile(a.out) else ""
        if have != text:
            raise SystemExit("%s is not what the licences give now: run tools/make_credits.py and look at the difference" % a.out)
        print("%s: matches the licences' files (%u lines of text)" % (os.path.basename(a.out), text.count("\n")))
        return 0
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("wrote %s" % a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
