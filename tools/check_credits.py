#!/usr/bin/env python3
"""A demo's CREDITS.md carries SH4DER-PVR's terms, and its art rows agree with its fetch_table.json.

    python tools/check_credits.py --root DIR   exit 0 and CREDITS_OK, or each problem and exit 1; DIR holds a demo's
                                               CREDITS.md (and its fetch_table.json and licenses/ when it fetches art)
    python tools/check_credits.py --self-test  the checks of this script, on made-up text (nothing is read or written)

--root is required here (the library has no art of its own). demo/pl4nar/tools/check_credits.py is a forward that
gives --root demo/pl4nar when called with no arguments.

The terms, in every CREDITS.md (AGENTS.md "Read first"):
  - SH4DER-PVR named with its author (Jilted Valkyrie), its licence given as its `LICENSE` file, and said not to be
    MIT; no "SH4DER-PVR ... MIT" that is not a "not MIT";
  - the no-sale line: "may not be sold as standalone shading or effect ...";
  - KOSMOS Maths, the bridge to SH4ZAM: "not owned by, maintained by, endorsed by or affiliated with Falco Girgis or
    the SH4ZAM project";
  - SH4ZAM named.
The art, when DIR has a fetch_table.json with "packs": every pack has a row in CREDITS.md and the reverse (an art row
is a table row under "## Art" whose first cell is the pack's name), each row carries the pack's page link and its
licence, and licenses/CC0-1.0.txt is there. A table that lists "files" instead is not checked against the rows, and
the output says so. Standard library only.
"""
import json
import os
import re
import sys

BRIDGE = "not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project"
NOT_MIT = re.compile(r"SH4DER-PVR is not MIT|SH4DER-PVR must not be labelled MIT|\(not MIT\)")
MIT_LABEL = re.compile(r"SH4DER-PVR[^.|\n]{0,60}?\bMIT\b")
LICENCE = re.compile(r"`LICENSE`|LICENSE file")


def art_rows(text):
    rows, inside = {}, False
    for line in text.splitlines():
        if line.startswith("## "):
            inside = line.strip() == "## Art"
            continue
        if inside and line.startswith("|") and not set(line) <= set("|- :"):
            cells = [c.strip() for c in line.strip().strip("|").split("|")]
            if cells and cells[0] != "Pack":
                rows[cells[0]] = line
    return rows


def terms_problems(text):
    """what the CREDITS.md text lacks of SH4DER-PVR's terms"""
    bad = []
    flat = " ".join(text.split())
    if "SH4DER-PVR" not in flat or "Jilted Valkyrie" not in flat or not LICENCE.search(flat) or not NOT_MIT.search(flat):
        bad.append("no SH4DER-PVR line: its name, its author (Jilted Valkyrie), its `LICENSE` and that it is not MIT")
    for m in MIT_LABEL.finditer(text):
        if not re.search(r"\bnot\b", m.group(0)):
            bad.append("SH4DER-PVR labelled MIT: %r" % m.group(0))
    if "may not be sold" not in flat or "standalone shading or effect" not in flat:
        bad.append("no no-sale line (may not be sold as standalone shading or effect source code, ...)")
    if BRIDGE not in flat:
        bad.append("no KOSMOS Maths line: %s" % BRIDGE)
    if "SH4ZAM" not in flat:
        bad.append("SH4ZAM is not named")
    return bad


def pack_problems(packs, text, has_cc0):
    """the art rows of CREDITS.md against the fetch table's packs"""
    bad = []
    packs = {p["name"]: p for p in packs}
    rows = art_rows(text)
    for name in sorted(set(packs) - set(rows)):
        bad.append("no CREDITS row: %s" % name)
    for name in sorted(set(rows) - set(packs)):
        bad.append("not in the fetch table: %s" % name)
    for name in sorted(set(packs) & set(rows)):
        if packs[name]["page"] not in rows[name]:
            bad.append("row without the pack's page link: %s" % name)
        if packs[name]["licence"] not in rows[name]:
            bad.append("row without the pack's licence: %s" % name)
    if not has_cc0:
        bad.append("licenses/CC0-1.0.txt is missing")
    return bad


