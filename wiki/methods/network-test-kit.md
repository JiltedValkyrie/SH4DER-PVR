---
title: Network test kit
tags: [method, test, screenshot]
updated: 2026-12-14
sources: [tools/netload/sh4der_netload.h, tools/netload/sh4der_netload.c, tools/netload/sh4der_assetopen.h, tools/netload/sh4der_assetopen.c, tools/netload/sh4der_netrun.h, tools/netload/sh4der_testmenu.h, tools/shot565.py, tools/shotstitch.py]
---
# Network test kit

**What you will learn:** how a test program ends so that dcload-ip comes back on the console, how to send the next program from the PC, how a test gets its screenshots to the PC, and how a test reads files from the disc or the PC.
**For:** a programmer running test programs on a Dreamcast with a broadband adapter and dcload-ip.

| Part | Files | Use |
| --- | --- | --- |
| Screenshot files | `sh4der_netload.h`, `sh4der_netload.c` (`sh4der_netshot`, `sh4der_netshot_files`) | Used. A screenshot is written as a file through dcload |
| File opener | `sh4der_assetopen.h`, `sh4der_assetopen.c` | Used. Opens each file from the disc, or from the PC through dcload |
| Test menu | `sh4der_testmenu.h` | Used. A page that lists a program's tests |
| Loader | `sh4der_netload.h`, `tools/netload.py` | Not used here. See the note below |
| Fallback exit | `sh4der_netrun.h`, `tools/netrun_dcload.py` | Parked. See the note below |

## Ending a test

Every test and demo program, when it is done, shuts down what it started and returns from `main`. dcload-ip then comes back on the console, and the next program is sent from the PC with dc-tool-ip. No program waits for another one over the network.

To end a program:

1. Let the last scene finish. Do not begin another one.
2. Call `sh4der_pvrx_wait_idle()`, so the last frame has been drawn before the PVR is shut down.
3. Shut down what the program started: a DMA queue with `sh4der_dmaq_shutdown()` (call it until it returns 1), the shadow shafts with `sh4der_shafts_shutdown()`, the glow with `sh4der_glow_free()`, and any sound or threads.
4. Call `pvr_shutdown()`.
5. Return from `main`.

A program that never returns from `main`, such as a menu loop with no way out, keeps dcload-ip from coming back. Give every test a button or a time that leads to the steps above. The demo ends on START.

## Sending the next program

