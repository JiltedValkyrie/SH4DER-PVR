# PVR hacks: the showcase disc

A disc of short scenes. Each one shows a thing the Dreamcast's PowerVR2 graphics chip can be made to do that it was not designed for, drawn in one flat-shaded, low-polygon look. With Show Technical Breakdowns ticked, PLAY ALL shows each scene with a caption under the picture. A goes on to the next caption, and after the last one the scene checks what the chip drew against the expected result worked out on the SH-4. With it unticked, PLAY ALL plays each scene for 30 seconds with no caption and no button to press, and goes straight on to the next.

The tricks are worked out in the research pages [PVR fixed-function hacks](../../wiki/research/pvr-fixed-function-hacks.md) and [Making the PVR do vertex work](../../wiki/research/pvr-vertex-work.md). Any routine a second program could use lives in the library (`include/`, `src/`); this folder holds only the scenes, the menu and the on-screen overlay.

## The scenes

| # | Name | What you see | Library part |
|---|---|---|---|
| 1 | BONE FENCE | A hen walks behind a picket fence at dusk. Where the planks and rails cover her, her skeleton and a dark ghost of her body show through them. In the gaps and in the open she is an ordinary hen. | [X-ray](../../wiki/effects/xray.md) (`include/sh4der_xray.h`) |
| 2 | PAPER SQUADRON | Eight paper darts weave in a V over a checker floor at golden hour. The SH-4 turns none of their corners: the chip's texture filter blends each corner from views stored at load, into a small hidden picture shown top right. | [Baked views](../../wiki/effects/bakeview.md) (`include/sh4der_bakeview.h`) |
| 3 | TOY BLOCKS | Sixty-four toy blocks ride a conveyor toward the camera under a fixed high sun, hopping and turning as they go. The SH-4 works out none of their light: one quad per block through the chip's bump unit lights its five faces into a small hidden picture, shown top right, and the faces read their light from it. | [Bump-lit faces](../../wiki/effects/bumplit.md) (`include/sh4der_bumplit.h`) |
| 4 | ICE FLOES | A sheet of ice floes drifts toward the camera over dark water, with white bergs on the skyline. The SH-4 works out no pixel of the pattern: each of 32 points is a cone that the chip's depth test keeps where it is nearest, and the fog table paints the water between the floes, into a hidden picture shown top right that tiles across the floor. | [Voronoi cells](../../wiki/effects/cells.md) (`include/sh4der_cells.h`) |
| 5 | LAVA POOL | A lava lake on the floor of a volcano's crater at dusk, its dark walls rising to a ragged rim and lit orange low down by the lava. Twelve plates of dark crust drift on the bright lava, swell and sink, running together where they meet and pulling apart again, each with a glowing red edge. The chip adds the blobs up in a hidden picture, shown top right, and keeps one alpha bit: is the sum over the threshold? | [Metaballs](../../wiki/effects/blobs.md) (`include/sh4der_blobs.h`) |
| 6 | LIGHT RINGS | Rain falls on a frozen pond at dusk, dark ice with pale cracks and a line of pines on the far shore. Every drop leaves a set of pale rings that runs out from where it landed and fades. Each set is one fixed texture of rings; one number per drop, from its age, moves the waves, and the chip's bump unit draws them. The whole pattern at full strength is shown top right. | [Light rings](../../wiki/effects/ripple.md) (`include/sh4der_ripple.h`) |
| 7 | FILM NEGATIVES | A harbour at noon: a blue sea, green hills, a wooden pier and five sailing boats that bob and drift. One see-through polygon turns the picture under it into a film negative, through the chip's blend alone: fully, part way, in one colour channel, or orange like colour-negative film. It takes a shape: the whole screen, a circle that opens and closes, a wipe from the bottom, or the sea alone (the sea's own polygons sent again, so the boats in front stay as they are). | [Film negatives](../../wiki/effects/negative.md) (`include/sh4der_negative.h`) |
| 8 | FOG SHAFT | A canyon at sunset, flown down at speed, with shafts of sun falling through notches in its rim and five paper darts flying ahead. The haze is one fog table, a curve of distance: the floor and walls fade into it toward the horizon. Two haze sheets over the floor and every sunbeam are drawn in fog mode 2, where the table's value at each pixel's own depth is the alpha, so a beam glows far off and fades away as the camera flies into it. A dart that flies into a beam flashes white, nose first, through per-vertex fog. | [Fog table curves](../../wiki/effects/fogcurve.md) (`include/sh4der_fogcurve.h`) |
| 9 | NEON STREET | A city street at night, driven down slowly: violet and teal buildings with lit shop windows, neon bands whose light streaks the wet road, blade signs, sodium lamps with orange pools, cars ahead and parked, and headlights coming the other way. Every polygon of the street goes through the chip's colour clamp, a floor and a ceiling on each pixel, which grades the whole picture for nothing per pixel: a film print, indigo blacks, red shadows or a faded print. The cars' shadows are black, blended by their alpha, so the clamp tints them and limits their depth. The neon and lamp glows use the screen blend, so where they overlap they approach white without clipping to a flat patch. Three layers (invert, add, invert) subtract a grey and leave only the brightest light. | [Colour clamp and screen blend](../../wiki/effects/clampblend.md) (`include/sh4der_clampblend.h`) |
| 10 | DUSK CONVOY | Three hover craft race over open ground at dusk toward a low sun, between rows of glowing posts. The ground turns from grass near the camera to sand further out and to the orange haze of the horizon, and the SH-4 colours no vertex for it: the ground's texture holds a different picture at each of its nine mip levels, and the chip's own choice of level for each pixel, which grows with distance and a slanting view, picks the material. Each craft's headlights throw a beam whose shape (slats, rays, rings or a soft cone) comes from a small table the chip reads at two interpolated values. What each level holds, and the beam's table, are shown top right. | [Mip-level masks and 2-D curves](../../wiki/effects/mipmask.md) (`include/sh4der_mipmask.h`) |
| 11 | SHADOW PUPPETS | A street of yellow paving, pink kerbs and teal and pink blocks at dusk, the camera gliding down it into the haze, the blocks folding up out of the street in the distance like a pop-up book. Three flat card puppets, a hen, a hand and a paper dart, fly over it under a fixed light, and their shadows bend exactly over every step, wall and kerb. Each shadow is a set of closed prisms pushed from the card along the light; the chip tests every pixel against them and draws the surfaces inside darker, with no fill. Two more modes put an exclusion volume on screen: CUT-OUT (one box darkens the street and the puppets' prisms exclude it) and BOX TEST (box B, sliding, excludes from box A). The hardware manual's words and its formula disagree on what that does, and the check settles it. | [Modifier volumes](../../wiki/effects/modbox.md) (`include/sh4der_modbox.h`) |
| 12 | NEON GRID | A neon grid at sunset: magenta lines on a black floor scroll toward the camera under a striped sun, with purple mountains and a small craft gliding ahead. The SH-4 never divides to place the grid's 256 corners: for each corner it puts two numbers on a one-pixel triangle as its 1/w, and the chip's perspective-correct texture interpolation works out x / z and y / z at the pixel's centre, into a small hidden picture read back as numbers (shown top right). The SH-4's own answer is a thin cyan wire over the magenta grid. | [Divide by interpolation](../../wiki/effects/quaddiv.md) (`include/sh4der_quaddiv.h`) |
| 13 | BIO INVADER | A splinter's cut seen down a microscope, from the germs coming in to the healed tissue. The tissue is a honeycomb of cream cells with purple membranes and nuclei; violet germs split in two and form colonies; lilac white cells roll along a blood vessel among tumbling red cells, squeeze out through its wall, follow the germs and swallow them whole; a big macrophage cleans up. Under it all the PVR draws four hidden pictures every frame: the tissue's cells as cones the depth test keeps, with membranes and nuclei from the fog table; and the cells' bodies, membranes and nuclei as soft blobs added up and cut at three thresholds. The damage spreads and heals as a palette burn, the alarm runs out as light rings, a white cell glows through the vessel's wall by the X-ray order, and the focus is pulled through drifting cells with fog mode 2. Three looks: a stained slide, fluorescence and phase contrast. | [Cells from the depth test](../../wiki/effects/cells.md), [Metaballs](../../wiki/effects/blobs.md), [Light rings](../../wiki/effects/ripple.md), [Fog curves](../../wiki/effects/fogcurve.md), [X-ray](../../wiki/effects/xray.md) |

## Running it

Boot the disc. The title comes up with four choices under it, TECH DEMOS, PLAY A GAME, SOUND TEST and CREDITS. Up and down pick one, A or Start opens it, and B on any of the next screens comes back here. PLAY A GAME is greyed out, and skipped by the cursor, when the disc does not hold the game. Beside the choices is a QR code: a phone's camera pointed at the screen opens the library's page, https://github.com/JiltedValkyrie/SH4DER-PVR.

TECH DEMOS opens the list of the scenes:

| Menu entry | What it does |
|---|---|
| PLAY ALL | With the tick box ticked: plays every scene with captions. A goes on to the next caption; after a scene's last caption, A runs its check. When every scene is done, the result pages show. With it unticked: plays every scene for 30 seconds (`AUTO_SCENE_S` in `pvrhacks.c`), its script's steps spread over that time, with no caption, no check and nothing to press, then the menu comes back. Start stops it either way. |
| 1 BONE FENCE, 2 PAPER SQUADRON, 3 TOY BLOCKS, 4 ICE FLOES, 5 LAVA POOL, 6 LIGHT RINGS, 7 FILM NEGATIVES, 8 FOG SHAFT, 9 NEON STREET, 10 DUSK CONVOY, 11 SHADOW PUPPETS, 12 NEON GRID, 13 BIO INVADER | That scene on its own, with every setting on a button. |
| Show Technical Breakdowns | A tick box, off on a cold boot. Press A on its row to tick or untick it. Ticked, the scenes show the technical overlay: the times, the dials, the check squares and the thumbnails. |

The list has two columns. The left one holds PLAY ALL, scenes 1 to 6 and, at its foot, the tick box; the right one holds scenes 7 to 13. Up and down step through the whole list, left and right jump between the columns, and A or Start runs the entry (on the tick box's row, only A, which ticks and unticks it). The box under the list says, in up to three lines, which PVR trick the picked entry shows and how. Any pad works the menu, the scenes and the result pages. If no button is pressed for ten seconds on this list, the menu starts PLAY ALL: with the tick box ticked it waits at its first caption for A, unticked it plays on by itself. No other screen (the first screen, the games' pages, the Sound Test, the credits) starts it, and the ten seconds start again each time you come back to this list.

PLAY A GAME lists the games on the disc, one line each. Each is a separate program, and none is part of PLAY ALL. Up and down pick one, and A or Start opens its first page: the game's name, what it asks of the player and its buttons in six short lines (`phu_game_info` in `ph_menu.h`, as each game words them). A there turns to the second page, the PVR tricks and library features the game uses, one per line in the menu's "NAME - what it does" style (`phu_game_feat`; a line too wide for the screen goes on over the next row). A on the second page starts the game, Start starts it from either page, and B goes back a page. A game whose file is not on the disc is greyed out and the cursor steps over it.

| Game | What it is | Its folder |
|---|---|---|
| THE PAPER DANCERS | A rail shooter for up to four players | `demo/thepaperdancers/` |
| CONVOY DASH | A road race against the clock for one player | `demo/convoydash/` |
| BIO INVADERS | Defend tissue against an infection, seen down a microscope | `demo/bioinvaders/` |

To come back, pick MAIN MENU in the game: it is on the screen that comes up after Start on the game's title.

SOUND TEST lists every song on the disc by name. Up and down pick one (the list wraps round), and A or Start plays it: what was playing fades out over one second and the picked song rises in, then loops on its own. The song playing is named in cyan under the list, with a bar that fills as the song goes on. B goes back to the first screen, and the menu's own songs come back in, from where they were when the first song was picked.

CREDITS shows who made the code on the disc and under which licence: SH4DER-PVR itself, then every outside project the programs are built with, each notice in full. Up and down scroll it by four lines; a bar at the right shows where you are. B goes back to the first screen.

Every screen of the menu plays a short sound: a tick when the cursor moves, another when an entry is picked, another for B, and its own two for the tick box turned on and off. The sounds play over the music without cutting it.

The menu stands on the disc's title picture, the logo over a beam of light and a grid floor, played as an old video tape plays it (the VHS playback effect, `include/sh4der_vhs.h`): the rows sway by about a pixel, the bottom rows jump, the colours smear a little, faint scratches and white streaks come and go, and about every 13 seconds the tracking slips for under half a second and a torn band rolls up the picture. The menu's words and panels are drawn over it and stay still. Without the picture (a build with `--no-art`, or no room left in video memory for its 640 KB once the scenes have theirs) the menu draws a poster of flat shapes with the title in KallistiOS's minifont instead.

Every word of the menu is in the disc's bold pixel font, the credit line's, except the poster's title and the line under it. `ph_menu.h` holds the menu's text, its buttons and where each thing is drawn, as plain C; `test/ph_menu_test.c` runs it on the host and, with `-ppm <folder>`, draws each screen into a picture.

### Starting a game, and coming back

A game can be started only when all three of these are true:

- The disc holds the game under its own file name, as a plain binary (the ELF through `objcopy -O binary`, as each game's `build.py --stage` makes it).
- That binary carries the suite's mail: the few words through which two programs on one disc hand over to each other (`include/sh4der_suite.h`).
- This program is on the disc as `/cd/MENU.BIN`, also as a plain binary, so the game can come back.

| Game | Its file |
|---|---|
| THE PAPER DANCERS | `/cd/PAPERDAN.BIN` |
| CONVOY DASH | `/cd/CONVOYD.BIN` |
| BIO INVADERS | `/cd/BIOINVAD.BIN` |

The program reads each game's file through once at start-up to check. A game that fails the check is greyed out on the games screen. When every game fails, or `/cd/MENU.BIN` is missing, PLAY A GAME is greyed out. Reading the files adds to a cold boot's time.

When you pick it:

1. A box says it is loading, and the music fades out over one second while the menu stays on screen.
2. The game's binary is read from the disc, which takes a few seconds. The picture holds still meanwhile.
3. This program shuts down and the game starts in its place.

For the game to come back, this program must also be on the disc as `/cd/MENU.BIN`: the game loads that file when it starts and starts it again when you pick MAIN MENU. Back in the menu, the games screen is up with that game picked, and the music carries on from where it stopped, rising from silence. The tick box keeps the setting it had when the game started. If the game's binary cannot be read when you pick it, the box says so and the music carries on.

### Music

The menu's three songs, Tropical SN (`/cd/MUSIC1.ADP`), New Horizon (`/cd/MUSIC2.ADP`) and 6212 For You (`/cd/FORYOU.ADP`), play in turn and loop, from the first song on a cold boot, through the menu, the scenes and the result pages. They stream from the disc through the library's music player (`include/sh4der_music.h`), with nothing to pay for in a frame. Every song is a 44,100 Hz track in the sound chip's own ADPCM format, written by `tools/music_adpcm.py`.

`ph_songs.h` is the one list of the disc's songs: each row is the song's name in the Sound Test, its file at the disc's root, and the file it is copied from. The menu's songs are its first `PHS_MENU_SET` rows, and the build's `--stage` copies every row's file onto the disc, so adding a song is one row there. A disc name is an 8.3 name in capitals. The Paper Dancers opens its two songs as `MUSIC3.ADP` and `TITLE.ADP`, so those two rows keep those names, and this program's third song goes on the disc as `FORYOU.ADP`. When the music cannot play (a file missing, the sound driver not starting), the menu's box says why on the first menu after boot, until a button is pressed, and everything else runs silent.

### Buttons in every scene

| Button | What it does |
|---|---|
| A | In PLAY ALL: goes on to the next caption, and after the last one to the scene's check. In a scene on its own: the scene's own key, as its table below says. |
| B | In a scene on its own: picture only. Hides the name, the caption or keys and, with the tick box on, the panel, the check's squares and the thumbnails, for a clean screenshot. Press again to bring them back. |
| L trigger | With the tick box on, hides or shows the times line. |
| R trigger | Runs the scene's check now and shows its result pages. |
| Start | Back to the menu. |

### Buttons in BONE FENCE

| Button | What it does |
|---|---|
| A | Turns the X-ray on and off. Turning it on sweeps a scan line across the screen and flashes the picture negative once. |
| X | Steps through the variants (below). |
| Y | Steps through the hidden layers: ghost and bones, ghost only, bones only, none. |
| Left, right | Steps the bones' depth compare through all eight modes. LESS is the effect; the others show what each mode does. |
| Up, down | The X-ray range: the bones' depth times 0.5 to 1.5. Above 1 the bones show only when the hen is well behind the fence. |

### The variants of BONE FENCE

| Variant | What you see | Why |
|---|---|---|
| RIGHT ORDER | Bones and ghost only behind the fence. | The ghost and bones are sent before the hen, with depth test LESS and depth write off. |
| MODEL FIRST | Her bones show through her own body everywhere. | The hen is sent before her bones, so the bones pass LESS behind her own front faces. |
| LIFE WALL | A walking skeleton in the open; behind the fence she is a full-colour hen. | The hen is the hidden layer and the bones the solid model. |
| SORTED LIST | Nothing is X-rayed. | The hidden layers are in the translucent list with autosort on, which always uses its own depth compare. |

### Buttons in PAPER SQUADRON

| Button | What it does |
|---|---|
| A | The true outline: each dart's front edges worked out the usual way, in yellow, over what the chip made. |
| X | Off by one: every corner reads its neighbour's pixel, and the darts fall apart. |
| Y | 16 or 8 stored turns. With 8 the darts wobble more between stored views. |
| Left, right | The filter's weight bits, 0 to 5. At 0 the darts snap from one stored view to the next. |
| Up, down | The bits read back, 2 to 6. Fewer bits put the corners on a coarser grid. |

### Buttons in TOY BLOCKS

| Button | What it does |
|---|---|
| A | Where the faces' light comes from: the hidden picture (the effect), the hidden picture filtered (each face runs into the next), or the light worked out on the SH-4, to compare. The first and the last should look the same. |
| X | Each block lit from its own direction: the light no longer agrees with the sun. |
| Y | The sun never moves: its direction is set once at load, in PLAY ALL too. This rounds the angle each block sees it at to 8 steps, then 4, then off: as a block rocks, its top jumps from one brightness to the next. |
| Left, right | The strength, 0.1 to 1. At 0.5 the shadowed sides are half lit; at 1 they are black. |
| Up, down | The lift, 0 to 0.45: raises every face, the darkest included. |

### Buttons in ICE FLOES

| Button | What it does |
|---|---|
| A | Turns the seams on and off. The scene starts with them off: each pixel takes the colour of its nearest point and nothing else, so the floes touch. |
| X | The cones' sides: 16, 6 (a honeycomb), 4 (diamonds and squares), 32, 3. |
| Y | How the points move: EVEN (every cone the same slope), UNEVEN (each cone its own slope, so some floes grow at their neighbours' cost), STOP-MOTION (the points move every eighth frame). |
| Left, right | The fog table: SOFT SEAMS, THIN SEAMS, BANDS (rings of equal distance round every point). |
| Up, down | Up squeezes the cones' depth to 1 .. 0.9999: the depth buffer has too few steps and the borders jag. Down puts it back. |

### Buttons in LAVA POOL

| Button | What it does |
|---|---|
| A | Turns the crust on and off. The crust is the same blobs cut at a lower threshold, 32 under the lava's. |
| X | The palette's curve: SMOOTH, LINEAR (soft blobs that join from further away), SHARP (tight blobs that join only when close), STEPS (edges that jump from ring to ring). |
| Y | The hidden pictures point sampled on screen: their pixels show as steps. |
| Left, right | The threshold, 16 to 240. Low: fat blobs that run into one pool. High: only the hottest cores, apart. |
| Up, down | The blobs' strength, 64 to 255. Near 255 the sums are held at 255 and piled blobs flatten on top. |

### Buttons in LIGHT RINGS

| Button | What it does |
|---|---|
| A | Turns the travelling band on and off. Off, the whole disc shows the waves, fading as one. |
| X | The pattern: RINGS, SPIRAL (the angle added, so the rings turn), STRIPES (bars that scroll), TWO CENTRES (two sets of rings added, with still lines where they cancel). |
| Y | Point sampled with a wave every 3 texels: the waves alias into a shimmer. |
| Left, right | The waves' speed, -4 to 8 waves per second. Below 0 they run inward; at 0 they stand still and only the band moves. |
| Up, down | The contrast, 0.25 to 1. At 1 the bands are hard and the troughs black. |

### Buttons in FILM NEGATIVES

| Button | What it does |
|---|---|
| X | The look: FULL (white, every channel 255 minus the picture), FADE (grey, part way to the negative), RED, GREEN, BLUE (that channel alone inverted), then MASK (a tint times the negative: colour-negative film) once per tint: ORANGE, CYAN, SEPIA. |
| Y | The shape: SCREEN, IRIS (a circle from the middle), WIPE (from the bottom), SEA ONLY (the sea's polygons sent again up to a slanted edge that sweeps across the screen; the boats and the pier in front stay as they are). |
| A | Hold the shape and the fade still (HELD on the top line), or let them move again from where they are. Unheld, the iris, the wipe and the sea's edge open and close, and the fade runs from the picture to its negative and back, once every 6 seconds. |
| Left, right | The fade's share, in steps of 0.125. Holds. |
| Up, down | The opening of the iris, the wipe and the sea's edge, in steps of 0.125. Holds. |

### Buttons in FOG SHAFT

| Button | What it does |
|---|---|
| A | Flashes every dart, whether or not it is in a beam. A dart flashes at most three times per second. |
| X | The curve in the fog table: SMOOTH (no haze near the camera, a smooth rise to the far haze), LAYERS (the same rise in four flat steps: haze in layers, beams cut into slices), RINGS (bands of haze that rush toward the camera as it flies). |
| Y | What the fog does: ALL (the normal look), FLAT (the beams and haze sheets at one fixed alpha, without mode 2: flat slabs of light, as bright near as far), NO TABLE FOG (the canyon without table fog: it ends in a hard edge against the sky). |
| Left, right | The far depth, the distance of the table's first entry: 32, 48, 64, 96, 128, 192 or 256 m. A shorter one brings all the haze closer. |
| Up, down | The flight speed, 0 to 18 m per second in steps of 3. |

### Buttons in NEON STREET

| Button | What it does |
|---|---|
| X | The clamp's grade: CLAMP OFF (no floor, no ceiling), FILM PRINT (no pure black or white, shadows at most 0.65 deep), INDIGO NIGHT (every black indigo), RED SHADOWS (red alone has a floor, so shadows and dark corners turn red), FADED PRINT (milky blacks, dull whites). It fades from one grade to the next over 0.6 seconds. |
| Y | The glows' blend: SCREEN (overlapping glows approach white softly), ADD (the usual way: where they overlap they clip to flat white), ROULETTE (any of the 64 pairs of source and destination factors, picked with left and right). |
| Left, right | The glows' pair of factors, one of 64, named on the second line by its source and destination factor. Switches the glows to ROULETTE. |
| A | A full-screen layer over the street: NONE, BRIGHT (invert, add a grey, invert: the grey is subtracted, and only the neon and the lamps stay) or NEGATIVE (one frame of the invert blend on every second beat). |
| Up, down | The grey that BRIGHT subtracts, 0 to 1 in steps of 0.05. Switches the layer to BRIGHT. |

### Buttons in DUSK CONVOY

| Button | What it does |
|---|---|
| X | The ground's look: HORIZON (grass, sand, then haze), RAINBOW (each level one flat colour with grid lines, so the chip's choice of level shows as bands), WHISPER (each level an unrelated picture: words, a smiley and a heart that show only at their own distance). |
| Y | The filter: BILINEAR (a hard step between levels), TRILINEAR (a second pass blends each level into the next), POINT (one texel of the picked level). |
| A | Turns the headlights on and off. |
| Left, right | The mip bias, 0.25 to 3.75 in steps of 0.25 (1.00 to start). Under 1 the levels are sharper and the bands move away; over 1 they are blurrier and come nearer. |
| Up, down | The beams' shape: SOFT, SLATS, RAYS, RINGS. |

### Buttons in SHADOW PUPPETS

| Button | What it does |
|---|---|
| X | The mode: PUPPETS (each puppet's prisms include: their shadows), CUT-OUT (one box over the street includes, the puppets' prisms exclude), BOX TEST (box A includes; box B, taller and sliding through it, excludes). |
| Y | The glass view: the prisms drawn again as faint see-through glass, blue for inclusion and pink for exclusion, so you can see the shapes doing the marking. |
| A | Hold the glide and the puppets still (HELD on the top line), or let them move again from where they are. |
| Left, right | The shadow's scale, 0 to 1 in steps of 0.125: how much of its colour a marked surface keeps. At 1 the shadows vanish; at 0 they are black. |
| Up, down | The number of puppets, 0 to 3. |

### Buttons in NEON GRID

| Button | What it does |
|---|---|
| X | ONE TEXTURE or TWO TEXTURES. One: each answer is one pixel, 1,024 steps across the range. Two: a second triangle per answer runs U eight times across the same texture and gives the low bits, 8,192 steps. |
| Y | The coarse table's steps: 1,024, 256, 64, 16. With one texture the corners snap to a coarse lattice and the grid wobbles like a pencil sketch; with two, the fine pass puts them back. |
| A | The dolly zoom on or off. On, the lens zooms in while the camera backs away, so the craft keeps its size and the floor and the sun swell behind it. |
| Left, right | Draw the magenta grid from an older read-back: 0, 3, 8 or 15 frames late. The cyan wire stays on this frame, so the grid trails it on the turns. |
| Up, down | The zoom by hand, 1 to 1.8 in steps of 0.1 (HELD on the top line). A starts the dolly zoom again. |

### Buttons in BIO INVADER

| Button | What it does |
|---|---|
| A | Stop the story's clock, or start it again (STOPPED on the top line). Everything holds still, so the hidden pictures can be looked at. |
| X | The look, faded over 1.5 seconds (the fade runs while the clock is stopped too): STAINED (a cream slide, purple membranes and nuclei, lilac white cells, violet germs), FLUORESCENT (a black ground, magenta white cells, green germs, blue nuclei), PHASE (greys, dark nuclei, a bright edge round every cell). |
| Y | What is drawn: everything; TISSUE (the tissue's map alone: no cells, vessel, burn or haze); CELLS (the three blob pictures over a plain ground). |
| Left, right | Jump to the start of the act before or after. Free play loops the eleven acts of the story and leaves out the closing card. |
| Up, down | Move the focus up or down, in steps of 0.05 of depth: the tissue washes out and the drifting cells above it come sharp, or the other way round. |

In PLAY ALL, each caption starts its act, and the story runs on from the act's first picture. When the act ends before A is pressed, the story holds on the act's last picture until A goes on.

## What is on the screen

With the tick box off (the default), a scene shows only three things: its name at the top left, its caption or keys in a box along the bottom, and the credit line. The name is the scene's menu name without its number (LAVA POOL, for example), in the same pixel font as the credit line. The bottom box and the credit line are always there. Every other item below appears only with Show Technical Breakdowns ticked in the menu.

- **Top left, tick box on:** the scene and variant, one line saying what the variant does, the times line, and the scene's dials (BONE FENCE: the bones' compare and range; PAPER SQUADRON: the weight bits, the bits read back, and how far the corners are from the true shape; TOY BLOCKS: the strength, the lift, and how far the hidden picture is from the expected result and from the true light, read back every 30 frames; ICE FLOES: how far the hidden picture is from the expected result, read back every 120 frames at every sixteenth pixel; LAVA POOL: the threshold, the strength, the curve, and how many read-back samples differ from the expected result and how many are too close to the threshold to call; LIGHT RINGS: the pattern, the speed, the contrast, and how far the waves read back every 120 frames are from the expected result, and from it squared; FILM NEGATIVES: the look, the shape, and how many pixels of the hidden picture, read back every 120 frames, differ from the expected result, one check case at a time; FOG SHAFT: the curve, the far depth, the speed, and how many pixels of a mode 2 sheet, read back every 120 frames, are off the table as the chip reads it; NEON STREET: the grade, the glows' blend (with the pair of factors in ROULETTE), the layer and its level, and how many pixels of the hidden picture, read back every 120 frames, differ from the expected result, one check case at a time; DUSK CONVOY: the look, the filter, the mip bias, the beams' shape, and one check case read back every two seconds with every fourth row compared: PASS or FAIL against the expected result, and how many pixels are off; SHADOW PUPPETS: the mode, the scale, the puppets, and the box test read back every 120 frames: how many pixels differ from the manual's words and from its formula, and which of them the console follows (WORDS, FORMULA, OTHER or NEITHER); NEON GRID: one or two textures, the coarse table's steps, how many frames late the grid is drawn, the zoom, and how far the read-back corners are from the SH-4's own divide, the worst of the last 60 frames; BIO INVADER: the act and its name, the look, what is drawn, one line saying which trick the act shows, the focal depth, and how many samples of the cells' bodies differ from the expected result and how many are too close to the threshold to call. Every 120 frames one band of 16 rows of the bodies' picture is read back, a different band each time, and every fourth pixel of it is measured).
- **The times line (tick box on):** `SH-4` is the frame time less the wait for the chip, `PVR` is the chip's render time from KallistiOS's statistics, `DMA` is the copy time of the read-back (`--` when the scene has none), and `TA` lists the chip's error events by kind with their counts, or says `ok`. The letters: I the render's sort cache filled, S a render stopped at a strip buffer switch, P the vertex buffer full, O the bin pool full, E an input error, F the input queue full. Averaged over eight frames.
- **Top right in PAPER SQUADRON:** the hidden picture, three times its size, in amber. Each pixel is one corner of one dart.
- **Top right in TOY BLOCKS:** the used part of the hidden picture, six times its size, in amber. Each row is four blocks; each dot is one face's light (five upper faces, then the bottom).
- **Top right in ICE FLOES:** the whole hidden picture, half its size: the cells and seams before they are laid on the floor.
- **Top right in LAVA POOL:** the two hidden pictures, half their size, as the pool shows them: the crust, and the lava over it.
- **Top right in LIGHT RINGS:** the whole pattern texture, flat, at full strength and at the clock's own number: what the chip makes of the texture before any band or fade.
- **Top right in FILM NEGATIVES:** the check's 32 coloured cells, with the current look over their right half: the left half is what goes in, the right half what the chip makes of it.
- **Top right in FOG SHAFT:** the fog table as a graph, in the haze colour: near on the left, far on the right, the height of each column the table's value.
- **Top right in NEON STREET:** three bands of the same grey ramp, from black to white: as drawn, through the clamp, and under a black shadow through the clamp, all with the grade on screen. The second band shows the floor and the ceiling; the third how deep a shadow can get and what tint it takes.
- **Top right in DUSK CONVOY:** nine squares, one per mip level from 0 (the full size, top left) to 8 (1 x 1, bottom right), each drawn so the chip picks that level for itself: what the ground shows at each distance. Under them, the beam's table, flat, with the lamp at the bottom.
- **Top right in SHADOW PUPPETS:** the box test's hidden picture, half its size: a white floor, box A's shadow and box B as the console combines it, read back every 120 frames.
- **Top right in NEON GRID:** the hidden picture, three times its size: coarse x and y on the left, the fine pass's x and y on the right (black with one texture). Each pixel is one corner's answer; its colour is the answer's bits.
- **Top right in BIO INVADER:** two of the hidden pictures, 96 pixels per side: the tissue's map as the cones and the fog table drew it, and below it the cells' bodies, blended by their alpha bit.
- **Lower left, tick box on:** the real frame time, picture to picture by the console's clock: `FRAME` is the mean of the last 8 frames and `worst` the longest of them. 16.7 ms is a picture every 60th of a second.
- **The read-backs between checks** (the "read back every 120 frames" figures above) run only with the tick box on. Each one holds its frame up for a hidden picture and a download, so with the tick box off no frame waits for one.
- **Three squares** after a check: green when that case matched the expected result, red when it did not.
- **Bottom centre, on every screen** (the menu, every scene with or without its overlay, and the result pages): the credit line, SH4DER-PVR by Jilted Valkyrie (2026), in a small pixel font of its own with a dark outline (`ph_credit.h`). It is not drawn into the hidden pictures the checks read back.
- **Bottom box:** in PLAY ALL with the tick box ticked, the caption, two lines, with "(A Continue)" at the bottom right. The scene keeps running behind the box until A goes on. In a scene on its own, the scene's keys and the buttons for picture only, the check and the menu.

## The checks

**BONE FENCE.** The same frame is drawn again with one flat colour for each pass (ground green, fence red, ghost blue, bones white, hen yellow, sky and background black), read back from the screen at every other pixel, and compared with the expected result worked out on the SH-4 (`sh4der_xray_tri`, drawing the same projected polygons in the same order with the same depth rules). Three cases are checked: the hen behind the fence, in the open, and stopped while she turns. A sample that differs and lies more than one sample from an edge between two colours counts as wrong; the samples next to an edge belong to the chip's own fill rule and are counted apart. A pass is 0 wrong.

**PAPER SQUADRON.** The hidden picture is read back by DMA and compared, pixel by pixel, with the chip's filter worked out on the SH-4 (`sh4der_bakeview_pixel`: 5-bit weights, each blend cut down by a shift). Three cases: two moments with 16 stored turns and one with 8. A pixel whose 6 green bits differ counts as wrong; a pass is 0 wrong. The page also gives the first wrong pixel, how many are one code apart, and how far the corners land from the true shape.

**TOY BLOCKS.** The hidden picture is read back by DMA and compared with the bump unit's level worked out on the SH-4 (`sh4der_bumplit_level`, a true cosine). Three cases: half-lit at 3 s, full strength at 8.5 s, and a lift with each block lit its own way at 12 s. The chip's curve is close to a true cosine but not equal to it, so a pixel more than 3 green codes (of 63) from the expected value counts as wrong; a pass is 0 wrong. The page also gives the largest difference, and the worst difference from the light worked out on the SH-4 (large in the third case, on purpose).

**ICE FLOES.** The hidden picture is read back by DMA and compared, at every other pixel, with the expected result worked out on the SH-4 (`sh4der_cells_nearest`: the nearest point under each cone's polygon distance, with the copies across the edges, and `sh4der_cells_fog_at`: the fog table read as the chip reads it). Three cases: at 3 s each cell's colour holds its point's number, with no seams; at 9 s white cells with black seams from the fog table; at 21 s six-sided uneven cones, numbered. Pixels within 1.5 pixels of a border between cells belong to the chip's fill rule and are left out. A pixel more than 2 green codes (of 63) from the expected value counts as wrong, the red difference counted twice; a pass is 0 wrong.

**LAVA POOL.** The lava's hidden picture is read back by DMA and its alpha bit compared, at every other pixel, with the expected result worked out on the SH-4 (`sh4der_blobs_sum`: each blob's texture filtered in floats, times its strength, summed and held at 255). Three cases: the lava at threshold 128 with the smooth curve at 3 s, the crust's threshold of 96 at the same moment, and threshold 128 with the stepped curve and strength 230 at 27 s. A pixel whose sum is within 2 levels, plus one for each blob over it, of the threshold is too close to call and left out (the chip's adds can round a level either way). A pixel whose bit differs counts as wrong; a pass is 0 wrong.

**LIGHT RINGS.** One texel row of the pattern, through its middle, is drawn 1 : 1 and point sampled into a 128 x 32 hidden picture, one picture row for each of 32 values of the number (0, 8 .. 248), read back by DMA, and every pixel's green compared with the expected result worked out on the SH-4 (`sh4der_ripple_level`: white times K1 + K3 cos S cos(R - Q), a true cosine). Three cases: rings at contrast 0.5; two centres at 0.5, whose wave strength sits in the elevation byte; a spiral at contrast 1, whose troughs are held at 0. The chip's curve is close to a true cosine but not equal to it, so a pixel more than 2 green codes (of 63) from the expected value counts as wrong; a pass is 0 wrong. The page also gives the largest difference from the expected value, and from it squared: the colour the hidden picture would hold if the texture's colour were the level too, not white.

**FILM NEGATIVES.** 32 flat cells of known colours (black, white, the three primaries, mid grey on each side of half way, and random colours) are drawn into a 256 x 256 hidden picture, a layer is drawn over them, the picture is read back by DMA, and every pixel is compared with the expected result worked out on the SH-4 (`sh4der_negative_rgb`: the chip's 8-bit blend, a factor of 255 counted as 256, each product shifted down 8 bits, the sum held at 255; then `sh4der_negative_565`, the frame's pack with dithering off). Three cases: the full negative over the whole picture; three bands of the fade at 0.25, 0.5 and 0.75; the orange mask over the left half and red alone over the right. The cells' edges sit a quarter pixel past a whole pixel, so no pixel's sample lands on an edge. Any pixel that differs at all counts as wrong; a pass is 0 wrong. The page gives the first wrong pixel, with the value expected and the value read.

**FOG SHAFT.** A sheet in fog mode 2 is drawn into a 128 x 256 hidden picture in 32 strips of 8 rows, each strip at its own depth, so that from the top row to the bottom the depth runs over nearly eight halvings of the distance and through most of the table. The left half is blended over black and the right half added over blue. The picture is read back by DMA and each pixel's green is compared with the expected result worked out on the SH-4 (`sh4der_fogcurve_entry` for the pixel's place in the table and `sh4der_fogcurve_at_entry` for the value there: the pair of table entries round the pixel's 1/w, interpolated as the chip does, then `sh4der_fogcurve_mode2` for the blend and `sh4der_fogcurve_565` for the frame's pack with dithering off), allowing a quarter of a table entry either side. Three cases: the layered curve at the far depth 128 m; the smooth curve at the far depth 64 m; and a quad in per-vertex fog whose offset alpha runs from 0 at the top to 255 at the bottom, toward white over black and over blue (`sh4der_fogcurve_vertex_mix`). A pixel more than 2 green codes (of 63) from the expected value counts as wrong; a pass is 0 wrong. The page also gives the average signed difference, in codes, and the first wrong pixel with the value expected and the value read.

**NEON STREET.** Flat cells of known colours are drawn into a 256 x 256 hidden picture with dithering off, read back by DMA, and every pixel is compared with the expected result worked out on the SH-4 (`sh4der_clampblend_clamp`, `sh4der_clampblend_pixel`: the chip's 8-bit blend, a factor of 255 counted as 256, a factor and its inverse adding to 256, each product shifted down 8 bits, the sum held at 255; then `sh4der_clampblend_565`, the frame's pack). The clamp's registers are set to a check floor of 0x00301848 and a ceiling of 0xa0c8e8b0 for those renders and put back after them. Three cases: CLAMP, a ramp of 32 greys in three bands (as drawn, through the clamp, and under a black shadow of alpha 1 through the clamp, whose depth the alpha ceiling limits); SCREEN, 16 colours under 16 screen-blended colours; SUBTRACT, 32 colours through invert, add 0x6080a0, invert, which must leave max(d - s, 0) in each channel. The cells' edges sit a quarter pixel past a whole pixel, so no pixel's sample lands on an edge. Any pixel that differs at all counts as wrong; a pass is 0 wrong. The page gives the first wrong pixel, with the value expected and the value read, and how many glows were too small to send.

**DUSK CONVOY.** One case at a time is drawn into a 256 x 128 hidden picture, point sampled, read back by DMA and compared, every pixel, with the expected result worked out on the SH-4. Two cases are a floor seen in perspective under the rainbow texture (each level its own colour): straight at a mip bias of 1.00, and with its texture turned 30 degrees at 0.50. Each pixel's level is read from its colour and compared with the chip's rule for the level: how fast u and v change, measured once per polygon at the screen's corner, scaled by the pixel's depth squared, each step cut to 8 significant bits. Pixels within 3 steps of a level's edge are too close to call and are left out. A level passes with at most 2 % of its pixels wrong, since the rule was not measured by us. The third case is the slatted beam's table drawn through a beam in perspective: each pixel against the table at its place, either side allowed where the place is within a quarter of a texel of a step in the table; a pass is 0 wrong. Between checks, one case is read back every two seconds, every fourth row compared, and the dials line gives the result.

**SHADOW PUPPETS.** A white floor fills a 256 x 256 hidden picture, drawn as one square whose corners carry the floor's depth, so it is the floor plane exactly. Box A, an inclusion volume, and box B over it are sent in the opaque modifier list with the cheap shadow's scale at 0.5, and the picture is read back by DMA. Each pixel is classed lit (white) or dark (grey), and compared with the flag worked out on the SH-4 for each way of reading the manual (`sh4der_modbox_sample`, `sh4der_modbox_apply`): its words (an exclusion volume makes its inside lit), its formula (where the volume covers the screen, dark only inside it), the volume ignored, or the volume acting as an inclusion one. A pixel whose neighbours differ from it is left out, so no sample lands on an edge. Three cases: box A alone; box A then box B as an exclusion volume; both as inclusion volumes. The first and last have one right answer and pass at 0 wrong; the middle one passes when one reading has 0 wrong, and the page names it. The page also gives the shadow's grey as read, and any download or target scene that failed. With no bins for the opaque modifier list the page says NOT CHECKED.

**NEON GRID.** The grid's 256 corners are divided by the chip at a fixed moment, the hidden picture is read back by DMA, and each corner's place is compared with the SH-4's own divide (x / z and y / z worked out in full). Three cases: one texture at 3 s, where a corner may be up to 1 pixel off; two textures at 3 s, 0.2 pixels; two textures with the coarse table at 16 steps and the zoom at 1.6, at 11 s, 0.2 pixels. A case passes when every corner is within its allowance and the read-back and the hidden picture's scene both worked. The page also counts every pixel against the texel an exact interpolation would pick (worked out on the SH-4 with `sh4der_quaddiv_u` and `sh4der_quaddiv_code`): exact, one step off, or more, and gives the mean distance.

**BIO INVADER.** The story is set to a fixed moment, the hidden pictures are drawn twice, read back by DMA and compared with the expected result worked out on the SH-4 at every other pixel. Three cases: the tissue's map at 20 s with every cone in its own colour and no fog, where each pixel must name the cone that is nearest by the cone's polygon distance, exactly; the same map with white cones in black fog, where the membranes and nuclei must be within 2 green codes (of 63) of the fog table read as the chip reads it; the cells' bodies at 46 s, where each pixel's alpha bit must equal the blobs' sum against the threshold (each blob's texture filtered in floats, times its strength, summed and held at 255). Pixels within 1.5 of a border between cones are too close to call, and so are sums within 2 levels, plus one per blob, of the threshold; the page counts them in its "close" column and leaves them out. A case passes with 0 wrong, with its download done and none of its target scenes refused.

The result pages give each scene's counts, then the chip's error events by kind and by when they arrived: inside scene begin, while the lists were sent, inside scene finish, or while the program waited, with the number of scenes begun. A and B turn the pages, Start on the last page plays everything again, and X goes back to the menu.

## Building

```sh
python demo/pvrhacks/build.py --tag <new tag> --out <folder>
```

Run it in an MSYS2 MINGW64 shell with KallistiOS's `environ.sh` sourced and `LC_ALL=C`. It runs the host checks first (`test/xray_test.c`, `test/boxfig_test.c`, `test/bakeview_test.c`, `test/bumplit_test.c`, `test/cells_test.c`, `test/blobs_test.c`, `test/ripple_test.c`, `test/negative_test.c`, `test/fogcurve_test.c`, `test/clampblend_test.c`, `test/mipmask_test.c`, `test/modbox_test.c`, `test/quaddiv_test.c`, `demo/pvrhacks/test/ph_scene_test.c`, `demo/pvrhacks/test/ph_craft_test.c`, `demo/pvrhacks/test/ph_blocks_test.c`, `demo/pvrhacks/test/ph_cells_test.c`, `demo/pvrhacks/test/ph_lava_test.c`, `demo/pvrhacks/test/ph_rain_test.c`, `demo/pvrhacks/test/ph_neg_test.c`, `demo/pvrhacks/test/ph_fog_test.c`, `demo/pvrhacks/test/ph_clamp_test.c`, `demo/pvrhacks/test/ph_mip_test.c`, `demo/pvrhacks/test/ph_box_test.c`, `demo/pvrhacks/test/ph_div_test.c`, `demo/pvrhacks/test/ph_bio_test.c`, `demo/pvrhacks/test/ph_credit_test.c`, `demo/pvrhacks/test/ph_menu_test.c` and `test/vhs_test.c`), then makes the title picture, then builds `sh4der-pvrhacks-<tag>.elf`, and refuses an ELF that is already there. `--host-only` stops after the host checks and needs no KallistiOS.

The title picture is made from the two pictures in `art/` by `tools/title_art.py`: the background scaled to the screen, the logo cut from its flat background and laid on its top, then given 24 mirrored columns each side and squeezed back to 640 texels (the tape look draws the picture 24 pixels past each side edge), packed as RGB565 into `<out>/ph_title_art-<tag>.c` and compiled in. The tool needs Pillow and numpy; when the Python that runs the build has neither, name one that does with `--art-python <python>`. `--no-art` builds without the picture.

The songs and the menu's sounds go into a folder for the disc with

```sh
python demo/pvrhacks/build.py --stage <folder>
```

which builds nothing. It copies every song of `ph_songs.h` to `<folder>/<disc name>`, and `sfx/*.wav` (not the files whose name starts with `_`, such as `_preview_all.wav`, which plays every sound in turn for listening) to `<folder>/PHSFX/` in capitals. A file already in the folder with the same bytes is kept; one with other bytes is refused. It prints the folder's size against a 650 MB CD and fails when it is larger. Make the disc from the ELF and the folder with mkdcdisc:

```sh
mkdcdisc -e sh4der-pvrhacks-<tag>.elf -o pvrhacks-<tag>.cdi -N -n "PVR HACKS" -d <folder>
```

Without the folder the disc has the scenes only. The disc's root holds:

| File | What it is |
|---|---|
| The songs of `ph_songs.h` (`MUSIC1.ADP`, `MUSIC2.ADP`, `FORYOU.ADP` and the Sound Test's others) | From `--stage`. |
| `PHSFX/TICK.WAV`, `SELECT.WAV`, `CANCEL.WAV`, `TICK_ON.WAV`, `TICK_OFF.WAV` | The menu's sounds, from `--stage`. A missing one is silent. |
| `MENU.BIN` | This program as a plain binary (`sh-elf-objcopy -R .stack -O binary`), so a game can come back. |
| `PAPERDAN.BIN` | The game as a plain binary, with its own files (its song, its title song and its `SFX` folder): `demo/thepaperdancers/README.md`. |
| `CONVOYD.BIN` | Convoy Dash as a plain binary, with its own files (`CVDASH.ADP`, its `CVSFX` folder): `demo/convoydash/README.md`. |
| `BIOINVAD.BIN` | Bio Invaders as a plain binary, with its own files (`BITITLE.ADP`, `BILOOP.ADP`, `BITITLE.TEX`, `BIART.TEX`, its `BISFX` folder): `demo/bioinvaders/README.md`. |

`demo/pvrhacks/test/ph_scene_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_craft_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_blocks_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_cells_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_lava_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_rain_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_neg_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_fog_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_clamp_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_mip_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_box_test.c -ppm <folder>`, `demo/pvrhacks/test/ph_div_test.c -ppm <folder>` and `demo/pvrhacks/test/ph_bio_test.c -ppm <folder>` write their scene at a few moments as 640 × 480 pictures from the expected result: a preview with no console. NEON GRID's preview also writes the expected hidden picture, three times its size, as `phd_target.ppm`; BIO INVADER's writes 17 screens (15 moments of the story in the stained look, one in fluorescence, one in phase contrast) and the tissue's hidden picture at each, `phi_<time>_<look>.ppm` and `phi_cells_<time>_<look>.ppm`.

## Files

| File | What it is |
|---|---|
| `pvrhacks.c` | The Dreamcast program's frame: the title, the menu, PLAY ALL, the overlay, the clock, the error counts, the result pages, the music, the Sound Test's playing, the menu's sounds and the start of the game. |
| `ph_frame.h` | What a scene file fills in (`ph_scene_t`), the frame calls it may use, and the shared flag for the technical breakdowns (`ph_tech`). |
| `ph_common.h` | The screen constants and colour helpers the scenes share. |
| `ph_s1.c` | BONE FENCE on the Dreamcast: its headers, frame, buttons and check. |
| `ph_scene.h` | BONE FENCE as plain C: the hen and her bones, the walk, the fence, the sky, the camera, the order of the passes and the expected picture. |
| `ph_s2.c` | PAPER SQUADRON on the Dreamcast: the key textures, the hidden picture's pass, the read-back, its buttons and check. |
| `ph_craft.h` | PAPER SQUADRON as plain C: the dart, the formation, the camera, the floor and sky, the row quads, the expected hidden picture and the route to the screen. |
| `ph_s3.c` | TOY BLOCKS on the Dreamcast: the bump texture, the hidden picture's pass, the read-back, its buttons and check. |
| `ph_blocks.h` | TOY BLOCKS as plain C: the blocks' hops, the belt, the ground and sky, the camera, the light words, the expected hidden picture and the true light. |
| `ph_s4.c` | ICE FLOES on the Dreamcast: the cones' pass, the fog table, the read-back, its buttons and check. |
| `ph_cells.h` | ICE FLOES as plain C: the points' drift, the cones, the fog tables, the floor, sky and bergs, the camera and the expected hidden picture. |
| `ph_s5.c` | LAVA POOL on the Dreamcast: the blob texture and palette, the two hidden pictures' passes with their thresholds (one per frame, in turn), the read-back, its buttons and check. |
| `ph_lava.h` | LAVA POOL as plain C: the blobs' drift and swell, the camera, the crater, the plain and sky, the pool's quads and the expected hidden pictures. |
| `ph_s6.c` | LIGHT RINGS on the Dreamcast: the pattern textures and the ice, the rings' headers, the check's hidden picture and read-back, its buttons and check. |
| `ph_rain.h` | LIGHT RINGS as plain C: the ice texture, the drops and their discs, the streaks, the camera, the floor, sky and pines, and the expected result of the check. |
| `ph_s7.c` | FILM NEGATIVES on the Dreamcast: the layer's headers, the shapes, the check's hidden picture and read-back, its buttons and check. |
| `ph_neg.h` | FILM NEGATIVES as plain C: the sea, the pier, the boats, the sky, hills and sun, the camera, the shapes' sizes, the check's cells and their expected colours. |
| `ph_s8.c` | FOG SHAFT on the Dreamcast: the fog table and its loads while the chip is idle, the headers for table fog, fog mode 2 and per-vertex fog, the table's graph, the check's hidden picture and read-back, its buttons and check. |
| `ph_fog.h` | FOG SHAFT as plain C: the canyon, its rim and notches, the sunbeams, the haze sheets, the darts and their flashes, the sky, the camera, the table's graph and the expected result of the check. |
| `ph_s9.c` | NEON STREET on the Dreamcast: the street's headers with and without the clamp, the clamp's registers and their fade between grades, the shadows, the glows, the layers, the ramp shown top right, the check's hidden picture and read-back, its buttons and check. |
| `ph_clamp.h` | NEON STREET as plain C: the street, the buildings, signs and lamps, the cars and their shadows, the sky, the camera on rails, the screen glows, the grades, and the check's cells and their expected colours. |
| `ph_s10.c` | DUSK CONVOY on the Dreamcast: the ground's textures and headers (one picture slot reloaded when the look changes, and the rainbow), the beam tables, the level ladder, the check's hidden picture and read-back, its buttons and check. |
| `ph_mip.h` | DUSK CONVOY as plain C: the ground's three pictures level by level, the camera, the floor, posts and sky, the craft and their beams, the check's quads and the expected level and texel of every pixel. |
| `ph_s11.c` | SHADOW PUPPETS on the Dreamcast: the receivers' and volumes' headers, the frame, the shadow scale, the check's hidden picture and read-back, its buttons and check. |
| `ph_box.h` | SHADOW PUPPETS as plain C: the street and its blocks, the camera, the light, the puppets and their pieces, the prisms of each mode, the glass view, and the check's boxes and expected flags. |
| `ph_s12.c` | NEON GRID on the Dreamcast: the function texture, the divide's headers, the hidden picture's pass and read-back, the screen's passes, its buttons and check. |
| `ph_div.h` | NEON GRID as plain C: the camera on its rail with the dolly zoom, the grid's corners and their divides, the sky, sun, mountains and stars, the craft, the lines, and the expected result of the check. |
| `ph_s13.c` | BIO INVADER on the Dreamcast: the four hidden pictures' passes (the cones with the seam table, three blob targets with their thresholds), the burn's palette and the two fog tables loaded between renders, the screen's passes, the read-back, its buttons and check. |
| `ph_bio.h` | BIO INVADER as plain C: the story (the germs' family tree, the white cells' and the macrophage's paths, the camera), the three looks, the tissue's cones, the blobs, the vessel, the crack, the burn and its palette, the rings, the haze, the eyepiece, the two fog tables and the expected result of the check. |
| `ph_menu.h` | The menu as plain C: its four screens, every entry's text, what each button does and which sound it plays, and the list of rectangles and words each screen draws. The Dreamcast sends that list; `test/ph_menu_test.c` checks the menu on the host and draws each screen into a picture. |
| `ph_credits.h` | The CREDITS screen's lines, written by `tools/ph_credits.py`: do not edit it. |
| `ph_qr.h` | The QR code beside the first screen's choices, one row of modules per 64-bit word, written by `tools/qr_rows.c` (version 3, level L). |
| `ph_songs.h` | The disc's songs: each one's name in the Sound Test, its file on the disc and the file it is copied from. The menu plays the first `PHS_MENU_SET` in turn. |
| `music/` | This program's songs as `.adp` tracks, and the recordings they were made from. |
| `sfx/` | The menu's sounds (`tick.wav`, `select.wav`, `cancel.wav`, `tick_on.wav`, `tick_off.wav`), and `_preview_all.wav`, all of them in turn for listening, which is not put on the disc. Their volumes are in `pvrhacks.c` (`sfx_kind`). |
| `art/` | The title picture's two sources, kept as they are: the background (`pvr-hacks-art.png`) and the logo on a flat background (`pvr-hacks-title.png`). |
| `tools/ph_credits.py` | Writes `ph_credits.h` from `tools/make_credits.py`'s disc credits and the notices only this disc needs (NTSCRT, the QR generator, skmp), each read from its own file and wrapped to the menu's pixel font. `--kos <KallistiOS tree>`; `--check` writes nothing and fails when the header differs. It refuses to overwrite: give a new `--out` and swap it in. |
| `tools/title_art.py` | Makes the title picture from `art/` at build time (Pillow and numpy). `--preview <file>.png` also writes it as the screen shows it. |
| `ph_credit.h` | The pixel font: the credit line at the bottom of every screen (drawn once into a 4 KB texture and shown as one quad per frame; the result pages get the same letters in the frame buffer) and the scene names at the top left (one texture, a row a name). `test/ph_credit_test.c` checks it on the host. |
| `test/ph_scene_test.c`, `test/ph_craft_test.c`, `test/ph_blocks_test.c`, `test/ph_cells_test.c`, `test/ph_lava_test.c`, `test/ph_rain_test.c`, `test/ph_neg_test.c`, `test/ph_fog_test.c`, `test/ph_clamp_test.c`, `test/ph_mip_test.c`, `test/ph_box_test.c`, `test/ph_div_test.c`, `test/ph_bio_test.c` | The host checks of the thirteen scenes and their preview pictures. |
| `build.py` | The build. |
| `CREDITS.md` | The credits. |
