---
title: "Menu logic [menu]: a list with headings, tabs, a scrolled text, tap or hold"
tags: [effect, routine, menu, list, scroll, input, suite]
updated: 2026-12-06
sources: [include/sh4der_menu.h, test/menu_test.c, include/sh4der_suite.h, test/suite_test.c, demo/psm/suite/suite_view.h, wiki/reference.md "Menu tuning"]
---
# Menu logic [menu]: a list with headings, tabs, a scrolled text, tap or hold

**What you will learn:** the small rules every menu needs, and the calls that make each one. The rules are: a cursor that skips headings, a list that scrolls so the cursor stays on screen, tabs, a held direction that repeats, a tap or a long press on one button, and a way to remember where the menu was across a restart.
**For:** a programmer who needs a menu, a settings page or a result browser, and does not want to write the cursor and scroll rules again.

> **In plain words.** A menu looks simple, but it is full of small rules. The cursor must jump over the headings. The list must scroll so the cursor stays on screen. A long text needs a scroll bar in the right place. Holding a direction should repeat. A tap and a long press of the same button can mean two different things. And when the program starts again, the menu should open where you left it. This library is those rules, and only the rules. It draws nothing. Your program reads the pad, calls these functions, and draws what they tell it to.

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

You draw the bar at the right of a long text yourself. `sh4der_menu_scroll_bar` tells you where it goes.

## How to add it

1. **Describe each tab as a list of rows.** Each row is one `sh4der_menu_row_t`. Its `kind` is `SH4DER_MENU_HEAD` (a heading, which the cursor never lands on) or `SH4DER_MENU_ITEM` (an item the player can pick). The `flags` and `id` fields are yours to use. The test disc (a disc that holds one menu and many tests; see [Test disc menu [suite]](suite.md)) stores each entry's index in `id`.

   ```c
   static const sh4der_menu_row_t sound_rows[] = {
       { SH4DER_MENU_HEAD, 0, 0 },
       { SH4DER_MENU_ITEM, 0, 1 },
       { SH4DER_MENU_ITEM, 0, 2 },
   };
   ```

2. **Make each list a tab.** A `sh4der_menu_list_t` holds the rows and how many there are: `{ sound_rows, 3 }`. Put the lists in an array, with one list for each tab. A list may hold at most `SH4DER_MENU_ROWS_MAX` rows, and a menu at most `SH4DER_MENU_TABS_MAX` tabs.
3. **Start the menu once.** `sh4der_menu_t m; sh4der_menu_init(&m, lists, tab_count, window);` Here `window` is how many rows fit on your screen. Each tab's cursor starts on its first item.
4. **On every pass through your loop, read the pad and move.**
   - Up or down: turn the D-pad into -1, 0 or 1, then run it through the repeat helper: `int step = sh4der_menu_repeat(&rep, dir, now_ms, SH4DER_MENU_REPEAT_FIRST_MS, SH4DER_MENU_REPEAT_MS);`. Set `sh4der_menu_repeat_t rep;` to zero at load. The helper gives a step when the direction is first pressed, another after the first delay, and then one each repeat interval for as long as the direction is held. Then call `sh4der_menu_move(&lists[m.tab], &m.pos[m.tab], step, window);`. A step of 0 moves nothing. The cursor skips over headings, and wraps round at the ends.
   - Stick: `sh4der_menu_stick_dir(stick_value, SH4DER_MENU_STICK_DEAD)` gives the direction. Run it through its own `sh4der_menu_repeat_t` in the same way.
   - Left or right: `sh4der_menu_tab(&m, +1)` or `(&m, -1)`, once per press. Each tab keeps its own place.
5. **For a long text, keep its scroll position.** Set up a `sh4der_menu_scroll_t s = { 0, total_lines, window_lines };`. Its three fields are the first visible line, the total number of lines, and the number of lines that fit on screen. On each step from step 4, call `sh4der_menu_scroll_step(&s, step)`. It keeps the position inside both ends, and returns 1 when it moved. Then copy the position with `m.scroll = s.pos;` so the saved place carries it. A tab change sets `m.scroll` to 0 by itself, so set `s.pos = 0` as well.
6. **Tap or hold one button.** Declare a `sh4der_menu_hold_t h;` and set it to zero at load, the same way as `rep`. Then pass the button's state and the clock to `sh4der_menu_hold_step(&h, down, now_ms, SH4DER_MENU_HOLD_MS, &permille);`. It returns one of these results:

   | Result | What it means |
   |---|---|
   | `SH4DER_MENU_HOLD_NONE` | No press is being timed |
   | `SH4DER_MENU_HOLD_TAP` | The button was let go before the hold time ran out |
   | `SH4DER_MENU_HOLD_HOLDING` | The button is still down. `permille` (0 to 1000) tells you how full a bar should be |
   | `SH4DER_MENU_HOLD_FIRED` | The hold time has run out. It fires once |

   Pass `NULL` for `permille` when you do not draw a bar.

