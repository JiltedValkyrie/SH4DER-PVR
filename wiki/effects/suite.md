---
title: "Test disc menu [suite]: a menu and a way back for many tests on one disc, and how to add one"
tags: [effect, suite, disc, menu, arch_exec, return]
updated: 2026-12-06
sources: [include/sh4der_suite.h, test/suite_test.c, demo/psm/suite/build.py, demo/psm/suite/suite_menu.c, README.md "The suite (chaining programs on one disc)", README.md "Menu tuning"]
---
# Test disc menu [suite]: a menu and a way back for many tests on one disc, and how to add one

**What you will learn:** how one disc holds a menu and many test programs, how a test hands the machine back to the menu, what a start keeps and clears, and how to add a test to the disc.
**For:** a programmer with several test programs who wants them on one disc, reached from a menu, with a way back after each one.

> **In plain words.** One disc, one menu, many test programs. The menu starts a test. When the test is done, it starts the menu again, so the machine is never switched off between tests. The two programs leave each other a few words by writing them into each other's program before the start. A test built with this header still runs on a disc of its own: with no menu on the disc, the menu part does nothing, and A and B still turn its result pages.

## Try this first

1. Write a table of your tests (see [On the disc](#on-the-disc) below) and build the disc: `python demo/psm/suite/build.py --tag <tag> --list <table.json> --out <folder>`. Run it where the KallistiOS environment is set up. The menu is `/cd/MENU.BIN`, and each test is a file the menu starts.
2. In the test's `main`, after `<kos.h>` (and after `sh4der_fault.h` if the test has one), call `suite_init();` first, while all is well. It reads the menu's binary into RAM.
3. In the result-page loop, once a pass: `if (suite_page(buttons, &page, pages)) redraw = 1;`. Holding A + B + X + Y goes back to the menu from any page. Holding A for 2 seconds on the last page does too.
4. Boot the disc, start one test from the menu, then press A + B + X + Y. The menu should come back.
5. Put `suite_keys_text(...)` on each result page, so the reader knows the keys, and `suite_rev_text(...)` on the first line, so a reader can tell which machine the page came from.

Header: [sh4der_suite.h](../../include/sh4der_suite.h). Menu program: [suite_menu.c](../../demo/psm/suite/suite_menu.c). Build script: [build.py](../../demo/psm/suite/build.py). Guide: [Tools and safety](../start-here/genre-tools-and-safety.md).

## What it does

The disc holds a menu program and every test as a file. A start from the menu loads the test's binary and starts it in the menu's place, with KallistiOS's `arch_exec`. A test that is done loads the menu's binary and starts that the same way. Nothing is switched off in between.

**The mail.** Each program carries one 32-byte mail record in its data. It has a 16-byte mark, `PSM-SUITE-MAIL-1`, which the menu and every test match byte for byte. After the mark come four words:

- `chain`: 1 means a chained run. The test turns its own pages and goes back to the menu after the last one. The current menu does not start a chained run, but the header still reads the flag.
- `index`: the test's row in the menu, so the cursor goes back to it.
- `status`: how the test ended: `SUITE_OK`, `SUITE_KEYS` (the four buttons) or `SUITE_FAULT` (from the fault page).
- `spare`: the menu's place (its tab, row and scroll). The menu writes it when it starts a test, and the test hands it back, so the menu opens where it was left.

Before a start, the leaving program writes its words into the other program's image, and it finds the mark there. The image must hold exactly one mark. None, or two, and the mail is refused.

A program also carries a second 32-byte record, the music mail, with its own 16-byte mark `PSM-MUSIC-MAIL-1`. The menu writes it so that a live program can play the menu's music on from where it stopped: the program calls `suite_music_keep()` to do so. A test with no music can ignore it.

**Result pages, when a test was started from the menu.**

- A: the next page, and the first page after the last. On the last page a tap is still the next page. Holding A for 2 seconds goes back to the menu, and a bar fills while A is held.
- B: the page before.
- A + B + X + Y: back to the menu, from any page.
- In a chained run, each page stays for 20 seconds, and the last page goes back to the menu.

On a disc of the test's own there is no menu. A and B turn the pages, and nothing else happens.

**A live view.** A program that is not a set of result pages calls `suite_hold_quit` once a frame. Holding A for 2 seconds goes back to the menu. A tap does nothing, so A stays the program's own button until it is held.

## What a start keeps and what it clears

These facts come from reading KallistiOS's source (its exec and init code). The leaving program runs KallistiOS's whole shutdown, puts back the status registers it was started with, turns the cache off, copies the new binary into place and jumps to it. The new program starts as from a boot: its own cache setting, its own `.bss` cleared, and every KallistiOS subsystem started again.

Not cleared by the start:

- main RAM outside the new program's image and `.bss`. The heap keeps what was there.
- sound RAM.
- the PVR registers that neither `vid_init` nor `pvr_init` writes, such as the fog table and the palette.
- the drive's state, the real-time clock, and what a memory card (VMU) shows.

A test that reads any of those before it writes them reads the last program's values.

## How to add it

### In the test

1. Include `sh4der_suite.h` in exactly one source file of the test. The mail is a static in each file that includes the header. Two copies put two marks in the program, and the build refuses that.
2. Keep `include/` on the include path. The header includes `sh4der_menu.h` and `sh4der_music.h`.
3. Call `suite_init();` once, first in `main`, after `<kos.h>`.
4. In the result-page loop, once a pass: `suite_page(buttons, &page, pages)`. It turns the pages, and it goes back to the menu when it should. It returns 1 when the page must be drawn again. It does not return when it goes to the menu.
5. For the key line: `suite_keys_text(alone)`. It gives "ABXY menu" when there is a menu, "ABXY menu (auto)" in a chained run, and `alone` when there is no menu. For the first line: `suite_rev_text(buf, size)`, which puts the chip revisions into `buf` as text (`HOLLY REV xxxx SB xx`). It reads two hardware registers and writes none.
6. In a chained run, skip anything that waits for a button. `suite_chained()` is 1 then.
7. In a live view, not a set of result pages: `suite_hold_quit(buttons)` once a frame. It returns how far the hold is, 0 to 1000, for a bar.
8. When a live view ends and result pages follow, call `suite_page_forget()`, so a button still held is not read as a press. `suite_page_line(0)` keeps the hint line off a last page that is a picture.

### On the disc

9. Write the table as JSON, `{"tests": [ ... ]}`. Each test has these fields:
   - `name`: up to 10 characters, shown in the menu.
   - `file`: the name on the disc, in the 8.3 form, upper case, ending in `.BIN`.
   - `elf`: the test's ELF, a path from the repository's root, or an absolute path.
   - `what`: one line, up to 49 characters, on what the test does.
   - `read`: one line, up to 59 characters, on what to look for on screen.
   - `group`: optional, `"demos"` or `"tools"`. Left out, it is `"tools"`.
   - `credits`: optional, a key of the menu's credits text, for third-party work the test carries.
   - `order`: its place in a RUN ALL, from 1 up (0 leaves it out of one). The current menu has no RUN ALL.

   - For the current menu (look B), also `menu_group` (one of `menu_groups` in the table's top level: Driving, Rooms and light, Characters, Town, Tools), `title` (25 characters at most), `effects` (a list of `{name, heading}`, the main effect first, each heading one of `effect_headings`) and `card` (`what` and `controls`, both needed). The table's top level also needs `menu_groups` (exactly Driving, Rooms and light, Characters, Town, Tools, in that order), `effect_headings` and `not_in_menu`; the build script's docstring says what each holds.
10. Run `build.py --tag <tag> --list <table.json> --out <folder>`. Other useful options: `--cdi-dir` (where the image goes), `--host-only` (stop after the host checks), `--no-image` (stop before the image), `--prefix` and `--image` (the image's name), and `--music <dir>` (the menu's music).
11. The build checks each test. Each ELF must be an SH-4 program that loads and starts at 0x8c010000, the address the start copies to. Its mark must be counted: exactly one means it comes back to the menu, and none means the build reports `NO RETURN`. Its image and `.bss` must end below the stack's room. The image is written as `psm-suite-<tag>.cdi` by default, and an existing image is never overwritten.

### Code sketch

`read_pad` and `draw_result_page` are your own functions.

```c
#include <kos.h>
#include "sh4der_suite.h"               /* after <kos.h>; after sh4der_fault.h when the test has one */

static unsigned page, pages = 3;        /* your result pages */
static int redraw = 1;

int main(void) {
    char rev[40];

    suite_init();                       /* first: reads the menu's binary into RAM */
    suite_rev_text(rev, sizeof rev);
    /* ... run the test and fill its result pages ... */

    for (;;) {
        const unsigned buttons = read_pad();          /* your pad read, with KallistiOS's CONT_ masks */

        if (suite_page(buttons, &page, pages))        /* does not return when it goes to the menu */
            redraw = 1;
        if (redraw) {
            draw_result_page(page, rev, suite_keys_text("A and B turn the pages"));
            redraw = 0;
        }
    }
}
```

A live view calls the hold instead, once a frame, and draws the bar from the number it returns:

```c
unsigned hold = suite_hold_quit(buttons);   /* 0 .. 1000; leaves to the menu when A has been held 2 seconds */
```

## Settings that matter

There is no `SH4DER_*` macro for the suite. These are the header's constants, and the menu's hold time from the menu logic.

| Name | Default | What it does |
|---|---|---|
| `SUITE_MENU_FILE` | `/cd/MENU.BIN` | The menu's binary on the disc, read by `suite_init`. |
| `SUITE_PAGE_MS` | 20000 | In a chained run, how long each result page stays, in milliseconds (20 seconds). |
| `SUITE_FAULT_SHOWS` | 120 | With the fault page built in: redraws of the fault page, one each half second, before it goes back to the menu. |
| `SUITE_IMAGE_MAX` | 12 MB | A binary larger than this is not read. |
| `SH4DER_MENU_HOLD_MS` | 2000 | How long A is held to go back, in milliseconds (2 seconds). |

Memory: `suite_init` reads the menu's whole binary into RAM, and keeps it until the program leaves. Its size is the menu's file size. The mail is 32 bytes, in the program's data.

## Pitfalls

- **Include the header in one file only.** Two copies put two marks in the program, and the build refuses it.
- **Call `suite_init()` first.** It reads the menu's binary while all is well, so the menu is in RAM even if the test goes wrong later.
- **Do not count on RAM to carry over.** The start leaves what is listed above as the last program left it, the heap included, so a program must not depend on it. Keep what must survive in the mail or on the disc.
- **Do not change the mark.** The menu and every test match its text byte for byte.
- **A test without the header has no way back.** The build reports `NO RETURN` for it, so the test cannot come back to the menu.
- **Never build `SH4DER_FAULT_TEST` into a program for players.** Its fault page can go back to the menu, and it may hang.
- **The fault page's way back may hang.** It runs KallistiOS's shutdown from inside a fault. Treat a fault as a broken program.
- **The current menu does not run a chain.** A chained run is in the header, but the menu does not start one.
- **A test that does not pass the place back makes the menu open on the test's own row.** This happens when the test does not hand the `spare` word back.
- **A live view must not use A for its own purposes if it calls `suite_hold_quit`.** Holding A for its own use leaves the program.

## Related

- [Menu logic [menu]](menu.md): the list, the hold and the place word that the menu and the result pages use.
- [Result pages [page]](page.md): the page kit that draws the result pages.
- [Crash and hang screen [fault]](fault.md): the fault page that can go back to the menu.
- [Menu music [music]](music.md): the songs the menu plays from the disc.
- [Tools and safety](../start-here/genre-tools-and-safety.md): the genre guide.
