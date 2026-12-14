---
title: Network test kit
tags: [method, test, network, screenshot]
updated: 2026-12-13
sources: [tools/netload/sh4der_netload.h, tools/netload/sh4der_assetopen.h, tools/netload/sh4der_netrun.h, tools/netload/sh4der_testmenu.h, tools/netload.py, tools/shot565.py, tools/shotstitch.py]
---
# Network test kit

**What you will learn:** how a console test takes its next program over the network without a reset, sends its result lines and screenshots back to the PC, and ends cleanly.
**For:** a programmer running test programs on a Dreamcast with a broadband adapter and dcload-ip.

The kit is for test builds only, made with `NETRUN=1` (each demo's `build.py --netrun`). It is never on a disc and is not part of the visual effects library. Its code is in `tools/netload/`. The one exception is the file opener, which a disc build keeps with its PC side left out.

| Part | Files | What it does |
| --- | --- | --- |
| Loader | `sh4der_netload.h`, `sh4der_netload.c`, PC side `tools/netload.py` | Takes the next program over UDP, checks it, starts it at a safe point; sends result lines and screenshots to the PC |
| Test exit | `sh4der_netrun.h`, PC side `tools/netrun_dcload.py` | Switches off what a finished test left on and starts dcload-ip again, so the console takes the next program |
| Test menu | `sh4der_testmenu.h` | A page that lists a program's tests; holding A, B, X and Y returns to it from any test |
| File opener | `sh4der_assetopen.h`, `sh4der_assetopen.c` | Opens each file from the disc, or from the PC through dcload when it is not on the disc |

## Sending the next program

1. Build the test with `--netrun`. Its program calls `sh4der_netload_start(cleanup)` once, and `sh4der_netload_poll()` between scenes.
2. On the PC, run `python tools/netload.py <console ip> <program.elf>`. The tool sends the program in numbered packets and waits until the console says it arrived whole and correct.
3. At its next safe point the running test calls `cleanup`, shuts the network down and starts the new program.
4. The tool then prints the new program's result lines. `--listen-only` sends nothing and only collects lines and screenshots, for a program started some other way.

Every second the PC tool tells the console which address and port it listens on, and lines go there. Until it has heard from the tool, the console sends them to the PC that dcload names.

## Taking screenshots

`sh4der_netshot(name)` copies the picture on screen out of video memory by PVR DMA and sends it to the PC. Call it between scenes, after the render has finished. It works in the 16-bit RGB565 display mode and in the 32-bit mode; any other mode is refused with a line.

| Way | Set up with | What the PC gets |
| --- | --- | --- |
| UDP packets (the default) | `tools/netload.py ... --shots <folder>` | `<tag>-<name>.png` in the folder |
| A file through dcload | `sh4der_netshot_files("/pc/j/<folder>/<tag>-")` once, after `sh4der_netload_start` | `<tag>-<name>.raw` (RGB565) or `<tag>-<name>.raw32` (32-bit) |

dcload hands the PC the path after `/pc` unchanged. A Windows build of `dc-tool-ip` opens it on its own current drive, so `/pc/j/shots/` is `\j\shots\` on the drive it was started from. To save on another drive, link a folder on that drive to it once, for example `mklink /J D:\j J:\` when `dc-tool-ip` runs from D:. The folder must already exist.

A raw file is the pixel rows, top row first, with no header. A `.raw` pixel is two bytes, little-endian RGB565. A `.raw32` pixel is four bytes in the order blue, green, red, unused. The RGB565 path has been run on a console; the 32-bit byte order has not been seen on one yet (ledger VID-017).

The PC tools need Pillow and check themselves with `--self-test`:

| Tool | What it does |
| --- | --- |
| `tools/shot565.py <files or folders>` | Makes a PNG of each `.raw` and `.raw32` file, next to it. `--width` when the screen is not 640 wide. |
| `tools/shotstitch.py <top-left> <top-right> <bottom-left> <bottom-right> <out.png>` | Joins four quarter shots with no overlap into one picture twice as wide and twice as high: four 640 x 480 quarters of one still picture make 1280 x 960. Each quarter can be `.raw`, `.raw32` or a PNG. |

## Reading files from the disc or the PC

A program that sends every file open through one call can run from a disc, or over dcload-ip with its files still on the PC, with no rebuild. The call (`sh4der_assetopen.h`) first tries the file on the disc, `/cd/<path>`. When that fails, it tries the same path in a folder on the PC, through dcload, without printing an error.

1. Open every file through `sh4der_asset_open(path, mode)`, which works like KallistiOS's `fs_open`, or `sh4der_asset_fopen(path, mode)`, which works like `fopen`. A path is on the disc when it starts with `/cd/` or has no leading `/`: `"/cd/maps/a10.bin"` and `"maps/a10.bin"` are the same file. Any other path, such as `/pc/...` or `/rd/...`, is opened as it is, with no fallback. To keep a file on the disc only (a disc swap, for example), open it with `fopen` directly. Link `tools/netload/sh4der_assetopen.c`.
2. Name the PC folder once at start-up with `sh4der_asset_pc_root("/pc/j/dev/game/disc")`, or build with `-DSH4DER_ASSET_PC_ROOT='"/pc/j/dev/game/disc"'`. The folder holds the same files the disc would. Write it with `/pc/`, a lower-case drive letter and no colon, and start `dc-tool-ip` from a drive where that letter links to the right drive (see the note on `/pc` paths under "Taking screenshots" above).
3. For a release disc, build with `-DSH4DER_ASSET_DISC_ONLY`. The PC side is then left out, so the disc never touches the network.

The first file read from the disc prints `files: reading from the disc (/cd)`. The first file read from the PC prints `files: not on the disc, reading from the PC (<folder>)`. No other line is printed, so the log shows where the program reads from without a line per file. `sh4der_asset_last()` says where the last file came from.

Only a file opened for reading falls back to the PC. A file opened for writing is opened where its path says.

## Ending a test

`sh4der_netrun_exit()` puts the DMA channels and interrupts off, copies a fresh dcload-ip over the old one and starts it, as a boot does. The demo build scripts make the copy with `tools/netrun_dcload.py` for `--netrun`. dcload-ip has its own licence, and its copy lives only in network test programs.

## Settings

| Name | Default | Meaning |
| --- | --- | --- |
| SH4DER_NETLOAD_PORT | 5000 | The console listens here for programs and for the PC tool's address |
| SH4DER_NETLOAD_LOG_PORT | 5001 | Where lines and UDP shots go until the PC tool names its own port |
| SH4DER_NETLOAD_CHUNK | 1024 | Payload bytes in one packet |
| SH4DER_NETLOAD_MAGIC | 0x324e4853 | First word of every packet ("SHN2") |
| SH4DER_NETLOAD_TIMEOUT_MS | 5000 | A program send that goes quiet this long is thrown away |
| SH4DER_NETRUN_LOAD | 0x8c004000 | Where dcload-ip lives and starts |
| SH4DER_NETRUN_DMAC_CH0 | 0xffa0000c | Control register of DMA channel 0 |
| SH4DER_NETRUN_DMAC_STEP | 16 | Bytes between one channel's control register and the next |
| SH4DER_NETRUN_DMAC_CHANS | 4 | DMA channels stopped on exit |
| SH4DER_NETRUN_DMAOR | 0xffa00040 | The DMA controller's operation register |
| SH4DER_NETRUN_ASIC_WORDS | 9 | Interrupt mask words cleared on exit |

## Pitfalls

- The kit copies with SH4ZAM's `shz_memcpy` and `shz_memmove`. A program that builds `sh4der_netload.c` must also link SH4ZAM's `shz_mem_sh4.s`, or the link fails.
- A screenshot stops the program for as long as the copy and the send take, so take it outside anything being timed.
- UDP can lose packets. A lost part of a shot comes out black, and `netload.py` says how many parts were lost.
- A firewall on the PC that blocks UDP coming in to Python stops lines and UDP shots from reaching `netload.py`, while dcload's own console still works. Shots written as files through dcload avoid this.
- The loader formats its lines with `snprintf`. That is fine for a line per test or per shot, not for a line every frame.
