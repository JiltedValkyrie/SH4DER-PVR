# normbench notes: packed normals against float normals

Spike: `normbench_spike.c` (rows and their check: `normbench_rows.h`; host check: `test/normbench_test.c`; `build.py --tag`). What it decides: whether lighting a mesh from packed normals (KOSMOS Maths's `ksma_normal_lit1`, `ksma_normal_lit4`) is faster than the float loops, in ms a frame, warm and cold. Findings in ledger form; the wiki row is SH4-092 in `wiki/hardware/ledger-sh4.md`.

## Build n1 (one console, one run, 2026-12-01)

| Claim | Status | Source | Test |
|---|---|---|---|
| One light: packed `ksma_normal_lit1` 224 / 232 ns a vertex (warm / cold) against the float loop 170 / 193. Packed is slower. | MEASURED (2026-12-01, one console, one run, n1); best of 80 runs, a floor, not a typical time | the owner's two result photos (images 13 and 14) | `normbench_spike.c`, rows F1 and P1 |
| Four lights: packed `ksma_normal_lit4` (one FTRV a vertex) 380 / 395 ns a vertex against four float passes 613 / 709. | MEASURED (same run) | same photos | rows F4 and P4 |
| Four lights, packed, is 1.6 to 1.8 times faster than four float passes. | DERIVED from the two rows above | | |
| The lit4 loop also decodes the packed word, so the FTRV is only part of its 380 ns (about 76 cycles). Where the rest goes is not measured. | DERIVED | | a cycle breakdown, not built |
| All 24 checks passed: every row's bytes within 1 of 255 of the exact answer, on both meshes, warm and cold. | MEASURED (same run) | same photos | `nb_check` after each row's runs |
| Which mesh (1,465 or 8,192 vertices) each figure above belongs to. | OPEN: to be read from the result pages | same photos | |
| The page CRCs of the two photos. | OPEN: to be added | same photos | `tools/page_crc.py` |

Not in the ledger row: the O1 (octahedral) and F4F (four lights, one pass) rows' figures. The spike prints every row, so they should be on the pages; they were not copied.

## Open

- Lighting four lights from float normals in one FTRV a vertex (no packed decode): not built.
- The cycle breakdown of `ksma_normal_lit4`.
