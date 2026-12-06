---
title: "The test disc: its menu and the hold of A"
tags: [method, suite, disc, menu]
updated: 2026-12-06
sources: [demo/psm/suite/suite_14.json, demo/psm/suite/suite_view.h, demo/psm/suite/suite_menu.c, include/sh4der_suite.h, include/sh4der_menu.h, wiki/effects/suite.md, wiki/effects/menu.md]
---
# The test disc: its menu and the hold of A

**What you will learn:** what is on the test disc, how its menu and the hold of A work, which programs return to the menu by which keys, and what to check when you run it.
**For:** the owner, running the disc.

The test disc is built from the current suite list in `demo/psm/suite/` (now `suite_14.json`): the car and street programs, the heat haze street demo and the result-page tests, with the menu described below. When the disc changes, this page changes with it; git history keeps the earlier discs.

## The menu

- Two tabs, BY DEMO and BY EFFECT. The list is on the left, with headings the cursor skips. The picked demo's card is on the right: WHAT IT IS, EFFECTS USED, CONTROLS, and COST on the cards that have a figure. The stick scrolls the card. There is no RUN ALL.
- Keys: the D-Pad moves the cursor, and left and right switch tabs. A or START starts the picked demo. B goes back (on BY EFFECT, to BY DEMO). Y opens the credits; Y or START goes back from them.
- The menu keeps its tab, row and scroll in the test's mail and gets them back when the test ends, so it opens where you left it.
- The heat haze is under Driving, as Heat haze on a hot road.

## The hold of A: which programs use it

- **Six test programs with result pages** use `suite_page`: Room shading, four ways; Lamp with a lit shade; Space soldier on a street; Glow that meets a wall; Hens that see the room; Copy video memory to RAM. On the last result page, a tap of A is the next page. A held for `SH4DER_MENU_HOLD_MS` (2000 ms) goes back to the menu, on the row the test was started from. A line and a fill bar show the hold; letting go early stays on the page. A + B + X + Y goes back from any page, and B goes to the previous page.
- **The other programs** return by A + B + X + Y only: Car in a city by day, Car on hills, Car on a wet night road, Drive a car in a city, Drive a car on hills, Drive a wet night road, Heat haze on a hot road, and Walled town square. A on their last page does not go to the menu.
- In a chained run the hold does not apply.

The rules are in [Test disc menu [suite]](../effects/suite.md) and [Menu logic [menu]](../effects/menu.md).

## What to check when you run it

1. The cursor skips the headings; left and right switch tabs; the stick scrolls the card.
2. START and A both start the picked demo.
3. A + B + X + Y from a test brings the menu back on the same item.
4. On one of the six, hold A on the last page: the line and bar fill, and at 2 s the menu returns. Let go early and the page stays.
5. On the others, A on the last page does not leave; A + B + X + Y does.
6. Y opens the credits; Y or START leaves them.
7. Only changed lines are redrawn. With a serial cable on, the log's `suite: redraw lines y0 .. y1` lines show it.
8. In Heat haze on a hot road, X steps the heat OFF, LIGHT, STRONG.
9. The first line of each test carries the console revision, so a photograph says which console it came from.

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Test disc menu [suite]](../effects/suite.md), [Menu logic [menu]](../effects/menu.md), [Demo guide](../start-here/demo-guide.md)
