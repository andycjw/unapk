#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROFILE="${1:-terra-battle}"
if [ $# -ge 1 ]; then shift; fi
APK_PATH=""
SHIMS_ONLY=0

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
    --shims-only)     SHIMS_ONLY=1; shift ;;
    --*) echo "Unknown arg: $1" >&2; exit 2 ;;
    *)
      if [ -n "$APK_PATH" ]; then echo "Unexpected extra positional arg: $1" >&2; exit 2; fi
      APK_PATH="$1"; shift ;;
  esac
done

PROFILE_DIR="$ROOT/profiles/$PROFILE"
if [ ! -f "$PROFILE_DIR/profile.json" ]; then
  echo "ERROR: profile '$PROFILE' not found at $PROFILE_DIR/profile.json" >&2
  exit 1
fi

if [ "$SHIMS_ONLY" != "1" ] && { [ -z "$APK_PATH" ] || [ ! -f "$APK_PATH" ]; }; then
  echo "Usage: $0 <profile> <path/to/app.apk> [--android-sysimg <system.img> | --bionic-dir <dir>] [--build-root <dir>] [--ca-der <path>]" >&2
  echo "       $0 <profile> --shims-only [--build-root <dir>] [--ca-der <path>]  # recompile guest shims + repack work.erofs only" >&2
  exit 1
fi

BUILD_DIR="$BUILD_ROOT/$PROFILE"
WORK_DIR="$BUILD_DIR/work"
HOST_BIN="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("hostBin","unity_host"))' "$PROFILE_DIR/profile.json")"
ABI="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("abi","arm64-v8a"))' "$PROFILE_DIR/profile.json")"

if [ "$SHIMS_ONLY" = "1" ]; then
  SHIMS_MISSING=""
  [ -d "$WORK_DIR/app" ] || SHIMS_MISSING=" $WORK_DIR/app"
  if [ "$HOST_BIN" = "dex_host" ]; then
    [ -f "$WORK_DIR/app/classes.jar" ] || SHIMS_MISSING="$SHIMS_MISSING $WORK_DIR/app/classes.jar"
    [ -f "$WORK_DIR/jvm/jre/bin/java" ] || SHIMS_MISSING="$SHIMS_MISSING $WORK_DIR/jvm/jre/bin/java"
  elif [ "$ABI" = "armeabi-v7a" ]; then
    [ -f "$WORK_DIR/android/bin/linker" ] || SHIMS_MISSING="$SHIMS_MISSING $WORK_DIR/android/bin/linker"
  else
    [ -f "$WORK_DIR/android/bin/linker64" ] || SHIMS_MISSING="$SHIMS_MISSING $WORK_DIR/android/bin/linker64"
  fi
  if [ -n "$SHIMS_MISSING" ]; then
    echo "ERROR: --shims-only requires a completed prior full setup; missing:$SHIMS_MISSING" >&2
    echo "Run a full setup first: $0 $PROFILE <path/to/app.apk>" >&2
    exit 1
  fi
fi

mkdir -p "$BUILD_ROOT" "$WORK_DIR/android/bin" "$WORK_DIR/android/lib64" "$WORK_DIR/android/lib" "$WORK_DIR/app/lib" "$WORK_DIR/app/apk_assets"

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

if [ "$SHIMS_ONLY" = "1" ]; then
  echo "=== [3/6] Extracting Android Bionic runtime — skipped (--shims-only) ==="
  echo "=== [4/6] Extracting APK/XAPK — skipped (--shims-only) ==="
else
echo "=== [3/6] Extracting Android Bionic runtime (abi=$ABI) ==="
if [ "$HOST_BIN" = "dex_host" ]; then
  echo "  Skipping Bionic extraction (dex_host uses bundled Alpine JVM)"
