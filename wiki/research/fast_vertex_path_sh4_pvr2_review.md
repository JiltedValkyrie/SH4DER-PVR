# SH-4 & PowerVR2 Technical Review: `ksma_mesh.h` & `submitbench.c`

Review of `fast_vertex_path_review.md`, `ksma_mesh.h`, `submitbench.c`, `sh4der_pvrx.c`, and console run `send-ob2-ovf3-20261215-183951.log`.

---

## 1. Executive Verdict & Cycle Audit

- **Measured Row 4 (`KSMA_MESH_STRIPS`):** **13.84 ms CPU / 14.14 ms PVR wait / 28.01 ms frame (35.7 fps)** for 50,802 vertices (**~54.5 SH-4 cycles/vertex** overall—over 2x the 24-cycle model).
- **Where the 13.84 ms (~2.77M SH-4 cycles) actually goes:**
  - `cull_and_sort()` (`4,168` AABB corner transforms + `qsort()`): ~2.0–2.5 ms
  - 521-batch dispatch overhead (double-cull, 521 headers, 521x `lds fpscr` stalls): ~1.2–1.5 ms
  - 11 clipped batches via `ksma_mesh_fallback_`: ~0.5–1.0 ms
  - 50,281 fast vertices at ~33–38 cycles/vert: ~8.5–9.5 ms
- **Projected after fixes below (same 50,802-vertex map):**
  - **Row 4 (Strip-ordered):** **~5.5–7.0 ms CPU**
  - **Row 5 (Indexed):** **~9–11 ms CPU** (at ~40% less vertex RAM)
  - **Frame time with CPU/PVR overlap:** **~13.8 ms (~70 fps)** immediately, and **<10–12 ms** once ISP sort-cache overflows (`isp 904`) are resolved.

---

## 2. PVR2 & Benchmarking Flaws

### 1. `sh4der_pvrx_wait_idle()` forces 0% CPU/PVR overlap
- **Location:** `submitbench.c` (`frame()`), `sh4der_pvrx.c` (`sh4der_pvrx_wait_idle`)
- `sh4der_pvrx_wait_idle()` calls `pvr_wait_render_done()`, stalling the SH-4 until the PVR finishes rasterizing the previous frame.
- Console logs confirm complete serialization:
  - Row 1: `35.1 ms CPU + 12.6 ms wait = 47.7 ms frame`
  - Row 4: `13.8 ms CPU + 14.1 ms wait = 28.0 ms frame`
  - `pvr wait` tracks `render` 1:1 on every row.
- Real Dreamcast games double-buffer with `pvr_wait_ready()` (TA ready), running CPU frame `N+1` in parallel with PVR render `N`. With overlap, `frame = max(CPU, PVR)` -> Row 4 is already **~14 ms (~70 fps)**. The "48 ms -> 28 ms" headline measures lockstep serialization, not real Dreamcast frame pacing.

### 2. Hidden `isp 904–911` TA errors (~3.8/frame)
- **Location:** `send-ob2-ovf3-20261215-183951.log`, `fast_vertex_path_review.md`, `submitbench.c` (`run_passed`)
- `fast_vertex_path_review.md` claims "the TA's own error counters read 0 for parameter, bin and input errors in every row" and `run_passed()` prints `Run: PASS`, because `sh4der_pvrx_ta_overflow()` skips `SH4DER_PVRX_TA_ISP`.
- Every row logs **`isp 904` to `isp 911`** over 240 frames (**~3.8 ISP sort-cache overflows per frame**). When the ISP parameter/sort cache fills inside a 32x32 tile, PowerVR2 stalls and performs multi-pass tile spills—explaining why rendering 16.3k visible triangles takes 13.8 ms. Audit translucent/punch-through overdraw and OPB bin sizing (`PVR_BINSIZE_16` on PT/TR in `submitbench.c`).

