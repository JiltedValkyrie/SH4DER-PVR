---
title: "The test disc"
tags: [method, suite, disc, menu]
updated: 2026-12-06
sources: [demo/psm/suite/suite_14.json, demo/psm/suite/suite_view.h, demo/psm/suite/suite_menu.c, include/sh4der_suite.h, include/sh4der_menu.h, wiki/effects/suite.md, wiki/effects/menu.md]
---
# The test disc

**What you will learn:** what is on the test disc, how to use its menu, and how to get back to the menu from a demo.
**For:** anyone running the disc on a Dreamcast.

The test disc is one CD image with a menu and a set of demos on it. You pick a demo from the menu, it runs, and when you are done you go back to the menu and pick another. The list of demos comes from a file in `demo/psm/suite/` (at the moment `suite_14.json`). When the disc changes, this page is updated to match.

## Using the menu

The menu has two tabs:

- **By demo** lists every demo, grouped under headings such as Driving.
- **By effect** lists the effects, and under each one the demos that use it.

The list is on the left. On the right is a card for the demo you have highlighted: what it is, which effects it uses, and its controls.

| Button | What it does |
|---|---|
| D-pad up and down | Move through the list (the headings are skipped) |
| D-pad left and right | Switch tab |
| Analog stick | Scroll the card on the right |
| A or Start | Start the highlighted demo |
| B | Go back (from the effect tab to the demo tab) |
| Y | Show the credits (Y or Start closes them) |

When you come back from a demo, the menu opens on the same tab and the same row you left.

## Getting back to the menu

There are two kinds of demo on the disc, and they return to the menu in different ways.

**Tests that finish with result pages.** These run by themselves and then show a few pages of results. Press A to go to the next page and B to go to the previous one. On the last page, **hold A for two seconds** to go back to the menu. A bar fills up while you hold it; let go early and you stay on the page. These are: Room shading, four ways; Lamp with a lit shade; Space soldier on a street; Glow that meets a wall; Hens that see the room; Copy video memory to RAM.

**Demos you play or watch.** These keep running until you leave. Press **A, B, X and Y together** to go back to the menu. These are: Car in a city by day, Car on hills, Car on a wet night road, Drive a car in a city, Drive a car on hills, Drive a wet night road, Heat haze on a hot road, and Walled town square.

Pressing A, B, X and Y together also works in the result-page tests, from any page.

## Things to try when you first run it

1. Move through the list: the cursor should jump over the headings.
2. Switch tabs with left and right, and scroll a card with the stick.
3. Start a demo with A, leave it, and check the menu comes back on the same row.
4. In one of the result-page tests, hold A on the last page and watch the bar fill. Let go halfway and check you stay on the page.
5. In Heat haze on a hot road, press X to switch the heat off, light and strong.

The first line of every test shows which console revision it is running on, so a photo of the screen tells you which Dreamcast it came from.

## Related

- [Test disc menu [suite]](../effects/suite.md): how a program on the disc starts and returns to the menu
- [Menu logic [menu]](../effects/menu.md): the menu's rules, for anyone building their own
- [Demo guide](../start-here/demo-guide.md): what each demo shows