elif [ "$ABI" = "armeabi-v7a" ]; then
  B32_SRC="${BIONIC_DIR:-$BUILD_ROOT/bionic32}"
  if [ ! -f "$B32_SRC/bin/linker" ] || [ ! -f "$B32_SRC/lib/libc.so" ]; then
    echo "  ERROR: 32-bit Bionic runtime not found at $B32_SRC (expected bin/linker and lib/libc.so)." >&2
    echo "  Pass --bionic-dir <dir> or extract Android armeabi-v7a Bionic into $BUILD_ROOT/bionic32." >&2
    exit 1
  fi
  cp "$B32_SRC/bin/linker" "$WORK_DIR/android/bin/linker.orig"
  for lib in libc.so libm.so libdl.so libc++.so libstdc++.so libz.so; do
    [ -f "$B32_SRC/lib/$lib" ] && cp "$B32_SRC/lib/$lib" "$WORK_DIR/android/lib/$lib"
  done
  cp "$WORK_DIR/android/lib/libc.so" "$WORK_DIR/android/lib/libc.so.orig"
  python3 "$ROOT/scripts/patch_bionic32.py" "$WORK_DIR/android/bin/linker.orig" "$WORK_DIR/android/bin/linker"
  python3 "$ROOT/scripts/patch_bionic32.py" "$WORK_DIR/android/lib/libc.so.orig" "$WORK_DIR/android/lib/libc.so"
  chmod +x "$WORK_DIR/android/bin/linker"
  rm -f "$WORK_DIR/android/bin/linker.orig" "$WORK_DIR/android/lib/libc.so.orig"
elif [ -n "$BIONIC_DIR" ]; then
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
if [ "$HOST_BIN" != "dex_host" ] && [ "$ABI" != "armeabi-v7a" ]; then
  if [ -f "$WORK_DIR/android/lib64/libc.so.orig" ]; then
    python3 "$ROOT/scripts/patch_bionic_tbi.py" "$WORK_DIR/android/lib64/libc.so.orig" "$WORK_DIR/android/lib64/libc.so"
  else
    cp "$WORK_DIR/android/lib64/libc.so" "$WORK_DIR/android/lib64/libc.so.orig"
    python3 "$ROOT/scripts/patch_bionic_tbi.py" "$WORK_DIR/android/lib64/libc.so.orig" "$WORK_DIR/android/lib64/libc.so"
  fi
fi

echo "=== [4/6] Extracting APK/XAPK ($APK_PATH) ==="
rm -rf "$WORK_DIR/app/lib" "$WORK_DIR/app/apk_assets/assets" "$WORK_DIR/app/apk_assets/res" "$WORK_DIR/app/app.apk" "$WORK_DIR/app/source.apk" "$WORK_DIR/app/classes.jar"
mkdir -p "$WORK_DIR/app/lib" "$WORK_DIR/app/apk_assets/assets"
if [ "$HOST_BIN" = "dex_host" ]; then
  cp "$APK_PATH" "$WORK_DIR/app/source.apk"
fi

python3 - "$APK_PATH" "$WORK_DIR/app" "$BUILD_DIR/movies" "$HOST_BIN" "$ABI" <<'PY'
import io, os, struct, sys, zipfile

pkg_path, app_dir, movies_dir, host_bin, abi = sys.argv[1:6]
lib_dir = os.path.join(app_dir, "lib")
assets_root = os.path.join(app_dir, "apk_assets")
unity_skip = {
    "assets/bin/Data/data.unity3d",
    "assets/bin/Data/resources.resource",
    "assets/bin/Data/Managed/Metadata/global-metadata.dat",
}

def parse_arsc_raw_index(arsc):
    def read_strpool(buf, off):
        _, hdr_sz, chunk_sz, str_cnt, _, flags, str_start, _ = struct.unpack_from("<HHIIIIII", buf, off)
        utf8 = bool(flags & (1 << 8))
        out = []
        for i in range(str_cnt):
            so, = struct.unpack_from("<I", buf, off + hdr_sz + i * 4)
            p = off + str_start + so
            if utf8:
                b = buf[p]; p += 1
                if b & 0x80: p += 1
                l = buf[p]; p += 1
                if l & 0x80: l = ((l & 0x7f) << 8) | buf[p]; p += 1
                out.append(buf[p:p+l].decode("utf-8", "replace"))
            else:
                l, = struct.unpack_from("<H", buf, p); p += 2
                if l & 0x8000:
                    l2, = struct.unpack_from("<H", buf, p); p += 2
                    l = ((l & 0x7fff) << 16) | l2
                out.append(buf[p:p+l*2].decode("utf-16le", "replace"))
        return out, off + chunk_sz
    raw_map = {}
    if len(arsc) < 12:
        return raw_map
    gpool, pos = read_strpool(arsc, 12)
    while pos + 8 <= len(arsc):
        ctype, chdr, csz = struct.unpack_from("<HHI", arsc, pos)
        if csz == 0: break
        if ctype == 0x0200:
            pkg_id, = struct.unpack_from("<I", arsc, pos + 8)
            sub, end = pos + chdr, pos + csz
            while sub + 8 <= end:
                st, sh, ss = struct.unpack_from("<HHI", arsc, sub)
                if ss == 0: break
                if st == 0x0201:
                    tid = arsc[sub + 8]
                    ecnt, estart = struct.unpack_from("<II", arsc, sub + 12)
                    for ei in range(ecnt):
                        eo, = struct.unpack_from("<I", arsc, sub + sh + ei * 4)
                        if eo == 0xffffffff: continue
                        ep = sub + estart + eo
                        esz, eflags, _ = struct.unpack_from("<HHI", arsc, ep)
                        if not (eflags & 1):
                            _, _, vtype, vdata = struct.unpack_from("<HBBI", arsc, ep + esz)
                            if vtype == 3 and vdata < len(gpool) and gpool[vdata].startswith("res/raw/"):
                                raw_map[(pkg_id << 24) | (tid << 16) | ei] = gpool[vdata]
                sub += ss
        pos += csz
    return raw_map

