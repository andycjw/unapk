#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROFILE="${1:-terra-battle}"
APK_PATH="${2:-}"
shift $(( $# >= 2 ? 2 : $# )) || true

BUILD_ROOT="${UNAPK_BUILD_ROOT:-$ROOT/build}"
SYSIMG="${ANDROID_SYSIMG:-}"
BIONIC_DIR="${BIONIC_DIR:-}"
CA_DER="${UNAPK_CA_DER:-}"

while [ $# -gt 0 ]; do
  case "$1" in
    --android-sysimg) SYSIMG="$2"; shift 2 ;;
    --bionic-dir)     BIONIC_DIR="$2"; shift 2 ;;
    --ca-der)         CA_DER="$2"; shift 2 ;;
    --build-root)     BUILD_ROOT="$2"; shift 2 ;;
    *) echo "Unknown arg: $1" >&2; exit 2 ;;
  esac
done

PROFILE_DIR="$ROOT/profiles/$PROFILE"
if [ ! -f "$PROFILE_DIR/profile.json" ]; then
  echo "ERROR: profile '$PROFILE' not found at $PROFILE_DIR/profile.json" >&2
  exit 1
fi

if [ -z "$APK_PATH" ] || [ ! -f "$APK_PATH" ]; then
  echo "Usage: $0 <profile> <path/to/app.apk> [--android-sysimg <system.img> | --bionic-dir <dir>] [--build-root <dir>]" >&2
  exit 1
fi

BUILD_DIR="$BUILD_ROOT/$PROFILE"
WORK_DIR="$BUILD_DIR/work"
mkdir -p "$BUILD_ROOT" "$WORK_DIR/android/bin" "$WORK_DIR/android/lib64" "$WORK_DIR/app/lib" "$WORK_DIR/app/apk_assets"

echo "=== [1/6] Installing unkernel npm package ==="
if [ ! -f "$ROOT/node_modules/unkernel/dist/unkernel.wasm" ]; then
  (cd "$ROOT" && npm install)
fi

