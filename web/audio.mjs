// Live Web Audio output over vsock:5003 (OpenSL ES PCM): stream framing, zero-alloc
// Catmull-Rom resampler, AudioWorklet scheduling, volume/mute, background pause glue.
// Extracted from web/index.html — native ES module, no build step.
import { state, audioStats } from "./gl_replay.mjs";
import { sendInput } from "./overlays.mjs";

// injected by initAudio (app-owned deps; same names as the original scope)
let log = () => {}, persist = true, activeNetSockets = null;

export function initAudio(d) {
  log = d.log; persist = d.persist; activeNetSockets = d.activeNetSockets;
  document.addEventListener("visibilitychange", () => syncBackgroundState(document.hidden));
  window.addEventListener("pagehide", () => syncBackgroundState(true));
  window.addEventListener("pageshow", () => { if (!document.hidden) syncBackgroundState(false); });
}

// ---- Live Web Audio output over vsock:5003 (OpenSL ES PCM) ----
let audioCtx = null;
let audioGain = null;
let nextAudioTime = 0;

function ensureAudioContext(sampleRate = 48000) {
  if (!audioCtx) {
    const AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) return null;
    audioCtx = new AC({ sampleRate: sampleRate || 48000 });
    audioGain = audioCtx.createGain();
    audioGain.gain.value = audioStats.muted ? 0 : audioStats.volume;
    audioGain.connect(audioCtx.destination);
    audioCtx.onstatechange = () => { audioStats.acState = audioCtx.state; };
    audioStats.acState = audioCtx.state;
  }
  if (audioCtx.state === "suspended") {
    audioCtx.resume().catch(() => {});
  }
  audioStats.acState = audioCtx.state;
  return audioCtx;
}

export let pageHidden = document.hidden;

export function syncBackgroundState(hidden) {
  pageHidden = !!hidden;
  state.paused = pageHidden;
  if (pageHidden) {
    sendInput(7);
    if (audioCtx && audioCtx.state === "running") {
      audioCtx.suspend().catch(() => {});
    }
    if (persist && window.__UNAPK?.vm) {
      window.__UNAPK.vm.sync().catch(() => {});
    }
  } else {
    nextAudioTime = 0;
    // Close stale idle WebSockets (>10s quiet) so Mono opens a fresh TLS connection instead of hitting EOF
    const now = performance.now();
    for (const s of activeNetSockets) {
      if (now - s.lastActive > 10000) {
        try { s.ws.close(); } catch {}
      }
    }
    sendInput(8);
    if (audioCtx && audioCtx.state === "suspended") {
      audioCtx.resume().catch(() => {});
    }
  }
}

function unlockAudio() {
  if (pageHidden) return;
  ensureAudioContext(audioStats.sampleRate || 48000);
}
window.addEventListener("pointerdown", unlockAudio, { passive: true });
window.addEventListener("keydown", unlockAudio, { passive: true });

