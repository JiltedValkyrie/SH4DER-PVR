#!/usr/bin/env python3
"""SH4DER-PVR demo: the PVR hacks menu's CREDITS screen text (demo/pvrhacks/ph_credits.h), from the licences' own files.
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/pvrhacks/tools/ph_credits.py --kos <KallistiOS tree> [--sh4zam <dir>] [--kosmaths <dir>] [--qr <dir>]
                                             [--out <file>] [--check]

The disc's credits are tools/make_credits.py's text (build(), with bios_font=False: this disc draws its own pixel font
and KallistiOS's minifont), and after it the pieces only this disc has, each notice read from its own file:
  NTSCRT          include/sh4der_timebase.h, the notice its port keeps (MIT)
  QR generator    <qr>/qrcodegen.c, the notice at its top (MIT); <qr> is demo/psm/assets/_dl, where
                  demo/psm/tools/fetch.py puts it
  skmp            his PowerVR2 test programs, which DUSK CONVOY's check follows (they carry no licence file)
Every line is wrapped to the menu's pixel font (demo/pvrhacks/ph_credit.h) at PHU_CRED_TW - 2 texels (ph_menu.h), so the menu
draws each one as it is; a character the font has no letter for is refused. Without --check it writes the header, and
refuses one that is there already; with --check it writes nothing and fails when the header on disk differs.
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEMO = os.path.normpath(os.path.join(HERE, ".."))
ROOT = os.path.normpath(os.path.join(DEMO, "..", ".."))
OUT = os.path.join(DEMO, "ph_credits.h")
TW = 256                                    # PHU_CRED_TW in ph_menu.h: the line picture's width in texels

sys.path.insert(0, os.path.join(ROOT, "tools"))
import make_credits  # noqa: E402  (the disc's credits text)


def font_widths():
    """each letter of ph_credit.h's font and its width in texels"""
    with open(os.path.join(DEMO, "ph_credit.h"), encoding="utf-8") as f:
        text = f.read()
    w = {}
    for c, row in re.findall(r"\{ '(\\'|[^'])', \{ \"([.#]+)\"", text):
        w["'" if c == "\\'" else c] = len(row)
    if len(w) < 70:
        raise SystemExit("ph_credit.h: its font was not found")
    return w


def width(s, w):
    """the texels ph_font_text gives s: one column at the left, each letter and one after it (a letter the font has
    not counts 4: it is refused once every line is made, so they are all named at once)"""
    return 1 + sum(w.get(c, 4) + 1 for c in s)


def wrap(para, w, indent=""):
    """one paragraph into lines that fit TW - 2 texels, words kept whole and in order"""
    out, line = [], ""
    for word in para.split():
        cand = word if not line else line + " " + word
        if width(cand, w) <= TW - 2 or not line:
            line = cand
        else:
            out.append(line)
            line = indent + word
    if line:
        out.append(line)
    for ln in out:
        if width(ln, w) > TW - 2:
            raise SystemExit("a word is wider than the screen: %r" % ln)
    return out


def notice(path, start, end, strip):
    """the lines of a file from the one holding `start` to the one before `end`, `strip` taken off each"""
    with open(path, encoding="utf-8") as f:
        lines = f.read().replace("\r\n", "\n").split("\n")
    a = next((i for i, l in enumerate(lines) if start in l), None)
    if a is None:
        raise SystemExit("%s: %r not found" % (path, start))
    b = next((i for i in range(a, len(lines)) if end in lines[i]), None)
    if b is None:
        raise SystemExit("%s: %r not found" % (path, end))
    return "\n".join(re.sub(strip, "", l) for l in lines[a:b])


def paras(text):
    """a notice's paragraphs (blank-line or bullet separated), each as one string"""
    out = []
    for p in re.split(r"\n\s*\n|\n(?=- )", text.strip("\n")):
        out.append(" ".join(p.split()))
    return out


