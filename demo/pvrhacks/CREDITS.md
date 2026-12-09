# Credits: PVR hacks demo

Nothing is fetched. The menu's title picture is the disc's own art (`art/`), converted at build time by `tools/title_art.py`; the hen, her bones, the fence, the sky, the rest of the menu and the text are made by our own code. The text is KallistiOS's minifont and the demo's own pixel font (`ph_credit.h`). The songs streamed from the disc (`ph_songs.h`) and the menu's sounds (`sfx/`) are the project's own. The CREDITS screen on the menu shows the lines below, written into `ph_credits.h` by `tools/ph_credits.py` from each licence's own file. THE PAPER DANCERS, started from the menu, is a separate program with its own credits (`demo/thepaperdancers/CREDITS.md`).

| Part | Author | Licence |
|---|---|---|
| The library and this demo (`demo/pvrhacks/`) | Jilted Valkyrie | Copyright (c) 2026 Jilted Valkyrie, under the terms of the `LICENSE` file of SH4DER-PVR. SH4DER-PVR is not MIT. |
| SH4ZAM (the SH-4 maths) | Falco Girgis and SH4ZAM contributors | MIT License, Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors. https://github.com/gyrovorbis/sh4zam |
| KOSMOS Maths: a bridge layer on top of SH4ZAM, its own repository, pinned in `third_party/kosmaths` | Jilted Valkyrie | MIT License, Copyright (c) 2026 Jilted Valkyrie. https://github.com/JiltedValkyrie/kosmaths. It is not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project. |
| NTSCRT: the timing model of the tape look on the menu's title picture (`include/sh4der_timebase.h`, a C port of parts of it, through `include/sh4der_vhs.h`) | Finn McKenty | MIT License, Copyright (c) 2026 Finn McKenty. https://github.com/finnmckenty/NTSCRT |
| KallistiOS (the PVR driver, the maple driver, the sound driver, minifont, the build) | KallistiOS contributors | KallistiOS License (`LICENSE.KOS`) |
| QR Code generator library (C): the QR code on the menu, made with it at build time by `tools/qr_rows.c` into `ph_qr.h` | Project Nayuki | MIT License, "Copyright (c) Project Nayuki. (MIT License)". https://www.nayuki.io/page/qr-code-generator-library. Its files are not in this repository: `demo/psm/tools/fetch.py` downloads them. "QR Code" is a registered trademark of DENSO WAVE INCORPORATED. |
| skmp's PowerVR2 test programs (`dreamcast-tests`) and chip model (`polly2-rtl`): DUSK CONVOY's check of the mip level the chip picks follows the rule worked out from them | skmp | No licence file; meant as open source and free to use. Credit is not asked for; it is given. |

A program built from this demo credits SH4DER-PVR (and its author, as named in `LICENSE`), SH4ZAM, NTSCRT (and its author), the QR Code generator library (Project Nayuki) and KallistiOS in its own credits, and keeps the copyright and licence notices with the source. SH4DER-PVR must not be labelled MIT. The original implementation, or substantially similar derivatives, may not be sold as standalone shading or effect source code, libraries, plugins, or software packages.