let lastNonZeroVol = 1;
{
  const storedVol = localStorage.getItem("unapk:vol");
  audioStats.volume = storedVol === null ? 1 : Math.min(1, Math.max(0, Number(storedVol) || 0));
  if (audioStats.volume > 0) lastNonZeroVol = audioStats.volume;
}
function applyVolume() {
  if (audioGain && audioCtx) audioGain.gain.setValueAtTime(audioStats.muted ? 0 : audioStats.volume, audioCtx.currentTime);
  const vidEl = document.getElementById("video-overlay");
  if (vidEl) { vidEl.muted = !!audioStats.muted; vidEl.volume = audioStats.volume; }
  for (const id of ["vol", "fab-vol"]) {
    const el = document.getElementById(id);
    if (el) el.value = audioStats.muted ? 0 : Math.round(audioStats.volume * 100);
  }
  const off = audioStats.muted || audioStats.volume === 0;
  document.getElementById("btn-mute").textContent = off ? "Sound: OFF" : "Sound: ON";
  document.getElementById("fab-mute").textContent = off ? "🔇" : "🔊";
}
function toggleMute() {
  if (audioStats.muted || audioStats.volume === 0) {
    audioStats.muted = false;
    if (audioStats.volume === 0) {
      audioStats.volume = lastNonZeroVol > 0 ? lastNonZeroVol : 1;
      localStorage.setItem("unapk:vol", String(audioStats.volume));
    }
  } else {
    audioStats.muted = true;
  }
  ensureAudioContext(audioStats.sampleRate || 48000);
  applyVolume();
}
document.getElementById("btn-mute").onclick = toggleMute;
document.getElementById("fab-mute").onclick = toggleMute;
for (const id of ["vol", "fab-vol"]) {
  const el = document.getElementById(id);
  el.onpointerdown = (e) => el.setPointerCapture(e.pointerId);
  el.oninput = () => {
    audioStats.volume = el.value / 100;
    if (audioStats.volume > 0) lastNonZeroVol = audioStats.volume;
    audioStats.muted = false;
    localStorage.setItem("unapk:vol", String(audioStats.volume));
    ensureAudioContext(audioStats.sampleRate || 48000);
    applyVolume();
  };
}
applyVolume();

