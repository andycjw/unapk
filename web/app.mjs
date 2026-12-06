// unapk browser runtime — main orchestration: profile/boot params, VM + vsock mux,
// HUD/telemetry, window.__UNAPK test API, boot sequence. Native ES module entrypoint
// (loaded by index.html); GL replay, audio and overlays live in sibling modules.
import { initGl, handleGlesConn, glStats, state, netStats, audioStats, td, dispW, dispH, readCanvasPixels, pendingPixelResolvers, preserveDB } from "./gl_replay.mjs";
import { initOverlays, handleInputConn, sendInput } from "./overlays.mjs";
import { initAudio, handleAudioConn, syncBackgroundState } from "./audio.mjs";
import { createKernel, formatProfile } from "/unkernel/web.mjs";

const params = new URLSearchParams(location.search);
const enableUiDiag = params.get("uidiag") === "1";
if (enableUiDiag) document.getElementById("btn-dump").style.display = "";
const isMobileDevice = window.matchMedia("(pointer: coarse)").matches || /Android|iPhone|iPad|iPod|Mobile/i.test(navigator.userAgent);
let panelManual = params.has("debug") ? params.get("debug") !== "0" : null;
function isPhoneRatio() {
  return window.innerWidth <= 860 || (window.innerWidth / Math.max(1, window.innerHeight)) < 1.05;
}
function applyPanelVisibility() {
  const show = panelManual !== null ? panelManual : (!isMobileDevice && !isPhoneRatio());
  document.body.classList.toggle("panel-hidden", !show);
  if (show) {
    logEl.textContent = logLines.join("\n");
    logEl.scrollTop = logEl.scrollHeight;
  }
}
function togglePanel() {
  const currentlyHidden = document.body.classList.contains("panel-hidden");
  panelManual = currentlyHidden;
  applyPanelVisibility();
  if (typeof wvViews !== "undefined") for (const v of wvViews.values()) wvPlace(v);
  if (typeof placeVideoOverlay === "function") placeVideoOverlay();
}
window.addEventListener("resize", applyPanelVisibility);
window.addEventListener("orientationchange", applyPanelVisibility);
document.getElementById("btn-hide").onclick = togglePanel;
document.getElementById("fab-debug").onclick = togglePanel;
window.addEventListener("keydown", (ev) => {
  const tag = document.activeElement?.tagName;
  if (tag === "INPUT" || tag === "TEXTAREA" || ev.metaKey || ev.ctrlKey || ev.altKey) return;
  if (ev.key === "d" || ev.key === "D" || ev.key === "`") {
    ev.preventDefault();
    togglePanel();
  }
});


const logEl = document.getElementById("log");
const hudEl = document.getElementById("hud");
const cv = document.getElementById("cv");
const kbModal = document.getElementById("kb-modal");
const kbInput = document.getElementById("kb-input");
const bootOverlay = document.getElementById("boot-overlay");
const bootText = document.getElementById("boot-text");

const pageT0 = performance.now();
let bootStageText = "Loading profile...";
let bootFailed = false;
const logLines = [];
applyPanelVisibility();
function log(s) {
  logLines.push(s);
  if (logLines.length > 500) logLines.shift();
  if (!document.body.classList.contains("panel-hidden")) {
    logEl.textContent = logLines.join("\n");
    logEl.scrollTop = logEl.scrollHeight;
  }
  console.log(s);
}
function setBootStatus(msg, logIt = false) {
  if (bootFailed) return;
  bootStageText = msg;
  const sec = ((performance.now() - pageT0) / 1000).toFixed(1);
  bootText.textContent = `${msg} (${sec}s)`;
  if (logIt) log(`[boot] ${msg}`);
}
function hideBootOverlay() {
  if (!bootFailed) bootOverlay.classList.add("hidden");
}
function showBootError(msg) {
  bootFailed = true;
  bootStageText = `ERROR: ${msg}`;
  bootOverlay.classList.remove("hidden");
  bootOverlay.classList.add("error");
  bootText.textContent = `Boot failed: ${msg}`;
  hudEl.textContent = `ERROR: ${msg}`;
}
document.getElementById("boot-show-log").onclick = () => {
  panelManual = true;
  applyPanelVisibility();
};
window.addEventListener("error", (ev) => {
  const msg = ev.message || String(ev.error || "uncaught error");
  log(`[error] ${msg}`);
  if (!bootFailed && bootOverlay && !bootOverlay.classList.contains("hidden")) showBootError(msg);
});
window.addEventListener("unhandledrejection", (ev) => {
  const msg = ev.reason?.message || String(ev.reason || "unhandled rejection");
  log(`[rejection] ${msg}`);
  if (!bootFailed && bootOverlay && !bootOverlay.classList.contains("hidden")) showBootError(msg);
});


