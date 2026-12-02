#!/usr/bin/env node
// Automated CI / pre-commit regression check for unapk:
// 1. Static syntax checks (web/server.mjs, web/index.html)
// 2. /wv proxy security checks (SSRF allowlist, redirect/private-host block, android_asset traversal, CORP/shim)
// 3. Live Chrome/CDP boot + audio + steady-state uncapped FPS benchmark (fps=0, cpus=2)
//
// Usage:
//   node scripts/ci_check.mjs [--min-fps 90] [--cpus 2] [--skip-browser]
// Uses existing Chrome CDP on :9222 if available (in a temporary tab it closes on exit),
// or launches headless Chrome on an ephemeral debug port. Never touches :5299 or open user tabs.

import { spawn, execFileSync } from "node:child_process";
import fs from "node:fs";
import net from "node:net";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, "..");

const args = process.argv.slice(2);
function getArg(name, def) {
  const i = args.indexOf(name);
  return i >= 0 && i + 1 < args.length ? args[i + 1] : def;
}
const SKIP_BROWSER = args.includes("--skip-browser");
const MIN_FPS = Number(getArg("--min-fps", "90"));
const CPUS = Number(getArg("--cpus", "2"));
const PROFILE = getArg("--profile", process.env.UNAPK_PROFILE || "terra-battle");
const BUILD_ROOT = process.env.UNAPK_BUILD_ROOT || (fs.existsSync("/Volumes/Crucial X9/Blocky/unapk-build")
  ? "/Volumes/Crucial X9/Blocky/unapk-build"
  : path.join(ROOT, "build"));
const PORTMAP = process.env.UNAPK_PORTMAP || "80:18080,443:19443";

let failures = 0;
function check(ok, label, detail = "") {
  const tag = ok ? "PASS" : "FAIL";
  console.log(`[${tag}] ${label}${detail ? " — " + detail : ""}`);
  if (!ok) failures++;
}

async function freePort() {
  return new Promise((resolve, reject) => {
    const s = net.createServer();
    s.listen(0, "127.0.0.1", () => {
      const p = s.address().port;
      s.close(() => resolve(p));
    });
    s.on("error", reject);
  });
}

// ---- 1. Static syntax checks ----
function runSyntaxChecks() {
  try {
    execFileSync(process.execPath, ["--check", path.join(ROOT, "web/server.mjs")], { stdio: "pipe" });
    check(true, "syntax: web/server.mjs");
  } catch (e) {
    check(false, "syntax: web/server.mjs", String(e.stderr || e));
  }

  try {
    const html = fs.readFileSync(path.join(ROOT, "web/index.html"), "utf8");
    const m = html.match(/<script type="module">([\s\S]*?)<\/script>/);
    if (!m) throw new Error("missing <script type=\"module\">");
    new Function(m[1].replace(/^\s*import\b.*$/gm, "").replace(/\bawait\b/g, ""));
    check(true, "syntax: web/index.html module script");
    check(html.includes('fr.setAttribute("sandbox", "allow-scripts allow-forms")'), "security: webview iframe sandboxed");
  } catch (e) {
    check(false, "syntax: web/index.html", String(e));
  }
}

// ---- 2. /wv proxy security checks ----
async function runWvSecurityChecks(port) {
  const base = `http://127.0.0.1:${port}`;
  const cases = [
    ["http://127.0.0.1:8080/", 403, "block loopback :8080"],
    ["http://127.0.0.1:18080/", 403, "block loopback :18080"],
    ["http://localhost:9222/json", 403, "block localhost CDP"],
    ["https://example.com/", 403, "block non-allowlisted external host"],
    ["file:///etc/passwd", 400, "block arbitrary file://"],
    ["file:///android_asset/../../etc/passwd", 404, "block android_asset traversal"],
    ["file:///android_asset/../app.apk", 404, "block sibling app.apk escape"],
  ];
  for (const [u, want, label] of cases) {
    const r = await fetch(`${base}/wv?u=${encodeURIComponent(u)}`);
    const corp = r.headers.get("cross-origin-resource-policy");
    check(r.status === want && corp === "cross-origin", `/wv ${label}`, `status=${r.status} corp=${corp}`);
  }
  const assetRes = await fetch(`${base}/wv?u=${encodeURIComponent("file:///android_asset/index.html")}`);
  const assetText = await assetRes.text();
  check(
    assetRes.status === 200 && assetText.includes("unapkWvCmd") && assetRes.headers.get("cross-origin-resource-policy") === "cross-origin",
    "/wv serve android_asset/index.html with postMessage shim",
    `status=${assetRes.status}`
  );
}

