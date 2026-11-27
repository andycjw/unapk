#!/usr/bin/env python3
"""Strip ARM64 TBI (Top-Byte-Ignore) pointer-tag ORRs from Android 13/14/15 Bionic Scudo libc.so.

kwemu's software MMU does not mask top-byte VA tags (bits 56-63). Android's Scudo
allocator tags chunks using:
  orr xD, xN, #0x200000000000000  (encoding 0xb2470000 | rn<<5 | rd)
  orr xD, xN, #0x100000000000000  (encoding 0xb2480000 | rn<<5 | rd)
Rewriting those to `mov xD, xN` (0xaa0003e0 | rn<<16 | rd) disables TBI tagging cleanly.
"""
import struct
import sys


def main() -> int:
    if len(sys.argv) != 3:
        print(f"usage: {sys.argv[0]} <libc.so.orig> <libc.so.out>", file=sys.stderr)
        return 2
    src, dst = sys.argv[1], sys.argv[2]
    data = bytearray(open(src, "rb").read())
    patched = 0
    for off in range(0, len(data) - 3, 4):
        w = struct.unpack_from("<I", data, off)[0]
        top = w & 0xFFFFFC00
        if top in (0xB2470000, 0xB2480000):
            rn = (w >> 5) & 0x1F
            rd = w & 0x1F
            mov = 0xAA0003E0 | (rn << 16) | rd
            struct.pack_into("<I", data, off, mov)
            patched += 1
    with open(dst, "wb") as f:
        f.write(data)
    print(f"[patch_bionic_tbi] patched {patched} instructions: {src} -> {dst}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