def extract_from_apk(z, label):
    has_unity = False
    lib_prefix = f"lib/{abi}/"
    has_exact_abi = any(n.startswith(lib_prefix) and n.endswith(".so") for n in z.namelist())
    if not has_exact_abi and abi == "armeabi-v7a":
        lib_prefix = "lib/armeabi/"
    for info in z.infolist():
        nm = info.filename
        if nm.endswith("/"):
            continue
        if nm.startswith(lib_prefix) and nm.endswith(".so"):
            base = os.path.basename(nm)
            dst = os.path.join(lib_dir, base)
            with z.open(info) as src, open(dst, "wb") as out:
                while True:
                    chunk = src.read(1 << 20)
                    if not chunk: break
                    out.write(chunk)
            if base == "libunity.so":
                has_unity = True
        elif nm.startswith("assets/") or (host_bin == "dex_host" and nm.startswith("res/raw/")):
            if nm.endswith(".mp4"):
                os.makedirs(movies_dir, exist_ok=True)
                dst = os.path.join(movies_dir, os.path.basename(nm))
                with z.open(info) as src, open(dst, "wb") as out:
                    while True:
                        chunk = src.read(1 << 20)
                        if not chunk: break
                        out.write(chunk)
                print(f"  [{label}] movie -> {dst}")
                continue
            if nm in unity_skip or nm.startswith("assets/bin/Data/Managed/SymbolMap-"):
                continue
            dst = os.path.join(assets_root, nm)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with z.open(info) as src, open(dst, "wb") as out:
                while True:
                    chunk = src.read(1 << 20)
                    if not chunk: break
                    out.write(chunk)
    if host_bin == "dex_host" and "resources.arsc" in z.namelist():
        try:
            rmap = parse_arsc_raw_index(z.read("resources.arsc"))
            if rmap:
                idx_path = os.path.join(assets_root, "res", "raw_index.txt")
                os.makedirs(os.path.dirname(idx_path), exist_ok=True)
                with open(idx_path, "w") as f:
                    for rid, val in sorted(rmap.items()):
                        f.write(f"{rid:08x}={val}\n")
                print(f"  [{label}] indexed {len(rmap)} res/raw entries")
        except Exception as e:
            print(f"  [{label}] warn: resources.arsc parse skipped: {e}")
    return has_unity

def stage_stripped_apk(zin, dst_path):
    with zipfile.ZipFile(dst_path, "w") as zout:
        for item in zin.infolist():
            if item.filename.startswith("lib/") or (item.filename.startswith("classes") and item.filename.endswith(".dex")):
                continue
            data = zin.read(item.filename)
            zi = zipfile.ZipInfo(item.filename, item.date_time)
            zi.compress_type = item.compress_type
            zi.external_attr = item.external_attr
            zout.writestr(zi, data)

