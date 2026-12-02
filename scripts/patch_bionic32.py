#!/usr/bin/env python3
"""Patch 32-bit Android Bionic's __NR_personality (syscall 136) stub to return 0.
unkernel's AArch64-only kernel rejects PER_LINUX32 with EINVAL, which causes
32-bit Android linker / libc.so __libc_init_common to abort on startup even
though qemu-arm already handles 32-bit execution and uname -m = armv7l."""
import struct
import sys

# ARM32 Bionic syscall stub prologue:
#   mov ip, r7; ldr r7, [pc, #20]; svc #0; mov r7, ip
STUB_PREFIX = bytes.fromhex("07c0a0e114709fe5000000ef0c70a0e1")
NR_PERSONALITY = 136
# Replacement: mov r0, #0; bx lr
RET_ZERO = struct.pack("<II", 0xE3A00000, 0xE12FFF1E)

def patch_file(src_path, dst_path):
    buf = bytearray(open(src_path, "rb").read())
    patched = 0
    idx = 0
    while True:
        p = buf.find(STUB_PREFIX, idx)
        if p < 0:
            break
        if p + 36 <= len(buf):
            (nr,) = struct.unpack_from("<I", buf, p + 32)
            if nr == NR_PERSONALITY:
                buf[p:p + 8] = RET_ZERO
                patched += 1
        idx = p + 4
    open(dst_path, "wb").write(buf)
    print(f"  [patch_bionic32] {dst_path}: patched {patched} __NR_personality stub(s)")

if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <src> <dst>", file=sys.stderr)
        sys.exit(2)
    patch_file(sys.argv[1], sys.argv[2])