// ---- 3. Live boot + audio + FPS benchmark via CDP ----
async function findOrLaunchChrome() {
  try {
    const r = await fetch("http://127.0.0.1:9222/json/version");
    if (r.ok) return { cdpBase: "http://127.0.0.1:9222", proc: null };
  } catch {}

  const chromeBin = [
    process.env.CHROME_BIN,
    "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
    "/usr/bin/google-chrome",
    "/usr/bin/chromium",
  ].find((p) => p && fs.existsSync(p));
  if (!chromeBin) throw new Error("Chrome not running on :9222 and no Chrome binary found");

  const cdpPort = await freePort();
  const userDataDir = `/tmp/unapk-ci-chrome-${process.pid}`;
  const proc = spawn(chromeBin, [
    `--remote-debugging-port=${cdpPort}`,
    `--user-data-dir=${userDataDir}`,
    "--headless=new",
    "--no-first-run",
    "--no-default-browser-check",
    "--autoplay-policy=no-user-gesture-required",
    "--use-gl=angle",
    "about:blank",
  ], { stdio: "ignore" });

  const cdpBase = `http://127.0.0.1:${cdpPort}`;
  for (let i = 0; i < 40; i++) {
    await new Promise((r) => setTimeout(r, 250));
    try {
      const r = await fetch(`${cdpBase}/json/version`);
      if (r.ok) return { cdpBase, proc, userDataDir };
    } catch {}
  }
  proc.kill("SIGKILL");
  throw new Error("Timed out launching headless Chrome");
}

function parseFdbg(line) {
  const m = /\[fdbg\] n=(\d+) render=([\d.]+)\/([\d.]+)ms lag=([-\d.]+)\/([-\d.]+)ms period=([\d.]+)ms over17=(\d+)/.exec(line);
  if (!m) return null;
  return {
    n: Number(m[1]),
    renderMs: Number(m[2]),
    renderMaxMs: Number(m[3]),
    lagMs: Number(m[4]),
    periodMs: Number(m[6]),
    over17: Number(m[7]),
    fps: 1000 / Number(m[6]),
  };
}

