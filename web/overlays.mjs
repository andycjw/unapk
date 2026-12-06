// UniWebView overlay (DOM iframe over the canvas, sharing web/wv_shim.mjs rewrite
// logic with the server), soft-keyboard/text overlay, touch/pointer/keyboard input
// forwarding to vsock:5002, video overlay. Extracted from web/index.html.
import { createWvRewriter, wvUrlAllowed } from "./wv_shim.mjs";
import { dispW, dispH, state, audioStats, td, te } from "./gl_replay.mjs";
import { pageHidden } from "./audio.mjs";

// injected by initOverlays (app-owned deps; same names as the original scope)
let profile = null, log = () => {};
const cv = document.getElementById("cv");
const kbModal = document.getElementById("kb-modal");
const kbInput = document.getElementById("kb-input");

export function initOverlays(d) {
  profile = d.profile; log = d.log;
  wvAllowHosts = new Set([
    ...Object.keys(profile.hosts || {}),
    ...(Array.isArray(profile.webviewHosts) ? profile.webviewHosts : []),
  ].map((h) => String(h).toLowerCase()));
  wvRw = createWvRewriter(wvAllowHosts, location.origin + "/wv?u=");
  if (profile.hostBin && profile.hostBin !== "unity_host") {
    window.addEventListener("keydown", (ev) => {
      if (state.softInputOpen || ev.target?.tagName === "INPUT" || ev.repeat) return;
      if (ev.code === "Escape" || ev.code === "Backspace") {
        ev.preventDefault();
        if (videoActive) stopGameVideo();
        else if (wvCloseModal()) return;
        else sendInput(5);
        return;
      }
      const k = GAME_KEY_MAP[ev.code];
      if (k) {
        ev.preventDefault();
        if (videoActive && (k === 5 || k === 6 || k === 8)) { stopGameVideo(); return; }
        sendInput(11, k, 1);
      }
    });
    window.addEventListener("keyup", (ev) => {
      const k = GAME_KEY_MAP[ev.code];
      if (k) { ev.preventDefault(); sendInput(11, k, 0); }
    });
  }
}

// ---- Live input & control channel over vsock:5002 ----
let inputWriter = null;
let inputTxChain = Promise.resolve();

export function sendInput(kind, x = 0, y = 0, text = "") {
  if (!inputWriter) return;
  const tb = text ? te.encode(text) : new Uint8Array(0);
  const pkt = new Uint8Array(11 + tb.length);
  const dv = new DataView(pkt.buffer);
  pkt[0] = kind;
  dv.setFloat32(1, x, true);
  dv.setFloat32(5, y, true);
  dv.setUint16(9, tb.length, true);
  if (tb.length) pkt.set(tb, 11);
  inputTxChain = inputTxChain.then(() => inputWriter.write(pkt)).catch(() => {});
}

// ---- UniWebView overlay: DOM iframe positioned over the canvas ----
const wvViews = new Map();
const stageEl = document.getElementById("stage");
let wvAllowHosts = new Set();

