# Credits: Submit-path bench

## The pinned-cache way of sending vertices

Row 3 sends vertices the way Falco Girgis does in his public Dreamcast port of a PC game: the
operand cache is indexed by address bit 25, a block of cache lines is claimed over a cached mirror
of the tile accelerator's input, finished vertices are written into those lines, and each line is
written back to send it. The technique is his. This bench was written from a reading of how it
works, and none of his code is copied.

The test map is not part of this repository. It is read from the PC when the program starts.

## Libraries in the program

- **SH4DER-PVR**, Copyright (c) 2026 Jilted Valkyrie: under the terms of the `LICENSE` file of SH4DER-PVR (this repository). SH4DER-PVR is not MIT. The original implementation, or substantially similar derivatives, may not be sold as standalone shading or effect source code, libraries, plugins, or software packages. A program built from this demo credits SH4DER-PVR and its author in its own credits, and keeps the copyright and licence notices with the source.
- **KOSMOS Maths** (`third_party/kosmaths`), its own repository (https://github.com/JiltedValkyrie/kosmaths), MIT License, Copyright (c) 2026 Jilted Valkyrie. It is not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project.
- **SH4ZAM**, MIT License, Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors.
- **KallistiOS**, under the KOS License. 
