---
title: "Bio Invader: the look"
tags: [research, showcase, voronoi, metaballs, palette, fog, look]
updated: 2026-12-07
sources: [wiki/research/pvr-fixed-function-hacks.md, wiki/research/pvr-vertex-work.md, wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-bus-dma.md]
---
# Bio Invader: the look

**What you will learn:** what white blood cells hunting bacteria really look like, at the scale of a microscope, and how to get each part of that look out of the PVR tricks of the showcase disc: the cell map from the depth test (Voronoi), the metaballs, the palette burn, the light rings (drawn by the bump unit) and the fog-mode-2 haze.
**For:** whoever builds the Bio Invader scene, and whoever writes its script. Research, not a recipe that has run. Every cost is an ESTIMATE unless a ledger row is named.

The scene recipes these build on are in [PVR fixed-function hacks](pvr-fixed-function-hacks.md), "Showcase disc: scene recipes" (scenes 4 to 8 above all). The biology here is textbook level.

## The real thing, for an artist

### Sizes

| Thing | Size | On a 640-pixel-wide view 100 micrometres across |
|---|---|---|
| Red blood cell | a disc about 7 to 8 micrometres across, 2 thick, dimpled in the middle on both faces | about 48 px |
| Neutrophil (the fast hunter) | about 10 to 15 micrometres when round, measured on blood smears | about 64 to 96 px |
| Macrophage (the big eater) | about 15 to 20 micrometres, larger when spread out | about 96 to 130 px |
| Rod bacterium | about 2 by 0.5 to 1 micrometre | a capsule of about 13 by 5 px |
| Round bacterium (coccus) | about 1 micrometre | about 6 px |
| Capillary | about 5 to 10 micrometres wide, just wide enough for red cells in single file | 30 to 60 px |
| Post-capillary venule (the smallest vein, just after the capillaries) | a few times wider than a capillary | wide enough for a white cell to roll along its wall |

A view about 100 micrometres across holds a few white cells, a few dozen bacteria and a capillary at the edge. Bacteria are small specks next to the hunters, which is most of the drama.

### How they move

- **A neutrophil crawls** through tissue at about 5 to 10 micrometres a minute in most studies of living animals. Some report 10 to 20, usually when the cells swarm or chase. So it moves somewhere between half its length and a bit more than its length every minute, faster on a hunt. Its front is a thin, ruffled, fan-shaped sheet that spreads over the surface. Its back is a narrow tail that drags and lets go. It changes direction by growing a new front on the side toward the target, so it turns smoothly, like a slug, never like a car.
- **It follows a smell.** Bacteria and damaged tissue release chemicals, and the cell crawls up the gradient. In time-lapse a neutrophil chasing a bacterium among red cells looks like a dog after a ball: it overshoots, swings round and keeps after it as the bacterium is jostled away.
- **It squeezes.** To leave the blood, a white cell rolls along the wall of a post-capillary venule (not a capillary, where the red cells pass), sticks, flattens, and pushes through a gap between the wall's cells, pinching to a waist as narrow as a few micrometres and swelling out on the other side. It squeezes between tissue cells the same way.
- **A macrophage** is slower, a micrometre or two a minute. It pushes out pseudopods and takes a bacterium in where it touches it. Long arms that reel a bacterium in are artistic licence: they read well on screen, but that is not how it happens.
- **Bacteria** without a motor only jiggle on the spot from being knocked by water molecules (Brownian motion), a visible shiver at 1 micrometre. Swimming bacteria dart in straight runs and tumble to a new direction. They split in two by pinching in the middle, every 20 to 30 minutes in good conditions, so a time-lapse shows small colonies swelling: one bacterium becomes about 4,000 in four hours at 20 minutes a split, or about 250 at 30.
- **Red cells** in a capillary move in single file, bend into bell shapes as they squeeze, and tumble where the vessel is wider. At this scale they pass fast, a fraction of a millimetre a second, while everything in the tissue crawls.

### Engulfing (phagocytosis)