setBootStatus("Loading /profile.json...", true);
let profile;
try {
  const resp = await fetch("/profile.json");
  if (!resp.ok) throw new Error(`/profile.json HTTP ${resp.status}`);
  profile = await resp.json();
} catch (err) {
  log("ERROR: " + (err?.stack || String(err)));
  showBootError(err?.message || String(err));
  throw err;
}
document.title = `${profile.name || profile.id} — unapk`;
document.getElementById("app-title").textContent = `${profile.name || profile.id} (unapk)`;
if (profile.width && profile.height) {
  cv.width = profile.width;
  cv.height = profile.height;
  cv.style.aspectRatio = `${profile.width} / ${profile.height}`;
  cv.style.setProperty("--ar", String(profile.width / profile.height));
  document.body.classList.toggle("landscape", profile.width > profile.height);
}

const frames = Number(params.get("frames") ?? 0); // 0 = continuous interactive
const defaultCpus = isMobileDevice ? 2 : Math.min(4, Math.max(2, Math.floor((navigator.hardwareConcurrency || 2) / 2)));
const cpus = Number(params.get("cpus") || defaultCpus);
const targetFps = params.has("fps") ? Number(params.get("fps")) : 60;
const audioRate = params.get("arate") || "";
const extraEnv = (params.get("env") || "").split(/\s+/).filter((e) => /^[A-Za-z_][A-Za-z0-9_]*=[A-Za-z0-9_.\-\/:]+$/.test(e)).join(" ");
const persist = params.get("persist") !== "0";
const clearCache = params.get("clearcache") === "1";
const tapl = params.get("tapl") || "";

// ---- module-scope wiring: init GL/overlay/audio subsystems with app-owned deps ----
const activeNetSockets = new Set();
initGl({ params, profile, isMobileDevice, log, setBootStatus, showBootError, hideBootOverlay });
initOverlays({ profile, log });
initAudio({ log, persist, activeNetSockets });



async function handleNetConn(conn) {
  netStats.conns++;
  const reader = conn.readable.getReader();
  const writer = conn.writable.getWriter();
  let hdr = new Uint8Array(0);
  let ws = null;
  let sockEntry = null;
  try {
    while (hdr.length < 2) {
      const { value, done } = await reader.read();
      if (done) return;
      const nb = new Uint8Array(hdr.length + value.length);
      nb.set(hdr); nb.set(value, hdr.length); hdr = nb;
    }
    const port = (hdr[0] << 8) | hdr[1];
    const rest = hdr.subarray(2);
    if (port === 443) netStats.tls443++;
    else if (port === 80) netStats.http80++;
    else if (port === 9500) netStats.uwr9500++;

    const wsProto = location.protocol === "https:" ? "wss:" : "ws:";
    ws = new WebSocket(`${wsProto}//${location.host}/tcp/${port}`);
    ws.binaryType = "arraybuffer";
    sockEntry = { ws, lastActive: performance.now() };
    activeNetSockets.add(sockEntry);
    await new Promise((resolve, reject) => {
      ws.onopen = resolve;
      ws.onerror = () => reject(new Error(`ws /tcp/${port} error`));
    });
    let writeChain = Promise.resolve();
    ws.onmessage = (ev) => {
      sockEntry.lastActive = performance.now();
      const chunk = new Uint8Array(ev.data);
      netStats.rxBytes += chunk.length;
      writeChain = writeChain.then(() => writer.write(chunk)).catch(() => {});
    };
    ws.onclose = () => { writeChain.finally(() => writer.close().catch(() => {})); };
    if (rest.length > 0) { sockEntry.lastActive = performance.now(); netStats.txBytes += rest.length; ws.send(rest); }
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      sockEntry.lastActive = performance.now();
      netStats.txBytes += value.length;
      if (ws.readyState === WebSocket.OPEN) ws.send(value);
    }
  } catch (err) {
    log(`[vsock:5001] err: ${err}`);
  } finally {
    if (sockEntry) activeNetSockets.delete(sockEntry);
    try { ws?.close(); } catch {}
    try { reader.releaseLock(); } catch {}
    try { writer.close().catch(() => {}); } catch {}
  }
}