with zipfile.ZipFile(pkg_path, "r") as z:
    inner_apks = [n for n in z.namelist() if n.endswith(".apk") and "/" not in n]
    if inner_apks:
        print(f"  Detected split/XAPK bundle ({len(inner_apks)} inner APKs)")
        base_apk = None
        has_unity = False
        for nm in inner_apks:
            with zipfile.ZipFile(io.BytesIO(z.read(nm)), "r") as iz:
                if extract_from_apk(iz, nm):
                    has_unity = True
                if not nm.startswith("config.") and nm != "packs.apk" and base_apk is None:
                    base_apk = nm
        if (host_bin == "unity_host" or has_unity) and base_apk:
            with zipfile.ZipFile(io.BytesIO(z.read(base_apk)), "r") as iz:
                stage_stripped_apk(iz, os.path.join(app_dir, "app.apk"))
    else:
        has_unity = extract_from_apk(z, os.path.basename(pkg_path))
        if host_bin == "unity_host" or has_unity:
            stage_stripped_apk(z, os.path.join(app_dir, "app.apk"))
PY
fi

prepare_apk_cache() {
  local cache_name="$1"
  local pkgs="$2"
  local with_community="${3:-0}"
  APK_CACHE_ARG=""
  USE_NET=1
  SAVE_APK_CACHE=0
  rm -rf "$WORK_DIR/$cache_name" && mkdir -p "$WORK_DIR/$cache_name"
  if [ -d "$BUILD_ROOT/$cache_name" ] && ls "$BUILD_ROOT/$cache_name/"*.apk >/dev/null 2>&1; then
    cp "$BUILD_ROOT/$cache_name/"*.apk "$WORK_DIR/$cache_name/"
    find "$WORK_DIR/$cache_name" -name '._*' -delete
    APK_CACHE_ARG="apk add --no-network --allow-untrusted /mnt/work/$cache_name/*.apk >/dev/null"
    USE_NET=0
  else
    local repo_cmd=""
    if [ "$with_community" = "1" ]; then
      repo_cmd="echo https://dl-cdn.alpinelinux.org/alpine/v3.24/community >> /etc/apk/repositories && "
    fi
    APK_CACHE_ARG="${repo_cmd}apk update >/dev/null && apk fetch --recursive -o /mnt/work/$cache_name $pkgs >/dev/null && apk add --no-network --allow-untrusted /mnt/work/$cache_name/*.apk >/dev/null"
    SAVE_APK_CACHE=1
  fi
}

save_apk_cache() {
  local cache_name="$1"
  if [ "$SAVE_APK_CACHE" = "1" ] && ls "$WORK_DIR/$cache_name/"*.apk >/dev/null 2>&1; then
    mkdir -p "$BUILD_ROOT/$cache_name"
    cp "$WORK_DIR/$cache_name/"*.apk "$BUILD_ROOT/$cache_name/"
    find "$BUILD_ROOT/$cache_name" -name '._*' -delete
  fi
  rm -rf "$WORK_DIR/$cache_name"
}

