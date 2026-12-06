---
title: "Demo readability: the standard for every demo and test disc"
tags: [limits, practice, demos, suite]
updated: 2026-12-06
sources: [wiki/effects/names.md, wiki/limits/header-recommended.md, wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-video.md]
---
# Demo readability: the standard for every demo and test disc

**What you will learn:** the six rules that every demo program and every test disc keeps, so that someone who has never seen the program knows what it shows, what to look at and what the numbers mean.
**For:** whoever writes or changes a demo, a test program or a test-disc program, and whoever films a console run.

The owner's finding is that most of our demos are very hard to read. Someone watching cannot tell what a stage changes, which key does what, or whether a result is good. The same gaps have cost us measurements: runs that were stopped too early, measured stages that someone interrupted by pressing a key, and a video that was filed under the wrong disc name (PVR-186, PVR-187, PVR-188).

## The six rules

| # | Rule | What it means on screen | Done when |
|---|---|---|---|
| 1 | **The first screen says what this is.** | Two lines before the first stage say what the program shows and what to look at. Example: "Ambient occlusion: four ways side by side. Look at the floor under each hen." If the run must not be touched, the first screen says so, and says how long it takes: "Hands off for 2 minutes: the last two stages measure the tile cut." | A viewer can say what the program is for from that screen alone. |
| 2 | **Every stage or row has a plain title, and names the one thing to compare.** | The title says what changes and is never a code name: "Shadow follows the sun", not "S3B". Under it, one line says what to compare ("left: baked AO; right: no AO. Look at the corner"). The stage number and the count stay on screen ("stage 4 of 19"). | No stage title needs the source code to be understood. |
| 3 | **The controls are on screen, only the ones that work now, and they come from one table.** | One line of keys shows only the keys that do something in this mode. The line is printed from the same table that drives the controller, so the two cannot drift apart. In a measured stage, the line says what a key press does to the measurement ("any button: stop and show the pages"). | There is one table in the code, and a host test (a test that runs on a PC, not on the console) checks that every listed key does something and every handled key is listed. |
| 4 | **A result page starts with a plain verdict.** | The first line after the title says in words what the numbers mean: "Baked AO costs 0.2 ms; the PVR map costs 7.5 ms more." Or: "Not measured: the run was stopped before the cut stages." Then come the numbers. A stage that was cut short or touched says so on the page. | A reader who reads only the first line of each page gets the result. |
| 5 | **Names follow [names](../effects/names.md).** | On-screen titles use the plain technique names ("planar reflection", "screen spotlight", "normal map"), not the old module names ("pl4nar", "torch", "bump"). An old name may follow in brackets while both are in use. | No title uses an old module name on its own. |
| 6 | **No game or engine names.** | No game, engine or product name appears in any on-screen text, title, page or file name that a viewer sees. | A text search of the program's strings finds none. |

## Also expected

- **The disc's volume name** matches its file name, so what the menu shows identifies the disc. The video of the street car demo's C9T build was filed as "hills" because the two disc names differed only by one letter (PVR-188).
- **A label on every live view** gives the mode and the stage, so that a frame grabbed from a video can be filed without guessing.
- **Each stage lasts long enough to read a page.** The test disc's result pages turn every few seconds.
- **The page kit's CRC stays on every text page** (`include/sh4der_page.h`). The CRC is a checksum line, so a person who types a page out from a photo can check the typing.

## Related

- [Names](../effects/names.md): the plain names
- [Header RECOMMENDED block](header-recommended.md): the same idea for headers
- [Frame budget](frame-budget.md)
- [Video ledger](../hardware/ledger-video.md)
- [Demo readability audit](demo-readability-audit.md): every program scored, 2026-11-25
