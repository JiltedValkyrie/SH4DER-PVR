#!/usr/bin/env python3
"""SH4DER-PVR: send a program to a network test build and print its result lines.
Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

    python tools/netload.py <console ip> <program.elf> [--listen-seconds N] [--window N]
        [--shots <folder>] [--tag <tag>]
    python tools/netload.py <console ip> --listen-only [--shots <folder>] [--tag <tag>]

--listen-only sends no program: it collects the lines and screenshots of the program already
running (one started from dcload, say). Every second the tool tells the console the address
and port it listens on, so lines and shots come here and not to dcload's PC address.

The program is a KallistiOS ELF linked at 0x8c010000. The tool flattens its loadable segments
into one image, sends it to the test running on the console (tools/netload/sh4der_netload.h)
in numbered 1024-byte packets under a new send ID, waits until the console says the image is
whole and right, then
prints every text line the new program sends back. Stop with Ctrl+C.

With --shots, each screenshot the program sends (sh4der_netshot) is saved in that folder as
<tag>-<name>.png. The tag is the part of the ELF's name after its last '-' unless --tag gives one.
Saving needs Pillow.
"""
import argparse
import os
import socket
import struct
import sys
import time
import zlib

import shot565

try:
    from PIL import Image
except ImportError:
    Image = None

MAGIC = 0x324e4853
PORT = 5000
LOG_PORT = 5001
CHUNK = 1024
BEGIN, DATA, END, HELLO = 1, 2, 3, 4
ACK_BEGIN, ACK_DATA, STATUS = 0x81, 0x82, 0x83
LOAD_ADDR = 0x8c010000
WINDOW = 8   # packets in flight; --window raises it
RETRY_S = 0.25
HEADER = "<6I"
HEADER_BYTES = 24
END_TRIES = 5
SHOT_BEGIN, SHOT_DATA, SHOT_END = 0x90, 0x91, 0x92


def flatten(path):
    d = open(path, "rb").read()
    if d[:4] != b"\x7fELF" or d[4] != 1 or d[5] != 1:
        raise SystemExit("not a 32-bit little-endian ELF: %s" % path)
    phoff, = struct.unpack_from("<I", d, 0x1c)
    phentsize, phnum = struct.unpack_from("<HH", d, 0x2a)
    segs = []
    for i in range(phnum):
        t, off, vaddr, paddr, filesz, memsz = struct.unpack_from("<6I", d, phoff + i * phentsize)
        if t == 1 and filesz:
            segs.append((paddr, off, filesz))
    if not segs:
        raise SystemExit("no loadable segment in %s" % path)
    lo = min(s[0] for s in segs)
    if lo != LOAD_ADDR:
        raise SystemExit("the program starts at 0x%08x, not 0x%08x" % (lo, LOAD_ADDR))
    top = max(s[0] + s[2] for s in segs)
    img = bytearray(top - lo)
    for paddr, off, filesz in segs:
        img[paddr - lo:paddr - lo + filesz] = d[off:off + filesz]
    return bytes(img)


def packet(kind, send_id, a=0, b=0, payload=b""):
    return struct.pack(HEADER, MAGIC, kind, send_id, a, b, 0) + payload


def unpack(r, send_id):
    """(kind, a, b) of a reply to this send, or None."""
    if len(r) < HEADER_BYTES:
        return None
    m, kind, rid, a, b, _ = struct.unpack_from(HEADER, r)
    if m != MAGIC or rid != send_id:
        return None
    return kind, a, b


def ask(sock, dest, pkt, send_id, want, tries=40):
    for _ in range(tries):
        sock.sendto(pkt, dest)
        end = time.time() + RETRY_S
        while time.time() < end:
            try:
                r, _ = sock.recvfrom(2048)
            except socket.timeout:
                break
            got = unpack(r, send_id)
            if got and got[0] == want:
                return got[1], got[2]
    raise SystemExit("no answer from the console at %s:%d" % dest)


def send_image(sock, dest, img, send_id, window):
    n = (len(img) + CHUNK - 1) // CHUNK
    crc = zlib.crc32(img) & 0xffffffff
    ask(sock, dest, packet(BEGIN, send_id, len(img), crc), send_id, ACK_BEGIN)
    todo = set(range(n))
    t0 = time.time()
    while todo:
        batch = sorted(todo)[:window]
        for c in batch:
            sock.sendto(packet(DATA, send_id, c, 0, img[c * CHUNK:(c + 1) * CHUNK]), dest)
        end = time.time() + RETRY_S
        while todo and time.time() < end:
            try:
                r, _ = sock.recvfrom(2048)
            except socket.timeout:
                break
            got = unpack(r, send_id)
            if got and got[0] == ACK_DATA:
                todo.discard(got[1])
        sys.stdout.write("\rsent %d of %d packets" % (n - len(todo), n))
        sys.stdout.flush()
    print("\n%d bytes in %.1f s" % (len(img), time.time() - t0))
    state = 0
    for _ in range(END_TRIES):
        state, _ = ask(sock, dest, packet(END, send_id), send_id, STATUS)
        if state != 0:
            break
        time.sleep(0.5)
    if state != 1:
        raise SystemExit("the console did not accept the image (state %d)" % state)
    print("image whole and checked: the console starts it at its next safe point")


