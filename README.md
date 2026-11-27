# unapk

Run unmodified **ARM64 Unity / native Android APKs** directly in Chrome — no Android VM, no cloud streaming, no game binary patches.

`unapk` layers a thin Android Bionic/JNI/GLES/OpenSL ES compatibility runtime on top of [**unkernel**](https://github.com/pithings/unkernel) (real ARM64 Linux 7.3.4 in WebAssembly + `kwemu` dynamic JIT). Graphics stream to WebGL2, audio streams to the Web Audio API, touch/drag and soft keyboard stream over `AF_VSOCK`, and `/data` saves persist across reloads in browser IndexedDB.

**Verified reference target (`profiles/terra-battle`):** unmodified **Terra Battle 5.5.7** (`libunity.so` + `libil2cpp.so`) running live at 45–58 fps in Chrome against [**reTB**](https://codeberg.org/WkmKsk/reTB) with full WebGL2 art, real-time 48 kHz OpenSL ES → Web Audio BGM/SFX, persistent saves, and playable combat.

---

## Scope (What Works Today)

- **Works:** Unmodified ARM64 **Unity** (IL2CPP / Mono) and **native NDK** APKs whose logic lives in `.so` libraries and uses OpenGL ES 2/3, OpenSL ES, and standard Unity/Android JNI APIs.
- **Not yet supported:** Standard Java/Kotlin Android apps that execute `classes.dex` UI (`View` / Compose) — `unapk` currently replaces ART/JVM with a C JNI host (`guest/unity_host.c`) rather than booting AOSP `libart.so`.

---

## Repository Layout

```text
unapk/
├── package.json                      # npm dependency: unkernel (prebuilt wasm + JS)
├── guest/                            # generic ARM64 Bionic Android/Unity C shims
│   ├── unity_host.c                  # Android/Unity JNI lifecycle host, UWR, SharedPrefs, input/keyboard
│   ├── libGLESv2.c                   # OpenGL ES 2/3 → AF_VSOCK:5000 serializer
│   ├── libEGL.c                      # EGL 1.4 shim
│   ├── libOpenSLES.c                 # OpenSL ES 1.0.1 → AF_VSOCK:5003 real-time PCM streamer
│   ├── libnet_vsock.c                # LD_PRELOAD TCP → AF_VSOCK:5001 redirector
│   ├── libandroid.c                  # ANativeWindow / ALooper / ASensorManager shims
│   └── liblog.c                      # __android_log_* → stderr
├── web/
│   ├── index.html                    # Chrome player (WebGL2 + Web Audio + touch/keyboard + IndexedDB)
│   ├── sw.js                         # Service Worker persistent Cache API for wasm/erofs Range chunks
│   └── server.mjs                    # Single COOP/COEP HTTP + WS-to-TCP + built-in /raw UWR relay
├── scripts/
│   ├── run_guest.mjs                 # Node unkernel runner (Bionic extract + Alpine gcc compile)
│   ├── patch_bionic_tbi.py           # 24-insn Android 13/14/15 Scudo TBI pointer-tag patcher
│   ├── setup.sh                      # One-command build & read-only EROFS image packer
│   └── start.sh                      # Launches profile backend + web/server.mjs
├── profiles/
│   └── terra-battle/
│       ├── profile.json              # Package metadata, canvas size, port map, CA cert flag
│       ├── reTB/                     # Git submodule → https://codeberg.org/WkmKsk/reTB
│       ├── prepare_ca.sh             # Generates/exports reTB local CA cert for guest Mono TLS
│       └── start_backend.sh          # Starts reTB HTTP (:8080) + TLS (:9443)
└── build/                            # gitignored (alpine.erofs, work.erofs, extracted APK/Bionic)
```

---

## Architecture

```text
┌─────────────────────────────────────────────────────────────────────────┐
│ Chrome (COOP/COEP + SharedArrayBuffer)                                  │
│  web/index.html                                                         │
│   ├── WebGL2 <canvas>      ◄──── AF_VSOCK:5000 ──── libGLESv2.so / EGL  │
│   ├── Web Audio API        ◄──── AF_VSOCK:5003 ──── libOpenSLES.so      │
│   ├── Touch / Soft KB      ◄───► AF_VSOCK:5002 ───► unity_host          │
│   ├── WS /tcp/<port>       ◄───► AF_VSOCK:5001 ───► libnet_vsock.so     │
│   └── IndexedDB ext4 (/data) ◄── virtio-blk ──────► unkernel.wasm       │
│                                      └─ Linux 7.3.4 + kwemu JIT         │
│                                         └─ Bionic linker64 + unity_host │
│                                            └─ libunity.so + libil2cpp.so│
└───────────────────────────────┬─────────────────────────────────────────┘
                                │ WebSocket /tcp/{80,443,9500}
┌───────────────────────────────▼─────────────────────────────────────────┐
│ Host: web/server.mjs (:5299)                                            │
│  ├── COOP/COEP HTTP static + Range server (work.erofs, unkernel.wasm)   │
│  ├── Built-in /raw/<port> HTTP→TLS/TCP relay (UnityWebRequest)          │
│  └── Profile backend: reTB HTTP (:8080) + TLS edge (:9443)              │
└─────────────────────────────────────────────────────────────────────────┘
```

---

## Prerequisites

1. **Node.js ≥ 24** (`node -v`)
2. **Python 3** (for `reTB` backend, APK staging, and `patch_bionic_tbi.py`)
3. **`unzip` & `openssl`** (standard on macOS / Linux)
4. **Android ARM64 Bionic Runtime (`system.img`)** — see [Android Bionic Runtime Requirement](#android-bionic-runtime-requirement) below.
5. **Your own copy of the APK** (e.g., `Terra Battle 5.5.7` ARM64 APK — never committed to git).
6. **For Terra Battle (`reTB`):** place your `gdresources` asset folder at `profiles/terra-battle/reTB/gdresources` (or symlink it; ignored by git).

---

## Android Bionic Runtime Requirement

Unmodified Android APKs (`libunity.so`, `libil2cpp.so`, etc.) are dynamically linked against Android's **Bionic** C runtime, not Alpine's `musl` libc. `unapk` needs 8 ARM64 Bionic system binaries at build time:

- `bin/linker64`
- `lib64/libc.so`, `libm.so`, `libdl.so`, `libdl_android.so`, `libc++.so`, `libstdc++.so`, `libz.so`

Because these binaries come from Android, they are not checked into git — `scripts/setup.sh` extracts and patches them automatically from an Android ARM64 `system.img`:

### Option A — Android SDK ARM64 System Image (recommended)
Install any ARM64 (`arm64-v8a`) Android system image (tested with **Android 14 / API 34, Google APIs ARM 64 v8a**):

- **Via Homebrew CLI (macOS — no Android Studio required):**
  ```sh
  brew install --cask android-commandlinetools
  sdkmanager --sdk_root="$HOME/Library/Android/sdk" "system-images;android-34;google_apis;arm64-v8a"
  ```
- **Via Android Studio:** *Settings → Languages & Frameworks → Android SDK → SDK Platforms → Show Package Details → Android 14.0 (API 34) → Google APIs ARM 64 v8a System Image*

`scripts/setup.sh` auto-detects `system.img` in:
- `$ANDROID_HOME` / `$ANDROID_SDK_ROOT`
- `~/Library/Android/sdk/system-images/...` and `/opt/homebrew/share/android-commandlinetools/system-images/...` (macOS)
- `~/Android/Sdk/system-images/...` (Linux)

Or pass it explicitly with `--android-sysimg /path/to/system.img`.

> **What `setup.sh` does under the hood:** parses the Android GPT / dynamic `super` partition and `com.android.runtime.apex` directly inside `unkernel` (no `sudo` or host loop mount required), extracts the 8 Bionic files, and runs `scripts/patch_bionic_tbi.py` to strip Android 13/14/15 Scudo TBI pointer-tag `orr` instructions (`kwemu`'s software MMU does not mask top-byte VA tags).

### Option B — Pre-extracted Bionic Directory
If you already extracted the 8 ARM64 files from an AOSP build or device into `<dir>/bin/linker64` and `<dir>/lib64/*.so`, pass `--bionic-dir <dir>` to `setup.sh` (TBI patching is still applied automatically).

---

## Quick Start (Terra Battle 5.5.7 + reTB)

### 1. Clone with submodules
```sh
git clone --recursive <repo-url> unapk
cd unapk
```

### 2. Build the guest runtime image (`work.erofs`)
```sh
./scripts/setup.sh terra-battle /path/to/TerraBattle_5.5.7.apk
```
Optional flags:
- `--android-sysimg /path/to/system.img` — explicit Android ARM64 system image
- `--bionic-dir /path/to/android` — reuse already-extracted `bin/linker64` + `lib64/*.so`
- `--ca-der /path/to/ca.der` — explicit DER root CA cert for guest Mono TLS
- `--build-root /Volumes/External/unapk-build` — store large build outputs (`work.erofs`, `alpine.erofs`) on an external drive

*(If you already have a configured `reTB` directory with `gdresources` and certs, export `RETB_DIR=/path/to/reTB` before running `setup.sh` and `start.sh`.)*

### 3. Launch and play in Chrome
```sh
./scripts/start.sh terra-battle
```
Open **`http://localhost:5299/`** in Chrome (requires SharedArrayBuffer / WebGL2 / Web Audio). Click the canvas once after boot to unlock browser audio!

*(If ports `8080`/`9443` are already in use on your machine, override the host port mapping with `UNAPK_PORTMAP="80:18080,443:19443" ./scripts/start.sh terra-battle`.)*

Useful URL parameters:
- `?persist=0` — ephemeral `/data` (do not read/write IndexedDB save)
- `?clearcache=1` — clear downloaded asset bundle cache while keeping save prefs
- `?cpus=2` — boot `unkernel` with 2 vCPUs

---

## Adding Another Unity / Native APK Profile

1. Create `profiles/<game-id>/profile.json` with `package`, `version`, `width`, `height`, `saveDbName`, and `portMap`.
2. Optionally add `profiles/<game-id>/start_backend.sh` if the game requires a local server.
3. Run `./scripts/setup.sh <game-id> /path/to/game.apk` and `./scripts/start.sh <game-id>`.
