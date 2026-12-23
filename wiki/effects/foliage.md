# Foliage Sway & Actor Bend (`sh4der_foliage.h`)

CPU/SH-4 vertex effect that animates grass, ferns, and brush with global wind sway, up to
four actor repulsion bend spheres, and combined far-distance plus near-camera aiming fade.

## Why it lives in `SH4DER-PVR`

Foliage bending and aiming fade are domain-specific visual effects rather than general math
primitives, so this header sits alongside `sh4der_deform.h`, `sh4der_distfade.h`, and
`sh4der_fur.h`, built directly on `SH4ZAM` (`shz_*`) via `sh4der_core.h`.

## Recommended settings

- **Wind:** `wind_amp = 0.08f`, `wind_freq = {0.75f, 0.55f}`, normalised `wind_dir`.
- **Actor bend sphere:** `radius = 0.90f` (`inv_r2 = 1.0f / 0.81f`), `push = 0.35f`.
- **Far fade:** `far_start = 16.0f`, `far_end = 26.0f` (`far_inv_span = 0.1f`).
- **Near aiming fade:** `near_clear = 0.35f`, `near_solid = 1.10f`
  (`near_inv_span = 1.0f / 0.75f`).

## Budget

| Resource | Cost |
|---|---|
| VRAM | 0 KB |
| SH-4 CPU | ~0.8 ms for 1,500 vertices |

## Pitfalls

- Set `flex = 0.0f` on rooted base vertices so blades stay planted in the ground.
- Stream displaced positions directly into `ksma_sqsend` / `ksma_strips`.
- Keep near-camera fade enabled during first-person aiming so tall blades do not obscure the
  sightline.
