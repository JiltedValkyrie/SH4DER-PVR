---
title: SH4DER-PVR wiki
tags: [start]
updated: 2026-12-06
sources: [README.md, AGENTS.md, wiki/STRUCTURE.md, wiki/start-here/what-do-you-want.md]
---
# SH4DER-PVR wiki

Effects list: [effects/README.md](effects/README.md)

**What you will learn:** what this wiki holds, how to read a page, and where to start.
**For:** everyone: people setting up a project with SH4DER-PVR, people porting to the Dreamcast, and agents working in this repository.

SH4DER-PVR is a library of visual effects for the Sega Dreamcast: glows, water, shadows, overlays and more. It is built on SH4ZAM, a maths library for the Dreamcast's processor, and on KallistiOS, the open-source Dreamcast library that does the drawing. This wiki explains the library in plain words and recommends limits. It also keeps a **ledger of hardware facts**, which is our record of what we measured on a real console.

The library's own `README.md` and `AGENTS.md` stay the reference for the calls and the tuning values. This wiki links to them and does not copy them.

## Where to start

- **Want to make something you can see?** Read [What do you want to make?](start-here/what-do-you-want.md). Pick the picture you have in mind, and it takes you to the right effect and its genre guide.
- **Making a racing game?** Read the [Racing game recipe](guides/racing-game.md). It covers the car, its shadow, its reflection and its lights, in order, with what each costs and what to cut first.
- **New here?** Read [What it is](start-here/what-it-is.md), then [Setup](start-here/setup.md).
- **Adding an effect to a game?** Use the [call orders](start-here/call-orders.md) (the order in which an effect's functions must be called), the [effect pages](effects/README.md), and the [recommended limits](limits/recommended-limits.md).
- **Need a hardware number?** Look in the [hardware ledger](hardware/README.md).
- **Want to know how far along a part is?** See the [maturity table](features.md).
- **Does something on the console disagree with a document?** See the [errata](errata/README.md), which lists the known conflicts and our rule for each.
- **Using the code in your project?** Read [Licence and credit](start-here/license-and-credit.md). Giving credit is required.

## How to read a page

Each page opens with **What you will learn**, which says what the page covers, and **For**, which says who the page is for. Words such as TA, PVR-DMA or punch-through are explained in the [glossary](glossary.md).

Every number on these pages carries a status, which says how well we know it:

| Status | Meaning |
|---|---|
| MEASURED | Read from our own real console, with the date and the number of consoles. |
| FACT | Written in a primary document (Sega's manuals, the SH-4 manual) or in our code, with the section it comes from. |
| REPORTED | Someone else's result. An emulator's result is always REPORTED, with the note "emulator, not evidence". |
| ESTIMATE | Our own arithmetic or model. It is never mixed with MEASURED in one row. |
| DISPUTED | Two sources disagree. |
| OPEN | Not known yet; the page names the test that would settle it. |

A recommended limit is either **PROVEN**, which means a MEASURED number backs it, or **ADVISED**, which means no measurement backs it yet. Each MEASURED row in the [hardware ledger](hardware/README.md) names the run it came from. The ledger gives that run's date and the number of consoles it was measured on, either in the row or in the list of runs on the row's page, so check those before you rely on a number.

## The tree

The wiki is arranged in these folders:

- **start-here/**: the pages for people new to the library: [what do you want to make?](start-here/what-do-you-want.md), [what it is](start-here/what-it-is.md), [setup](start-here/setup.md), [call orders](start-here/call-orders.md), [licence and credit](start-here/license-and-credit.md), [demo guide](start-here/demo-guide.md), and the six genre guides: [light and glow](start-here/genre-light-and-glow.md), [water and weather](start-here/genre-water-and-weather.md), [shadows](start-here/genre-shadows.md), [surfaces and materials](start-here/genre-surfaces-and-materials.md), [camera and screen](start-here/genre-camera-and-screen.md), [tools and safety](start-here/genre-tools-and-safety.md)
- **effects/**: [one page for each effect and helper in the library](effects/README.md)
- **guides/**: one recipe for each kind of game, with its effects, the order to draw them and a budget: [racing](guides/racing-game.md), [first-person shooter](guides/shooter-game.md), [action and platformer](guides/action-platformer-game.md), [fighting and sports arena](guides/fighting-sports-arena-game.md), [flight and space](guides/flight-space-game.md), [horror and night](guides/horror-night-game.md), [RPG, town and adventure](guides/rpg-town-adventure-game.md), and a tutorial on [god rays](guides/god-rays.md)
- **limits/**: [budgets](limits/budgets.md), [recommended limits](limits/recommended-limits.md), [scenes](limits/scenes.md)
- **status/**: [maturity](features.md)
- **hardware/**: [the ledger](hardware/README.md), which has a page for each part of the console: [PVR](hardware/ledger-pvr.md), [SH-4](hardware/ledger-sh4.md), [buses and DMA](hardware/ledger-bus-dma.md), [AICA](hardware/ledger-aica.md), [video](hardware/ledger-video.md)
- **errata/**: [conflicts and corrections](errata/README.md)
- **methods/**: how we work and test: [benchmarking](methods/benchmarking.md), [host test first](methods/host-test-first.md), [the SH4ZAM rule](methods/sh4zam-rule.md), [the fault catcher](methods/fault-catcher.md), [the test disc](methods/test-disc.md), [16-bit angles](methods/u16-angles.md)
- **shadows/**: [overview](shadows/README.md), [PSM routes](shadows/psm-routes.md), [bump compare chain](shadows/bump-compare-chain.md), [the thesis](shadows/thesis.md)
- **research/**: [research notes](research/README.md), [outside sources](research/outside-sources.md)

Five more files sit at the top of the wiki:

- the [glossary](glossary.md);
- the [open questions](open-questions.md);
- the [INDEX](INDEX.md), with one line for each page;
- [llms.txt](llms.txt), a plain-text map of the wiki for AI agents;
- [STRUCTURE](STRUCTURE.md), which says how the wiki is built and kept.

## Keeping it right

- After every console run, the agent who owns the run writes each finding into the hardware ledger (see [hardware/README.md](hardware/README.md)).
- The wiki names no game and no game engine. If you need to say that something is new, write "we know of no earlier use". Never write "first".
- Do not copy code or tables from `third_party/skmp` into the wiki. We read that folder for reference only, and none of it goes into this tree unless a project decision allows it. Do not copy the library's source or tuning tables into the wiki either; link to them instead.
