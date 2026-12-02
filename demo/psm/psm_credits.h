/* SH4DER-PVR: the disc's copyright footer and CREDITS text. WRITTEN BY demo/psm/tools/make_credits.py from the
   licences' own files: do not edit; change the script and run it.

   demo/psm/psm_credits.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE. The third-party notices below are their owners'.

   psm_credits_foot   two lines for the foot of every menu screen
   psm_credits_text   the CREDITS screen's lines, 64 columns; "\f" alone starts a new page
   PSM_CREDITS_PL4NAR defined: the disc carries the street demo, and its art's page is in.
   PSM_CREDITS_SQUARE defined: the disc carries the walled square, and its art's page is in.
   PSM_CREDITS_UI defined: the menu is drawn with the UI panels, and their page is in.
   PSM_CREDITS_SPACE defined: the disc carries the space street (hero1), and its art's page is in.
   PSM_CREDITS_MUSIC defined: the disc's menu plays the author's music, and its credit is in. */

#ifndef PSM_CREDITS_H
#define PSM_CREDITS_H

static const char *const psm_credits_foot[2] = {
    "SH4DER-PVR Copyright (c) 2026 Jilted Valkyrie",
    "Uses SH4ZAM (MIT) and KallistiOS (KOS License). Y: CREDITS",
};