function wvIsAllowed(u) {
  return wvUrlAllowed(u, wvAllowHosts);
}
function wvPayload(id, code, data) {
  return JSON.stringify({ identifier: id, resultCode: code, data: String(data) });
}
function wvPlace(v) {
  const sx = cv.clientWidth / dispW, sy = cv.clientHeight / dispH;
  v.wrap.style.left = (cv.offsetLeft + v.x * sx) + "px";
  v.wrap.style.top = (cv.offsetTop + v.y * sy) + "px";
  v.wrap.style.width = (v.w * sx) + "px";
  v.wrap.style.height = (v.h * sy) + "px";
}
function wvMake(name) {
  let v = wvViews.get(name);
  if (v) return v;
  const wrap = document.createElement("div");
  wrap.className = "wv-wrap";
  const fr = document.createElement("iframe");
  fr.className = "wv-frame";
  fr.setAttribute("sandbox", "allow-scripts allow-forms");
  fr.setAttribute("allow", "autoplay; fullscreen; clipboard-write");
  const sp = document.createElement("div");
  sp.className = "wv-spin";
  sp.textContent = "Loading…";
  wrap.append(fr, sp);
  wrap.style.display = "block"; /* Android attaches the view visible on init */
  stageEl.appendChild(wrap);
  v = { name, wrap, fr, sp, x: 0, y: 0, w: dispW, h: dispH, url: "" };
  fr.addEventListener("load", () => {
    v.sp.style.display = "none";
    sendInput(10, 0, 0, `${name}@PageFinished@${wvPayload("", "0", v.url)}`);
  });
  fr.addEventListener("error", () => {
    v.sp.style.display = "none";
    sendInput(10, 0, 0, `${name}@PageErrorReceived@${wvPayload("", "-1", "load error")}`);
  });
  wvViews.set(name, v);
  return v;
}
function wvProxy(u) {
  if (/^(https?:|file:\/\/\/android_asset\/)/i.test(u)) return location.origin + "/wv?u=" + encodeURIComponent(u);
  return u;
}
// URL rewriting + srcdoc shim injection share one implementation with the
// server-side /wv proxy (web/wv_shim.mjs); browser uses absolute proxy prefix
// because srcdoc iframes resolve refs against the opaque origin otherwise.
let wvRw = null;
function wvRewriteRef(raw, base) {
  return wvRw.rewriteWvUrl(raw, base);
}
function wvDocPrep(html, base) {
  return wvRw.injectWvHtml(html, base);
}
function wvPostCmd(v, cmd) {
  if (!v || !v.fr.contentWindow) return;
  try { v.fr.contentWindow.postMessage(cmd, "*"); } catch {}
}
// Link navigation and eval results inside the sandboxed iframe come back as
// postMessage from the injected shim (verified by e.source === contentWindow).
window.addEventListener("message", (e) => {
  const d = e.data;
  if (!d || d.unapkWv === undefined) return;
  for (const v of wvViews.values()) {
    if (v.fr.contentWindow !== e.source) continue;
    if (d.unapkWv === "scheme") {
      sendInput(10, 0, 0, `${v.name}@MessageReceived@${d.url}`);
    } else if (d.unapkWv === "jsres") {
      const meth = d.op === "eval" ? "EvalJavaScriptFinished" : "AddJavaScriptFinished";
      sendInput(10, 0, 0, `${v.name}@${meth}@${wvPayload(d.id || "", d.code || "0", d.out || "")}`);
    } else if (d.unapkWv === "nav") {
      if (wvIsAllowed(d.url)) {
        sendInput(10, 0, 0, `${v.name}@PageStarted@${d.url}`);
        v.url = d.url;
        v.sp.style.display = "flex";
        v.fr.src = wvProxy(d.url);
      } else if (/^https?:/i.test(d.url)) {
        window.open(d.url, "_blank", "noopener,noreferrer");
      }
    }
    break;
  }
});
function wvCloseModal() {
  for (const [nm, v] of wvViews.entries()) {
    if (!v.closeBtn) continue;
    v.fr.src = "about:blank";
    v.wrap.remove();
    wvViews.delete(nm);
    sendInput(13);
    return true;
  }
  return false;
}
function wvOp(m) {
  const v = wvViews.get(m.name);
  switch (m.op) {
    case "init": {
      const nv = wvMake(m.name);
      nv.x = m.x | 0; nv.y = m.y | 0; nv.w = m.w | 0; nv.h = m.h | 0;
      if (m.closeBtn && !nv.closeBtn) {
        const btn = document.createElement("button");
        btn.className = "wv-close";
        btn.textContent = "✕ Close";
        btn.onclick = () => wvCloseModal();
        nv.wrap.appendChild(btn);
        nv.closeBtn = btn;
      }
      wvPlace(nv);
      break;
    }
    case "frame": {
      if (!v) break;
      v.x = m.x | 0; v.y = m.y | 0; v.w = m.w | 0; v.h = m.h | 0;
      wvPlace(v);
      break;
    }
    case "load": {
      const nv = v || wvMake(m.name);
      nv.url = m.url || "";
      if (!wvIsAllowed(nv.url)) {
        log(`[wv] blocked non-allowlisted url: ${nv.url}`);
        sendInput(10, 0, 0, `${nv.name}@PageErrorReceived@${wvPayload("", "-1", "host not allowed")}`);
        break;
      }
      sendInput(10, 0, 0, `${nv.name}@PageStarted@${nv.url}`);
      nv.sp.style.display = "flex";
      nv.fr.src = wvProxy(nv.url);
      break;
    }
    case "html": {
      const nv = v || wvMake(m.name);
      nv.url = m.base || nv.url;
      sendInput(10, 0, 0, `${nv.name}@PageStarted@${nv.url}`);
      nv.sp.style.display = "flex";
      nv.fr.srcdoc = wvDocPrep(m.html, m.base);
      break;
    }
    case "show": if (v) v.wrap.style.display = "block"; break;
    case "hide": if (v) v.wrap.style.display = "none"; break;
    case "destroy":
      if (!v) break;
      v.fr.src = "about:blank";
      v.wrap.remove();
      wvViews.delete(m.name);
      break;
    case "reload": wvPostCmd(v, { unapkWvCmd: "reload" }); break;
    case "stop": wvPostCmd(v, { unapkWvCmd: "stop" }); break;
    case "goback": wvPostCmd(v, { unapkWvCmd: "goback" }); break;
    case "gofwd": wvPostCmd(v, { unapkWvCmd: "gofwd" }); break;
    case "eval": case "addjs": {
      if (!v) break;
      wvPostCmd(v, { unapkWvCmd: m.op, id: m.id || "", js: m.js || "" });
      break;
    }
    case "alpha": if (v) v.fr.style.opacity = String(m.a ?? 1); break;
    case "scroll": wvPostCmd(v, { unapkWvCmd: "scroll", x: m.x | 0, y: m.y | 0 }); break;
  }
}
window.addEventListener("resize", () => { for (const v of wvViews.values()) wvPlace(v); });