1. The white cell touches the bacterium and sticks.
2. Its edge rises round the bacterium as a cup, then as two arms.
3. The arms meet on the far side and fuse: the bacterium is now inside, in a bubble (a phagosome). For a bacterium this takes from seconds to a few minutes; "about a minute" is a fair number to animate with.
4. Afterwards the bacterium is a dark or bright speck inside the cell. Granules in the cell empty into the bubble, the speck fades as it is digested, and the cell rounds up for a while. Real digestion takes minutes to hours; a fade over a few seconds is licence.
5. Most neutrophils die after a day or two in tissue by a normal self-destruct programme. Dead neutrophils and debris are pus. Some cast out a sticky web of their own DNA that traps bacteria, which looks like threads and smears; that is one way they end, not the rule. A hunter that dies after eating many is a simplification the scene may keep.

### Tissue, fluid and depth

- **Cells packed side by side** in a layer (an epithelium) look from above like a mosaic of polygons with thin dark borders. This is a Voronoi pattern almost exactly.
- **Connective tissue** is loose: wavy fibre bundles in a clear jelly, with spaces a white cell can crawl through.
- **Depth:** a microscope's sharp layer is only a few micrometres deep. Layers above and below are soft, low in contrast, and washed toward the background colour. That is a haze by depth, which fog mode 2 gives.
- **Membranes** are seen as outlines. Under phase contrast, every cell has a dark edge with a bright halo just outside it. Under differential interference contrast, cells look embossed, lit from one side.

### Colours

| Source | What it looks like |
|---|---|
| Stained blood smear | A pale cream background. Red cells salmon pink, paler in the middle. White cell nuclei deep purple-blue, a neutrophil's nucleus in 3 to 5 joined lobes. Cytoplasm pale lilac with fine granules |
| Gram-stained bacteria | Violet-purple for one large group, pink-red for the other |
| Stained tissue section | Nuclei blue-purple, cytoplasm and fibres pink, red cells bright red |
| Fluorescence | A black background with glowing colours: green, red or magenta markers, blue nuclei |
| Phase contrast | Grey, cells with dark edges and bright halos |
| Electron micrograph | Grey relief, often coloured by hand afterwards: warm cells, contrasting bacteria |

What an artist would pick on purpose:
- **Stain palette:** cream ground, salmon red cells, lilac hunters with purple lobed nuclei, violet bacteria. Readable and true.
- **Fluorescence palette:** black ground, magenta hunters, acid-green bacteria, blue nuclei, a soft glow on everything. The most striking.
- **Phase palette:** grey ground, dark outlines, white halos. Austere, like an old documentary.

## From each look to a trick

### The infection front: the cell map, two teams

**What it shows:** each point of the tissue belongs to whatever is nearest: a white cell or a bacterium. Ground the hunters own is clear tissue. Ground the bacteria own is infected. The border between them is the infection front, and it moves as the hunters advance and the bacteria multiply.

**Recipe** (scene 4):
1. A 256 × 256 RGB565 render target for the picture, a cone for each site: white cells and bacteria are both sites. Each cone's colour is its team's ground colour: clear tissue under hunters, inflamed tissue under bacteria.
2. The colour also carries the site's identity, for the logic: red's 5 bits hold the team and a flag, green's 6 bits the site's number (up to 64 sites). One pass gives the owner of every pixel. The display uses the same colours, through a small palette-free mapping: draw the target on the floor with `PVR_TXRENV_MODULATE` and a team tint, or keep a second, display-only target if the ID colours clash with the look.
3. Seams by table fog, as scene 4: thin dark borders between owners, which read as cell membranes.
4. Hunters reach further than bacteria: give their cones a gentler slope (a lower rim 1/w is a slower fall), so a hunter claims more ground. The front then bulges round each hunter.
5. For the logic, read back a separate 128 × 128 version every fourth frame (32 KB) and count pixels by team: the share of infected ground is the scene's state.

**Two teams, one pass or two:** one pass is enough when only "who is nearest" matters, because the cone colour carries the team. Two passes (one target with only the hunters' cones, one with only the bacteria's) give each pixel both distances. Then the gap between them marks a contested band along the front, which can glow. That doubles the render and the read-back.

**Looks:**
1. **The stained front (pick this one).** Cream clear tissue with pale lilac seams; bacteria ground in pink going to deep red, like inflamed skin. The front is a ragged line where the colours meet.
2. **Fluorescent front.** Black ground; the hunters' cells glow faint magenta, the infected cells acid green. The front is where green meets magenta.
3. **Wild: the board game.** Hard flat colours, a seam of 3 pixels, the cone sides at 6 so the cells are hexagon-like: the infection front becomes a territory map.

