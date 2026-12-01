# Credits: fur (shell fur on a spinning ball)

Nothing is fetched and no art is used: the ball is built from a sphere's sine and cosine and the fur texture is made from an integer hash at startup.

| Part | Author | Licence |
|---|---|---|
| The shell fur routines (`include/sh4der_fur.h`) and this scene (`demo/fur/fur.c`) | Jilted Valkyrie | Copyright (c) 2026 Jilted Valkyrie, under the terms of the `LICENSE` file of SH4DER-PVR. SH4DER-PVR is not MIT. |
| The look and the shell scheme: the prototype `fur-shading.js` | Jilted Valkyrie | Her own work, ported to C here. |
| SH4ZAM (the SH-4 maths: vectors, matrices, sine and cosine, the XMTRX calls) | Falco Girgis and SH4ZAM contributors | MIT License, Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors. https://github.com/gyrovorbis/sh4zam |
| SH4ZAM-DCE (`shz_dce_pvr_project`, the store-queue sender): a bridge layer on top of SH4ZAM, its own repository, pinned in `third_party/sh4zam-dce` | Jilted Valkyrie | MIT License, Copyright (c) 2026 Jilted Valkyrie. https://github.com/JiltedValkyrie/sh4zam-dce. It is not affiliated with, endorsed by or maintained by Falco Girgis or the SH4ZAM project. |
| KallistiOS (the PVR driver, the maple driver, the build) | KallistiOS contributors | KallistiOS License (`LICENSE.KOS`) |

A program built from this scene credits SH4DER-PVR (and its author, as named in `LICENSE`), SH4ZAM and KallistiOS in its own credits, and keeps the licence notices with the source. SH4DER-PVR must not be labelled MIT.