static const char *const psm_credits_text[] = {
    "SH4DER-PVR",
    "Copyright (c) 2026 Jilted Valkyrie",
    "",
    "Every program on this disc is part of SH4DER-PVR and is under",
    "the licence in the LICENSE file of its source. Wherever",
    "SH4DER-PVR is used, attribution to its author is required in a",
    "credits or notices section such as this one.",
    "",
    "SH4DER-PVR, Copyright (c) 2026 Jilted Valkyrie, under the terms",
    "of its LICENSE file. Dreamcast math: SH4ZAM, by Falco Girgis",
    "(MIT License), a separate project that SH4DER-PVR depends on.",
    "",
    "THIRD-PARTY SOFTWARE IN THE PROGRAMS",
    "",
    "SH4ZAM (the SH-4 maths), by Falco Girgis, MIT License",
    "Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors",
    "",
    "SH4ZAM, by Falco Girgis, is a separate project that SH4DER-PVR",
    "depends on. The KOSMOS Maths layer is part of SH4DER-PVR under its",
    "LICENSE, and is not affiliated with or maintained by SH4ZAM or",
    "Falco Girgis.",
    "\f",
    "SH4ZAM: MIT License",
    "Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors",
    "Permission is hereby granted, free of charge, to any person",
    "obtaining a copy of this software and associated documentation",
    "files (the \"Software\"), to deal in the Software without",
    "restriction, including without limitation the rights to use,",
    "copy, modify, merge, publish, distribute, sublicense, and/or",
    "sell copies of the Software, and to permit persons to whom the",
    "Software is furnished to do so, subject to the following",
    "conditions:",
    "",
    "The above copyright notice and this permission notice shall be",
    "included in all copies or substantial portions of the Software.",
    "",
    "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND,",
    "EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES",
    "OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND",
    "NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT",
    "HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,",
    "WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING",
    "FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR",
    "OTHER DEALINGS IN THE SOFTWARE.",
    "\f",
    "KallistiOS (the Dreamcast system library): KOS License",
    "All of the documentation and software included in the KallistiOS",
    "Releases is copyrighted (C) 1997-2024 by Megan Potter, Lawrence",
    "Sebald, and others (as noted in each file).",
    "",
    "Copyright (C) 1997-2024 KallistiOS Contributors. All rights",
    "reserved.",
    "",
    "Redistribution and use in source and binary forms, with or",
    "without modification, are permitted provided that the following",
    "conditions are met:",
    "1. Redistributions of source code must retain the above",
    "   copyright notice, this list of conditions and the following",
    "   disclaimer.",
    "2. Redistributions in binary form must reproduce the above",
    "   copyright notice, this list of conditions and the following",
    "   disclaimer in the documentation and/or other materials",
    "   provided with the distribution.",
    "3. Neither the name of Cryptic Allusion nor the names of its",
    "   contributors may be used to endorse or promote products",
    "   derived from this software without specific prior written",
    "   permission.",
    "\f",
    "KallistiOS: KOS License, the rest",
    "",
    "THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS",
    "IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT",
    "LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND",
    "FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT",
    "SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,",
    "INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL",
    "DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF",
    "SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR",
    "BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF",
    "LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT",
    "(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF",
    "THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF",
    "SUCH DAMAGE.",
    "\f",
    "KallistiOS's contributors, from its AUTHORS file (the years of",
    "each are in that file):",
    "",
    "Megan Potter, Lawrence Sebald, Sam Steele, Gil Megidish, Florian",
    "Schulze, Walter van Niftrik, Donald Haase, Andrew Kieschnick,",
    "Jordan DeLong, Bero, Kazuaki Matsumoto, Anders Clerwall (scav),",
    "Nick Kochakian, Vincent Penne, Roger Cattermole, Paul Boese,",
    "Brian Paul, Josh Pearson, Joe Fenton, Stefan Galowicz, Luke",
    "Benstead, Eric Fradella, Falco Girgis, Ruslan Rostovtsev, Colton",
    "Pawielski, Andy Barajas, Paul Cercueil, Matt Slevinsky, TapamN.",
    "",
    "ALSO",
    "The C library (Newlib) and the compiler's runtime library",
    "(libgcc) are linked into the programs by the toolchain. Their",
    "own licences apply; KallistiOS's AUTHORS file names them as",
    "outside its own.",
    "The text on screen is drawn from the console's own BIOS font,",
    "read when a program runs. No font is on this disc.",
    "The disc image was written by mkdcdisc, Copyright (C) 2022-2026",
    "Simulant and contributors. It is a tool: none of it is in the",
    "programs.",
#ifdef PSM_CREDITS_PL4NAR
    "\f",
    "ART IN THE STREET DEMO",
    "All of it is CC0 1.0, a public domain dedication. Credit is not",
    "required; it is given gladly.",
    "",
    "Kenney (kenney.nl): Car Kit, Modular Buildings, City Kit",
    "Commercial, City Kit Suburban.",
    "ambientCG (ambientcg.com): Asphalt025A, Bricks075A, Concrete034,",
    "PaintedPlaster017.",
    "The numbers on that demo's own screen are Pillow's built-in",
    "bitmap font, drawn into a texture when the demo is built",
    "(Pillow: MIT-CMU licence).",
    "",
    "The car, the street's props and structures, the map, the sky and",
    "the code of that demo are SH4DER-PVR's own work.",
#endif
#ifdef PSM_CREDITS_SQUARE
    "\f",
    "WALLED SQUARE",
    "Fantasy Town Kit (2.0) by Kenney (www.kenney.nl), CC0 1.0.",
    "Sky: Kloofendal 48d Partly Cloudy (Pure Sky) by Greg Zaal",
    "(original) and Jarod Guest (sky edits), Poly Haven",
    "(polyhaven.com), CC0 1.0.",
#endif
#ifdef PSM_CREDITS_UI
    "\f",
    "MENU",
    "UI panels: UI Pack (2.0) by Kenney (www.kenney.nl), CC0 1.0.",
#endif
#ifdef PSM_CREDITS_SPACE
    "\f",
    "SPACE STREET",
    "Space Kit (2.0) by Kenney (www.kenney.nl), CC0 1.0.",
#endif
#ifdef PSM_CREDITS_MUSIC
    "\f",
    "MUSIC",
    "Music: Jilted Valkyrie. The menu's music is the author's own",
    "work: Showcase Wave A, Showcase Wave B, Showcase Wave C - Come",
    "Around Tonight.",
#endif
};
#define PSM_CREDITS_N ((unsigned)(sizeof psm_credits_text / sizeof psm_credits_text[0]))

#endif /* PSM_CREDITS_H */
