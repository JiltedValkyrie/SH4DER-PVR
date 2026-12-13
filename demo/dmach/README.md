# DMA channel spike

A console test that copies textures between RAM and video memory four ways and compares their speed: the graphics chip's own DMA (PVR-DMA), channels 1 and 3 of the SH-4's own DMA controller (the DMAC), and DMAC channel 2 into the tile accelerator's texture window. Every copy is checked word for word. It answers one question: which way is fastest for texture swaps, alone, beside a frame's vertices, or two at once?

## The textures

The same six textures as the [PVR DMA queue spike](../dmaq/README.md), at their real sizes, written as C arrays at build time by `demo/dmaq/tools/dq_assets.py`: three 640 x 480 title pictures (614,400 bytes each), box art at 512 x 512 and 256 x 256, and a 128 x 128 icon.

## The four ways of copying

| Way | What drives it | Video memory address it uses |
|---|---|---|
| PVR-DMA | SH4DER-PVR's pvrx calls (`sh4der_pvrx_vram_upload_start`, `_download_start`), the end taken from its interrupt | The 64-bit area, `0x04000000` + the texture's offset (`SH4DER_PVRX_AREA_64`) |
| CH1, CH3 | The DMAC's registers, written by the spike: auto request, 32-byte units, both addresses counting up, the end read from the channel's end flag | The same window, as an SH-4 physical address: `0x04000000` + offset. `pvr_mem_malloc` hands out `0xa4000000` + offset, which maps there |
| TAWIN | KallistiOS's `pvr_txr_load_dma`: DMAC channel 2 feeds the tile accelerator's texture window in burst mode, the end taken from pvr_dma's callback | The texture window for the 64-bit path, `0x11000000` + offset, which writes into the same 64-bit area |

The DMAC channels run in cycle steal mode: the channel hands the bus back after every 32 bytes. The "CH1 burst" rows run channel 1 in burst mode, where it keeps the bus until the piece ends.

Channel 2 is KallistiOS's DMA for the tile accelerator. The spike sends its vertices through the store queues, so channel 2 is idle, and the TAWIN rows use it only between scenes, never while a scene is open. The texture window can only be written, so TAWIN has upload rows and no download rows; each upload is read back by PVR-DMA. Channel 0 is touched only through the pvrx calls. At the start of a round the spike saves the four registers of channels 1, 2 and 3 (source, destination, count and control) and channel 2's end-interrupt handler, and at the end it writes them back and reads them again. Channel 2 is left alone at the end if a TAWIN copy may still be running. KallistiOS's channel 2 copy runs in burst mode, which holds the SH-4 until the copy is almost done, so each TAWIN row also shows how long the SH-4 spent inside the start calls. The TAWIN copies run after a scene's finish, while the PVR renders that scene. Whether writing the texture window during a render is allowed on hardware is not known; the word-for-word check and the TA error counts are what show it. A channel that holds a running copy at the start is left alone and its rows are skipped. DMAOR, the register shared by all four channels, is only read. If a piece leaves an address error flag in it, the value read at the start is written back so the other channels run again, and that channel's later rows are skipped.

## What a row does

A row copies all six textures in one direction, in pieces of 8 KB or 32 KB. Each piece is timed from the moment it was started to its end, and the row's rate is its bytes over the sum of those times. The page gives it in KB per ms (1,024 bytes) and in MB per s (1,000,000 bytes); 1 KB per ms is 1.024 MB per s.

Every copy is checked so that a copy which did nothing shows as wrong:

- Before an upload, video memory is filled with a marker pattern. After it, PVR-DMA reads the texture back and it is compared word for word (32-bit words) with the original.
- Before a download, PVR-DMA puts the texture in video memory and the RAM buffer is filled with the marker. After it, the buffer is compared.

These filling and reading-back copies are not timed.

| Load | What runs beside the copies |
|---|---|
| none | Nothing: no scenes, no vertices |
| verts | One scene per frame with 12,288 vertices sent through the store queues. Copies start only after the scene's finish, while the PVR renders it, for up to 8 ms per frame, and end before the next scene begins |
| OVERLAP | **Not the rule, and it may hang the console.** This is the case the DMA queue exists to prevent, so these rows run last. Copies start inside the scene and run while the vertices are sent. The TAWIN row ("TA OVERLAP") is among them: its start call holds the SH-4 until the copy is nearly done, so few vertices go out while it runs. The channel is read after every strip of vertices; each read that finds a copy running is counted as "busy", and the next piece starts there. A piece's end is seen at the next strip, so its time is a little long |

CH1+PVR runs channel 1 and PVR-DMA at the same time, each on its own place in video memory and its own RAM buffer, with no load. Its line on the page gives the rate of the two together and each one's own rate.

## The result page

The program boots into the round. When it ends, the result page appears. A and B turn the pages; Start runs the round again. If a PVR-DMA or TAWIN copy never ended, Start is turned off, since that copy may still be writing.

| Line | What it shows |
|---|---|
| PASS / FAIL | The wrong words over every checked texture, and how many rows ran or were skipped |
| DMAOR, ch1, ch2, ch3 | The registers at the start, whether each channel and channel 2's end-interrupt handler were restored, and how often DMAOR was written back |
| One line per row | Way and load, direction (up: RAM to video memory, dn: video memory to RAM), piece size, rate in KB per ms and MB per s, wrong words, busy reads inside a scene, and whether the tile accelerator ran out of room (`-` for rows with no vertices) |
| CH1+PVR lines | The two together, and each way's own rate |
| TA lines | The tile accelerator's error counts for the vertices alone, and for each OVERLAP row |
| Two graphs | The rates for 8 KB and 32 KB pieces, up and down |

## Building

Source KallistiOS's `environ.sh` first, then:

    python demo/dmach/build.py --tag <new tag> --art-python <python with Pillow and numpy>

The host checks run first: `tools/check_waits.py`, `tools/check_clears.py`, and a scan of `dmach_spike.c` that fails on `memcpy`, `memset`, a `<math.h>` call, or a printf-family call outside the result page. Then it writes the textures into `build/dmach/assets-<tag>/` and builds `build/dmach/sh4der-dmach-<tag>.elf`. It builds no disc.

## Running over the network

A build made with `--netrun` prints its result as text and then starts dcload-ip again, so the console takes the next program. The ELF carries a copy of the dcload-ip binary for this (`--dcload <dcload.bin>`, or the `DCLOAD_BIN` variable). dcload-ip has its own licence. The copy is in network test ELFs only, never in a disc or in the library.