7. **Draw the screen.** Draw the rows from `m.pos[m.tab].first` for `window` rows, with the cursor on `m.pos[m.tab].cursor`. Then call `sh4der_menu_scroll_bar(&s, track_px, least_px, &off, &len)`. It returns 1 when a bar is needed. It also gives the offset and length of the thumb (the sliding part of the bar) along the track, so you know where to draw it.
8. **Remember the place across a restart (optional).** `uint32_t word = sh4der_menu_pack(&m);` packs the menu's place into one 32-bit word. The place is the tab, the cursor row, the first row on screen and the scroll position. Store the word. On the next start, call `sh4der_menu_init` with the same lists, and then `sh4der_menu_unpack(&m, lists, word, window);`. It returns 1 when it takes the word. It returns 0, and leaves the menu as it was, when the word has no mark, the tab is not there, or the cursor is not on an item.
9. **Wrap a text (optional).** `size_t take; size_t step = sh4der_menu_wrap(s, cols, &take);` gives how many characters go on this line (`take`), and how far to move `s` on for the next line (`step`). Keep calling it until `step` is 0. `sh4der_menu_wrap_lines(s, cols)` counts the lines.
10. **Stop a held button from firing on a new screen.** If the button is already down when a screen opens, call `sh4der_menu_hold_reset(&h, down);` first. A press that was already down at the reset does nothing until the button is let go.

The functions are in `include/sh4der_menu.h`. Their checks run in `test/menu_test.c` (`make test`). The test disc uses them in `demo/psm/suite/suite_view.h`. The way to hold the A button for two seconds to leave a test's last result page is in `include/sh4der_suite.h`.

## Variants

- **Tap or hold on the same button.** A tap is the common action (next page, select). A hold is the rare one (leave, confirm). A hold is hard to do by accident, so put the dangerous action there.
- **Several tabs.** Up to four. Each tab keeps its own cursor and window. `sh4der_menu_tab` goes round at the ends.
- **No text.** Skip steps 5 and 9.
- **No restart.** Skip step 8.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_MENU_HOLD_MS` | 2000 | A button that is held this long fires (milliseconds) |
| `SH4DER_MENU_REPEAT_FIRST_MS` | 300 | A held direction waits this long before its second step (milliseconds) |
| `SH4DER_MENU_REPEAT_MS` | 80 | After that, one step this often (milliseconds) |
| `SH4DER_MENU_STICK_DEAD` | 40 | A stick reading (-128 to 127) within this distance of the centre, either way, counts as at rest |
| `SH4DER_MENU_TABS_MAX` | 4 | Most tabs in one menu |
| `SH4DER_MENU_ROWS_MAX` | 511 | Most rows in one list (the saved place has 9 bits for a row) |
| `SH4DER_MENU_PLACE_MARK` | 0xA0000000 | The mark in the top four bits of a saved place word |

The repeat and hold times are the header's values. Set your own in your program if a different feel suits your game. The library reads the times you pass it.

## Pitfalls

- **The library draws nothing.** The list, the scroll bar and the fill of a hold are yours to draw.
- **Use one clock.** The repeat and the hold take `now_ms` from you. Give both the same clock. A 32-bit millisecond clock that wraps (after about 49 days) is handled.
- **Copy the scroll position back.** `sh4der_menu_scroll_step` changes the `sh4der_menu_scroll_t`, not `m.scroll`. Copy it across after each step, or the saved place stores the old line.
- **A saved place is refused** when it has no mark, its tab is not one of the menu's tabs, or its cursor is not on an item in that tab's list. Restore a place only into the lists that made the word. Another list can still accept a word whose cursor lands on one of its items.
- **A saved scroll position is stored as 255 at most.** A scroll past 255 lines is saved as 255.
- **Draw the scroll bar when the screen changes.** `sh4der_menu_scroll_bar` does two whole-number divisions. Call it when you redraw, not every frame when nothing has moved.
- **Build each tab's rows once.** Do not rebuild the row arrays every frame. The menu works on the pointers you gave it.

## Related

- [Test disc menu [suite]](suite.md): the test disc's menu, and the way back from a test.
- [Result pages [page]](page.md): the pages a test shows before it returns to the menu.
- [Genre: tools and safety](../start-here/genre-tools-and-safety.md) and [what do you want?](../start-here/what-do-you-want.md): where menu rules fit among the other routines.
- [Names](names.md): the effect names, and which kind of effect each one is.