// ---- Direct UnityWebRequest bridge over vsock:5004 ----
// Guest sends one binary-framed request per connection:
//   [u32le methodLen][method][u32le urlLen][url][u32le hdrLen][hdr][u32le bodyLen][body]
// and the /uwr response frame (status+headers+streamed body) is spliced back verbatim.
async function handleUwrConn(conn) {
  netStats.uwr9500++;
  const reader = conn.readable.getReader();
  const writer = conn.writable.getWriter();
  try {
    let buf = new Uint8Array(0);
    let frameLen = -1;
    const scanFrame = () => {
      if (frameLen >= 0 || buf.length < 4) return;
      const dv = new DataView(buf.buffer, buf.byteOffset, buf.length);
      let off = 0;
      for (let s = 0; s < 4; s++) {
        if (buf.length < off + 4) return;
        const len = dv.getUint32(off, true);
        if (len > 256 * 1024 * 1024) throw new Error("uwr frame section too large");
        off += 4 + len;
      }
      frameLen = off;
    };
    for (;;) {
      const { value, done } = await reader.read();
      if (value && value.length) {
        const nb = new Uint8Array(buf.length + value.length);
        nb.set(buf); nb.set(value, buf.length);
        buf = nb;
        scanFrame();
      }
      if (frameLen >= 0 && buf.length >= frameLen) break;
      if (done) throw new Error("uwr frame truncated");
    }
    const frame = buf.subarray(0, frameLen);
    netStats.txBytes += frameLen;
    const resp = await fetch("/uwr", { method: "POST", body: frame, cache: "no-store" });
    if (!resp.ok || !resp.body) throw new Error(`/uwr http ${resp.status}`);
    const sr = resp.body.getReader();
    for (;;) {
      const { value, done } = await sr.read();
      if (done) break;
      if (value && value.length) {
        netStats.rxBytes += value.length;
        await writer.write(value);
      }
    }
    writer.close().catch(() => {});
  } catch (err) {
    log(`[vsock:5004] err: ${err}`);
    try { writer.close().catch(() => {}); } catch {}
  } finally {
    try { reader.releaseLock(); } catch {}
  }
}

let lastSwaps = 0, lastGlMs = 0, lastHudTs = performance.now(), fps = 0, glMsPerFrame = 0;
setInterval(() => {
  const now = performance.now();
  const dt = (now - lastHudTs) / 1000;
  const dSwaps = glStats.swaps - lastSwaps;
  if (dt > 0) fps = dSwaps / dt;
  if (dSwaps > 0) glMsPerFrame = (glStats.glMs - lastGlMs) / dSwaps;
  lastSwaps = glStats.swaps;
  lastGlMs = glStats.glMs;
  lastHudTs = now;
  if (!bootFailed && glStats.swaps === 0 && !bootOverlay.classList.contains("hidden")) {
    const sec = ((now - pageT0) / 1000).toFixed(1);
    bootText.textContent = `${bootStageText} (${sec}s)`;
  }
  if (!state.ready) {
    hudEl.textContent = bootFailed
      ? bootStageText
      : `booting: ${bootStageText} (${((now - pageT0) / 1000).toFixed(1)}s)`;
    return;
  }
  if (glStats.swaps > 0 && document.body.classList.contains("panel-hidden")) return;
  const vs = window.__UNAPK?.vm?.stats?.();
  const vmInfo = vs ? `cpus=${vs.cpus}  jit=${vs.jit?.enabled ? vs.jit.compiled : "off"}  glMs=${glMsPerFrame.toFixed(1)}` : "";
  hudEl.textContent =
    `gstate=${state.gtype}  frame=${state.frame}  fps=${fps.toFixed(1)}  swaps=${glStats.swaps}  draws=${glStats.draws}  objs=${state.objs ?? 0}  ${vmInfo}\n` +
    `progs=${glStats.progsOk}/${glStats.progsFail}  tex=${glStats.texUploads}  glErr=${glStats.exceptions}  tls=${netStats.tls443}  uwr=${netStats.uwr9500} (${(netStats.rxBytes / 1048576).toFixed(1)}MB)\n` +
    `audio=${audioStats.sampleRate ? `${audioStats.sampleRate}Hz/${audioStats.channels}ch` : "idle"}  chunks=${audioStats.chunks} (nz=${audioStats.nonZeroChunks})  peak=${audioStats.peakAmp}  ac=${audioStats.acState}${audioStats.muted || audioStats.volume === 0 ? " [MUTED]" : ""}`;
}, 500);