### 3. Front-to-back opaque `qsort()` hurts PowerVR2
- **Location:** `submitbench.c` (`cull_and_sort`, `drawn_nearer`)
- PowerVR2 is a **Tile-Based Deferred Renderer (TBDR)**. The ISP resolves per-pixel visibility in on-chip tile Z-buffers before the TSP shades any opaque pixel. Front-to-back sorting gives **zero opaque fillrate gain**.
- `qsort()` wastes ~1.2 ms in indirect comparison calls AND scrambles material order, forcing `pass_mesh()` to emit **521 polygon headers** (one per batch) instead of **42** (one per material).
- **Fix:** Group opaque batches by material at load (0 ms/frame sort) and emit headers only on `material != last_material`.

### 4. Unshippable VRAM budget & `BATCH_MAX = 256` fragmentation
- **Location:** `submitbench.c` (`BATCH_MAX`, `VERTEX_BUF_BYTES`)
- `VERTEX_BUF_BYTES = 2560 * 1024` x 2 buffers consumes **5.0 MB of 8 MB VRAM**, leaving only 853 KB free with 588 KB of textures.
- `BATCH_MAX = 256` (leftover constraint from the 8 KB OCRAM `ROW_SCRATCH` row) slices chunks into 521 tiny batches (~97 vertices/batch, ~3.7 vertices/strip), multiplying header, sphere-test, and loop prologue overhead.

---

## 3. SH-4 Silicon Bottlenecks in `ksma_mesh.h`

### 1. `FPSCR.SZ=0` (no `fschg` 64-bit `fmov.d`)
- **Location:** `ksma_mesh.h` (`KSMA_MESH_FP_ENTER_`, `KSMA_MESH_BODY_`)
- `KSMA_MESH_FP_ENTER_` forces `SZ=0`. Inside `KSMA_MESH_BODY_`, each vertex executes 17 memory/`pref` instructions plus `fmov fr14,fr1`, `fmov fr15,fr2`, `fldi1`, and `fmov N2,fr0` = **21 LS-group instructions/vertex**.
- On SH7750 silicon, `fmov frM, frN` and `fldi1` execute in the **LS group**, not the FE group. With a 1-wide LS pipe, **21 cycles/vertex is a hard lower bound** before any cache miss or FPU stall.

### 2. Viewport projection (`sx, -sy, cx, cy, zs`) not folded into `XMTRX`
- **Location:** `ksma_mesh.h` (`KSMA_MESH_BODY_`, `KSMA_MESH_STRIPS_ASM_`)
- `XMTRX` holds only `view_m`, forcing **5 extra FPU ops/vertex** (`fmul sx`, `fmul -sy`, `fmov cx`, `fmov cy`, `fmul zs`—multiplying by `1.0f` every vertex!) and pinning **7 FPU registers** (`fr1, fr2, fr3, fr12, fr13, fr14, fr15`).
- Folding `proj * view` into `XMTRX` once per view/object eliminates all 5 FPU ops and frees 7 FPU registers for true 3-deep unrolling + `fmov.d` UV/color streaming.

