---
title: The sound chip as a precompute unit
tags: [research, aica, arm7, dsp, offload]
updated: 2026-12-06
sources: [demo/psm/OFFLOAD_PLAN.md, demo/psm/ARM7_TOOLCHAIN_NOTES.md, wiki/hardware/ledger-aica.md, AICA manual (Yamaha/Sega), ARM7TDMI TRM, Corlett's AICA notes (cited only)]
---
# The sound chip as a precompute unit

**What you will learn:** what the three engines of the Dreamcast's sound chip (the AICA) can and cannot compute for shading and shadows. The engines are the ARM7 (a small general-purpose processor), the DSP (a digital signal processor that does multiply-adds on audio) and the 64 voices (the units that play samples). The page goes beyond what `demo/psm/OFFLOAD_PLAN.md` already says, and gives a console test for each idea.
**For:** whoever plans offload work (moving work from the main processor to another chip), person or agent. Research, not a recipe.

![A diagram of the sound chip used as an offload unit. The SH-4 reaches sound RAM, the ARM7DI, the DSP and the 64 voices only over the G2 bus. On one console that bus was measured at 5.7 MB/s going in and 4.9 to 5.0 MB/s coming back, and also 5.0 MB/s straight to texture memory, so a 32 KB map costs about 6.5 ms to bring back (ESTIMATE). Only rare, small jobs fit: the ARM's timer A used as a pacing clock (S2), ADPCM storage for smooth bulk tables (S3), a muted DSP blur in the background (S1, which rests on Q59), and the plan's rebake of the ground shadow. Four questions are still OPEN: the ARM's wait states (Q28), its multiply timing (Q29), whether a muted DSP still computes (Q59) and the ring buffer's base step (Q60).](../images/aica-offload.svg)

**Status: research only.** Nothing here was built or run. A fact is labelled FACT when it comes from the vendor manual (with the page given), and REPORTED when it comes from Corlett's notes, a third party's reverse engineering of the chip. Corlett's notes are cited by heading only, and nothing is copied. Ideas are ESTIMATE or OPEN. The only measured numbers are the G2 rates (G2 is the slow bus between the SH-4 and the sound chip) that are already in the ledger (AICA-020 to AICA-023).

## What the offload plan already settled

Read `OFFLOAD_PLAN.md` first; it is not repeated here. In short:

- The ARM7 is slow and can only work in the background. No job that must finish every frame fits on it.
- Everything has to cross the G2 bus: 5.7 MB/s into sound RAM, and 4.9-5.0 MB/s back out (AICA-020, AICA-021). Bringing a 32 KB map back costs 6.5 ms (AICA-025).
- The one job that fits is to rebake the static town's ground sun shadow on the ARM7 and bring it back by G2 DMA (a hardware copy over the G2 bus). The plan wrote this job for a sun that moves with the clock. The town's sun is now fixed (`PSM_SUN_FIXED` 1 in `demo/psm/psm_town.h`, a project decision of 2026-11-28), so that shadow is baked once, at build time or at load (item OFF-01 of the plan). A rebake on the ARM7 is needed only for a moving light, and the project keeps every light static unless a project decision allows a moving one.
- The DSP does not fit work that must be done for every vertex.

The plan had listed the vendor manual as "not read, wanted". This page adds what the manual says.

## Sources

Each fact below is tagged with the key of the source it came from, and with a page number where there is one.

| Key | Source | How it was read |
|---|---|---|
| AICA | Yamaha / Sega, *AICA Sound-block User's Manual*, ver. 1.00 (history to July 1997), 53 pages | Fetched and read as extracted text. Superscripts are lost in the text layer (see "Reading notes"). Pages below are PDF pages. |
| TRM | ARM, *ARM7TDMI Technical Reference Manual*, DDI 0029G | Fetched; the cycle tables were read. This is the later ARM7TDMI core, not the ARM7DI in the AICA. |
| Corlett | Neill Corlett, *Yamaha AICA notes* (a reverse-engineering text) | Read from the local reference copy under `third_party/skmp/nulldc3/docs/`, which has no clear licence: cited by heading, nothing copied. REPORTED. |

## New facts from the manual

These facts extend the [AICA ledger](../hardware/ledger-aica.md), where rows AICA-026 to AICA-031 record this reading.

**Clocks.**

- The audio block runs at 22.5792 MHz (AICA p.41). One audio sample at 44.1 kHz is therefore exactly 512 clocks long (22,579,200 / 44,100: arithmetic). FACT + arithmetic.
- The DSP does 128 steps per sample, so one DSP step is 4 clocks (512 clocks / 128 steps). ESTIMATE (arithmetic on FACT figures).
- A random read or write of sound RAM takes 4 clocks (177 ns) at the memory controller (AICA p.44-46). The manual does not say how many such memory cycles one ARM access costs, so AICA-007 stays OPEN.

**The ARM7's own timers and interrupts** (AICA p.16-19). FACT.

- There are three 8-bit timers (A, B and C), each with a prescale (a divider) of 1 to 128 samples. Timer A at prescale 1 overflows every 256 samples, which is every 5.8 ms or 172 times a second (arithmetic).
- There is also an interrupt every sample (every 512 clocks), one when a DMA transfer ends, one when the main CPU has written, and others. They are routed to the ARM with interrupt levels.
- The plan covered only the interrupt from the ARM to the SH-4 (AICA-014). The ARM can also pace itself, with no polling from the SH-4.

**The DSP** (AICA p.33-38; Corlett "DSP PROGRAM" agrees). FACT unless marked.

- The DSP runs 128 steps for each sample, with no branches. Each step does one multiply of a 24-bit value by a 13-bit value, a shift, and an add. That is at most 5.64 M multiply-adds a second (arithmetic).
- The 13-bit operand can come from a coefficient, from a fraction register, or **from data** (a value latched from the inputs). So multiplying data by data is possible.
- The DSP can read or write sound RAM only on odd steps, so at most 64 times for each sample (2.8 M a second).
- **Table mode:** a memory address can be a base plus a 12-bit index taken from data, so a table lookup indexed by a computed value is built in. Fetching a neighbouring entry with a fraction gives a linearly interpolated read, which takes 2 memory steps and 1 multiply-add.
- The DSP's inputs are 32 values read from sound RAM, 16 sums of voice outputs (called MIXS) and 2 CD audio inputs. Its outputs are 16 values sent to the mixer (called EFREG, which the CPUs can also read, AICA p.9, p.33), and writes to sound RAM.
- No stop bit is documented, so the program runs every sample. Its sound can be muted by setting the send level to 0 and the master volume to 0 (AICA p.27-28). Whether a muted DSP still computes and writes as normal is OPEN.
- The program (128 × 64 bits) and the coefficients can be rewritten while the DSP runs (AICA p.8-9, p.33).

**The voices** (AICA p.9-29). FACT unless marked.

- There are 64 voices. Each plays samples from sound RAM, as 16-bit, 8-bit or 4-bit ADPCM (a compressed sample format), at a set pitch and with interpolation (AICA p.10). Corlett reports that the interpolation is linear (REPORTED).
- A voice's output can be routed into the DSP's inputs (MIXS) with no CPU work (AICA p.11-12, p.28).
- A voice's envelope level (its volume curve) and its play position can be read back, one voice at a time, by register reads over G2 (AICA p.15).
- A voice can play noise instead of a sample (AICA p.9). Where the noise starts and whether it repeats are not documented (OPEN).

**Cycle costs of the ARM7 family** (TRM §6.20, Table 6-23). REPORTED for this core: they are the ARM7TDMI's, and the ARM7DI's own table was not read.

- A load takes 3 cycles plus memory waits, and a store takes 2. MUL (multiply) takes 1 + m cycles and MLA (multiply and add) takes 2 + m, where m depends on the size of the multiplier and runs from 1 to 4.
- That gives AICA-008 a figure for the processor family to test against, but not a number for our core.

## Ideas

Unless a row says otherwise, the table uses a G2 rate of 5.0 MB/s for a round trip (AICA-020, AICA-021). Every number in the table is an ESTIMATE, and the arithmetic is shown. The column "Fits?" says whether the idea is worth doing.

| # | Idea | Engine | Fits? | Why | Numbers (ESTIMATE) | Console test |
|---|---|---|---|---|---|---|
| S1 | **Silent DSP blur** of a static map kept in sound RAM, to give soft shadow edges for the baked ground map or a bloom table (the DSP runs with its sound muted) | DSP | **Background only** | It costs no SH-4 or ARM time, but the map still crosses G2, and the SH-4 could blur the same data quickly | 4-5 steps and 2 memory steps per texel, so 25-32 texels per sample, which is 1.1-1.4 M texels a second. For 128 × 128 texels along one axis: 12-15 ms of DSP time (two axes double it). G2: 32 KB goes in in 5.7 ms and comes out in 6.7 ms | Program a 3-tap blur (each output mixes 3 neighbouring texels) with linear data, with the sound muted; compare the result with the SH-4's blur; time it with the one-sample interrupt |
| S2 | **ARM pacing clock** for the plan's background bake | ARM timers | **Yes, as a mechanism** | Timer A at 172 Hz gives the bake a tick with no polling from the SH-4. The one-sample interrupt (44,100 times a second) is too frequent for a heavy handler | 5.8 ms per tick | Count timer A overflows against the real-time clock over 60 s; time the ARM's interrupt entry and return |
| S3 | **ADPCM storage for bulk smooth tables** (height fields, sun tables), decoded on the SH-4 after the G2 read | the voices' format, SH-4 decoder | **Yes, as lossy storage** | 4 bits per value instead of 16 cuts the bytes crossing G2 by a factor of 4. It is not suitable for shadow bits or masks, because the compression error is in every value | 128 KB of 16-bit table takes 26 ms of G2; as 4-bit data it takes 6.5 ms. The SH-4's decode time is unmeasured | Encode the real height map on the host; measure the shading error; time both DMAs and the decode |
| S4 | **The voices as a hardware decompressor** into sound RAM: a voice decodes ADPCM, its output goes through MIXS into the DSP, and the DSP writes it to sound RAM; then a G2 DMA carries it to texture memory (AICA-023) | voices + DSP | **Crazy; low use** | It decodes with no CPU work, but only at the sample rate: one value per voice per sample, with at most 16 voices because there are 16 MIXS inputs. The result is 16-bit, so the G2 trip takes 4 times as long as the compressed data's would | 16 × 44,100 = 0.7 M values a second at most. A 32 KB result takes 6.5 ms of G2 to texture memory | Key one ADPCM voice into one MIXS; write it out with MWT (the DSP's instruction for writing a result to sound RAM, as `demo/psm/OFFLOAD_PLAN.md` describes it); compare it bit for bit with a decoder on the host; then try 16 voices |
| S5 | **DSP table lookup with interpolation** for a static curve (Fresnel, a highlight falloff) | DSP | **No**, not every frame | Data that changes for every vertex in every frame is limited by G2 | 32 lookups per sample, which is 1.4 M a second. But 6,600 vertices × 4 bytes is 26 KB, which costs 5.3 ms of G2 every frame | None needed unless a static set appears |
| S6 | **Sun visibility for each vertex, stored as tables of day intervals,** for static geometry (the occlusion-interval idea of `GPU_GEMS_NOTES.md`, chapter 13) | ARM | **Background; not better than the plan's ground map** | Storage is small; the ray marches are the cost. It is useful only for a moving sun, and the town's sun is fixed | 8,700 vertices × 4 time samples × 2 bytes = 70 KB, moved once in 14 ms. Ray marching: 8,700 × 64 steps × 8 instructions = 4.5 M instructions for each time sample, which is 0.3-0.9 s at 5-15 MIPS | Run the plan's bench B1 first, then run this next to the plan's height-field bake |
| S7 | Sun-path table, fog ramp, palette animation, noise for dither or grain | ARM or voices | **No** | These are small tables that the SH-4 can make faster than a G2 trip takes. The voices' noise is not documented as repeatable, and `sh4der_film.h` needs a pattern that depends only on the time and a seed | 1-9 KB: 0.2-1.7 ms each way | None |
| S8 | The voices' envelope or LFO (low-frequency oscillator) as an arithmetic unit | voices | **No** | The envelope can be read only one voice at a time, by register reads over G2, and the LFO wave has no read port | — | None |
| S9 | The DSP as a vertex transform (the plan's rejected idea, checked again against the manual) | DSP | **No** | The manual's step and memory counts agree with the plan's 9 vertices per sample; the G2 trip decides | 158 KB per frame: 28-32 ms of G2 | None |

**The strongest ideas, in order:** S2 gives the plan's background bake an exact tick at no SH-4 cost. S3 cuts the bytes crossing G2 by 4:1 for smooth bulk data, if the decode is cheap. S1 is the only real extra computing the sound chip adds, and only in the background.

**The honest summary:** the manual confirms the plan. The sound chip has real arithmetic, with a DSP that does 5.6 M multiply-adds a second and 64 interpolating voices, but every result for the picture must cross a 5 MB/s bus. Only work that is done once, or rarely, and kept small, pays.

## Reading notes

- **Superscripts lost in extraction.** The manual's text layer prints the pitch formula as "(210 + FNS)/210". The same text says one step of FNS is 1.69 cents, and its table gives FNS 60.9 for a semitone. Both fit a base of 1,024. So the "210" is 2 to the power 10 with the superscript flattened, not an error in the manual. Read formulas from the page image, not from the text layer.
- **The ring buffer's base step.** The DSP's ring buffer (a circular buffer in sound RAM) can start only at certain addresses. The manual gives the step between them as "1 K word" on one page (p.14) and as "4 K word" on another (p.32). Corlett's figure (one step = 2 KB = 1 K words) agrees with the first. This is DISPUTED until a console test writes at two bases and reads back.
- **Clock pin.** The manual's pin table says the master clock is 33 MHz. The system manual gives 33.8688 MHz, taken through a PLL (a clock-conversion circuit) to 22.5792 MHz (AICA-005). Both arrive at the same audio clock.
- **Filter Q.** The manual's filter section gives the filter's Q (its resonance) as 0 to 48 dB, while its register table and revision history give −3 to 20.25 dB. The register table is the later text.
- **RAM access blocks.** A register (MRWINH) can stop the DSP, the voices, the ARM or the SH-4 from reaching sound RAM. The manual says the ARM's own block cannot be undone by the ARM, and Corlett reports that setting it from the ARM locks the ARM up. Do not set that bit from the ARM.

## Open

These are the new questions. Each has a number in the [open questions](../open-questions.md) page:

- Does a muted DSP still compute and write as normal [Q59]? This matters for S1 and S4 (AICA-029).
- What is the step between the DSP ring buffer's possible base addresses [Q60] (AICA-031)?
- How many clocks does an ARM load from sound RAM really take, with and without voices playing [Q28] (AICA-007)? The question is sharper now that the length of the memory cycle is known.
- Does the ARM7DI have the ARM7TDMI's multiply timing [Q29] (AICA-008)?

## Related

- `demo/psm/OFFLOAD_PLAN.md` (the plan this extends), `demo/psm/ARM7_TOOLCHAIN_NOTES.md`
- [AICA ledger](../hardware/ledger-aica.md)
- [Bus and DMA ledger](../hardware/ledger-bus-dma.md)
- [Research notes](README.md)
