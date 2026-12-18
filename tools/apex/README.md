# Apex geometry tools

PC tools for the test maps the submit-path bench reads (`geometry.dcb` and `textures.pak`): they
rebuild a map's triangle strips so fewer vertices are sent, make dense test maps, and work out
what one view of a map costs the PowerVR. They are for people tuning how much geometry a frame
can hold.

They need Python 3 with numpy (and Pillow for `preview.py`).

| Tool | What it does |
|---|---|
| `stripify.py` | Rebuilds a map's strips: welds equal vertices, grows long strips, orders them along a space-filling curve |
| `densify.py` | Cuts a map into about N triangles with the same picture (`split`), or makes a terrain of small triangles (`terrain`) |
| `apex_report.py` | For a map and a camera: vertices sent per triangle, tiles per triangle, object list words, parameter bytes, the split over three screen bands, and the budget model's limits |
| `preview.py` | A rough picture of a map from the bench camera, drawn on the PC |
| `make_maps.py` | Builds the whole set of test maps, one folder each |
| `dcbs.py` | Reads and writes `geometry.dcb`; used by the others |

## Try this first

```
python tools/apex/stripify.py <map>/geometry.dcb out/geometry.dcb --merge
python tools/apex/apex_report.py out/geometry.dcb --frames 0,120
python tools/apex/make_maps.py <bench map folder> <out folder>
```

`stripify.py` checks that the new map draws the same triangles as the old one, wound the same
way, before it writes it, and stops if not.

## What the cost report counts

The camera is the submit-path bench's: it circles the map's centre, `--frames` picks frames of
that circle, `--orbit N` spreads N frames round it, and `--eye x,y,z --at x,y,z` sets your own.

| Line | Meaning |
|---|---|
| triangles sent | Every triangle of the chunks whose box is in view: the fast mesh path sends a chunk whole and lets the chip drop back faces |
| vertices sent | What the CPU writes to the tile accelerator: each strip costs its length |
| tiles per triangle | The 32 x 32 tiles in each triangle's screen box. The tile accelerator lists a triangle in every tile its box touches, and the pixel stages set it up once in each |
| object list words | One word for each piece of strip in each tile any of its triangles touches. The tile accelerator cuts strips into pieces of at most six triangles |
| parameter bytes | What the tile accelerator stores: three header words per piece, and each piece's own vertices, so neighbouring pieces both store the two vertices they share. A textured vertex is 6 words, 5 with 16-bit texture coordinates (`--uv16`) |
| bands | The same counts for three bands of five tile rows each. A triangle whose box crosses a band edge counts in both |

With the budget model (`--budget <apex_budget.py>`, the default path is the Apex scratch
folder), it also prints scheme C of that model (three bands, two parameter sets) with this view's
vertices per triangle, tiles per triangle and band duplication put in.

## Settings

| Option | Tool | Effect |
|---|---|---|
| `--merge` | stripify | Joins chunks of one cell and material, so strips can cross the old chunk edges |
| `--swaps` | stripify | Lets a strip turn by sending one vertex again. Rarely pays: the turn only works on every other triangle |
| `--colour-tol N` | stripify | Welds vertices whose colours differ by at most N per channel. Changes the lighting by up to N levels |
| `--max-strip N` | stripify | The most vertices in a strip (default 256, the bench's batch size) |
| `--triangles N` | densify split | The triangle count to aim for |
| `--grid N` | densify terrain | N x N squares, 2 N^2 triangles |

## Pitfalls

- A strip never gets cheaper than its length plus two. Joining two strips with repeated
  vertices costs two or three vertices, the same as or more than starting a new strip, so the
  tools never do it. What sets the vertex count is how many pieces of the map are joined by
  shared edges: a vertex shared by two faces with different texture coordinates or colours is two
  vertices, and the faces cannot share a strip.
- The tile accelerator stores at least 8 vertices for every 6 triangles (pieces of six), so
  strips longer than six triangles lower the vertices sent but not the bytes stored per triangle
  below about 34.
- A map that holds more than about 256 vertices in one strip cannot be read by the bench's
  batch loader. Keep `--max-strip` at 256 or less for it.
- `densify.py split` keeps the picture: each small triangle lies inside one original triangle
  and takes its values. It does not make the map's pieces join up, so vertices sent per triangle
  stays well above 1 on a map built from many small separate pieces.
