---
title: "Menu logic [menu]: a list with headings, tabs, a scrolled text, tap or hold"
tags: [effect, routine, menu, list, scroll, input, suite]
updated: 2026-12-06
sources: [include/sh4der_menu.h, test/menu_test.c, include/sh4der_suite.h, test/suite_test.c, demo/psm/suite/suite_view.h, README.md "Menu tuning"]
---
# Menu logic [menu]: a list with headings, tabs, a scrolled text, tap or hold

**What you will learn:** the small rules every menu needs (the cursor that skips headings, the list window that scrolls, tabs, a held direction that repeats, a tap or a long press on one button, a place kept across a restart) and the calls that make each one.
**For:** a programmer who needs a menu, a settings page or a result browser, and does not want to write the cursor and scroll rules again.

> **In plain words.** A menu looks simple, but it is full of small rules. The cursor must jump over the headings. The list must scroll so the cursor stays on screen. A long text needs a scroll bar in the right place. Holding a direction should repeat. A tap and a long press of the same button can mean two things. And when the game comes back from somewhere else, the menu should open where you left it. This library is those rules, and only the rules: it draws nothing. Your program reads the pad, calls these functions, and draws what they say.

## What it looks like

Nothing on screen by itself. Your menu draws its rows and marks the cursor. For a list with two headings:

```
  -- SOUND --          heading: the cursor skips it
> Sound on            cursor on an item
  Music volume
  -- SCREEN --
  Brightness
  Scanlines
```

The bar at the right of a long text is drawn by you, where `sh4der_menu_scroll_bar` says it goes.

## How to add it

