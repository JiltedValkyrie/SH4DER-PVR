#!/usr/bin/env python3
"""SH4DER-PVR: write a dcload-ip binary as a C array for the network test builds (NETRUN=1).
Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

    python tools/netrun_dcload.py <dcload.bin> <out.c>

The array is sh4der_netrun_dcload (32-byte aligned) with its length in sh4der_netrun_dcload_size.
tools/netload/sh4der_netrun.h copies it back to its load address when a test finishes. dcload-ip has
its own licence: it goes into network test ELFs only, never into a disc or into this library.
"""
import sys


def main():
    src, dst = sys.argv[1], sys.argv[2]
    data = open(src, "rb").read()
    pad = (-len(data)) % 4
    padded = data + b"\0" * pad
    words = [int.from_bytes(padded[i:i + 4], "little") for i in range(0, len(padded), 4)]
    lines = ["/* made by tools/netrun_dcload.py: do not edit */", "#include <stdint.h>", "",
             "const uint32_t sh4der_netrun_dcload_size = %du;" % len(data),
             "const uint32_t sh4der_netrun_dcload[%d] __attribute__((aligned(32))) = {"
             % len(words)]
    for i in range(0, len(words), 8):
        lines.append("    " + ", ".join("0x%08xu" % w for w in words[i:i + 8]) + ",")
    lines.append("};")
    open(dst, "w", newline="\n").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