async function runBrowserBench(serverPort) {
  const { cdpBase, proc: chromeProc, userDataDir } = await findOrLaunchChrome();
  const url = `http://localhost:${serverPort}/?persist=0&fps=0&cpus=${CPUS}&mem=1024&env=UNAPK_FRAMEDBG%3D1`;
  const tab = await (await fetch(`${cdpBase}/json/new?${encodeURIComponent(url)}`, { method: "PUT" })).json();
  const ws = new WebSocket(tab.webSocketDebuggerUrl);
  let seq = 1;
  const evalJs = (expression) => new Promise((resolve, reject) => {
    const id = seq++;
    const onMsg = (e) => {
      const m = JSON.parse(e.data);
      if (m.id === id) {
        ws.removeEventListener("message", onMsg);
        if (m.result?.exceptionDetails) reject(new Error(JSON.stringify(m.result.exceptionDetails)));
        else resolve(m.result?.result?.value);
      }
    };
    ws.addEventListener("message", onMsg);
    ws.send(JSON.stringify({ id, method: "Runtime.evaluate", params: { expression, returnByValue: true } }));
  });

  try {
    await new Promise((res, rej) => {
      ws.addEventListener("open", res);
      ws.addEventListener("error", rej);
    });

    let titleFrame = -1;
    let steadyStartFdbg = -1;
    const seenFdbg = [];
    const seenSet = new Set();
    let lastSnap = null;
    const t0 = Date.now();

    while (Date.now() - t0 < 120000) {
      await new Promise((r) => setTimeout(r, 2000));
      const snap = JSON.parse(await evalJs(`JSON.stringify({
        gtype: window.__UNAPK?.state?.gtype,
        frame: window.__UNAPK?.state?.frame ?? 0,
        glStats: window.__UNAPK?.state?.glStats,
        audioStats: window.__UNAPK?.state?.audioStats,
        hud: (document.getElementById("hud")?.textContent || "").split("\\n")[0],
        fdbg: (window.__UNAPK?.logs ? window.__UNAPK.logs(200) : []).filter(l => l.includes("[fdbg]"))
      })`));
      lastSnap = snap;
      for (const l of snap.fdbg) {
        const key = `${seenFdbg.length}:${l}`;
        if (!seenSet.has(l)) {
          seenSet.add(l);
          seenFdbg.push(l);
        }
      }
      if (snap.gtype === 1 && titleFrame < 0) {
        titleFrame = snap.frame;
        console.log(`[bench] reached title (gstate=1) at ${((Date.now() - t0) / 1000).toFixed(1)}s frame=${titleFrame}`);
      }
      // Wait for title asset download/warmup to settle (frame >= titleFrame + 450)
      if (titleFrame >= 0 && steadyStartFdbg < 0 && snap.frame >= titleFrame + 450) {
        steadyStartFdbg = seenFdbg.length;
        console.log(`[bench] warmup complete at frame=${snap.frame}, collecting 3 steady [fdbg] buckets (900 frames)...`);
      }
      if (steadyStartFdbg >= 0 && seenFdbg.length >= steadyStartFdbg + 3) {
        break;
      }
    }

    check(lastSnap && lastSnap.gtype === 1, "boot: reached title screen (gstate=1)", `gstate=${lastSnap?.gtype}`);
    check(lastSnap?.glStats?.exceptions === 0 && lastSnap?.glStats?.progsFail === 0,
      "gl: zero errors & shader failures",
      `glErr=${lastSnap?.glStats?.exceptions} progsFail=${lastSnap?.glStats?.progsFail}`);
    check((lastSnap?.audioStats?.nonZeroChunks || 0) > 0,
      "audio: non-zero PCM chunks received",
      `chunks=${lastSnap?.audioStats?.chunks} nz=${lastSnap?.audioStats?.nonZeroChunks}`);

    const steadyLines = steadyStartFdbg >= 0 ? seenFdbg.slice(steadyStartFdbg, steadyStartFdbg + 3) : [];
    const parsed = steadyLines.map(parseFdbg).filter(Boolean);
    for (const l of steadyLines) console.log("  " + l);
    if (parsed.length > 0) {
      const avgRender = parsed.reduce((s, x) => s + x.renderMs, 0) / parsed.length;
      const avgPeriod = parsed.reduce((s, x) => s + x.periodMs, 0) / parsed.length;
      const avgFps = 1000 / avgPeriod;
      const outerOverhead = avgPeriod - avgRender;
      check(avgFps >= MIN_FPS, `perf: steady uncapped FPS >= ${MIN_FPS} (cpus=${CPUS})`,
        `fps=${avgFps.toFixed(1)} render=${avgRender.toFixed(2)}ms period=${avgPeriod.toFixed(2)}ms`);
      check(outerOverhead <= 0.5, "perf: outer loop overhead <= 0.5ms at fps=0",
        `overhead=${outerOverhead.toFixed(3)}ms`);
    } else {
      check(false, "perf: collected steady [fdbg] buckets", `got ${parsed.length}`);
    }
  } finally {
    try { ws.close(); } catch {}
    try { await fetch(`${cdpBase}/json/close/${tab.id}`); } catch {}
    if (chromeProc) {
      chromeProc.kill("SIGTERM");
      if (userDataDir) fs.rmSync(userDataDir, { recursive: true, force: true });
    }
  }
}

async function main() {
  runSyntaxChecks();

  const port = await freePort();
  const srv = spawn(process.execPath, [path.join(ROOT, "web/server.mjs"), PROFILE], {
    env: { ...process.env, PORT: String(port), UNAPK_BUILD_ROOT: BUILD_ROOT, UNAPK_PORTMAP: PORTMAP },
    stdio: ["ignore", "pipe", "pipe"],
  });
  let srvErr = "";
  srv.stderr.on("data", (d) => { srvErr += String(d); });

  try {
    await new Promise((resolve, reject) => {
      const t = setTimeout(() => reject(new Error("server start timeout: " + srvErr)), 10000);
      srv.stdout.on("data", (d) => {
        if (String(d).includes(String(port))) { clearTimeout(t); resolve(); }
      });
      srv.on("exit", (code) => { clearTimeout(t); reject(new Error(`server exited ${code}: ${srvErr}`)); });
    });

    await runWvSecurityChecks(port);
    if (!SKIP_BROWSER) {
      await runBrowserBench(port);
    }
  } finally {
    srv.kill("SIGTERM");
  }

  console.log(`\nCI summary: ${failures === 0 ? "ALL PASSED" : `${failures} FAILED`}`);
  process.exit(failures === 0 ? 0 : 1);
}

main().catch((e) => {
  console.error("[CI ERROR]", e);
  process.exit(1);
});