**Dials:** cone sides (round to hexagonal cells), each team's slope (who claims more), the read-back lag (the logic sees the front a few frames late, so the front visibly overshoots), seam width.

### Cells, crawling and engulfing: metaballs

**What it shows:** soft, blobby cells that stretch toward a target, pinch through gaps, and close round a bacterium.

**Recipe** (scene 5):
1. **A white cell is five to seven blobs:** a large body blob, a front blob that leads toward the target, a tail blob that trails, and two or three pseudopod blobs that reach out. The front blob sits ahead of the body in the direction of the smell; the body follows it with a lag, the tail follows the body. The cell stretches when it moves fast and rounds up when it stops.
2. **Engulfing:** when the front blob touches a bacterium, two pseudopod blobs swing round it on arcs from either side and meet behind it over about a second. The threshold merges them into one outline: the cup closes by itself, because metaballs merge.
3. **Afterwards:** the bacterium's own blob is removed from the cell map, and a small dark sprite is drawn inside the cell where it was, then fades over several seconds (alpha down, or a palette ramp). The cell's blobs move closer for a while, so it rounds up.
4. **Bacteria splitting:** a bacterium is two small blobs at the same place. To split, move them apart: the threshold shows the waist pinching and snapping into two, like real division.
5. **Membranes:** the rim from two thresholds (scene 5) is the membrane. Three thresholds give a phase-contrast look: the lowest drawn as a bright, faint halo, the middle as the dark edge, the highest as the cytoplasm.
6. **Nuclei:** a neutrophil's nucleus is three or four small blobs in their own target, purple, inside the body. The threshold joins them into a lobed shape on its own.

**Looks:**
1. **Stain colours (pick this one).** Lilac cytoplasm with a slightly darker membrane rim, purple lobed nuclei, violet bacteria. The cell map's cream tissue below.
2. **Fluorescence.** Black ground, magenta cells with a glowing halo (the low threshold, additive), green bacteria, blue nuclei.
3. **Wild: ink hunters.** The cells are black ink on the cream tissue; engulfing looks like ink swallowing a drop of colour.

**Dials:** threshold (fat or thin cells), the lag between blobs (sluggish or snappy movement), the halo threshold, blob count per cell (a few big blobs look cartoonish; many small ones look alive and lumpy).

### Infection spreading over tissue: palette burn

**What it shows:** a stain of damage spreading from where bacteria settle, on top of the cell map.

**Recipe** (scene 7): an 8-bit palette texture laid over the tissue whose index is the distance from a colony plus noise. One bank's threshold moves as the colony grows: tissue beyond it unchanged, a reddened edge band, damaged tissue behind (darker, mottled). When hunters clear the colony, run the threshold back: the tissue heals from the edge inward. A bank for each colony (four for 8-bit textures).

**Looks:** redness spreading under the stain palette (pick); a dying grey under the phase palette; wild: palette cycling on the infected area at about one beat a second, so it throbs like inflamed tissue.

### The immune alarm: the light rings

**What it shows:** the chemical signal that calls the hunters, spreading out from the infection. On the scene card these are the light rings; underneath, the PVR's bump unit draws them.

**Recipe** (scene 6): ring discs centred on each colony, expanding slowly (a few seconds a ring), pale blue added over the tissue, the envelope fading with distance. The hunters crawl up the rings toward the centre, so the viewer sees why they turn.

**Looks:** soft blue rings (pick); fluorescence green rings; wild: rings from every colony overlap into an interference pattern, a map of where the smell is strongest.

**Flashes:** the rings are smooth waves, not flashes. Any flash (a hit, a burst) stays under three a second.

### Depth and the microscope: fog mode 2 and the lens effects

- **Depth of focus** (scene 8): a fog-mode-2 sheet between the sharp layer and a deeper layer of drifting cells and fibres, its colour the background's (cream for stain, black for fluorescence), so the deep layer looks out of focus and washed out.
- **The eyepiece:** a round vignette (`sh4der_lens.h`, `sh4der_lens_vig_round`) frames the view as a microscope does.
- **Film grain** (`sh4der_lens.h` grain) for a recorded look.
- **Old documentary:** film wear (`sh4der_film.h`: flicker, scratches, dust) in black and white with the phase palette, for the look of a mid-century science film. Tape wobble (`sh4der_timebase.h`) for a video recording.

### Cells seen through tissue: the X-ray