1. Stop any dc-tool-ip still running on the PC. Only one may run at a time.
2. On the PC, start a fresh dc-tool-ip from `D:\`: `J:\dev\tools\dc-tool-ip\dc-tool-ip.exe -t <console address> -x <file.elf>`. Starting it from `D:\` makes the `/pc/j/` paths reach `J:\`.
3. Run it in the background and send its output to a log file on `J:`, so the console's lines stay on the PC.
4. Each send needs a fresh dc-tool-ip.

## Running a test in Flycast instead

When the console is not available, run the same ELF in the Flycast emulator, hidden, with its lines saved to a log:

```
powershell -File tools/flycast_run.ps1 -Elf build/upload_dc_test.elf -Log J:\dev\kosmos-scratch\flycast\upload.log -Done "shutting down"
```

Flycast opens no window. With no dcload present, KallistiOS sends `printf` to the serial port, and the script saves it to the log. The run stops when a line contains the `-Done` text, when Flycast exits, or after `-Seconds` (120 by default), and the script then stops Flycast. It needs the console copy of the emulator, `flycast-serial-*.exe`, beside `flycast.exe`: the stock exe opens its own window for that output.

What Flycast does not give you:

| Missing | Why |
| --- | --- |
| Screenshots through dcload | There is no `/pc`, so `sh4der_netshot` reports the shot as failed |
| Timings that count | The emulator's timings are not the console's; only a console run goes in the hardware ledger |
| Hardware faults | An unaligned access or a PVR fault that hangs the console may run fine here |

## Lines and screenshots

A program prints its result lines with `printf`. Through dcload they appear in the output of dc-tool-ip. Print once per event, or about once a second. A `printf` every frame slows the frame down.

A screenshot is written as a file on the PC through dcload. Set the file's name prefix once, then take each shot between scenes, after the render has finished:

1. Call `sh4der_netshot_files("/pc/j/dev/kosmos-scratch/pvr-shots/<tag>-")` once, at start-up.
2. Call `sh4der_netshot("<name>")` between scenes. It copies the picture on screen out of video memory by PVR DMA and writes it as a file.

It works in the 16-bit RGB565 display mode and in the 32-bit mode. Any other mode is refused.

dcload hands the PC the path after `/pc` unchanged. A Windows build of `dc-tool-ip` opens it on its own current drive, so `/pc/j/shots/` is `\j\shots\` on the drive it was started from. To save on another drive, link a folder on that drive to it once, for example `mklink /J D:\j J:\` when `dc-tool-ip` runs from D:. The folder must already exist.

The files:

| Mode | File name | What it holds |
| --- | --- | --- |
| RGB565 | `<tag>-<name>.raw` | The pixel rows, top row first, no header. Two bytes a pixel, little-endian RGB565 |
| 32-bit | `<tag>-<name>.raw32` | The pixel rows, top row first, no header. Four bytes a pixel: blue, green, red, unused |

The 32-bit byte order has not yet been checked on a console. Check a `.raw32` picture against the screen before you trust it.

The PC tools need Pillow and check themselves with `--self-test`:

| Tool | What it does |
| --- | --- |
| `tools/shot565.py <files or folders>` | Makes a PNG of each `.raw` and `.raw32` file, next to it. `--width` when the screen is not 640 wide |
| `tools/shotstitch.py <top-left> <top-right> <bottom-left> <bottom-right> <out.png>` | Joins four quarter shots with no overlap into one picture twice as wide and twice as high. Each quarter can be `.raw`, `.raw32` or a PNG |

A screenshot stops the program while the copy and the write take. Take it outside any code that is timed.

The DMA queue (`sh4der_dmaq`) owns whichever channel it runs on. Run on the PVR's channel, it refuses the copy a screenshot needs, so every shot fails. In a build that takes screenshots, run the queue on `SH4DER_DMAQ_CH3`.

Every dcload call (a `printf`, a file open, a write, a close) keeps the console's interrupts off until the PC has answered, which takes a few milliseconds and sometimes over 20. `sh4der_netshot` writes its file in pieces of 4 KB, so the program's interrupts can run between them. Write any big file the same way. The measured call times are in the hardware ledger (`wiki/hardware/ledger-pvr.md`).

## Reading files from the disc or the PC

A program that sends every file open through one call can run from a disc, or over dcload-ip with its files still on the PC, with no rebuild. The call (`sh4der_assetopen.h`) first tries the file on the disc, `/cd/<path>`. When that fails, it tries the same path in a folder on the PC, through dcload, without printing an error.

1. Open every file through `sh4der_asset_open(path, mode)`, which works like KallistiOS's `fs_open`, or `sh4der_asset_fopen(path, mode)`, which works like `fopen`. A path is on the disc when it starts with `/cd/` or has no leading `/`: `"/cd/maps/a10.bin"` and `"maps/a10.bin"` are the same file. Any other path, such as `/pc/...` or `/rd/...`, is opened as it is, with no fallback. To keep a file on the disc only (a disc swap, for example), open it with `fopen` directly. Link `tools/netload/sh4der_assetopen.c`.
2. Name the PC folder once at start-up with `sh4der_asset_pc_root("/pc/j/dev/game/disc")`, or build with `-DSH4DER_ASSET_PC_ROOT='"/pc/j/dev/game/disc"'`. Under MSYS2, prefer the call: MSYS2 rewrites a `/pc/...` path on the command line into `C:/msys64/pc/...`, so the fallback silently looks in the wrong folder. If you use the define there, set `MSYS2_ARG_CONV_EXCL='-DSH4DER_ASSET_PC_ROOT'` for the build. The folder holds the same files the disc would. Write it with `/pc/`, a lower-case drive letter and no colon, and start `dc-tool-ip` from a drive where that letter links to the right drive (see the note on `/pc` paths under "Lines and screenshots" above).
3. For a release disc, build with `-DSH4DER_ASSET_DISC_ONLY`. The PC side is then left out, so the disc never touches the network.

The first file read from the disc prints `files: reading from the disc (/cd)`. The first file read from the PC prints `files: not on the disc, reading from the PC (<folder>)`. No other line is printed, so the log shows where the program reads from without a line per file. `sh4der_asset_last()` says where the last file came from.

Only a file opened for reading falls back to the PC. A file opened for writing is opened where its path says.

## Not used here: the UDP loader

`tools/netload.py` sends a program over UDP, and the loader in `tools/netload/sh4der_netload.c` takes it and sends lines and screenshots back over UDP. No test here uses either one. Programs are sent with dc-tool-ip, as described above, and lines and screenshots go through dcload.

If the loader is used again, the PC's firewall must let Python receive UDP on the local network. On one PC, the program send printed `no answer from the console` while the console was listening, because the console's replies did not get back through the firewall. This page does not change the firewall.

## Parked: the restart of dcload-ip

`sh4der_netrun_exit()` turns off what a test left switched on, copies a fresh dcload-ip over the old one and starts it. It is for a program that has overwritten dcload-ip's memory. No build step puts a dcload-ip copy into a program, so no demo calls it.

dcload-ip has its own licence. Its copy goes only into test programs, never onto a disc and never into this library.