def build(kos, sh4zam, kosmaths, qr):
    w = font_widths()
    make_credits.COLS = 100000               # one element a paragraph: this script wraps to the font
    main = make_credits.build(kos, sh4zam, kosmaths, bios_font=False)[0]
    ntscrt = notice(os.path.join(ROOT, "include", "sh4der_timebase.h"), "Copyright (c) 2026 Finn McKenty", "*/", r"^   ")
    nayuki = os.path.join(qr, "qrcodegen.c")
    if not os.path.isfile(nayuki):
        raise SystemExit("no %s: run demo/psm/tools/fetch.py (or give --qr)" % nayuki)
    qrtext = notice(nayuki, "Permission is hereby granted", "*/", r"^ \*\s?")

    joined = []                              # a line that ends in a comma goes on into the next one
    for el in main:
        if joined and joined[-1].endswith(",") and el not in ("", make_credits.PAGE):
            joined[-1] += " " + el
        else:
            joined.append(el)
    lines = []
    for el in joined:
        if el == make_credits.PAGE:
            if lines and lines[-1] != "":
                lines.append("")
            lines.append("")
        elif el == "":
            lines.append("")
        else:
            lines += wrap(el, w, "   " if re.match(r"\d\. ", el) else "")
    extra = ["ALSO ON THIS DISC", "",
             "NTSCRT, by Finn McKenty, MIT License",
             "The tape wobble on the menu's title picture is a port to C of parts of NTSCRT "
             "(https://github.com/finnmckenty/NTSCRT).", "",
             ("notice", ntscrt),
             "QR Code generator library (C), by Project Nayuki, MIT License",
             "The QR code on the menu was made with it when the disc was built. "
             "https://www.nayuki.io/page/qr-code-generator-library", "",
             "Copyright (c) Project Nayuki.", "",
             ("notice", qrtext),
             "QR Code is a registered trademark of DENSO WAVE INCORPORATED.", "",
             "skmp: his PowerVR2 test programs (dreamcast-tests) and model of the chip's core (polly2-rtl)",
             "DUSK CONVOY's check of the mip level the chip picks follows the rule worked out from them. "
             "They carry no licence file. Credit is not required; it is given gladly."]
    lines += ["", ""]
    for el in extra:
        if isinstance(el, tuple):           # a notice: its paragraphs, a blank line after each
            for p in paras(el[1]):
                lines += wrap(p, w) + [""]
        elif el == "":
            lines.append("")
        else:
            lines += wrap(el, w)
    while lines and lines[-1] == "":
        lines.pop()
    bad = sorted({c for ln in lines for c in ln if c not in w})
    if bad:
        raise SystemExit("letters the font has not: %s" % " ".join(repr(c) for c in bad))
    return lines


def c_str(s):
    return '"%s"' % s.replace("\\", "\\\\").replace('"', '\\"')


def render(lines):
    o = ["/* SH4DER-PVR demo: the PVR hacks menu's CREDITS screen, one string a line, each wrapped to the menu's pixel",
         "   font. WRITTEN BY demo/pvrhacks/tools/ph_credits.py from the licences' own files: do not edit; change the",
         "   script and run it.",
         "",
         "   demo/pvrhacks/ph_credits.h",
         "   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE. The third-party notices below are their owners'. */",
         "",
         "#ifndef PH_CREDITS_H",
         "#define PH_CREDITS_H",
         "",
         "static const char *const ph_credits_text[] = {"]
    o += ["    %s," % c_str(ln) for ln in lines]
    o += ["};", "#define PH_CREDITS_N ((unsigned)(sizeof ph_credits_text / sizeof ph_credits_text[0]))", "", "#endif", ""]
    return "\n".join(o)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kos", default=os.environ.get("KOS_BASE"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--qr", default=os.path.join(ROOT, "demo", "psm", "assets", "_dl"))
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    if not a.kos:
        raise SystemExit("give --kos <KallistiOS tree> (or source its environ.sh)")
    text = render(build(a.kos, a.sh4zam, a.kosmaths, a.qr))
    if a.check:
        with open(a.out, encoding="utf-8", newline="") as f:
            same = f.read() == text
        print("ph_credits: %s" % ("same" if same else "DIFFERS: run the script"))
        return 0 if same else 1
    if os.path.exists(a.out):
        raise SystemExit("refuse to overwrite %s (--check compares it)" % a.out)
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("ph_credits: %s, %u lines" % (a.out, text.count("\n    \"")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