export async function handleInputConn(conn) {
  log("[vsock:5002] input/control connected");
  inputWriter = conn.writable.getWriter();
  if (pageHidden) sendInput(7);
  const reader = conn.readable.getReader();
  let rem = "";
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      rem += td.decode(value, { stream: true });
      for (;;) {
        const nl = rem.indexOf("\n");
        if (nl < 0) break;
        const line = rem.slice(0, nl).trim();
        rem = rem.slice(nl + 1);
        if (!line) continue;
        try {
          const msg = JSON.parse(line);
          if (msg.t === "gstate") {
            state.gtype = msg.type;
            state.frame = msg.frame;
            log(`[gstate@${msg.frame}] type=${msg.type} (${msg.ms}ms)`);
          } else if (msg.t === "stats") {
            state.frame = msg.frame;
            state.gtype = msg.gtype;
            if (typeof msg.objs === "number") state.objs = msg.objs;
          } else if (msg.t === "paused") {
            state.paused = !!msg.paused;
            log(`[lifecycle] ${state.paused ? "paused (background)" : "resumed (foreground)"}`);
          } else if (msg.t === "alert") {
            const modal = document.getElementById("alert-modal");
            const posBtn = document.getElementById("alert-pos");
            const negBtn = document.getElementById("alert-neg");
            document.getElementById("alert-title").textContent = msg.title || "Alert";
            document.getElementById("alert-msg").textContent = msg.msg || "";
            const posText = msg.pos || "OK";
            const negText = msg.neg || "";
            posBtn.textContent = posText;
            posBtn.onclick = () => { modal.classList.remove("open"); sendInput(9, 0, 0, posText); };
            if (negText) {
              negBtn.textContent = negText;
              negBtn.style.display = "";
              negBtn.onclick = () => { modal.classList.remove("open"); sendInput(9, 0, 0, negText); };
            } else {
              negBtn.style.display = "none";
            }
            modal.classList.add("open");
            log(`[alert] ${msg.title}: ${msg.msg}`);
          } else if (msg.t === "softinput") {
            state.softInputOpen = !!msg.open;
            state.softInputText = msg.text || "";
            if (msg.open) {
              kbInput.value = msg.text || "";
              kbModal.classList.add("open");
              kbInput.focus();
            } else {
              kbModal.classList.remove("open");
            }
          } else if (msg.t === "wv") {
            wvOp(msg);
          } else if (msg.t === "video") {
            playGameVideo(msg.src || "");
          } else if (msg.t === "openurl") {
            const u = String(msg.url || "").trim();
            if (/^https?:\/\//i.test(u)) {
              log(`[openurl] ${u}`);
              window.open(u, "_blank", "noopener,noreferrer");
            } else if (u.startsWith("file:///android_asset/")) {
              wvOp({ op: "init", name: "legal", x: 0, y: 0, w: dispW, h: dispH, closeBtn: true });
              wvOp({ op: "load", name: "legal", url: u });
            }
          }
        } catch {}
      }
    }
  } finally {
    reader.releaseLock();
    inputWriter = null;
  }
}