export async function handleAudioConn(conn) {
  audioStats.connected = true;
  log("[vsock:5003] OpenSL ES audio connected");
  let buf = new Uint8Array(32768);
  let bufLen = 0;
  let dv = new DataView(buf.buffer);
  const MAX_BATCH = 2048;
  let batchTarget = MAX_BATCH;
  let batchCh = 0, batchRate = 0, batchPos = 0, batchData = null;
  let rsPos = 1.0, outBufs = null;
  const flushBatch = () => {
    if (!batchData || batchPos <= 0) return;
    const ac = audioCtx || ensureAudioContext(batchRate);
    if (!pageHidden && ac && ac.state === "running" && audioGain) {
      let ab;
      if (ac.sampleRate === batchRate) {
        ab = ac.createBuffer(batchCh, batchPos, batchRate);
        for (let c = 0; c < batchCh; c++) {
          ab.copyToChannel(batchData[c].subarray(3, 3 + batchPos), c);
        }
      } else {
        // Continuous 4-point Catmull-Rom resampling into ac.sampleRate so
        // AudioBufferSourceNode runs 1:1 with zero boundary clicks or aliasing.
        // batchData[c] is the virtual sample array: [0..2] carry-over history,
        // batch frames at [3+k] — zero allocation in the steady state.
        const n = batchPos;
        const step = batchRate / ac.sampleRate;
        const needCap = Math.ceil(batchTarget * (ac.sampleRate / batchRate)) + 8;
        if (!outBufs || outBufs.length !== batchCh || outBufs[0].length < needCap) {
          const cap = Math.max(needCap, outBufs && outBufs[0] ? outBufs[0].length : 0);
          outBufs = Array.from({ length: batchCh }, () => new Float32Array(cap));
        }
        let outLen = 0;
        let nextPos = rsPos;
        for (let c = 0; c < batchCh; c++) {
          const src = batchData[c];
          const out = outBufs[c];
          let p = rsPos, k = 0;
          while (p < n + 1) {
            const i = p | 0;
            const f = p - i;
            const y0 = src[i - 1], y1 = src[i], y2 = src[i + 1], y3 = src[i + 2];
            const a0 = -0.5 * y0 + 1.5 * y1 - 1.5 * y2 + 0.5 * y3;
            const a1 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
            const a2 = -0.5 * y0 + 0.5 * y2;
            const s = ((a0 * f + a1) * f + a2) * f + y1;
            out[k++] = s > 1 ? 1 : s < -1 ? -1 : s;
            p += step;
          }
          outLen = k;
          nextPos = p - n;
          src.copyWithin(0, n, n + 3);
        }
        rsPos = nextPos;
        if (outLen > 0) {
          ab = ac.createBuffer(batchCh, outLen, ac.sampleRate);
          for (let c = 0; c < batchCh; c++) ab.copyToChannel(outBufs[c].subarray(0, outLen), c);
        }
      }
      if (ab) {
        const src = ac.createBufferSource();
        src.buffer = ab;
        src.connect(audioGain);
        const now = ac.currentTime;
        if (nextAudioTime < now + 0.005 || nextAudioTime > now + 0.35) {
          nextAudioTime = now + 0.06;
        }
        src.start(nextAudioTime);
        nextAudioTime += ab.duration;
      }
    }
    batchPos = 0;
  };
  const reader = conn.readable.getReader();
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      const need = bufLen + value.length;
      if (need > buf.length) {
        let cap = buf.length;
        while (cap < need) cap <<= 1;
        const nb = new Uint8Array(cap);
        nb.set(buf.subarray(0, bufLen));
        buf = nb;
        dv = new DataView(buf.buffer);
      }
      buf.set(value, bufLen);
      bufLen = need;

      let off = 0;
      while (off + 12 <= bufLen) {
        const rate = dv.getUint32(off + 0, true) || 48000;
        const ch = dv.getUint16(off + 4, true) || 2;
        const bits = dv.getUint16(off + 6, true) || 16;
        const len = dv.getUint32(off + 8, true);
        if (len > (1 << 20)) { off = bufLen; break; }
        if (off + 12 + len > bufLen) break;
        const pcmOff = off + 12;
        off += 12 + len;

        audioStats.chunks++;
        audioStats.bytes += len;
        audioStats.sampleRate = rate;
        audioStats.channels = ch;
        audioStats.bits = bits;

        const bps = Math.max(1, bits >> 3);
        const frameCount = Math.floor(len / (ch * bps));
        if (frameCount <= 0) continue;

        if (!batchData || batchCh !== ch || batchRate !== rate) {
          flushBatch();
          batchCh = ch;
          batchRate = rate;
          batchTarget = rate <= 24000 ? 1024 : MAX_BATCH;
          batchData = Array.from({ length: ch }, () => new Float32Array(batchTarget + 3));
          outBufs = null;
          rsPos = 1.0;
        }

        let peak = 0;
        if (bits === 16) {
          const aoff = buf.byteOffset + pcmOff;
          const s16 = (aoff & 1) === 0 ? new Int16Array(buf.buffer, aoff, frameCount * ch) : null;
          for (let i = 0; i < frameCount; i++) {
            for (let c = 0; c < ch; c++) {
              const idx = i * ch + c;
              const s = (s16 ? s16[idx] : dv.getInt16(aoff + idx * 2, true)) * (1 / 32768);
              batchData[c][3 + batchPos] = s;
              const a = s < 0 ? -s : s;
              if (a > peak) peak = a;
            }
            if (++batchPos >= batchTarget) flushBatch();
          }
        } else if (bits === 32) {
          const aoff = buf.byteOffset + pcmOff;
          const f32 = (aoff & 3) === 0 ? new Float32Array(buf.buffer, aoff, frameCount * ch) : null;
          for (let i = 0; i < frameCount; i++) {
            for (let c = 0; c < ch; c++) {
              const idx = i * ch + c;
              const s = f32 ? f32[idx] : dv.getFloat32(aoff + idx * 4, true);
              batchData[c][3 + batchPos] = s;
              const a = s < 0 ? -s : s;
              if (a > peak) peak = a;
            }
            if (++batchPos >= batchTarget) flushBatch();
          }
        }
        if (peak > 0.0005) audioStats.nonZeroChunks++;
        if (peak > audioStats.peakAmp) audioStats.peakAmp = +peak.toFixed(4);
      }
      if (off > 0) {
        if (off < bufLen) buf.copyWithin(0, off, bufLen);
        bufLen -= off;
      }
    }
    flushBatch();
  } catch (err) {
    log(`[vsock:5003] err: ${err}`);
  } finally {
    audioStats.connected = false;
    reader.releaseLock();
  }
  log("[vsock:5003] OpenSL ES audio closed");
}