// Programmatic API for CDP tests & automation

window.__UNAPK = {
  state,
  async tap(x720, y1280, holdMs = 120) {
    sendInput(0, x720, y1280);
    await new Promise((r) => setTimeout(r, holdMs));
    sendInput(1, x720, y1280);
  },
  async drag(x0, y0, x1, y1, steps = 12, stepMs = 18) {
    sendInput(0, x0, y0);
    for (let i = 1; i <= steps; i++) {
      await new Promise((r) => setTimeout(r, stepMs));
      sendInput(2, x0 + (x1 - x0) * (i / steps), y0 + (y1 - y0) * (i / steps));
    }
    await new Promise((r) => setTimeout(r, stepMs));
    sendInput(1, x1, y1);
  },
  type(text) {
    kbModal.classList.remove("open");
    state.softInputOpen = false;
    sendInput(3, 0, 0, text);
  },
  back() { sendInput(5); },
  dump() { sendInput(6); },
  setPaused(p) { syncBackgroundState(!!p); },
  pixels() { return readCanvasPixels(); },
  pixelsAsync() {
    if (preserveDB) return Promise.resolve(readCanvasPixels());
    return new Promise((resolve) => pendingPixelResolvers.push(resolve));
  },
  logs(n = 40) { return logLines.slice(-n); },
  sync: async () => false,
};