echo "=== [5/6] Compiling guest shims inside unkernel (host=$HOST_BIN) ==="
if [ "$HOST_BIN" = "dex_host" ]; then
  if [ "$SHIMS_ONLY" != "1" ]; then
    mkdir -p "$BUILD_ROOT/tools" "$WORK_DIR/jvm/lib"
    D2J_ZIP="$BUILD_ROOT/tools/dex-tools-v2.4.zip"
    if [ ! -f "$D2J_ZIP" ]; then
      echo "  Downloading dex2jar (dex-tools-v2.4.zip)..."
      curl -fsSL -o "$D2J_ZIP" "https://github.com/pxb1988/dex2jar/releases/download/v2.4/dex-tools-v2.4.zip"
    fi
    cp "$D2J_ZIP" "$WORK_DIR/_dex-tools.zip"
  fi
  rm -rf "$WORK_DIR/_stubs"
  if [ -d "$PROFILE_DIR/stubs" ]; then
    cp -R "$PROFILE_DIR/stubs" "$WORK_DIR/_stubs"
  fi
  prepare_apk_cache apkcache-jvm "gcc musl-dev binutils openjdk8 libpng-dev libvorbis-dev libogg-dev" 1
  DISTRO="$ALPINE_EROFS" WORK_DIR="$WORK_DIR" NET="$USE_NET" TIMEOUT_MS=420000 node "$ROOT/scripts/run_guest.mjs" "
    set -e
    $APK_CACHE_ARG
    # Ensure musl-dev headers if offline cache only had gcc/openjdk8
    if [ ! -f /usr/include/stdio.h ]; then
      echo 'ERROR: musl-dev headers missing' >&2; exit 1
    fi
    JNI_INC='-I/usr/lib/jvm/java-1.8-openjdk/include -I/usr/lib/jvm/java-1.8-openjdk/include/linux'
    gcc -O2 -fPIC -shared -Wl,-soname,libGLESv2.so -o /mnt/work/app/lib/libGLESv2.so /mnt/guest/libGLESv2.c
    gcc -O2 -fPIC -shared \$JNI_INC -Wl,-soname,libandengine.so -o /mnt/work/app/lib/libandengine.so /mnt/guest/libandengine.c -L/mnt/work/app/lib -lGLESv2
    gcc -O2 -fPIC -shared \$JNI_INC -Wl,-soname,libunapk_java.so -o /mnt/work/app/lib/libunapk_java.so /mnt/guest/libunapk_java.c -L/mnt/work/app/lib -lGLESv2 -lpng -lvorbisfile -lvorbis -logg -lm -lpthread
    # Compile generic Android Java shim
    rm -rf /tmp/shim_cls && mkdir -p /tmp/shim_cls
    find /mnt/guest/java_shim -name '*.java' ! -name '._*' > /tmp/shim_srcs.txt
    javac -source 1.8 -target 1.8 -d /tmp/shim_cls @/tmp/shim_srcs.txt
    jar cf /mnt/work/app/android-shim.jar -C /tmp/shim_cls .
    # Compile optional profile-specific stubs (e.g. offline Ad/GMS no-ops)
    rm -f /mnt/work/app/profile-stubs.jar
    if [ -d /mnt/work/_stubs ]; then
      rm -rf /tmp/stub_cls && mkdir -p /tmp/stub_cls
      find /mnt/work/_stubs -name '*.java' ! -name '._*' > /tmp/stub_srcs.txt
      if [ -s /tmp/stub_srcs.txt ]; then
        javac -source 1.8 -target 1.8 -cp /mnt/work/app/android-shim.jar -d /tmp/stub_cls @/tmp/stub_srcs.txt
        jar cf /mnt/work/app/profile-stubs.jar -C /tmp/stub_cls .
      fi
    fi
    if [ \"$SHIMS_ONLY\" != \"1\" ]; then
    # Convert unmodified APK classes.dex -> classes.jar via dex2jar
    rm -rf /tmp/d2j && mkdir -p /tmp/d2j
    unzip -q /mnt/work/_dex-tools.zip -d /tmp/d2j
    D2J=\$(find /tmp/d2j -name 'd2j-dex2jar.sh' | head -n 1)
    chmod +x \"\$D2J\" \"\$(dirname \"\$D2J\")\"/d2j_invoke.sh
    sh \"\$D2J\" -f -o /mnt/work/app/classes.jar /mnt/work/app/source.apk
    rm -f /mnt/work/app/source.apk /mnt/work/_dex-tools.zip
    # Stage minimal JRE + native runtime libs into /mnt/work/jvm
    rm -rf /mnt/work/jvm && mkdir -p /mnt/work/jvm/lib
    cp -a /usr/lib/jvm/java-1.8-openjdk/jre /mnt/work/jvm/jre
    rm -rf /mnt/work/jvm/jre/man /mnt/work/jvm/jre/lib/charsets.jar \
      /mnt/work/jvm/jre/lib/ext/nashorn.jar /mnt/work/jvm/jre/lib/ext/cldrdata.jar \
      /mnt/work/jvm/jre/lib/ext/localedata.jar /mnt/work/jvm/jre/lib/jfr.jar \
      /mnt/work/jvm/jre/lib/jfr /mnt/work/jvm/jre/lib/cmm /mnt/work/jvm/jre/lib/images \
      /mnt/work/jvm/jre/lib/aarch64/libawt_xawt.so /mnt/work/jvm/jre/lib/aarch64/libfontmanager.so \
      /mnt/work/jvm/jre/lib/aarch64/libsplashscreen.so /mnt/work/jvm/jre/lib/aarch64/libmlib_image.so \
      /mnt/work/jvm/jre/bin/jjs /mnt/work/jvm/jre/bin/rmid /mnt/work/jvm/jre/bin/rmiregistry \
      /mnt/work/jvm/jre/bin/orbd /mnt/work/jvm/jre/bin/tnameserv /mnt/work/jvm/jre/bin/servertool \
      /mnt/work/jvm/jre/bin/policytool /mnt/work/jvm/jre/bin/pack200 /mnt/work/jvm/jre/bin/unpack200
    for pat in 'libz.so*' 'libpng16.so*' 'libvorbisfile.so*' 'libvorbis.so*' 'libogg.so*' 'libgcc_s.so*' 'libstdc++.so*' 'libffi.so*'; do
      for f in /usr/lib/\$pat /lib/\$pat; do
        [ -e \"\$f\" ] && cp -a \"\$f\" /mnt/work/jvm/lib/ || true
      done
    done
    fi
    ls -lh /mnt/work/app/lib/lib*.so /mnt/work/app/*.jar
    du -sh /mnt/work/jvm
  "
  save_apk_cache apkcache-jvm
  rm -rf "$WORK_DIR/_stubs" "$WORK_DIR/apkcache"
elif [ "$ABI" = "armeabi-v7a" ]; then
  prepare_apk_cache apkcache-arm32 "qemu-arm clang lld" 1
  HOST_BUILD_CMD=""
  if [ "$HOST_BIN" = "ka3d_host" ]; then
    HOST_BUILD_CMD='$CC32 -fPIE -pie -Wl,-dynamic-linker,/system/bin/linker -Wl,--no-as-needed -Wl,--allow-shlib-undefined -Wl,-e,_start -o /mnt/work/android/bin/ka3d_host /mnt/guest/ka3d_host.c -L/mnt/work/android/lib -lc -ldl -lm -lz -lEGL'
  else
    HOST_BUILD_CMD="\$CC32 -fPIE -pie -Wl,-dynamic-linker,/system/bin/linker -Wl,--no-as-needed -Wl,--allow-shlib-undefined -Wl,-e,_start -o /mnt/work/android/bin/$HOST_BIN /mnt/guest/${HOST_BIN}.c -L/mnt/work/android/lib -lc -ldl -lm -lEGL"
  fi
  DISTRO="$ALPINE_EROFS" WORK_DIR="$WORK_DIR" NET="$USE_NET" TIMEOUT_MS=300000 node "$ROOT/scripts/run_guest.mjs" "
    set -e
    $APK_CACHE_ARG
    cp /usr/bin/qemu-arm /mnt/work/android/bin/qemu-arm
    chmod +x /mnt/work/android/bin/qemu-arm
    CC32='clang --target=armv7a-linux-androideabi24 -mfloat-abi=softfp -mfpu=neon -O2 -nostdlib -fno-stack-protector -fuse-ld=lld'
    SHLIB32=\"\$CC32 -fPIC -shared -Wl,--allow-shlib-undefined\"
    \$SHLIB32 -Wl,-soname,liblog.so       -o /mnt/work/android/lib/liblog.so       /mnt/guest/liblog.c       -L/mnt/work/android/lib -lc
    \$SHLIB32 -Wl,-soname,libandroid.so   -o /mnt/work/android/lib/libandroid.so   /mnt/guest/libandroid.c   -L/mnt/work/android/lib -lc
    \$SHLIB32 -Wl,-soname,libGLESv2.so    -o /mnt/work/android/lib/libGLESv2.so    /mnt/guest/libGLESv2.c    -L/mnt/work/android/lib -lc
    \$SHLIB32 -Wl,-soname,libGLESv1_CM.so -o /mnt/work/android/lib/libGLESv1_CM.so /mnt/guest/libGLESv1_CM.c -L/mnt/work/android/lib -lc -ldl -lm
    \$SHLIB32 -Wl,-soname,libEGL.so       -o /mnt/work/android/lib/libEGL.so       /mnt/guest/libEGL.c       -L/mnt/work/android/lib -lc -ldl
    $HOST_BUILD_CMD
    ls -lh /mnt/work/android/bin/qemu-arm /mnt/work/android/bin/$HOST_BIN /mnt/work/android/lib/lib*.so
  "
  save_apk_cache apkcache-arm32
else
  prepare_apk_cache apkcache "gcc binutils" 0
  HOST_BUILD_CMD=""
  if [ "$HOST_BIN" = "retro_host" ]; then
    HOST_BUILD_CMD='gcc -O2 -fPIE -pie -nostdlib -fno-stack-protector -mno-outline-atomics -Wl,-dynamic-linker,/mnt/work/android/bin/linker64 -Wl,--no-as-needed -Wl,--allow-shlib-undefined -Wl,-e,_start -o /mnt/work/android/bin/retro_host /mnt/guest/retro_host.c -L/mnt/work/android/lib64 -lc -ldl -lm -lEGL'
  else
    HOST_BUILD_CMD='gcc -O2 -fPIE -pie -nostdlib -fno-stack-protector -mno-outline-atomics -Wl,-dynamic-linker,/mnt/work/android/bin/linker64 -Wl,--no-as-needed -Wl,--allow-shlib-undefined -Wl,-e,_start -o /mnt/work/android/bin/unity_host /mnt/guest/unity_host.c -L/mnt/work/android/lib64 -lc -ldl -lm -lGLESv2 -lEGL'
  fi
  DISTRO="$ALPINE_EROFS" WORK_DIR="$WORK_DIR" NET="$USE_NET" node "$ROOT/scripts/run_guest.mjs" "
    set -e
    $APK_CACHE_ARG
    SHLIB='gcc -O2 -fPIC -shared -nostdlib -fno-stack-protector -mno-outline-atomics -Wl,--allow-shlib-undefined'
    \$SHLIB -Wl,-soname,liblog.so       -o /mnt/work/android/lib64/liblog.so       /mnt/guest/liblog.c       -L/mnt/work/android/lib64 -lc
    \$SHLIB -Wl,-soname,libandroid.so   -o /mnt/work/android/lib64/libandroid.so   /mnt/guest/libandroid.c   -L/mnt/work/android/lib64 -lc
    \$SHLIB -Wl,-soname,libGLESv2.so    -o /mnt/work/android/lib64/libGLESv2.so    /mnt/guest/libGLESv2.c    -L/mnt/work/android/lib64 -lc
    \$SHLIB -Wl,-soname,libGLESv1_CM.so -o /mnt/work/android/lib64/libGLESv1_CM.so /mnt/guest/libGLESv1_CM.c -L/mnt/work/android/lib64 -lc -ldl -lm
    \$SHLIB -Wl,-soname,libEGL.so       -o /mnt/work/android/lib64/libEGL.so       /mnt/guest/libEGL.c       -L/mnt/work/android/lib64 -lc -ldl
    \$SHLIB -Wl,-soname,libOpenSLES.so  -o /mnt/work/android/lib64/libOpenSLES.so  /mnt/guest/libOpenSLES.c  -L/mnt/work/android/lib64 -lc
    \$SHLIB -Wl,-soname,libnet_vsock.so -o /mnt/work/android/lib64/libnet_vsock.so /mnt/guest/libnet_vsock.c -L/mnt/work/android/lib64 -lc -ldl
    $HOST_BUILD_CMD
    ls -lh /mnt/work/android/bin/$HOST_BIN /mnt/work/android/lib64/lib*.so
  "
  save_apk_cache apkcache
fi

echo "=== [6/6] Packing read-only work.erofs ==="
STAGE="$WORK_DIR/_stage"
rm -rf "$STAGE"
mkdir -p "$STAGE"
if [ "$HOST_BIN" = "dex_host" ]; then
  cp -R "$WORK_DIR/jvm" "$WORK_DIR/app" "$STAGE/"
else
  cp -R "$WORK_DIR/android" "$WORK_DIR/app" "$STAGE/"
fi
rm -f "$STAGE/android/lib64/libc.so.orig"

if [ -n "$CA_DER" ] && [ -f "$CA_DER" ]; then
  cp "$CA_DER" "$STAGE/ca.der"
elif [ -x "$PROFILE_DIR/prepare_ca.sh" ]; then
  "$PROFILE_DIR/prepare_ca.sh" "$STAGE/ca.der"
fi

find "$STAGE" -name '._*' -delete
prepare_apk_cache apkcache-erofs "erofs-utils" 1
DISTRO="$ALPINE_EROFS" WORK_DIR="$WORK_DIR" NET="$USE_NET" node "$ROOT/scripts/run_guest.mjs" "
  set -e
  $APK_CACHE_ARG
  mkfs.erofs -T0 /mnt/work/work.erofs.new /mnt/work/_stage
  ls -lh /mnt/work/work.erofs.new
"
save_apk_cache apkcache-erofs
mv "$WORK_DIR/work.erofs.new" "$BUILD_DIR/work.erofs"
rm -rf "$STAGE"

echo ""
echo "Setup complete! Image ready: $BUILD_DIR/work.erofs"
echo "Start with: ./scripts/start.sh $PROFILE"