**What it shows:** a hunter crawling under a membrane or inside a vessel wall, seen as a glowing outline through it (scene 1's order: the wall, then the hidden cell with "less" and no depth write, then the visible parts).

**Use:** the moment a white cell squeezes out of the venule: its shape glows through the vessel wall while it is inside, then the real cell appears on the tissue side.

### The drifting floor and the blood vessel

- **Floor:** the cell map and the tissue texture scroll slowly, like a microscope stage being moved by hand: small, uneven drifts with stops, never a steady scroll.
- **The capillary:** a tube along one edge with red cells passing in single file. A red cell is a rigid dimpled disc that tumbles, which suits scene 2's baked views (16 × 9 keys of a disc), or the SH-4's ordinary transform.
- **The venule:** a wider tube where the capillary drains, along which the hunters roll, stop and squeeze out.

## What each act can show

For the script. Each line is what the tricks can carry; the script decides the acts.

| Moment | What the viewer sees | Tricks |
|---|---|---|
| Calm | Clear tissue mosaic, a capillary with red cells passing, a few resting cells | Cell map, baked views or SH-4 for the red cells, haze |
| Invasion | Bacteria arrive, jiggle, and start to split; damage spreads round them | Metaball splitting, palette burn, cell map front starts |
| Alarm | Rings spread from the colonies | Light rings (the bump unit) |
| Recruitment | Hunters roll in the venule, stick, squeeze through its wall, glowing through it | X-ray, metaball squeeze |
| Hunt | Hunters crawl up the light rings; the front bends round each one | Metaballs, cell map, light rings |
| Engulfing | Cups close round bacteria; specks fade inside the cells | Metaball merge, fading sprites |
| Aftermath | Cells rounded up, debris, some dead hunters | Metaballs at rest, palette burn running back |
| Healing | The mosaic returns to clear tissue colours | Cell map front retreats, palette burn heals |

## A budget on paper

All ESTIMATE, with the rows they are scaled from:

| Part | How many | Cost |
|---|---|---|
| Cell map sites | up to 64 (enough for 6 to 10 hunters and 40 to 50 bacteria) | 64 cones × 48 vertices ≈ 3,100 vertices, about 4,600 with the copies that make the map tile. Sent with `pvr_prim` at about 260 ns a vertex (BUS-001): about 1.2 ms of SH-4 time |
| Cell map render | one 256 × 256 target | 64 tiles. 20 tiles took 375 µs with the tile list cut (PVR-092), so about 1.2 ms (scaled, ESTIMATE). Hidden layers of the opaque cones cost nothing that shows (PVR-005) |
| Cell map read-back | a 128 × 128 copy every fourth frame, for the logic | 32 KB at about 37 MB/s (BUS-021): about 0.9 ms when it runs. The 256 × 256 picture is used as a texture and never read back |
| Metaball blobs | up to about 96 (hunters × 6, bacteria × 2, nuclei) | 4 vertices each. Fill: a 48-pixel blob is about 2,300 pixels; 96 of them, about 220,000 pixels of translucent adds. A paletted layer costs about 10 µs for 1,000 pixels (DERIVED from PVR-006), so about 2.2 ms for each threshold pass |
| Threshold passes | 2 (cytoplasm and rim) or 3 (with the halo) | Each is the whole blob set again into its own target: 2.2 ms each |
| Counting infected ground | 16,384 pixels of the 128 × 128 copy | well under 0.2 ms on the SH-4 |

Two teams in one pass: the cone colour carries the team, so the same render and the same read-back serve both teams. Two passes, for the contested band, double the cell map's render and read-back: about 2.4 ms of render and 1.8 ms of read-back when both run.

A frame with the cell map, two threshold passes and the main scene would spend roughly 6 to 7 ms of PVR time on the effects (ESTIMATE). Measure it before adding the third threshold.

## Safety

Nothing here is on the hang list. The rules that apply:
- Fog and palette registers are written only between renders.
- The 1555 threshold register keeps its pack mode at 3 (scene 5); only the threshold bits change.
- Bump textures stay twiddled when filtered.
- Every triangle goes through `sh4der_tri_area_ok`, and every header through `sh4der_poly_hdr_ok`.
- No flash more often than three times a second.

## Related

- [PVR fixed-function hacks](pvr-fixed-function-hacks.md): the scene recipes.
- [Making the PVR do vertex work](pvr-vertex-work.md): baked views, for tumbling red cells.