try {
  // Register Service Worker for persistent local caching of unkernel.wasm, alpine.erofs, and work.erofs chunks
  if ("serviceWorker" in navigator && params.get("sw") !== "0") {
    try {
      if (clearCache) await caches.delete("unapk-assets-v1").catch(() => {});
      navigator.storage?.persist?.().catch(() => {});
      const reg = await navigator.serviceWorker.register("/sw.js", { scope: "/" });
      await reg.update().catch(() => {});
      if (!navigator.serviceWorker.controller) {
        await new Promise((resolve) => {
          const timer = setTimeout(resolve, 1500);
          navigator.serviceWorker.addEventListener("controllerchange", () => { clearTimeout(timer); resolve(); }, { once: true });
        });
      }
      const sw = navigator.serviceWorker.controller || reg.active;
      if (sw) {
        navigator.serviceWorker.addEventListener("message", (ev) => {
          if (ev.data?.type === "pruned") {
            log(`[cache] local cache ready (${ev.data.kept} cached chunks${ev.data.removed ? `, pruned ${ev.data.removed} stale` : ""})`);
          }
        }, { once: true });
        sw.postMessage({ type: "prune", keep: [profile.workVer, profile.alpineVer, profile.wasmVer] });
      }
    } catch (swErr) {
      log(`[cache] SW skipped: ${swErr?.message || swErr}`);
    }
  }

  const verQ = (v) => (v && v !== "0") ? `?v=${encodeURIComponent(v)}` : "";
  const kernelUrl = `/unkernel/unkernel.wasm${verQ(profile.wasmVer)}`;
  const distroUrl = `/alpine.erofs${verQ(profile.alpineVer)}`;
  const workUrl = `/build/work.erofs${verQ(profile.workVer)}`;
  const disks = [{ kind: "http", url: workUrl, readOnly: true, chunkSize: 1024 * 1024 }];
  if (persist) {
    disks.push({
      kind: "data",
      template: "bundled",
      mode: "persistent",
      name: params.get("db") || profile.saveDbName || `unapk-${profile.id}-v1`,
      size: (profile.saveSizeMiB || 256) * 1024 * 1024,
    });
  }
  const defaultMem = isMobileDevice ? Math.min(1024, profile.memoryMiB || 1024) : (profile.memoryMiB || 1536);
  const memoryMiB = Number(params.get("mem") || defaultMem);
  setBootStatus(`Starting kernel (${memoryMiB} MiB RAM, ${cpus} CPU)...`, true);
  let lastDlPct = -1;
  let lastDlLogTs = 0;
  const t0 = performance.now();
  const vm = await createKernel({
    kernel: kernelUrl,
    distro: distroUrl,
    worker: true,
    cpus,
    memoryMiB,
    disks,
    profile: params.get("profile") === "1" ? true : undefined,
    log: (m) => log(`[vm] ${m}`),
    onDiskError: (index, err) => {
      const msg = `disk #${index} error: ${err?.message || err}`;
      log(`[vm] ${msg}`);
    },
    onProgress: (p) => {
      if (p.stage === "worker") {
        setBootStatus(`Starting worker (JSPI=${p.jspi})...`, true);
      } else if (p.stage === "download") {
        const mb = (p.loaded / 1048576).toFixed(1);
        const hasValidTotal = p.total > 0 && p.loaded <= p.total;
        const tot = hasValidTotal ? ` / ${(p.total / 1048576).toFixed(1)} MB` : " MB";
        const pct = hasValidTotal ? Math.round((p.loaded / p.total) * 100) : -1;
        const msg = `Downloading ${p.what}: ${mb}${tot}${pct >= 0 ? ` (${pct}%)` : ""}`;
        const now = performance.now();
        const shouldLog = p.done || (pct >= 0 && pct - lastDlPct >= 20) || (now - lastDlLogTs > 2500);
        if (shouldLog) {
          if (pct >= 0) lastDlPct = pct;
          lastDlLogTs = now;
        }
        setBootStatus(msg, shouldLog);
      } else if (p.stage === "compile") {
        setBootStatus("Compiling WebAssembly kernel...", true);
      } else if (p.stage === "compiled") {
        setBootStatus(`Kernel compiled (${p.ms?.toFixed?.(0) ?? p.ms}ms)...`, true);
      } else if (p.stage === "memory") {
        setBootStatus(`Allocating ${memoryMiB} MiB VM memory...`, true);
      } else if (p.stage === "instantiate") {
        setBootStatus("Instantiating kernel...", true);
      } else if (p.stage === "start") {
        setBootStatus("Booting Linux & mounting disk...", true);
      }
    },
  });
  state.bootMs = +(performance.now() - t0).toFixed(1);
  state.ready = true;
  window.__UNAPK.vm = vm;
  window.__UNAPK.sync = () => vm.sync();
  window.__UNAPK.profile = async () => formatProfile(await vm.profile(), 25);
  document.getElementById("btn-sync").onclick = async () => {
    const ok = await vm.sync();
    log(`[sync] ${ok ? "flushed to IndexedDB" : "timeout"}`);
  };
  log(`[boot] ready in ${state.bootMs}ms cpus=${vm.stats().cpus} mem=${memoryMiB}MiB persist=${persist} profile=${profile.id}`);
  setBootStatus(`Mounting app image & launching ${profile.name || profile.id}...`);

  vm.vsock.listen(5000, (c) => { handleGlesConn(c); });
  vm.vsock.listen(5001, (c) => { handleNetConn(c); });
  vm.vsock.listen(5002, (c) => { handleInputConn(c); });
  vm.vsock.listen(5003, (c) => { handleAudioConn(c); });
  vm.vsock.listen(5004, (c) => { handleUwrConn(c); });

  const pkg = profile.package || "com.example.app";
  const ver = profile.version || "1.0.0";
  const verCode = profile.versionCode || 1;
  const mountData = persist
    ? `mkdir -p /data && (mount /dev/wdc /data 2>/dev/null || true) && mkdir -p /data/local/tmp /data/sdcard && rm -rf /sdcard && ln -s /data/sdcard /sdcard${clearCache ? ` && rm -rf /data/user/0/${pkg}/cache/Assets` : ""}`
    : "mkdir -p /data/local/tmp /sdcard";

  const caCopy = profile.hasCaCert
    ? [
        "if [ -f /mnt/work/ca.der ]; then cp /mnt/work/ca.der /.config/mono/certs/CA/unapk_ca.cer && cp /mnt/work/ca.der /.config/mono/certs/Root/unapk_ca.cer && cp /mnt/work/ca.der /root/.config/mono/certs/CA/unapk_ca.cer && cp /mnt/work/ca.der /root/.config/mono/certs/Root/unapk_ca.cer; fi",
      ]
    : [];

  const hostBin = profile.hostBin || "unity_host";
  const abi = profile.abi || "arm64-v8a";
  const commonEnv = [
    "UNAPK_GLES_VSOCK=1",
    "UNAPK_INPUT_VSOCK=1",
    "UNAPK_AUDIO_VSOCK=1",
    `UNAPK_PKG='${pkg}'`,
    `UNAPK_VER='${ver}'`,
    `UNAPK_VER_CODE=${verCode}`,
    `UNAPK_W=${dispW}`,
    `UNAPK_H=${dispH}`,
    `UNAPK_FPS=${Number.isFinite(targetFps) ? targetFps : 60}`,
    `UNAPK_SPIN_MS=${isMobileDevice ? 0 : 2.5}`,
    audioRate ? `UNAPK_ARATE=${audioRate}` : "",
    profile.guestEnv || "",
    extraEnv || "",
  ];
  const launchCmd = hostBin === "dex_host"
    ? [
        ...commonEnv,
        `UNAPK_ACTIVITY='${profile.mainActivity || ""}'`,
        "LD_LIBRARY_PATH=/mnt/work/jvm/lib:/mnt/work/app/lib",
      ].filter(Boolean).join(" ")
      + " /mnt/work/jvm/jre/bin/java -Xmx128m -XX:TieredStopAtLevel=1 -Djava.library.path=/mnt/work/app/lib:/mnt/work/jvm/lib -cp /mnt/work/app/android-shim.jar:/mnt/work/app/profile-stubs.jar:/mnt/work/app/classes.jar unapk.UnapkDexMain"
    : abi === "armeabi-v7a"
      ? "mkdir -p /system/bin && ln -sf /mnt/work/android/bin/linker /system/bin/linker && "
        + commonEnv.filter(Boolean).join(" ")
        + ` /mnt/work/android/bin/qemu-arm -E LD_LIBRARY_PATH=/mnt/work/android/lib:/mnt/work/app/lib /mnt/work/android/bin/${hostBin}`
      : [
          ...commonEnv,
          "UNAPK_NET_VSOCK=1",
          profile.tbProbe ? "UNAPK_TB_PROBE=1" : "",
          enableUiDiag ? "UNAPK_UIDIAG=1" : "",
          `NFRAMES=${frames}`,
          tapl ? `TAPL='${tapl}'` : "",
          "LD_LIBRARY_PATH=/mnt/work/android/lib64:/mnt/work/app/lib",
          "LD_PRELOAD=/mnt/work/android/lib64/libnet_vsock.so",
        ].filter(Boolean).join(" ")
        + ` /mnt/work/android/bin/linker64 /mnt/work/android/bin/${hostBin}`;

  const guestCmd = [
    "set -e",
    "mkdir -p /mnt/work /.config/mono/certs/CA /.config/mono/certs/Root /root/.config/mono/certs/CA /root/.config/mono/certs/Root",
    "mount -t erofs -o ro /dev/wdb /mnt/work",
    mountData,
    ...caCopy,
    launchCmd,
  ].join(" && ");

  // Stream stdout/stderr live via spawn(pty:false)
  const proc = await vm.spawn("/bin/sh", ["-c", guestCmd], { pty: false, user: "root" });
  const pump = async (stream, tag) => {
    const r = stream.getReader();
    let rem = "";
    try {
      for (;;) {
        const { value, done } = await r.read();
        if (done) break;
        rem += td.decode(value, { stream: true });
        for (;;) {
          const nl = rem.indexOf("\n");
          if (nl < 0) break;
          const line = rem.slice(0, nl);
          rem = rem.slice(nl + 1);
          if (line.includes("[uwr] done")) {
            state.uwrDone++;
            if (state.uwrDone <= 3 || state.uwrDone % 25 === 0) log(line);
          } else if (line.includes("[net-vsock] connect") && line.includes(":9500")) {
            // suppress verbose per-asset connect spam
          } else if (line.includes("[frame ") && frames === 0) {
            // HUD shows live frame/fps
          } else if (line.trim()) {
            if (line.includes("[ui@") || line.includes("[tree]")) state.lastUi = line;
            log(line);
          }
        }
      }
    } finally { r.releaseLock(); }
  };
  pump(proc.stdout, "out");
  pump(proc.stderr, "err");
  const ex = await proc.ended;
  const exitCode = ex?.code ?? proc.exitCode;
  log(`[${hostBin}] exited code=${exitCode} reason=${ex?.reason ?? "ok"}`);
  if (exitCode !== 0 && glStats.swaps === 0) {
    showBootError(`Guest exited with code ${exitCode} (see Debug Log)`);
  }
  window.__RESULT = { ok: exitCode === 0, exitCode, state, pixels: window.__UNAPK.pixels() };
  window.__DONE = true;
} catch (err) {
  log("ERROR: " + (err?.stack || String(err)));
  showBootError(err?.message || String(err));
  window.__RESULT = { ok: false, error: err?.stack || String(err) };
  window.__DONE = true;
}
