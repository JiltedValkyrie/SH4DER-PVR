# Surface Decal Ring Buffer (`sh4der_decal.h`)

Fixed 64-entry ring-buffer decal projector for footprints, bullet marks, knife scars, mud
prints, and wall blood — zero heap allocation and automatic normal offset to prevent Z-fighting.

## Recommended settings

- **Atlas:** one 128×128 `ARGB4444` decal sheet (16 KB VRAM).
- **Normal offset:** `SH4DER_DECAL_NORMAL_OFFSET` (`0.005f` m).
- **Lifetime:** `12.0f .. 20.0f` s with `2.0f` s smooth fade tail.
- **Submission:** draw in `PVR_LIST_TR_POLY` with `PVR_DEPTHCMP_GEQUAL`,
  `PVR_DEPTHWRITE_DISABLE`, and `ksma_sqsend`.

## Budget

| Resource | Cost |
|---|---|
| VRAM | 16 KB (`128×128 ARGB4444` atlas) |
| RAM | ~4 KB (`64` entries) |
| Fill-rate (640×480) | `< 0.3 ms` |