def check(root):
    with open(os.path.join(root, "CREDITS.md"), encoding="utf-8") as fh:
        text = fh.read()
    bad = terms_problems(text)
    table_path = os.path.join(root, "fetch_table.json")
    what = "no fetch table"
    if os.path.isfile(table_path):
        with open(table_path, encoding="utf-8") as fh:
            table = json.load(fh)
        if "packs" in table:
            bad += pack_problems(table["packs"], text, os.path.exists(os.path.join(root, "licenses", "CC0-1.0.txt")))
            what = "%d packs" % len(table["packs"])
        else:
            what = "packs not checked: fetch_table.json lists 'files'"
    for b in bad:
        print(b)
    if bad:
        return 1
    print("CREDITS_OK terms, %s" % what)
    return 0


GOOD = """# Credits

## Art

| Pack | Author | Source | Licence | Used for |
| --- | --- | --- | --- | --- |
| Kit | Someone | https://example.org/kit | CC0 1.0 | the walls |

## SH4DER-PVR's terms

- **SH4DER-PVR**, Copyright (c) 2026 Jilted Valkyrie: under the terms of the `LICENSE` file of SH4DER-PVR. SH4DER-PVR is
  not MIT. The original implementation, or substantially similar derivatives, may not be sold as standalone shading or
  effect source code, libraries, plugins, or software packages.
- **KOSMOS Maths**: its own repository, MIT License. It is not owned by, maintained by, endorsed by or affiliated with
  Falco Girgis or the SH4ZAM project.
- **SH4ZAM**, by Falco Girgis: MIT License.
"""
PACKS = [{"name": "Kit", "page": "https://example.org/kit", "licence": "CC0 1.0"}]


def self_test():
    fails = []

    def expect(name, text, want, packs=None, cc0=True):
        got = terms_problems(text) + (pack_problems(packs, text, cc0) if packs is not None else [])
        if len(got) != want:
            fails.append("%s: %d problems, want %d: %s" % (name, len(got), want, got))

    def cut(a, b=""):
        if GOOD.count(a) != 1:
            fails.append("the change %r did not apply" % a)
        return GOOD.replace(a, b)

    expect("good", GOOD, 0, PACKS)
    expect("no name", GOOD.replace("SH4DER-PVR", "the library"), 1)
    expect("no author", cut("Copyright (c) 2026 Jilted Valkyrie: "), 1)
    expect("no LICENSE", cut("the `LICENSE` file of SH4DER-PVR", "its terms"), 1)
    expect("no not MIT", cut("SH4DER-PVR is\n  not MIT. "), 1)
    expect("labelled MIT", GOOD + "\nSH4DER-PVR (MIT License) is used.\n", 1)
    expect("not MIT in brackets", cut("SH4DER-PVR is\n  not MIT. ") + "\nSH4DER-PVR (not MIT) is used.\n", 0)
    expect("no no-sale", cut("may not be sold", "may be sold"), 1)
    expect("no bridge", cut("not owned by, maintained by, endorsed by or affiliated with",
                            "not affiliated with, endorsed by or maintained by"), 1)
    expect("no SH4ZAM", GOOD.replace("SH4ZAM", "the maths"), 2)
    expect("pack row missing", GOOD, 1, PACKS + [{"name": "Other", "page": "x", "licence": "CC0 1.0"}])
    expect("pack page", GOOD, 1, [{"name": "Kit", "page": "https://example.org/other", "licence": "CC0 1.0"}])
    expect("no CC0 text", GOOD, 1, PACKS, cc0=False)
    for f in fails:
        print("FAIL " + f)
    print("check_credits self-test: %s" % ("ok" if not fails else "%d failed" % len(fails)))
    return 1 if fails else 0


def main():
    if sys.argv[1:] == ["--self-test"]:
        return self_test()
    if len(sys.argv) == 3 and sys.argv[1] == "--root":
        return check(os.path.abspath(sys.argv[2]))
    print("usage: check_credits.py --root DIR | --self-test")
    return 2


if __name__ == "__main__":
    sys.exit(main())
