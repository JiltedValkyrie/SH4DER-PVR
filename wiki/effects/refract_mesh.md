# Refraction Mesh / Optical Camouflage (`sh4der_refract_mesh.h`)

Screen-space normal-perturbed refraction helper built on `ksma_refract_uv.h` (`XMTRX`) and
PowerVR2 hardware offset colour (`oargb`) for optical camouflage, glass, and heat shimmer.

## Recommended settings

- **Distortion:** `refract_k = 0.035f` (optical stealth) or `0.06f` (thick glass).
- **Fresnel rim:** `rim_power = 3`, `rim_strength = 0.65f`, `rim_rgb = 0x558899u`.
- **RTT:** reuse a shared 256×128 or 256×256 `RGB565` backbuffer RTT (`0 KB` extra VRAM).
- **Submission:** enable `PVR_SPECULAR_ENABLE` so `oargb` adds the Fresnel edge sheen at
  zero extra fill-rate cost, and send vertices through `ksma_sqsend`.

## Budget

| Resource | Cost |
|---|---|
| VRAM | 0 KB extra (shared RTT reserve) |
| Fill-rate (640×480) | `< 0.5 ms` |
| SH-4 CPU | ~16 cycles/vertex |
