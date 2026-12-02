# unapk

Run unmodified **ARM64 Unity & native Android APKs/XAPKs** directly in Chrome — no Android VM, no cloud streaming, no game binary patches.

`unapk` layers a thin Android Bionic/JNI/GLES/OpenSL ES compatibility runtime on top of [**unkernel**](https://github.com/pithings/unkernel) (real ARM64 Linux 7.3.4 in WebAssembly + `kwemu` dynamic JIT). Graphics (OpenGL ES 1.1, 2.0, and 3.0) stream to WebGL2, audio streams to the Web Audio API, multi-touch/keyboard/dialogs/video overlays stream over `AF_VSOCK`, and `/data` saves persist across reloads in browser IndexedDB.

### Verified Targets

- **Terra Battle 5.5.7 (`profiles/terra-battle`, Unity IL2CPP):** unmodified `libunity.so` + `libil2cpp.so` running at locked **60 fps** (~120–159 fps uncapped) in Chrome & mobile browsers against [**reTB**](https://codeberg.org/WkmKsk/reTB), with full WebGL2 rendering, 48 kHz OpenSL ES BGM/SFX, persistent saves, sandboxed UniWebView notices, and playable combat.
- **Sonic CD Classic 4.0.0 (`profiles/sonic-cd`, non-Unity Retro Engine C++ NDK):** unmodified `libRetroEngineJNI.so` (GLES 1.1 + `Data.rsdk.xmf`, `.xapk` split bundle) booting in **~0.7s** to locked **60 fps** with 44.1 kHz OpenSL ES stereo audio, multi-touch + keyboard controls, native HTML5 `<video>` cutscene playback, and **no backend required**.

---

## Scope (What Works Today)

- **Works:** Unmodified ARM64 (`arm64-v8a`) **Unity** (IL2CPP / Mono) and **native NDK** APKs/XAPKs whose logic lives in `.so` libraries and uses OpenGL ES 1.1/2/3, OpenSL ES, `AAssetManager`, and standard engine JNI bridges.
- **Not yet supported:** 32-bit-only (`armeabi-v7a`) APKs and Java/Kotlin Android apps that execute `classes.dex` UI (`View` / Compose) — `unapk` runs on 64-bit `unkernel` and uses thin C engine hosts (`unity_host`, `retro_host`) rather than booting AOSP `libart.so`.

---

## Repository Layout

```text
unapk/
├── package.json                      # npm dependency: unkernel (prebuilt wasm + JS)
├── guest/                            # generic ARM64 Bionic Android/engine C shims
│   ├── unity_host.c                  # Unity JNI lifecycle host, UWR, SharedPrefs, UniWebView, input
│   ├── retro_host.c                  # Retro Engine (RSDK) JNI host, multi-touch, keyboard, video trigger
│   ├── libGLESv2.c                   # OpenGL ES 2/3 → AF_VSOCK:5000 binary command serializer
│   ├── libGLESv1_CM.c                # Generic OpenGL ES 1.1 fixed-function → libGLESv2.so shim
│   ├── libEGL.c                      # EGL 1.4 shim
│   ├── libOpenSLES.c                 # OpenSL ES 1.0.1 → AF_VSOCK:5003 real-time PCM streamer
│   ├── libnet_vsock.c                # LD_PRELOAD TCP → AF_VSOCK:5001 redirector
│   ├── libandroid.c                  # ANativeWindow / AAssetManager / ALooper / ASensorManager shims
│   └── liblog.c                      # __android_log_* → stderr
├── web/
│   ├── index.html                    # Browser player (WebGL2, Web Audio, volume, multi-touch/KB, <video>, UniWebView, IndexedDB)
│   ├── sw.js                         # Service Worker persistent Cache API for wasm/erofs Range chunks
│   └── server.mjs                    # COOP/COEP HTTP/Range server + WS-to-TCP + /raw UWR relay + allowlisted /wv proxy
├── scripts/
│   ├── run_guest.mjs                 # Node unkernel runner (Bionic extract + Alpine gcc compile)
│   ├── patch_bionic_tbi.py           # 24-insn Android 13/14/15 Scudo TBI pointer-tag patcher
│   ├── setup.sh                      # One-command APK/XAPK extract, shim build & EROFS image packer
│   ├── start.sh                      # Launches profile backend (if any) + web/server.mjs
│   └── ci_check.mjs                  # Automated syntax, /wv security, boot, audio, and uncapped FPS check
├── profiles/
│   ├── terra-battle/                 # Unity IL2CPP reference profile + reTB submodule
│   │   ├── profile.json              # Package metadata, canvas size, guestEnv, hosts, portMap
│   │   ├── reTB/                     # Git submodule → https://codeberg.org/WkmKsk/reTB
│   │   ├── prepare_ca.sh             # Generates/exports reTB local CA cert for guest Mono TLS
│   │   └── start_backend.sh          # Starts reTB HTTP (:8080) + TLS (:9443)
│   └── sonic-cd/                     # Non-Unity Retro Engine offline profile (GLES 1.1 + XAPK)
│       └── profile.json              # Landscape 854x480, hostBin: "retro_host"
└── build/                            # gitignored (alpine.erofs, <profile>/work.erofs, movies/)
```

---

## Architecture

```text
┌───────────────────────────────────────────────────────────────────────────┐
│ Browser (COOP/COEP + SharedArrayBuffer)                                   │
│  web/index.html                                                           │
│   ├── WebGL2 <canvas>      ◄──── AF_VSOCK:5000 ──── libGLESv1_CM/v2 + EGL │
│   ├── Web Audio API        ◄──── AF_VSOCK:5003 ──── libOpenSLES.so        │
│   ├── Touch/KB/WV/<video>  ◄───► AF_VSOCK:5002 ───► unity_host/retro_host │
│   ├── WS /tcp/<port>       ◄───► AF_VSOCK:5001 ───► libnet_vsock.so       │
│   └── IndexedDB ext4 (/data) ◄── virtio-blk ──────► unkernel.wasm         │
│                                      └─ Linux 7.3.4 + kwemu JIT           │
│                                         └─ Bionic linker64 + <hostBin>    │
│                                            └─ app lib/arm64-v8a/*.so      │
└───────────────────────────────┬───────────────────────────────────────────┘
                                │ HTTP / Range / WebSocket /tcp/{80,443,9500}
┌───────────────────────────────▼───────────────────────────────────────────┐
│ Host: web/server.mjs (:5299)                                              │
│  ├── COOP/COEP static + HTTP Range server (work.erofs, wasm, movies/*.mp4)│
│  ├── Allowlisted /wv UniWebView proxy (profile.hosts + android_asset)     │
│  ├── Built-in /raw/<port> HTTP→TLS/TCP relay (UnityWebRequest)            │
│  └── Optional profile backend (e.g. reTB HTTP :8080 + TLS :9443)          │
└───────────────────────────────────────────────────────────────────────────┘
```

---

## Prerequisites

1. **Node.js ≥ 24** (`node -v`)
2. **Python 3** (for APK/XAPK extraction, `patch_bionic_tbi.py`, and `reTB`)
3. **`unzip` & `openssl`** (standard on macOS / Linux)
4. **Android ARM64 Bionic Runtime (`system.img`)** — see [Android Bionic Runtime Requirement](#android-bionic-runtime-requirement) below.
5. **Your own copy of the APK / XAPK** (never committed to git — `apk/`, `*.apk`, `*.xapk`, `*.obb` are gitignored).
6. **For Terra Battle (`reTB`) only:** place your `gdresources` asset folder at `profiles/terra-battle/reTB/gdresources` (or symlink it; ignored by git).

---

## Android Bionic Runtime Requirement

Unmodified Android APKs are dynamically linked against Android's **Bionic** C runtime, not Alpine's `musl` libc. `unapk` needs 8 ARM64 Bionic system binaries at build time:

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

`scripts/setup.sh` auto-detects `system.img` in `$ANDROID_HOME`, `$ANDROID_SDK_ROOT`, `~/Library/Android/sdk`, `/opt/homebrew/share/android-commandlinetools`, and `~/Android/Sdk`, or pass `--android-sysimg /path/to/system.img`.

> **What `setup.sh` does under the hood:** parses the Android GPT / dynamic `super` partition and `com.android.runtime.apex` directly inside `unkernel` (no `sudo` or host loop mount required), extracts the 8 Bionic files, and runs `scripts/patch_bionic_tbi.py` to strip Android 13/14/15 Scudo TBI pointer-tag `orr` instructions (`kwemu`'s software MMU does not mask top-byte VA tags).

### Option B — Pre-extracted Bionic Directory
If you already extracted the 8 ARM64 files into `<dir>/bin/linker64` and `<dir>/lib64/*.so`, pass `--bionic-dir <dir>` to `setup.sh` (TBI patching is still applied automatically).

---

## Quick Start

### 1. Clone with submodules
```sh
git clone --recursive <repo-url> unapk
cd unapk
```

### 2A. Terra Battle 5.5.7 (Unity IL2CPP + reTB)
```sh
./scripts/setup.sh terra-battle /path/to/TerraBattle_5.5.7.apk
./scripts/start.sh terra-battle
```
Open **`http://localhost:5299/`** in Chrome and click the canvas once to unlock audio.

**How backend ports work (`portMap`):**
- Terra Battle connects to HTTP (`:80`) and HTTPS (`:443`) inside the guest VM. `libnet_vsock.so` tunnels those connections to `web/server.mjs`, which forwards them to `reTB` on your host using `portMap` in `profiles/terra-battle/profile.json`.
- By default, `portMap` is `80 → 8080` (`reTB` HTTP server) and `443 → 9443` (`reTB` TLS edge) — `start_backend.sh` automatically starts `reTB` on `8080`/`9443` (or reuses it if already listening there).
- It is **not** changed from `8080`/`9443` unless you override it. If `8080` or `9443` are already used by something else on your machine, pass `UNAPK_PORTMAP="80:<http>,443:<tls>"` (e.g. `UNAPK_PORTMAP="80:18080,443:19443" ./scripts/start.sh terra-battle`), which updates both `reTB` and `web/server.mjs` together.
- Export `RETB_DIR=/path/to/reTB` before running `setup.sh` / `start.sh` if you already have an existing `reTB` checkout with `gdresources` and certs.

### 2B. Sonic CD Classic 4.0.0 (Non-Unity Retro Engine, offline XAPK)
```sh
./scripts/setup.sh sonic-cd /path/to/com.sega.soniccd.classic_4.0.0.xapk
./scripts/start.sh sonic-cd
```
Open **`http://localhost:5299/`** in Chrome. Play with touch/multi-touch or desktop keyboard (**Arrow keys** + **Space / Z / X / C / Enter**, **Esc / Backspace** for Back).

### Common `setup.sh` Flags & `start.sh` Env Vars
- `--android-sysimg /path/to/system.img` — explicit Android ARM64 system image
- `--bionic-dir /path/to/android` — reuse already-extracted `bin/linker64` + `lib64/*.so`
- `--ca-der /path/to/ca.der` — explicit DER root CA cert for guest Mono TLS
- `--build-root /Volumes/External/unapk-build` (or `UNAPK_BUILD_ROOT=...`) — store large build outputs (`work.erofs`, `alpine.erofs`, `movies/`) on an external drive
- `PORT=<port>` — override `web/server.mjs`'s default `5299` HTTP port (e.g. `PORT=5300 ./scripts/start.sh <profile>` when running multiple profiles at once)
- `UNAPK_PORTMAP="80:<http>,443:<tls>"` — override profile `portMap` backend ports (e.g. when `8080`/`9443` are already in use)

### Useful URL Parameters
- `?persist=0` — ephemeral `/data` (do not read/write IndexedDB save)
- `?clearcache=1` — clear downloaded asset bundle cache while keeping save prefs
- `?cpus=2` — boot `unkernel` with 2 vCPUs
- `?fps=0` — disable frame cap for uncapped benchmarking (default `60`)
- `?env=UNAPK_FRAMEDBG=1` — inject extra guest environment variables (e.g. `UNAPK_FRAMEDBG=1`, `UNAPK_SPIN_MS=0`)
- `?gldbg=1` — log per-frame WebGL2 opcode histogram every 300 swaps

---

## CI & Regression Verification

Run the automated check before committing runtime changes (starts an isolated server on an ephemeral port without touching `:5299` or open tabs):

```sh
node scripts/ci_check.mjs                  # full check: syntax + /wv security + live boot + audio + uncapped FPS >= 90
node scripts/ci_check.mjs --skip-browser   # fast ~1s static syntax + /wv SSRF/sandbox security checks
```

---

## Adding Another APK Profile

1. Create `profiles/<game-id>/profile.json` with `package`, `version`, `width`, `height`, `saveDbName`, optional `hostBin` (`"unity_host"` default, or `"retro_host"`), and optional `hosts`/`portMap`.
2. Optionally add `profiles/<game-id>/start_backend.sh` if the game requires a local server.
3. Run `./scripts/setup.sh <game-id> /path/to/game.apk` (or `.xapk`) and `./scripts/start.sh <game-id>`.