// Canvas pointer -> Android MotionEvent (multi-touch ready)
const activePointers = new Map();
function canvasCoords(ev) {
  const r = cv.getBoundingClientRect();
  return [
    Math.max(0, Math.min(dispW, ((ev.clientX - r.left) / r.width) * dispW)),
    Math.max(0, Math.min(dispH, ((ev.clientY - r.top) / r.height) * dispH)),
  ];
}
cv.addEventListener("touchstart", (ev) => { ev.preventDefault(); }, { passive: false });
cv.addEventListener("contextmenu", (ev) => { ev.preventDefault(); });
cv.addEventListener("pointerdown", (ev) => {
  ev.preventDefault();
  try { cv.setPointerCapture(ev.pointerId); } catch {}
  activePointers.set(ev.pointerId, 0);
  const [x, y] = canvasCoords(ev);
  sendInput(0, x, y, String(ev.pointerId));
});
cv.addEventListener("pointermove", (ev) => {
  if (!activePointers.has(ev.pointerId)) return;
  const now = performance.now();
  if (now - activePointers.get(ev.pointerId) < 14) return;
  activePointers.set(ev.pointerId, now);
  const [x, y] = canvasCoords(ev);
  sendInput(2, x, y, String(ev.pointerId));
});
function endDrag(ev) {
  if (!activePointers.has(ev.pointerId)) return;
  activePointers.delete(ev.pointerId);
  const [x, y] = canvasCoords(ev);
  sendInput(1, x, y, String(ev.pointerId));
}
cv.addEventListener("pointerup", endDrag);
cv.addEventListener("pointercancel", endDrag);

// Native video cutscene overlay (e.g., Retro Engine playIntroMovie)
const videoEl = document.getElementById("video-overlay");
let videoActive = false;
function placeVideoOverlay() {
  if (!videoActive) return;
  videoEl.style.left = cv.offsetLeft + "px";
  videoEl.style.top = cv.offsetTop + "px";
  videoEl.style.width = cv.clientWidth + "px";
  videoEl.style.height = cv.clientHeight + "px";
}
function stopGameVideo() {
  if (!videoActive) return;
  videoActive = false;
  try { videoEl.pause(); } catch {}
  videoEl.removeAttribute("src");
  videoEl.load();
  videoEl.style.display = "none";
  sendInput(12);
}
function playGameVideo(rawName) {
  let base = String(rawName || "").split("/").pop().trim();
  if (!base) { sendInput(12); return; }
  if (!/\.[a-z0-9]+$/i.test(base)) base += ".mp4";
  const url = "/build/movies/" + encodeURIComponent(base);
  log(`[video] playing ${base}`);
  videoActive = true;
  placeVideoOverlay();
  videoEl.style.display = "block";
  videoEl.muted = !!audioStats.muted;
  videoEl.volume = audioStats.volume;
  videoEl.src = url;
  videoEl.play().catch((err) => {
    log(`[video] autoplay blocked (${err}), trying muted`);
    videoEl.muted = true;
    videoEl.play().catch(() => stopGameVideo());
  });
}
videoEl.addEventListener("ended", stopGameVideo);
videoEl.addEventListener("error", () => { log("[video] load/play error"); stopGameVideo(); });
videoEl.addEventListener("pointerdown", (ev) => { ev.preventDefault(); stopGameVideo(); });
window.addEventListener("resize", placeVideoOverlay);

// Gamepad-style keyboard controls (Arrows + Space/Z/X/C/Enter + Esc/Backspace for Back)
const GAME_KEY_MAP = {
  ArrowUp: 1, ArrowDown: 2, ArrowLeft: 3, ArrowRight: 4,
  Space: 5, KeyZ: 5, KeyX: 6, KeyC: 7, Enter: 8,
};
document.getElementById("kb-ok").onclick = () => {
  kbModal.classList.remove("open");
  state.softInputOpen = false;
  sendInput(3, 0, 0, kbInput.value);
};
document.getElementById("kb-cancel").onclick = () => {
  kbModal.classList.remove("open");
  state.softInputOpen = false;
  sendInput(4, 0, 0);
};
kbInput.addEventListener("keydown", (ev) => {
  if (ev.key === "Enter") document.getElementById("kb-ok").click();
  else if (ev.key === "Escape") document.getElementById("kb-cancel").click();
});
document.getElementById("btn-back").onclick = () => { if (videoActive) stopGameVideo(); else if (!wvCloseModal()) sendInput(5); };
document.getElementById("btn-dump").onclick = () => sendInput(6);