class Shots:
    """Puts screenshot packets back together and saves each shot as a PNG."""

    def __init__(self, folder, tag):
        self.folder = folder
        self.tag = tag
        self.open = {}

    def flush(self):
        """Saves the shots whose end packet never came."""
        for s in self.open.values():
            self.save(s)
        self.open = {}

    def packet(self, r):
        _, kind, shot, a, b, pixel = struct.unpack_from(HEADER, r)
        body = r[HEADER_BYTES:]
        if kind == SHOT_BEGIN:
            name = body.split(b"\x00")[0].decode("latin-1")
            name = "".join(ch for ch in name if ch.isalnum() or ch in "-_") or "shot"
            self.open[shot] = {"w": a & 0xffff, "h": a >> 16, "n": b, "name": name, "got": {},
                              "pixel": pixel if pixel in (2, 4) else 2}
            print("shot %s: %d x %d coming" % (name, a & 0xffff, a >> 16))
        elif kind == SHOT_DATA and shot in self.open:
            self.open[shot]["got"][a] = body
        elif kind == SHOT_END and shot in self.open:
            self.save(self.open.pop(shot))

    def save(self, s):
        size = s["w"] * s["h"] * s["pixel"]
        data = bytearray(size)
        lost = 0
        for c in range(s["n"]):
            part = s["got"].get(c)
            if part is None:
                lost += 1
            else:
                data[c * CHUNK:c * CHUNK + len(part)] = part
        path = os.path.join(self.folder, "%s-%s.png" % (self.tag, s["name"]))
        if Image is None:
            print("shot %s: Pillow is missing, not saved" % s["name"])
            return
        shot565.to_image(data[:size], s["w"], s["pixel"]).save(path)
        note = ", %d of %d chunks lost (black)" % (lost, s["n"]) if lost else ""
        print("shot saved: %s%s" % (path, note))


def listen(seconds, sock, dest, send_id, shots):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("", LOG_PORT))
    s.settimeout(0.5)
    end = time.time() + seconds if seconds else None
    next_ping = 0.0
    try:
        while end is None or time.time() < end:
            if time.time() >= next_ping:
                # tells the program where to send lines and shots
                sock.sendto(packet(HELLO, send_id, LOG_PORT), dest)
                next_ping = time.time() + 1.0
            try:
                r, _ = s.recvfrom(2048)
            except socket.timeout:
                continue
            if len(r) >= HEADER_BYTES and struct.unpack_from("<I", r)[0] == MAGIC:
                if shots:
                    shots.packet(r)
                elif struct.unpack_from("<I", r, 4)[0] == SHOT_BEGIN:
                    print("a screenshot came in; give --shots <folder> to save it")
                continue
            print(r.decode("latin-1").rstrip())
            sys.stdout.flush()
    except KeyboardInterrupt:
        pass
    if shots:
        shots.flush()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("ip")
    ap.add_argument("elf", nargs="?")
    ap.add_argument("--listen-only", action="store_true",
                    help="send no program; collect the running program's lines and shots")
    ap.add_argument("--listen-seconds", type=int, default=0)
    ap.add_argument("--window", type=int, default=WINDOW,
                    help="packets sent before waiting for answers (default %d)" % WINDOW)
    ap.add_argument("--shots", help="folder for the screenshots the program sends")
    ap.add_argument("--tag",
                    help="names the screenshots (default: the ELF name after its last '-')")
    a = ap.parse_args()
    if not a.elf and not a.listen_only:
        ap.error("give a program to send, or --listen-only")
    shots = None
    if a.shots:
        os.makedirs(a.shots, exist_ok=True)
        tag = a.tag or (os.path.splitext(os.path.basename(a.elf))[0].rsplit("-", 1)[-1]
                        if a.elf else "shot")
        shots = Shots(a.shots, tag)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(0.05)
    dest = (a.ip, PORT)
    send_id = int.from_bytes(os.urandom(4), "little") | 1
    if not a.listen_only:
        send_image(sock, dest, flatten(a.elf), send_id, max(1, a.window))
    listen(a.listen_seconds, sock, dest, send_id, shots)


if __name__ == "__main__":
    main()
