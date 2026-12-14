/* SH4DER-PVR: a network loader for test builds, so a new program can be sent without a reset.
   tools/netload/sh4der_netload.h, tools/netload/sh4der_netload.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: KallistiOS (its BBA network), SH4ZAM (link shz_mem_sh4.s).
   Runs on KallistiOS (the KallistiOS licence, see its own LICENSE). Nothing of KallistiOS is
   copied or changed.
   Wiki: wiki/methods/network-test-kit.md

   What it is. A test built with NETRUN=1 listens on a UDP port in a thread of its own. A PC
   sends a program in numbered packets (tools/netload.py). The loader checks the whole image
   against its checksum, and at the next safe point of the test it shuts the test down and
   starts the new program. Result lines go back to the PC over the same network.

   How to use it.
   1. Build with KOS_INIT_FLAGS(INIT_DEFAULT), without INIT_NET, and link
      tools/netload/sh4der_netload.c. The loader starts and stops the network itself, and draws each
      start-up step on screen, where it can be read even when no network works.
   2. Call sh4der_netload_start(cleanup) once. cleanup turns off whatever the test turned on
      (the PVR, a DMA queue); it runs just before the new program starts, outside any scene.
   3. Call sh4der_netload_poll() between scenes, where a scene cannot be open. When a complete
      image is waiting it does not return.
   4. Send result lines with sh4der_netload_log(). They go to printf, and to the PC that last
      sent a HELLO (tools/netload.py sends one every second), at the port it named. Before any
      HELLO they go to the PC dcload names, at SH4DER_NETLOAD_LOG_PORT.
   5. Take a screenshot with sh4der_netshot(name) between scenes, after the last render has
      finished. It reads the picture on screen back from video memory by PVR DMA, in the
      16-bit RGB565 display mode or the 32-bit one, and sends it to the PC. By UDP the PC saves
      it as <tag>-<name>.png (tools/netload.py --shots <folder>). After
      sh4der_netshot_files(prefix) it is written as a file on the PC through dcload instead,
      and tools/shot565.py makes a PNG of it. The program links src/sh4der_pvrx.c for the
      copy. A shot takes the program away from its frames for a while, so take it outside
      anything being timed. A program running the DMA queue (sh4der_dmaq) on the PVR's
      channel makes every shot fail, because the queue owns that channel; run the queue on
      SH4DER_DMAQ_CH3 in a build that takes shots.

   The DMA state a program leaves behind is reset twice: just before the jump, and at the new
   program's sh4der_netload_start, which first shows what it found. KallistiOS takes the BIOS's
   settings of DMAOR and channel 2 for granted on a Dreamcast and never writes them itself.

   The loader formats its lines with snprintf: fine for a line per test, per pass or per
   shot, never for a line every frame.

   A send that stops part-way (the PC tool killed, packets lost) is thrown away after
   SH4DER_NETLOAD_TIMEOUT_MS without packets, and the loader keeps listening. The checksum is
   checked again just before the program starts, so a partial or wrong image never runs.

   The image is the program as a flat binary linked at 0x8c010000 (tools/netload.py makes it
   from an ELF). Network test builds only: never a disc. */

#ifndef SH4DER_NETLOAD_H
#define SH4DER_NETLOAD_H

#include <stdint.h>

#define SH4DER_NETLOAD_PORT      5000u   /* the PC sends here */
#define SH4DER_NETLOAD_LOG_PORT  5001u   /* the PC listens here for result lines */
#define SH4DER_NETLOAD_CHUNK     1024u   /* payload bytes in one packet */
#define SH4DER_NETLOAD_MAGIC     0x324e4853u   /* "SHN2" */
#define SH4DER_NETLOAD_TIMEOUT_MS 5000u  /* a send quiet this long is thrown away */

/* Every packet starts with six words: magic, type, send ID, a, b, 0. The PC picks a new
   nonzero send ID per send; a BEGIN with a new ID replaces any unfinished image. A screenshot
   packet's sixth word is its bytes per pixel: 2 for RGB565, 4 for 32-bit. */
enum {
    SH4DER_NETLOAD_BEGIN = 1,    /* PC: a = total length, b = checksum */
    SH4DER_NETLOAD_DATA = 2,     /* PC: a = chunk number, then the payload */
    SH4DER_NETLOAD_END = 3,      /* PC: asks whether the image is whole */
    SH4DER_NETLOAD_HELLO = 4,    /* PC: a = the port it listens on for lines and shots */
    SH4DER_NETLOAD_ACK_BEGIN = 0x81,
    SH4DER_NETLOAD_ACK_DATA = 0x82,
    SH4DER_NETLOAD_STATUS = 0x83, /* test: a = one of the states below */
    /* A screenshot, test to PC; the send ID word holds the shot's number. */
    SH4DER_NETLOAD_SHOT_BEGIN = 0x90, /* a = width | height << 16, b = chunks; payload: name */
    SH4DER_NETLOAD_SHOT_DATA = 0x91,  /* a = chunk number, b = chunks; payload: pixel rows */
    SH4DER_NETLOAD_SHOT_END = 0x92    /* a = chunks */
};

enum {
    SH4DER_NETLOAD_NOT_WHOLE = 0,
    SH4DER_NETLOAD_WHOLE = 1,    /* whole and right: it starts at the next safe point */
    SH4DER_NETLOAD_BAD_CRC = 2   /* whole but wrong: thrown away */
};

typedef void (*sh4der_netload_cleanup_t)(void);

/* Starts the listening thread. Returns 1 when it runs. */
int sh4der_netload_start(sh4der_netload_cleanup_t cleanup);

/* 1 when a whole, checked image is waiting. */
int sh4der_netload_ready(void);

/* At a safe point: starts the waiting program, or returns at once when none is waiting. */
void sh4der_netload_poll(void);

/* A start-up line, drawn on screen and sent to dcload's console. Call it only before
   sh4der_netload_start, while dcload still owns the network adapter. */
void sh4der_netload_mark(const char *what);

/* A line saying `what`, then the DMA registers (DMAOR, channels 1 to 3, channel 2's TA side,
   PVR DMA, the pending ends and the interrupt masks), to the PC and to printf. */
void sh4der_netload_dma_log(const char *what);

/* One text line to the PC and to printf. */
void sh4der_netload_log(const char *line);

/* A screenshot of the picture on screen, sent to the PC under `name` (letters, digits, '-' and
   '_'). Call it between scenes, after the render finished. 0 sent; -1 when there is no PC, the
   screen is neither RGB565 nor 32-bit, no buffer could be had, or the copy failed (a line
   says which).
   UDP drops packets now and then: the PC fills a lost chunk with black and says so. */
int sh4der_netshot(const char *name);

/* Sends later shots as files instead, written through dcload's file calls: <prefix><name>.raw
   in the RGB565 mode, <prefix><name>.raw32 in the 32-bit mode. dcload passes the path after
   /pc to the PC unchanged; a Windows dc-tool-ip opens it on its own drive, so "/pc/j/shots/"
   is \j\shots\ there (wiki/methods/network-test-kit.md). The folder must exist. Both files are the pixel rows, top row first, with no header. A .raw
   pixel is two bytes, little-endian RGB565. A .raw32 pixel is four bytes in the order blue,
   green, red, unused, as the PVR stores it. tools/shot565.py makes PNGs of both. NULL goes
   back to UDP. The prefix string must outlive the shots. */
void sh4der_netshot_files(const char *prefix);

#endif /* SH4DER_NETLOAD_H */
