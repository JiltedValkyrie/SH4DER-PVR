---
title: "Test disc menu [suite]: a menu and a way back for many tests on one disc, and how to add one"
tags: [effect, suite, disc, menu, arch_exec, return]
updated: 2026-12-06
sources: [include/sh4der_suite.h, test/suite_test.c, demo/psm/suite/build.py, demo/psm/suite/suite_menu.c, wiki/reference.md "The suite (chaining programs on one disc)", wiki/reference.md "Menu tuning"]
---
# Test disc menu [suite]: a menu and a way back for many tests on one disc, and how to add one

**What you will learn:** how one disc holds a menu and many test programs, how a test hands the console back to the menu, which things a start keeps and which it clears, and how to add a test to the disc.
**For:** a programmer with several test programs who wants them on one disc, reached from a menu, with a way back after each one.

> **In plain words.** One disc, one menu, many test programs. The menu starts a test. When the test is done, it starts the menu again, so the console is never switched off between tests. Before a start, the program that is leaving writes a few words into the next program, so the two can pass information along. A test built with this header still runs on a disc of its own. With no menu on that disc, the menu part does nothing, and A and B still turn its result pages.

## Try this first

1. Write a table that lists your tests (see [On the disc](#on-the-disc) below). Then build the disc with `python demo/psm/suite/build.py --tag <tag> --list <table.json> --out <folder>`. Run the build where the KallistiOS environment is set up (KallistiOS is the open-source Dreamcast system library this project builds on). On the disc, the menu is the file `/cd/MENU.BIN`, and each test is a file that the menu starts.
2. In the test's `main`, include `"sh4der_suite.h"` after `<kos.h>`, and after `sh4der_fault.h` if the test has one. Then call `suite_init();` first, before anything else, while all is still well. It reads the menu's binary into RAM.
3. In the loop that shows the result pages, call `if (suite_page(buttons, &page, pages)) redraw = 1;` once each pass. Holding A for 2 seconds on the last page goes back to the menu.
4. Boot the disc, start one test from the menu, turn to its last page and hold A for 2 seconds. The menu should come back.
5. Put `suite_keys_text(...)` on each result page, so the reader knows which keys to press. Put `suite_rev_text(...)` on the first line, so a reader can tell which console the page came from.

Header: [sh4der_suite.h](../../include/sh4der_suite.h). Menu program: [suite_menu.c](../../demo/psm/suite/suite_menu.c). Build script: [build.py](../../demo/psm/suite/build.py). Guide: [Tools and safety](../start-here/genre-tools-and-safety.md).

## What it does

The disc holds the menu program, and each test, as a file. When you start a test from the menu, the menu loads the test's binary and starts it in the menu's place, using KallistiOS's `arch_exec` call. When a test is done, it loads the menu's binary and starts that in the same way. The console is not switched off in between.

**The mail.** The mail is a small block of data that the programs use to pass a few words to each other. Each program carries one 32-byte mail record in its data. The record starts with a 16-byte mark, `PSM-SUITE-MAIL-1`. The menu and every test check for that mark, byte for byte. After the mark come four words:

- `chain`: 1 means a chained run, in which the test turns its own pages and goes back to the menu after the last one. The menu on the test disc does not start a chained run, but the header reads this flag for a menu that does.
- `index`: the test's row in the menu, so the cursor can go back to it.
- `status`: how the test ended. `SUITE_OK` is a normal end, `SUITE_KEYS` means the player chose to leave (a game's MAIN MENU entry), and `SUITE_FAULT` means the test came back from the fault page.
- `spare`: the menu's place, meaning its tab, its row and its scroll position. The menu writes it when it starts a test. The test hands it back, so the menu opens where it was left.

Before a start, the program that is leaving writes its words into the next program's image, and it finds the mark in that image first. The image must hold exactly one mark. If there are none, or two, the mail is refused.

Each program also carries a second 32-byte record, the music mail, with its own 16-byte mark, `PSM-MUSIC-MAIL-1`. The menu writes it so that a live program (see A live view below) can carry on playing the menu's music from where it stopped. The program does this by calling `suite_music_keep()`. A test with no music can ignore this record.

**Result pages, when a test was started from the menu.**

- **A:** the next page. From the last page, A goes round to the first page. On the last page, a quick tap still turns the page, but holding A for 2 seconds goes back to the menu, and a bar fills while A is held.
- **B:** the page before.
- In a chained run, each page stays on screen for 20 seconds, and the last page goes back to the menu.

On a disc made for one test alone, there is no menu. A and B turn the pages, and nothing else happens.

**A live view.** A live view is any program that is not a set of result pages, such as a demo that keeps running until you leave it. It calls `suite_hold_quit` once each frame. Holding A for 2 seconds goes back to the menu. A tap does nothing, so A stays the program's own button until it is held. A program that holds A for its own use (to walk, say) passes 0 for the buttons while A is in that use, and lets the hold work where A is only tapped, such as in its settings panel.

**A game.** `suite_present()` returns 1 when the program was started from the menu, and 0 on a disc of its own. A game shows a MAIN MENU entry on its title screen only when it returns 1, and that entry calls `suite_exit(SUITE_KEYS)`.

## What a start keeps and what it clears

These facts come from reading KallistiOS's source code (its program-start and start-up code). When a program leaves, it runs KallistiOS's whole shutdown. It then puts back the processor's status registers that it was started with, turns the cache off, copies the new binary into place, and jumps to it. The new program then starts as if from a boot. It gets its own cache setting, its own `.bss` cleared (the part of its data that starts out zeroed), and every KallistiOS subsystem started again.

Not cleared by the start:

- Main RAM outside the new program's image and `.bss`. The heap keeps what was there.
- Sound RAM.
- The PVR registers that neither `vid_init` nor `pvr_init` writes, such as the fog table and the palette.
- The drive's state, the real-time clock, and what a memory card (VMU) shows.

A test that reads any of these before it writes them gets the values that the last program left.

## How to add it

### In the test

1. Include `sh4der_suite.h` in exactly one source file of the test. The mail is a static variable in each file that includes the header. Two copies would put two marks in the program, and the build refuses that.
2. Keep `include/` on your include path. The header includes `sh4der_menu.h` and `sh4der_music.h`.
3. Call `suite_init();` once, first in `main`, after `<kos.h>` is included.
4. In the result-page loop, call `suite_page(buttons, &page, pages)` once each pass. It turns the pages, and it goes back to the menu when it should. It returns 1 when the page must be drawn again. When it goes to the menu, it does not return at all.
5. For the key line, use `suite_keys_text(alone)`. It gives "hold A on last: menu" when there is a menu, "menu: auto" in a chained run, and `alone` when there is no menu. For the first line, use `suite_rev_text(buf, size)`. It puts the chip revisions into `buf` as text (`HOLLY REV xxxx SB xx`). HOLLY REV is the revision of the graphics core (the PVR's REVISION register) and SB is the revision of the system bus (its SB_SBREV register). The function reads those two registers and writes none.
6. In a chained run, skip anything that waits for a button press. `suite_chained()` returns 1 in that case.
7. In a live view (a program that is not a set of result pages), call `suite_hold_quit(buttons)` once each frame. It returns how far the hold has got, from 0 to 1000, which you can use to draw a bar. If the program turned on the render-done hook (`sh4der_pvrx_wait_hook(1)`), name a call with `suite_leave_hook(fn)` once, in which `fn` turns it off with `sh4der_pvrx_wait_hook(0)`. Every way back to the menu makes that call first, because the menu's start shuts the PVR down.
8. When a live view ends and result pages follow, call `suite_page_forget()`. That way, a button still held down is not read as a press. Call `suite_page_line(0)` to keep the hint line (the steady line under the last page that says how to go back to the menu) off a last page that is only a drawn picture, because the line would be drawn into the picture.

### On the disc

9. Write the table as JSON, in the form `{"tests": [ ... ]}`. Each test has these fields:
   - `name`: the name shown in the menu, up to 10 characters.
   - `file`: the file's name on the disc, in the 8.3 form (up to eight characters, a dot, then up to three), in upper case, ending in `.BIN`.
   - `elf`: the test's ELF file (the compiled program), given as a path from the repository's root or as an absolute path.
   - `what`: a line of up to 49 characters on what the test does.
   - `read`: a line of up to 59 characters on what to look for on screen.
   - `group`: optional, either `"demos"` or `"tools"`. If it is left out, it is `"tools"`.
   - `credits`: optional, a key in the menu's credits text, for third-party work that the test carries.
   - `order`: its place in a RUN ALL, counting from 1. A RUN ALL runs the tests of one group, in this order. Each test turns its own result pages and then goes back to the menu, which starts the next one. 0 leaves the test out of a RUN ALL. The menu on the disc does not offer a RUN ALL.

   - For the two-tab menu (the By demo and By effect tabs, described in [The test disc](../methods/test-disc.md)), also add `menu_group` (one of the `menu_groups` in the table's top level: Driving, Rooms and light, Characters, Town, Tools), `title` (25 characters at most), `effects` (a list of `{name, heading}` pairs, with the main effect first, each heading one of `effect_headings`), and `card` (with `what` and `controls`, both needed). The table's top level also needs `menu_groups` (exactly Driving, Rooms and light, Characters, Town, Tools, in that order), `effect_headings` and `not_in_menu`. The build script's docstring says what each of these holds.
10. Run `build.py --tag <tag> --list <table.json> --out <folder>`. Other useful options are `--cdi-dir` (where the disc image goes), `--host-only` (stop after the host checks), `--no-image` (stop before the disc image is made), `--prefix` and `--image` (the image's name), and `--music <dir>` (the menu's music).
11. The build checks each test. Each ELF must be an SH-4 program (the console's processor) that loads and starts at 0x8c010000, which is the address the start copies to. The build counts the test's mark in its image. One mark means the test comes back to the menu. With no mark, the build still accepts the test and reports `NO RETURN` for it: the test cannot come back to the menu. With two or more marks, the build refuses the test. The test's image and `.bss` must end below the room left for the stack. By default the disc image is written as `psm-suite-<tag>.cdi`, and an existing image is never overwritten.

### Code sketch

`read_pad` and `draw_result_page` are your own functions.

```c
#include <kos.h>
#include "sh4der_suite.h"               /* include after <kos.h>, and after sh4der_fault.h when the test has one */

static unsigned page, pages = 3;        /* your result pages */
static int redraw = 1;

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    char rev[40];

    suite_init();                       /* first: reads the menu's binary into RAM */
    suite_rev_text(rev, sizeof rev);
    /* ... run the test and fill its result pages ... */

    for (;;) {
        const unsigned buttons = read_pad();          /* your own pad read, using KallistiOS's CONT_ button masks */

        if (suite_page(buttons, &page, pages))        /* does not return when it goes to the menu */
            redraw = 1;
        if (redraw) {
            draw_result_page(page, rev, suite_keys_text("A and B turn the pages"));
            redraw = 0;
        }
    }
}
```

A live view calls the hold instead, once each frame, and draws its bar from the number it returns:

```c
unsigned hold = suite_hold_quit(buttons);   /* 0 .. 1000; leaves to the menu when A has been held for 2 seconds */
```

## Settings that matter

The suite has no `SH4DER_*` macros of its own. The table lists the header's constants, plus the menu's hold time, which comes from the menu logic.

| Name | Default | What it does |
|---|---|---|
| `SUITE_MENU_FILE` | `/cd/MENU.BIN` | The menu's binary on the disc, read by `suite_init`. |
| `SUITE_PAGE_MS` | 20000 | In a chained run, how long each result page stays on screen, in milliseconds (20 seconds). |
| `SUITE_FAULT_SHOWS` | 120 | With the fault page built in: how many times the fault page is redrawn (one each half second) before it goes back to the menu. |
| `SUITE_IMAGE_MAX` | 12 MB | A binary larger than this is not read. |
| `SH4DER_MENU_HOLD_MS` | 2000 | How long A must be held to go back to the menu, in milliseconds (2 seconds). |

Memory: `suite_init` reads the menu's whole binary into RAM, and keeps it until the program leaves. The copy is the size of the menu's file. The mail takes 32 bytes in the program's data.

## Pitfalls

- **Include the header in one file only.** Two copies put two marks in the program, and the build refuses it.
- **Call `suite_init()` first.** It reads the menu's binary while all is still well, so the menu is already in RAM if the test goes wrong later.
- **Do not count on RAM to carry over.** A start leaves the things listed above as the last program left them, the heap included. A program must not depend on them. Keep anything that must survive in the mail or on the disc.
- **Do not change the mark.** The menu and every test match its text, byte for byte.
- **A test without the header has no way back.** The build reports `NO RETURN` for it, so the test cannot come back to the menu.
- **Never build `SH4DER_FAULT_TEST` into a program for players.** That switch adds test calls that crash or hang the program on purpose, so the fault screens can be seen on a console. The program's fault page can go back to the menu, and it may hang.
- **The fault page's way back may hang.** It runs KallistiOS's shutdown from inside a fault. Treat a fault as a broken program.
- **The test disc's menu never starts a chain.** The header supports a chained run, but that menu does not start one.
- **A test that does not hand the place back makes the menu open on the test's own row.** This happens when the test does not hand back the `spare` word.
- **A live view that calls `suite_hold_quit` cannot use A for anything else.** Holding A for its own use would leave the program.

## Related

- [Menu logic [menu]](menu.md): the list, the hold and the place (the `spare` word of the mail, described under **The mail** above), which the menu and the result pages use.
- [Result pages [page]](page.md): the page kit that draws the result pages.
- [Crash and hang screen [fault]](fault.md): the fault page that can go back to the menu.
- [Menu music [music]](music.md): the songs the menu plays from the disc.
- [The test disc](../methods/test-disc.md): what a player sees on the disc, and how to use its menu.
- [Tools and safety](../start-here/genre-tools-and-safety.md): a guide to effects like this one.
