# Optical Sun Lens Flare (`sh4der_lensflare.h`)

Screen-space multi-element lens flare generator that places up to 8 additive ghost/halo
sprites along the projected sun-to-screen-centre axis, with behind-camera rejection and
viewport-edge fade.

## Recommended settings

- **Atlas:** one 64×64 `ARGB4444` texture (8 KB VRAM) containing soft halo and hexagonal
  iris sprites.
- **Elements:** 6 sprites spanning `axis_t = {0.0, 0.35, 0.62, 1.0, 1.38, 1.75}`.
- **Blend:** additive (`PVR_BLEND_SRCALPHA` / `PVR_BLEND_ONE`) in `PVR_LIST_TR_POLY` with premultiplied soft halo RGB so corners add zero.
- **Submission:** send quads through `ksma_sqsend` (never `pvr_prim`).
- **Occlusion:** pass smooth `0..1` visibility from `ksma_bsp_descend_segment()`.

## Budget

| Resource | Cost |
|---|---|
| VRAM | 8 KB (`64×64 ARGB4444`) |
| Fill-rate (640×480) | `< 0.4 ms` |
| SH-4 CPU | ~80 cycles/frame |