1. **Describe each tab as rows.** A row is a `sh4der_menu_row_t`: `kind` is `SH4DER_MENU_HEAD` (a heading, never picked) or `SH4DER_MENU_ITEM` (can be picked), then `flags` (yours) and `id` (yours; the suite uses the entry's index).

   ```c
   static const sh4der_menu_row_t sound_rows[] = {
       { SH4DER_MENU_HEAD, 0, 0 },
       { SH4DER_MENU_ITEM, 0, 1 },
       { SH4DER_MENU_ITEM, 0, 2 },
   };
   ```

2. **Make one list a tab.** A `sh4der_menu_list_t` is the rows and their count: `{ sound_rows, 3 }`. Put the lists in an array, one a tab. A list may hold at most `SH4DER_MENU_ROWS_MAX` rows, and a menu at most `SH4DER_MENU_TABS_MAX` tabs.
3. **Start the menu once.** `sh4der_menu_t m; sh4der_menu_init(&m, lists, tab_count, window);` `window` is how many rows fit on your screen. Each tab's cursor starts on its first item.
4. **Each pass, read the pad and move.**
   - Up or down: turn the D-Pad into -1, 0 or 1 and pass it through the repeat, `int step = sh4der_menu_repeat(&rep, dir, now_ms, SH4DER_MENU_REPEAT_FIRST_MS, SH4DER_MENU_REPEAT_MS);` with `sh4der_menu_repeat_t rep;` zeroed at load. Then `sh4der_menu_move(&lists[m.tab], &m.pos[m.tab], step, window);`. A step of 0 moves nothing. The cursor goes over headings and round at the ends.
   - Stick: `sh4der_menu_stick_dir(stick_value, SH4DER_MENU_STICK_DEAD)` gives the direction, and it goes through its own `sh4der_menu_repeat_t` the same way.
   - Left or right: `sh4der_menu_tab(&m, +1)` or `(&m, -1)`, once per press. Each tab keeps its own place.
5. **A long text.** Keep a `sh4der_menu_scroll_t s = { 0, total_lines, window_lines };`. On a step, `sh4der_menu_scroll_step(&s, step)` clamps it at both ends and returns 1 when it moved; then copy `m.scroll = s.pos;` so the packed place carries it. A tab change sets `m.scroll` to 0 itself, so set `s.pos = 0` as well.
6. **Tap or hold on one button.** Give the button's state and the clock to `sh4der_menu_hold_step(&h, down, now_ms, SH4DER_MENU_HOLD_MS, &permille);`. It returns one of `SH4DER_MENU_HOLD_NONE`, `_TAP` (let go before the time), `_HOLDING` (still down; `permille` 0 .. 1000 fills a bar) or `_FIRED` (the time is up, once). Pass `NULL` for `permille` when you do not draw a bar.
7. **Draw.** The rows from `m.pos[m.tab].first` for `window` rows, the cursor on `m.pos[m.tab].cursor`. Ask `sh4der_menu_scroll_bar(&s, track_px, least_px, &off, &len)`: it returns 1 when a bar is needed, with the thumb's offset and length on the track.
8. **Keep the place across a restart (optional).** `uint32_t word = sh4der_menu_pack(&m);` store it. On the next start, after `sh4der_menu_init` for the same lists, `sh4der_menu_unpack(&m, lists, word, window);` returns 1 when the word is taken. It returns 0 and leaves the menu as it was when the word has no mark, the tab is not there, or the cursor is not on an item.
9. **Wrap a text (optional).** `size_t take; size_t step = sh4der_menu_wrap(s, cols, &take);` gives the line's characters (`take`) and how far to step `s` for the next line (`step`). Step again until `step` is 0. `sh4der_menu_wrap_lines(s, cols)` counts the lines.
10. **Hold on a new screen.** If the button is already down when a screen opens, call `sh4der_menu_hold_reset(&h, down);` first. A press that was down at the reset does nothing until it is let go.

Where the functions are: `include/sh4der_menu.h`. The checks run in `test/menu_test.c` (`make test`). The suite's use is in `demo/psm/suite/suite_view.h`, and its hold of A on a result page is in `include/sh4der_suite.h`.

## Variants

- **Tap or hold on the same button.** A tap is the common action (next page, select); a hold is the rare one (leave, confirm). A hold is hard to do by accident, so put the dangerous action there.
- **Several tabs.** Up to four. Each keeps its cursor and window; `sh4der_menu_tab` goes round at the ends.
- **No text.** Skip steps 5 and 9.
- **No restart.** Skip step 8.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_MENU_HOLD_MS` | 2000 | A button held this long fires (milliseconds) |
| `SH4DER_MENU_REPEAT_FIRST_MS` | 300 | A held direction waits this long before its second step (milliseconds) |
| `SH4DER_MENU_REPEAT_MS` | 80 | Then one step this often (milliseconds) |
| `SH4DER_MENU_STICK_DEAD` | 40 | A stick axis (-128 .. 127) inside this value either way is at rest |
| `SH4DER_MENU_TABS_MAX` | 4 | Most tabs in one menu |
| `SH4DER_MENU_ROWS_MAX` | 511 | Most rows in one list (the packed place has 9 bits for a row) |
| `SH4DER_MENU_PLACE_MARK` | 0xA0000000 | The mark in the top four bits of a packed place |

The repeat and hold times are the header's values. Set your own in your program if a different feel suits your game; the library reads them from the arguments you pass.

## Pitfalls

- **The library draws nothing.** The list, the scroll bar and the fill of a hold are yours to draw.
- **Use one clock.** The repeat and the hold take `now_ms` from you. Give both the same clock. A 32-bit millisecond clock that wraps (after about 49 days) is handled.
- **Keep the text's place in both places.** `sh4der_menu_scroll_step` changes the `sh4der_menu_scroll_t`, not `m.scroll`. Copy it across after each step or the packed place stores the old line.
- **A place word is refused** when it has no mark, its tab is not one of the menu's, or its cursor is not on an item of that tab's list. Restore only into the lists that made the word: another list can still take a word whose cursor lands on an item.
- **A scrolled place is stored as 255 at most.** A scroll past 255 lines packs as 255.
- **Divides.** `sh4der_menu_scroll_bar` does two integer divides. Call it when you redraw, not every frame when nothing moved.
- **Build each tab's rows once.** Do not rebuild the row arrays every frame; the menu works on the pointers you gave it.

## Related

- [Test disc menu [suite]](suite.md): the test disc's menu and the way back from a test. The first user of this page.
- [Result pages [page]](page.md): the pages a test shows before it returns to the menu.
- [Genre: tools and safety](../start-here/genre-tools-and-safety.md) and [what do you want?](../start-here/what-do-you-want.md): where menu rules fit among the other routines.
- [Names](names.md): the effect names, and which kind of effect each one is.
