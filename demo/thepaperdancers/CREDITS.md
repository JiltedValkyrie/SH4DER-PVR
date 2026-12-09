# Credits: The Paper Dancers

Nothing is fetched. The planes, the enemies, the planets, the effects and the text are made by our own code; the title screen's picture is made at build time from the two pictures in `art/`, as supplied. The sound effects are made by our own generator. The two songs are streamed from the disc.

| Part | Author | Licence |
|---|---|---|
| The library and this game (`demo/thepaperdancers/`), the credit line's letters (`demo/pvrhacks/ph_credit.h`) | Jilted Valkyrie | Copyright (c) 2026 Jilted Valkyrie, under the terms of the `LICENSE` file of SH4DER-PVR. SH4DER-PVR is not MIT. |
| The title screen's pictures (`art/the-paper-dancers-art.png`, `art/the-paper-dancers-title.png`) | Jilted Valkyrie | Copyright (c) 2026 Jilted Valkyrie |
| NTSCRT: the timing model of the tape look on the title picture (`include/sh4der_timebase.h`, a C port of parts of it, through `include/sh4der_vhs.h`) | Finn McKenty | MIT License, Copyright (c) 2026 Finn McKenty. https://github.com/finnmckenty/NTSCRT |
| The sound effects (`SFX/*.WAV` on the disc) | Jilted Valkyrie | Copyright (c) 2026 Jilted Valkyrie |
| The title song, "The Paper Dancers - Title" (`TITLE.ADP` on the disc) | Jilted Valkyrie | Copyright (c) 2026 Jilted Valkyrie |
| The high-score save's method (`pd_vmu.c`: a VMU package with an icon, its fields written one by one, a CRC32 of the rows), after another Dreamcast project's save | Jilted Valkyrie | Copyright (c) 2026 Jilted Valkyrie |
| SH4ZAM (the SH-4 maths: vectors, matrices, sine and cosine, reciprocals and square roots) | Falco Girgis and SH4ZAM contributors | MIT License, Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors. https://github.com/gyrovorbis/sh4zam |
| KOSMOS Maths: a bridge layer on top of SH4ZAM, its own repository, pinned in `third_party/kosmaths` | Jilted Valkyrie | MIT License, Copyright (c) 2026 Jilted Valkyrie. https://github.com/JiltedValkyrie/kosmaths. It is not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project. |
| KallistiOS (the PVR driver, the maple driver, the sound driver, the VMU file system, minifont, the build) | KallistiOS contributors | KallistiOS License (`LICENSE.KOS`) |

A program built from this game credits SH4DER-PVR (and its author, as named in `LICENSE`), SH4ZAM, NTSCRT (and its author) and KallistiOS in its own credits, and keeps the copyright and licence notices with the source. SH4DER-PVR must not be labelled MIT. The original implementation, or substantially similar derivatives, may not be sold as standalone shading or effect source code, libraries, plugins, or software packages.