### 3. Per-vertex branch, pointer churn, and `FPSCR` stalls
- **Location:** `ksma_mesh.h` (`KSMA_MESH_BODY_`, `KSMA_MESH_STRIPS_ASM_`)
- Every vertex recomputes `rn = rc + 64` and `wc = rc + 96` (4 wasted insns) and runs a **per-vertex branch** (`cmp/hs k2, n; bf 7f`) solely to guard `pref @wc`. Peel the final 3 vertices (or allow harmless SDRAM `pref`) and delete all 6 instructions.
- `tst n, n; bt 2f` sits inside label `1:`, so `bf 1b` re-tests `n == 0` right after proving `n != 0`. Hoist `tst/bt` above `1:`.
- Every branch (`bf 7f`, `bt 3f`, `bf 1b`) is non-delayed, losing 1 cycle/branch compared to `bf/s` / `bt/s` (e.g., `pref @sq` fits directly in the loop's `bf/s` delay slot).
- Calling `ksma_mesh_draw()` 521 times per frame triggers **521x `lds fpscr` stalls** (4–6 cycle pipeline serialization on entry + exit), 521x view loads, and 521x redundant `ksma_mesh_classify()` calls after `cull_and_sort()` already transformed 4,168 AABB corners.

### 4. `ftrv` vs `fmul` FPU collision in `FSRRA` build
- **Location:** `ksma_mesh.h` (`KSMA_MESH_BODY_`)
- `KSMA_MESH_SQR_FSRRA_` issues `fmul N2, fr0` two instructions after `ftrv xmtrx, CV` (4-cycle FPU issue occupancy), stalling on the FPU multiplier.
- `FDIV` runs on the separate FPU divider unit, skips `fmul + fsrra`, gives exact 24-bit IEEE `1/z` with **no `z <= 0` mirror bug**, and already beat `FSRRA` on real hardware (`13.5 ms` vs `13.7 ms`).

---

## 4. Fixing Row 5 (`KSMA_MESH_INDEXED`)

- **Why Row 5 took 20.7 ms (`ksma_mesh.h` `KSMA_MESH_IX_VTX_`):**
  - Unpipelined (1 vertex at a time—stalls on both `ftrv` and `fsrra`).
  - Zero `pref` on indexed vertex records.
  - Zero `fmov.d` (`SZ=0`).
  - Three shifts (`shll2; shll2; shll`) per vertex to multiply 16-bit index by 32.
  - Nested outer strip loop + inner vertex loop.
- **How to drop Row 5 from 20.7 ms to ~9–11 ms (at ~40% less RAM than strip-ordered):**
  1. At `ksma_mesh_bake()`, pre-encode each 16-bit strip entry as **`(vtx_idx << 5) | is_eol`** (supports up to 1,024 vertices/batch = 32 KB, using the free low 5 bits of the 32-byte stride).
  2. Eliminate all 3 shifts (`and #-32, offset`) AND eliminate the outer per-strip loop (single flat loop over `send_count` entries).
  3. Add 2x software-pipelined `fdiv` + `pref` on the next indexed vertex + `SZ=1` `fmov.d` + folded `XMTRX`.

---

## 5. Bugs & Review Document Contradictions

1. **Non-square aspect ratio dropped (`ksma_mesh.h` `ksma_mesh_view4_`):**
   - `v4->focal = view->sx` silently ignores `view->sy`. The fast path uses both `sx` and `sy`, so any non-square projection diverges between fast and clipped paths.
2. **Guard-band mismatch (`ksma_mesh.h` `ksma_mesh_classify` vs `ksma_mesh_fallback_`):**
   - `ksma_mesh_classify()` forces any mesh touching the guard band into `KSMA_MESH_CLIPPED`, yet `ksma_mesh_fallback_()` sets `s->clip_mask = KSMA_PROJECT_NEAR` only and never clips against guard-band planes (only rejects triangles wholly outside). Either remove guard-band demotion from `classify` if PVR2 handles large screen coords natively, or clip guard-band planes in fallback.
3. **Incorrect diff explanation (`fast_vertex_path_review.md`):**
   - Attributes View 120's 245 pixel differences to *"the depth reciprocal is computed differently"*. In the `FSRRA` build, **both** Row 1 (`submitbench.c` `strip_vertex`) and Row 4 use `FSRRA`. The actual differences come from 5-plane vs. 1-plane clipping, `shz_invf` in `clip_send`, and Row 1 breaking strips at every back-face (`run_end`).

---

## 6. Itagaki-Grade Fast Kernel Spec (~16–18 Cycles/Vert)

### 1. Align `ksma_mesh_vtx_t` to 8-byte pairs
```c
typedef struct ksma_mesh_vtx {
    float    x, y;          /*  0,  4 : 1x fmov.d @rn+, dr4 (or dr8) */
    float    z;             /*  8     \ 1x fmov.d @rn+, dr6 (fr7 overwritten by fldi1) */
    uint32_t cmd;           /* 12     / mov.l @(12, rc), r_cmd */
    float    u, v;          /* 16, 20 : 1x fmov.d -> 1x fmov.d @-sq (TA +16,+20) */
    uint32_t argb, oargb;   /* 24, 28 : 1x fmov.d -> 1x fmov.d @-sq (TA +24,+28) */
} __attribute__((aligned(32))) ksma_mesh_vtx_t;
```

### 2. Permute `proj * view` into `XMTRX` (loaded once per view/object)
- **Row 0:** `R2 / zs` -> `ftrv` puts `w_clip` in `fr0` / `fr4` / `fr8`
- **Row 1:** `sx * R0 + cx * R2` -> `ftrv` puts `x_clip` in `fr1` / `fr5` / `fr9`
- **Row 2:** `-sy * R1 + cy * R2` -> `ftrv` puts `y_clip` in `fr2` / `fr6` / `fr10`
- **Row 3:** `0, 0, 0, 0` -> `fr3` / `fr7` / `fr11` is immediately free for `fldi1` + `fdiv`

### 3. 3-deep `SZ=1` `fmov.d` + `fdiv` loop skeleton (`fv0` / `fv4` / `fv8`, `dr12`/`dr14` for UV/color)
```asm
; In SZ=1, PR=0 mode (entered once per list, not per batch):
; - inv_B starts in fr11 via fldi1 + fdiv fr8, fr11 (no fmov copy)
; - Vertex A finishes while Vertex B divides and Vertex C loads/FTRVs:
  fmul    fr7, fr6          ; A.y_scr = A.y_clip * inv_A  -> dr6 = (y_scr, inv_A)
  fmul    fr7, fr5          ; A.x_scr = A.x_clip * inv_A  -> dr4 = (w_A,   x_scr)
  fmov.d  dr14, @-sq        ; write TA +24,+28 (argb, oargb)
  fmov.d  dr12, @-sq        ; write TA +16,+20 (u, v)
  fmov.d  dr6, @-sq         ; write TA  +8,+12 (y_scr, z_ta = inv_A)
  fmov.d  dr4, @-sq         ; write TA  +0, +4 (trash, x_scr)
  mov.l   r_cmd, @sq        ; overwrite TA +0 with PVR_CMD_VERTEX / _EOL
  dt      n
  bf/s    1b
  pref    @sq               ; flush SQ in branch delay slot
```

- **Operation count:** **12–13 LS ops/vert** (down from 21) and **4 FPU ops/vert** (`ftrv`, `fdiv`, 2x `fmul`, down from 9), with 0 per-vertex `pref` branches and `pref @sq` hidden in the `bf/s` delay slot.
- **Outer loop cleanup:**
  - Enter/leave `FPSCR` (`PR=0`, `SZ=1`) once per PVR list, not 521 times per frame.
  - Pre-sort opaque batches by material at load, emit headers only on material change.
  - Cull once with the bounding sphere (remove redundant AABB + `qsort`), and drop the `BATCH_MAX = 256` cap for the mesh rows.

### 4. Verification Checklist (Real Hardware Only)
1. Replace `sh4der_pvrx_wait_idle()` with `pvr_wait_ready()` between frames and log true overlapped FPS.
2. Verify zero `SH4DER_PVRX_TA_ISP` (`isp`) errors in addition to `opb`/`param`/`input`/`overflow` in `run_passed()`.
3. Assert 8-byte alignment on all `fmov.d` sources, 32-byte alignment on SQ/DMA targets, and `FPSCR.PR == 0` prior to `fschg` with full `FPSCR` restore on exit.
4. Re-run `shotdiff.py` on View 0 and View 120 to confirm pixel parity between `FDIV` + `SZ=1` and the reference output.
