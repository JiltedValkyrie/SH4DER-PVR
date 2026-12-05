# Sound credits: Match Light

Nothing listed here is in the repository: `tools/audio.py --fetch` downloads each file and checks its sha256
(`audio_public.json`). Every sound file is CC0 1.0 on its page; CC0 needs no credit, and we credit anyway. The font is under the SIL Open Font License.

| File | Author | Licence | Page |
|---|---|---|---|
| ignition.flac | qubodup | CC0 1.0 | https://opengameart.org/content/flare-ignition |
| fire-1.wav | AntumDeluge | CC0 1.0 | https://opengameart.org/content/fire-crackling |
| wind woosh loop.ogg | SketchMan3 | CC0 1.0 | https://opengameart.org/content/wind-whoosh-loop |
| qubodup-snow_steps_dry_0.7z | qubodup | CC0 1.0 | https://opengameart.org/content/4-dry-snow-steps |
| bell3_0.mp3 | n4 | CC0 1.0 | https://opengameart.org/content/basic-sound-effects |

Music: "musicbox3_sad_tune", from "4 Music Box Tracks" by Aureolus_Omicron. CC0 1.0 (no credit required; credited anyway).
Source page: https://opengameart.org/content/4-music-box-tracks (licence line "CC0. No credit required."). Retrieved 2026-11-23.
The archive and the track are pinned by sha256 in `audio_public.json`.

Narrator: the film maker's own recording, supplied at build time; not in the repository.

End credits type: Cinzel, Copyright 2020 The Cinzel Project Authors (designer Natanael Gama), and Cormorant Garamond,
Copyright 2015 The Cormorant Project Authors (designer Christian Thalmann), both SIL Open Font License 1.1. The font files
are fetched at build time (`audio_public.json`); the disc carries a picture of the glyphs the cards use (`credits.bin`,
which uses neither font's name) and the licence texts (`LICENSES/`).

Libraries in the program: KallistiOS (KOS License), SH4ZAM (MIT License, Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM
Contributors), SH4DER-PVR (Copyright (c) 2026 Jilted Valkyrie, under the terms of its LICENSE file). Their licence texts go onto the
disc with `tools/credits.py --licence`.

Subtitle type: Aldrich, Copyright (c) Matthew Desmond, 2011, SIL Open Font License 1.1. The font file is fetched at build time
(`audio_public.json`); the disc carries a 16 pixel picture of its glyphs (`font.bin`, which does not use the font's name)
and the licence text (`FONTLIC.TXT`).

Thanks: Finn McKenty, author of NTSCRT (https://github.com/finnmckenty/NTSCRT), whose work on the look of old screens prompted this
film's old-film look (end credits card "Look Inspired By"). No NTSCRT code is part of the film: the look is drawn by `sh4der_film`
and `sh4der_lens`.

Narration written for this film by the project, in its own words. Tale: Hans Christian Andersen, "Den lille Pige med
Svovlstikkerne" (first published December 1845, Danish; public domain). Beats checked against "The Fairy Tales of Hans
Christian Andersen" (Philadelphia: J. B. Lippincott, 1899; translator not named; public domain by 1899 publication in the
US; archive.org item fairytalesofhans00ande, retrieved 2026-11-23; sha256 pins in `audio_public.json`, "references"). No
translated text is quoted or shipped.

## SH4DER-PVR's terms

- **SH4DER-PVR**, Copyright (c) 2026 Jilted Valkyrie: under the terms of the `LICENSE` file of SH4DER-PVR (this repository). SH4DER-PVR is not MIT. The original implementation, or substantially similar derivatives, may not be sold as standalone shading or effect source code, libraries, plugins, or software packages. A program built from this demo credits SH4DER-PVR and its author in its own credits, and keeps the copyright and licence notices with the source.
- **KOSMOS Maths** (`third_party/kosmaths`): a bridge layer on top of SH4ZAM, its own repository (https://github.com/JiltedValkyrie/kosmaths), MIT License, Copyright (c) 2026 Jilted Valkyrie. It is not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project.