echo "=== [2/6] Ensuring Alpine rootfs (alpine.erofs) ==="
ALPINE_EROFS="$BUILD_ROOT/alpine.erofs"
if [ ! -f "$ALPINE_EROFS" ]; then
  (cd "$ROOT" && node --input-type=module -e '
    import fs from "node:fs";
    import { fetchDistro } from "unkernel/node";
    const src = await fetchDistro("alpine");
    fs.copyFileSync(src, process.argv[1]);
    console.log("Fetched alpine.erofs ->", process.argv[1]);
  ' "$ALPINE_EROFS")
fi

echo "=== [3/6] Extracting Android ARM64 Bionic runtime ==="
if [ -n "$BIONIC_DIR" ]; then
  [ "$BIONIC_DIR/bin/linker64" -ef "$WORK_DIR/android/bin/linker64" ] || cp "$BIONIC_DIR/bin/linker64" "$WORK_DIR/android/bin/linker64"
  for lib in libc.so libm.so libdl.so libdl_android.so libc++.so libstdc++.so libz.so libc.so.orig; do
    if [ -f "$BIONIC_DIR/lib64/$lib" ] && [ ! "$BIONIC_DIR/lib64/$lib" -ef "$WORK_DIR/android/lib64/$lib" ]; then
      cp "$BIONIC_DIR/lib64/$lib" "$WORK_DIR/android/lib64/$lib"
    fi
  done
else
  if [ -z "$SYSIMG" ]; then
    for sdk_root in "${ANDROID_HOME:-}" "${ANDROID_SDK_ROOT:-}" "$HOME/Library/Android/sdk" "/opt/homebrew/share/android-commandlinetools" "$HOME/Android/Sdk"; do
      [ -n "$sdk_root" ] && [ -d "$sdk_root/system-images" ] || continue
      SYSIMG="$(ls -1 "$sdk_root/system-images"/android-*/google_apis*/arm64-v8a/system.img 2>/dev/null | tail -n 1 || true)"
      [ -n "$SYSIMG" ] && break
    done
  fi
  if [ -z "$SYSIMG" ] || [ ! -f "$SYSIMG" ]; then
    echo "ERROR: Android ARM64 system.img not found. Pass --android-sysimg <path> or --bionic-dir <dir>." >&2
    exit 1
  fi
  echo "  Using Android system.img: $SYSIMG"
  SYS_OFFSET="$(python3 -c '
import struct, sys
f = open(sys.argv[1], "rb")
f.seek(1024)
if struct.unpack_from("<H", f.read(64), 56)[0] == 0xEF53:
    print(0); sys.exit(0)
f.seek(512); hdr = f.read(92)
if hdr[:8] == b"EFI PART":
    part_lba, nparts, psize = struct.unpack_from("<QII", hdr, 72)
    f.seek(part_lba * 512)
    ents = [f.read(psize) for _ in range(min(nparts, 32))]
    for ent in ents:
        if not any(ent[:16]): continue
        s_lba = struct.unpack_from("<Q", ent, 32)[0]
        nm = ent[56:128].decode("utf-16le", errors="ignore").rstrip("\x00")
        off = s_lba * 512
        f.seek(off + 1024)
        if nm in ("system", "system_a") and struct.unpack_from("<H", f.read(64), 56)[0] == 0xEF53:
            print(off); sys.exit(0)
        if nm == "super":
            for cand in (0x3000, 0x2000, 0x1000):
                f.seek(off + cand); lh = f.read(256)
                if struct.unpack_from("<I", lh, 0)[0] == 0x414C5030:
                    hdr_sz = struct.unpack_from("<I", lh, 8)[0]
                    p_off, p_num, p_esz = struct.unpack_from("<III", lh, 80)
                    e_off, e_num, e_esz = struct.unpack_from("<III", lh, 92)
                    base = off + cand + hdr_sz
                    f.seek(base + e_off); exts = [f.read(e_esz) for _ in range(e_num)]
                    f.seek(base + p_off); parts = [f.read(p_esz) for _ in range(p_num)]
                    for pe in parts:
                        pnm = pe[:36].split(b"\x00", 1)[0].decode("ascii", errors="ignore")
                        first_e, num_e = struct.unpack_from("<II", pe, 40)
                        if pnm in ("system", "system_a") and num_e >= 1:
                            _, _, tgt_data = struct.unpack_from("<QIQ", exts[first_e], 0)
                            print(off + tgt_data * 512); sys.exit(0)
print(0)
' "$SYSIMG")"
  echo "  Detected system ext4 offset: $SYS_OFFSET"
  DISTRO="$ALPINE_EROFS" WORK_DIR="$WORK_DIR" SYSIMG="$SYSIMG" SYSIMG_OFFSET="$SYS_OFFSET" node "$ROOT/scripts/run_guest.mjs" '
    set -e
    mkdir -p /mnt/sys
    mount -t ext4 -o ro,noload /dev/wdb /mnt/sys
    rm -f /mnt/work/_apex_payload.img
    for p in /mnt/sys/system/apex/com.android.runtime.apex /mnt/sys/system/apex/com.android.runtime; do
      if [ -f "$p" ]; then
        unzip -q -o "$p" apex_payload.img -d /tmp
        cp /tmp/apex_payload.img /mnt/work/_apex_payload.img
        break
      elif [ -d "$p" ]; then
        [ -f "$p/bin/linker64" ] && cp -L "$p/bin/linker64" /mnt/work/android/bin/linker64
        for lib in libc.so libm.so libdl.so libdl_android.so; do
          [ -f "$p/lib64/bionic/$lib" ] && cp -L "$p/lib64/bionic/$lib" "/mnt/work/android/lib64/$lib"
        done
        break
      fi
    done
    [ -f /mnt/work/android/bin/linker64 ] || [ ! -f /mnt/sys/system/bin/linker64 ] || cp -L /mnt/sys/system/bin/linker64 /mnt/work/android/bin/linker64
    for lib in libc.so libm.so libdl.so libdl_android.so libc++.so libstdc++.so libz.so; do
      if [ ! -f "/mnt/work/android/lib64/$lib" ]; then
        src=$(find /mnt/sys/system/lib64 -name "$lib" 2>/dev/null | head -n 1 || true)
        [ -n "$src" ] && cp -L "$src" "/mnt/work/android/lib64/$lib"
      fi
    done
  '
  if [ -f "$WORK_DIR/_apex_payload.img" ]; then
    DISTRO="$ALPINE_EROFS" WORK_DIR="$WORK_DIR" EXTRA_DISK="$WORK_DIR/_apex_payload.img" node "$ROOT/scripts/run_guest.mjs" '
      set -e
      mkdir -p /mnt/apex
      mount -t ext4 -o ro,noload /dev/wdb /mnt/apex
      cp -L /mnt/apex/bin/linker64 /mnt/work/android/bin/linker64
      for lib in libc.so libm.so libdl.so libdl_android.so; do
        [ -f "/mnt/apex/lib64/bionic/$lib" ] && cp -L "/mnt/apex/lib64/bionic/$lib" "/mnt/work/android/lib64/$lib"
      done
    '
    rm -f "$WORK_DIR/_apex_payload.img"
  fi
  cp "$WORK_DIR/android/lib64/libc.so" "$WORK_DIR/android/lib64/libc.so.orig"
fi
if [ -f "$WORK_DIR/android/lib64/libc.so.orig" ]; then
  python3 "$ROOT/scripts/patch_bionic_tbi.py" "$WORK_DIR/android/lib64/libc.so.orig" "$WORK_DIR/android/lib64/libc.so"
else
  cp "$WORK_DIR/android/lib64/libc.so" "$WORK_DIR/android/lib64/libc.so.orig"
  python3 "$ROOT/scripts/patch_bionic_tbi.py" "$WORK_DIR/android/lib64/libc.so.orig" "$WORK_DIR/android/lib64/libc.so"
fi

echo "=== [4/6] Extracting APK ($APK_PATH) ==="
TMP_APK="$BUILD_DIR/_apk_extract"
rm -rf "$TMP_APK"
mkdir -p "$TMP_APK"
unzip -q -o "$APK_PATH" "lib/arm64-v8a/*" "assets/*" -d "$TMP_APK"
cp "$TMP_APK/lib/arm64-v8a/"*.so "$WORK_DIR/app/lib/"
rm -rf "$WORK_DIR/app/apk_assets/assets"
cp -R "$TMP_APK/assets" "$WORK_DIR/app/apk_assets/assets"
# Avoid duplicating large Unity data files that libunity.so reads directly from app.apk
rm -f "$WORK_DIR/app/apk_assets/assets/bin/Data/data.unity3d" \
      "$WORK_DIR/app/apk_assets/assets/bin/Data/resources.resource" \
      "$WORK_DIR/app/apk_assets/assets/bin/Data/Managed/Metadata/global-metadata.dat" \
      "$WORK_DIR/app/apk_assets/assets/bin/Data/Managed"/SymbolMap-*
rm -rf "$TMP_APK"
# Strip already-extracted native libs and unused DEX from staged app.apk to shrink image
python3 -c '
import sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(src, "r") as zin, zipfile.ZipFile(dst, "w") as zout:
    for item in zin.infolist():
        if item.filename.startswith("lib/") or item.filename.startswith("classes") and item.filename.endswith(".dex"):
            continue
        data = zin.read(item.filename)
        zi = zipfile.ZipInfo(item.filename, item.date_time)
        zi.compress_type = item.compress_type
        zi.external_attr = item.external_attr
        zout.writestr(zi, data)
' "$APK_PATH" "$WORK_DIR/app/app.apk"

echo "=== [5/6] Compiling guest Bionic shims inside unkernel ==="
APK_CACHE_ARG=""
if [ -d "$BUILD_ROOT/apkcache" ] && ls "$BUILD_ROOT/apkcache/"*.apk >/dev/null 2>&1; then
  mkdir -p "$WORK_DIR/apkcache"
  cp "$BUILD_ROOT/apkcache/"*.apk "$WORK_DIR/apkcache/"
  APK_CACHE_ARG="apk add --no-network --allow-untrusted /mnt/work/apkcache/*.apk >/dev/null"
  USE_NET=0
else
  APK_CACHE_ARG="apk add --no-cache gcc binutils >/dev/null"
  USE_NET=1
fi

DISTRO="$ALPINE_EROFS" WORK_DIR="$WORK_DIR" NET="$USE_NET" node "$ROOT/scripts/run_guest.mjs" "
  set -e
  $APK_CACHE_ARG
  SHLIB='gcc -O2 -fPIC -shared -nostdlib -fno-stack-protector -mno-outline-atomics -Wl,--allow-shlib-undefined'
  \$SHLIB -Wl,-soname,liblog.so       -o /mnt/work/android/lib64/liblog.so       /mnt/guest/liblog.c       -L/mnt/work/android/lib64 -lc
  \$SHLIB -Wl,-soname,libandroid.so   -o /mnt/work/android/lib64/libandroid.so   /mnt/guest/libandroid.c   -L/mnt/work/android/lib64 -lc
  \$SHLIB -Wl,-soname,libGLESv2.so    -o /mnt/work/android/lib64/libGLESv2.so    /mnt/guest/libGLESv2.c    -L/mnt/work/android/lib64 -lc
  \$SHLIB -Wl,-soname,libEGL.so       -o /mnt/work/android/lib64/libEGL.so       /mnt/guest/libEGL.c       -L/mnt/work/android/lib64 -lc -ldl
  \$SHLIB -Wl,-soname,libOpenSLES.so  -o /mnt/work/android/lib64/libOpenSLES.so  /mnt/guest/libOpenSLES.c  -L/mnt/work/android/lib64 -lc
  \$SHLIB -Wl,-soname,libnet_vsock.so -o /mnt/work/android/lib64/libnet_vsock.so /mnt/guest/libnet_vsock.c -L/mnt/work/android/lib64 -lc -ldl
  gcc -O2 -fPIE -pie -nostdlib -fno-stack-protector -mno-outline-atomics \
    -Wl,-dynamic-linker,/mnt/work/android/bin/linker64 -Wl,--no-as-needed -Wl,--allow-shlib-undefined -Wl,-e,_start \
    -o /mnt/work/android/bin/unity_host /mnt/guest/unity_host.c \
    -L/mnt/work/android/lib64 -lc -ldl -lm -lGLESv2 -lEGL
  ls -lh /mnt/work/android/bin/unity_host /mnt/work/android/lib64/lib*.so
"

echo "=== [6/6] Packing read-only work.erofs ==="
STAGE="$WORK_DIR/_stage"
rm -rf "$STAGE"
mkdir -p "$STAGE"
cp -R "$WORK_DIR/android" "$WORK_DIR/app" "$STAGE/"
rm -f "$STAGE/android/lib64/libc.so.orig"

if [ -n "$CA_DER" ] && [ -f "$CA_DER" ]; then
  cp "$CA_DER" "$STAGE/ca.der"
elif [ -x "$PROFILE_DIR/prepare_ca.sh" ]; then
  "$PROFILE_DIR/prepare_ca.sh" "$STAGE/ca.der"
fi

find "$STAGE" -name '._*' -delete
DISTRO="$ALPINE_EROFS" WORK_DIR="$WORK_DIR" NET=1 node "$ROOT/scripts/run_guest.mjs" '
  set -e
  apk add --no-cache -X https://dl-cdn.alpinelinux.org/alpine/v3.24/community erofs-utils >/dev/null
  mkfs.erofs -T0 /mnt/work/work.erofs.new /mnt/work/_stage
  ls -lh /mnt/work/work.erofs.new
'
mv "$WORK_DIR/work.erofs.new" "$BUILD_DIR/work.erofs"
rm -rf "$STAGE"

echo ""
echo "Setup complete! Image ready: $BUILD_DIR/work.erofs"
echo "Start with: ./scripts/start.sh $PROFILE"
