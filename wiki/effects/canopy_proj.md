# Canopy / Leaf-Shadow Projection (`sh4der_canopy_proj.h`)

Scrolling orthographic projection layer that stamps moving dappled sunlight or cloud shadows
across opaque terrain, props, and characters in a single translucent multiplicative pass.

## What it does

- Uses `ksma_proj_uv.h` (`XMTRX`) to project world-space vertex positions onto a repeating
  2D shadow mask with zero per-vertex scrolling arithmetic.
- Draws in `PVR_LIST_TR_POLY` with `PVR_DEPTHCMP_EQUAL`, `PVR_DEPTHWRITE_DISABLE`, and
  `DESTCOLOR / ZERO` blending so only visible opaque pixels receive the shadow darkening.

## Recommended settings

- **Texture:** 128x128 twiddled `PAL4BPP` (8 KB) or `ARGB4444` (32 KB), tileable grayscale
  leaf or cloud mask with bilinear filtering and wrapping enabled (`PVR_UVCLAMP_NONE`).
- **Scale:** `u_scale = v_scale = 0.08f` (~12.5 m per tile).
- **Scroll:** `scroll_u_rate = 0.025f`, `scroll_v_rate = 0.012f` UV/s.
- **Strength:** `0.45f .. 0.60f` for dense canopy contrast without crushing shadows to black.

## Budget

| Resource | Cost |
|---|---|
| VRAM | 8 KB (`PAL4BPP`) to 32 KB (`ARGB4444`) |
| Fill-rate (640x480) | ~1.5–2.2 ms |
| SH-4 CPU | ~12 cycles/vertex |

## Pitfalls

- Do not project onto sky, water, or translucent particles.
- Skip meshes that opt out of sunlight projection.
- Stream projected vertices through `ksma_sqsend` / `ksma_strips` (never `pvr_prim`).
- Keep scroll phases wrapped into `[0, 1)` via `sh4der_canopy_proj_step()` to preserve float
  precision over long play sessions.
