#!/usr/bin/env node
// Single COOP/COEP static server + WS-to-TCP bridge + folded-in /raw/<port> HTTP/TLS relay.
import http from "node:http";
import https from "node:https";
import fs from "node:fs";
import path from "node:path";
import net from "node:net";
import tls from "node:tls";
import crypto from "node:crypto";
import zlib from "node:zlib";
import { promisify } from "node:util";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, "..");

const PROFILE = process.env.UNAPK_PROFILE || process.argv[2] || "terra-battle";
const PORT = Number(process.env.PORT || 5299);
const PROFILE_DIR = path.join(ROOT, "profiles", PROFILE);
const PROFILE_JSON = path.join(PROFILE_DIR, "profile.json");
const BUILD_ROOT = process.env.UNAPK_BUILD_ROOT || path.join(ROOT, "build");
const BUILD_DIR = path.join(BUILD_ROOT, PROFILE);
const UNKERNEL_DIST = path.join(ROOT, "node_modules/unkernel/dist");

if (!fs.existsSync(PROFILE_JSON)) {
  console.error(`[server] profile not found: ${PROFILE_JSON}`);
  process.exit(1);
}
const profile = JSON.parse(fs.readFileSync(PROFILE_JSON, "utf8"));
const PORTMAP = {};
for (const [k, v] of Object.entries(profile.portMap || {})) PORTMAP[Number(k)] = Number(v);
const TLS_TARGETS = new Set((profile.tlsTargets || []).map(Number));
if (process.env.UNAPK_PORTMAP) {
  for (const pair of process.env.UNAPK_PORTMAP.split(",")) {
    const [g, t] = pair.split(":").map((s) => Number(s.trim()));
    if (g && t) {
      if (TLS_TARGETS.has(PORTMAP[g])) TLS_TARGETS.add(t);
      PORTMAP[g] = t;
    }
  }
}
const HOST_REDIRECT = {}; // profile "hosts": hostname -> guest port (/etc/hosts-style)
for (const [h, gp] of Object.entries(profile.hosts || {})) HOST_REDIRECT[h.toLowerCase()] = Number(gp);
const WV_ALLOW_HOSTS = new Set([
  ...Object.keys(HOST_REDIRECT),
  ...(Array.isArray(profile.webviewHosts) ? profile.webviewHosts.map((h) => String(h).toLowerCase()) : []),
]);
const WS_MAGIC = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
const gzCache = new Map();
const gzipAsync = promisify(zlib.gzip);

const MIME = {
  ".html": "text/html; charset=utf-8",
  ".mjs": "text/javascript; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".wasm": "application/wasm",
  ".json": "application/json",
  ".css": "text/css",
  ".png": "image/png",
  ".mp4": "video/mp4",
  ".erofs": "application/octet-stream",
  ".img": "application/octet-stream",
};

const ISOLATE_HEADERS = {
  "Cross-Origin-Opener-Policy": "same-origin",
  "Cross-Origin-Embedder-Policy": "require-corp",
  "Cross-Origin-Resource-Policy": "same-origin",
  "Cache-Control": "no-store",
};

// ---- Folded-in UWR /raw/<port> HTTP-to-TCP/TLS relay (replaces standalone ws2tcp.mjs) ----
/* Incremental chunked-transfer cursor: phases 0=size-line, 1=chunk-data,
 * 2=data-trailing-CRLF, 3=trailer-lines. Chunk payload bytes are skipped
 * arithmetically so feeding cost is O(1) per byte worst case (size lines only). */
function feedChunked(st, buf) {
  let i = 0;
  const n = buf.length;
  while (i < n && !st.done) {
    if (st.phase === 1) {
      const take = Math.min(st.remaining, n - i);
      st.remaining -= take;
      i += take;
      if (st.remaining === 0) st.phase = 2;
      continue;
    }
    const c = buf[i++];
    if (st.phase === 0) {
      if (c === 10) {
        const s = Buffer.from(st.line).toString("latin1").trim();
        const semi = s.indexOf(";");
        const sz = parseInt(semi >= 0 ? s.slice(0, semi) : s, 16);
        st.line = [];
        if (!Number.isFinite(sz) || Number.isNaN(sz)) { st.done = true; return; }
        if (sz === 0) { st.phase = 3; st.tlEmpty = true; }
        else { st.phase = 1; st.remaining = sz; }
      } else if (c !== 13) {
        if (st.line.length < 24) st.line.push(c);
        else { st.done = true; return; }
      }
    } else if (st.phase === 2) {
      if (c === 10) st.phase = 0;
    } else if (st.phase === 3) {
      if (c === 10 && st.tlEmpty) st.done = true;
      else if (c === 10) st.tlEmpty = true;
      else if (c !== 13) st.tlEmpty = false;
    }
  }
}

function respComplete(buf) {
  const hEnd = buf.indexOf("\r\n\r\n");
  if (hEnd < 0) return false;
  const head = buf.toString("latin1", 0, hEnd);
  const cl = head.match(/content-length:\s*(\d+)/i);
  if (cl) return buf.length >= hEnd + 4 + Number(cl[1]);
  if (/transfer-encoding:\s*chunked/i.test(head)) {
    let p = hEnd + 4;
    for (;;) {
      const e = buf.indexOf("\r\n", p);
      if (e < 0) return false;
      const sz = parseInt(buf.toString("latin1", p, e).trim(), 16);
      if (!Number.isFinite(sz)) return false;
      if (sz === 0) {
        const t = buf.indexOf("\r\n\r\n", e);
        return t >= 0 && buf.length >= t + 4;
      }
      p = e + 2 + sz + 2;
      if (buf.length < p) return false;
    }
  }
  return false;
}

function handleRawRelay(req, res, gport) {
  const tport = PORTMAP[gport] || gport;
  const bufs = [];
  req.on("data", (d) => bufs.push(d));
  req.on("end", () => {
    const body = Buffer.concat(bufs);
    const isTls = body[0] === 0x16 && body[1] === 0x03;
    const head = body.toString("latin1");
    const httpish = /^[A-Z]+ \S+ HTTP\/1\./.test(head);
    let tcp;
    if (!isTls && httpish && TLS_TARGETS.has(tport)) {
      const hm = head.match(/(?:^|\r\n)Host:\s*([^\s:]+)/i);
      tcp = tls.connect({
        host: "127.0.0.1",
        port: tport,
        servername: hm ? hm[1] : undefined,
        rejectUnauthorized: false,
      });
    } else {
      tcp = net.connect(tport, "127.0.0.1");
    }
    const out = [];
    let settled = false;
    let idle = null;
    const finish = (err) => {
      if (settled) return;
      settled = true;
      clearTimeout(idle);
      try { tcp.destroy(); } catch {}
      const buf = Buffer.concat(out); /* single concat, once */
      if (err) {
        res.writeHead(502, { "x-unapk-err": String(err) });
        return res.end();
      }
      res.writeHead(200, {
        "content-type": "application/octet-stream",
        "content-length": String(buf.length),
      });
      res.end(buf);
    };
    const arm = () => {
      clearTimeout(idle);
      idle = setTimeout(() => finish(null), Number(process.env.UP_IDLE || 8000));
    };
    arm();
    /* Incremental response completion tracking: headers are accumulated only
     * until \r\n\r\n (small), then completion is arithmetic (content-length)
     * or an incremental chunked cursor (payload bytes skipped, not scanned). */
    let headProbe = Buffer.alloc(0);
    let headLen = -1;      /* total header bytes incl. final CRLFCRLF, once known */
    let contentLength = -1;
    let ck = null;         /* chunked cursor */
    let totalBytes = 0;
    const feed = (d) => {
      out.push(d);
      totalBytes += d.length;
      if (headLen < 0) {
        headProbe = headProbe.length ? Buffer.concat([headProbe, d]) : d;
        const hEnd = headProbe.indexOf("\r\n\r\n");
        if (hEnd < 0) return;
        headLen = hEnd + 4;
        const head = headProbe.toString("latin1", 0, hEnd);
        const cl = head.match(/content-length:\s*(\d+)/i);
        if (cl) contentLength = Number(cl[1]);
        else if (/transfer-encoding:\s*chunked/i.test(head)) {
          ck = { phase: 0, remaining: 0, line: [], tlEmpty: true, done: false };
          if (headProbe.length > headLen) feedChunked(ck, headProbe.subarray(headLen));
        }
        headProbe = null;
      } else if (ck) {
        feedChunked(ck, d);
      }
      if (contentLength >= 0 && totalBytes >= headLen + contentLength) finish(null);
      else if (ck && ck.done) finish(null);
    };
    tcp.on("connect", () => tcp.write(body));
    tcp.on("secureConnect", () => tcp.write(body));
    tcp.on("data", (d) => {
      feed(d);
      arm();
    });
    tcp.on("close", () => finish(null));
    tcp.on("error", (e) => finish(e.code || "connect"));
  });
}

const rawSrv = http.createServer((req, res) => {
  const m = (req.url || "").match(/^\/raw\/(\d+)/);
  if (req.method === "POST" && m) return handleRawRelay(req, res, Number(m[1]));
  res.writeHead(404);
  res.end();
});

let rawPort = 0;
await new Promise((resolve) => rawSrv.listen(0, "127.0.0.1", () => {
  rawPort = rawSrv.address().port;
  PORTMAP[9500] = rawPort;
  resolve();
}));

// ---- POST /uwr — binary-framed UnityWebRequest proxy (no loopback rawSrv hop) ----
// Request body frame:  [u32le methodLen][method][u32le urlLen][url]
//                      [u32le hdrLen][hdr "K: V\r\n" lines][u32le bodyLen][body]
// Response body frame: [u32le status][u32le hdrLen][hdr][raw body bytes streamed to EOF]
// status 0 = transport error (x-unapk-error header carries the cause). Body bytes
// pass through verbatim (gzip/content-encoding preserved, node only dechunks).
function handleUwr(req, res) {
  const chunks = [];
  req.on("data", (d) => chunks.push(d));
  req.on("end", () => {
    const buf = Buffer.concat(chunks);
    const sections = [];
    let off = 0;
    for (let s = 0; s < 4; s++) {
      if (off + 4 > buf.length) { res.writeHead(400); return res.end("bad frame"); }
      const len = buf.readUInt32LE(off);
      off += 4;
      if (len > 256 * 1024 * 1024 || off + len > buf.length) { res.writeHead(400); return res.end("bad frame"); }
      sections.push(buf.subarray(off, off + len));
      off += len;
    }
    const method = sections[0].toString("latin1") || "GET";
    const url = sections[1].toString("latin1");
    const hdrRaw = sections[2].toString("latin1");
    const body = sections[3];

    const um = url.match(/^(https?):\/\/([^\/:]+)(?::(\d+))?(\/.*)?$/i);
    const sendErrorFrame = (msg) => {
      const hdrBuf = Buffer.from(`x-unapk-error: ${msg}\r\n`, "latin1");
      const head = Buffer.alloc(8);
      head.writeUInt32LE(0, 0);
      head.writeUInt32LE(hdrBuf.length, 4);
      if (!res.headersSent) res.writeHead(200, { "content-type": "application/octet-stream" });
      res.end(Buffer.concat([head, hdrBuf]));
    };
    if (!um) return sendErrorFrame("malformed url");
    const host = um[2];
    const gport = um[3] ? Number(um[3]) : (um[1].toLowerCase() === "https" ? 443 : 80);
    const pathQ = um[4] || "/";
    const tport = PORTMAP[gport] || gport;
    const useTls = TLS_TARGETS.has(tport);

    const outHeaders = {};
    for (const line of hdrRaw.split("\r\n")) {
      if (!line) continue;
      const col = line.indexOf(":");
      if (col <= 0) continue;
      const k = line.slice(0, col).trim();
      const v = line.slice(col + 1).trim();
      if (/^(connection|host|content-length|transfer-encoding|keep-alive)$/i.test(k)) continue;
      outHeaders[k] = v;
    }
    outHeaders["host"] = host; /* match legacy raw relay: Host carries hostname w/o port */

    const reqOpts = {
      host: "127.0.0.1",
      port: tport,
      path: pathQ,
      method,
      headers: outHeaders,
    };
    const breq = (useTls ? https : http).request(
      useTls ? { ...reqOpts, servername: host, rejectUnauthorized: false } : reqOpts,
      (bres) => {
        const hadTE = "transfer-encoding" in bres.headers;
        const lines = [];
        for (const [k, v] of Object.entries(bres.headers)) {
          if (/^(transfer-encoding|connection|keep-alive)$/i.test(k)) continue;
          if (hadTE && /^content-length$/i.test(k)) continue; /* stale after dechunk */
          if (Array.isArray(v)) for (const vv of v) lines.push(`${k}: ${vv}\r\n`);
          else lines.push(`${k}: ${v}\r\n`);
        }
        const hdrBuf = Buffer.from(lines.join(""), "latin1");
        const head = Buffer.alloc(8);
        head.writeUInt32LE(bres.statusCode >>> 0, 0);
        head.writeUInt32LE(hdrBuf.length, 4);
        res.writeHead(200, { "content-type": "application/octet-stream" });
        res.write(Buffer.concat([head, hdrBuf]));
        bres.on("data", (d) => res.write(d));
        bres.on("end", () => res.end());
        bres.on("error", () => res.end());
      },
    );
    breq.on("error", (e) => sendErrorFrame(String(e.code || e.message || "connect")));
    res.on("close", () => breq.destroy());
    if (body.length) breq.write(body);
    breq.end();
  });
}

// ---- Static file routing with Range + COOP/COEP headers ----
function resolveStatic(urlPath) {
  if (urlPath === "/" || urlPath === "/index.html" || urlPath === "/play.html") {
    return path.join(__dirname, "index.html");
  }
  if (urlPath === "/sw.js") return path.join(__dirname, "sw.js");
  if (urlPath === "/profile.json") return PROFILE_JSON;
  if (urlPath.startsWith("/unkernel/")) {
    const rel = path.normalize(urlPath.slice("/unkernel/".length)).replace(/^(\.\.[/\\])+/, "");
    const full = path.join(UNKERNEL_DIST, rel);
    return full.startsWith(UNKERNEL_DIST) ? full : null;
  }
  if (urlPath === "/alpine.erofs") return path.join(BUILD_ROOT, "alpine.erofs");
  if (urlPath.startsWith("/build/")) {
    const rel = path.normalize(urlPath.slice("/build/".length)).replace(/^(\.\.[/\\])+/, "");
    const inProfile = path.join(BUILD_DIR, rel);
    if (inProfile.startsWith(BUILD_DIR) && fs.existsSync(inProfile)) return inProfile;
    const inRoot = path.join(BUILD_ROOT, rel);
    if (inRoot.startsWith(BUILD_ROOT) && fs.existsSync(inRoot)) return inRoot;
    return null;
  }
  return null;
}

function fileVer(p) {
  try {
    const st = fs.statSync(p);
    return `${st.size}-${Math.floor(st.mtimeMs)}`;
  } catch {
    return "0";
  }
}

// ---- /wv?u=<url> — UniWebView iframe proxy ----
// Fetches allowlisted pages server-side so the guest webview iframe works under
// COEP/X-Frame-Options and resolves profile.hosts against the local backend.
// Restricts HTTP(S) targets to profile.hosts + profile.webviewHosts (no SSRF /
// open proxy) and rewrites subresource URLs so the iframe can stay sandboxed
// without allow-same-origin.
function isPrivateHostname(host) {
  const h = host.toLowerCase().replace(/^\[|\]$/g, "");
  if (!h || h === "localhost" || h.endsWith(".localhost") || h.endsWith(".local")) return true;
  if (h === "::1" || h === "::" || h.startsWith("fe80:") || h.startsWith("fc") || h.startsWith("fd") || h.startsWith("::ffff:")) {
    return true;
  }
  const m = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/.exec(h);
  if (m) {
    const [a, b] = [Number(m[1]), Number(m[2])];
    if (a === 0 || a === 10 || a === 127) return true;
    if (a === 169 && b === 254) return true;
    if (a === 172 && b >= 16 && b <= 31) return true;
    if (a === 192 && b === 168) return true;
  }
  return false;
}

function resolveWvFetchTarget(rawUrl) {
  let uu;
  try { uu = new URL(rawUrl); } catch { return null; }
  if (uu.protocol !== "http:" && uu.protocol !== "https:") return null;
  const host = uu.hostname.toLowerCase();
  if (!WV_ALLOW_HOSTS.has(host)) return null;
  const gp = HOST_REDIRECT[host];
  const fetchUrl = new URL(uu.href);
  if (gp) {
    // /etc/hosts-style redirect: local backend serves every route in
    // cleartext (its TLS listener is just a terminating proxy).
    fetchUrl.hostname = "127.0.0.1";
    fetchUrl.port = String(PORTMAP[gp] || gp);
    fetchUrl.protocol = "http:";
  } else if (isPrivateHostname(host)) {
    return null;
  }
  return { logicalUrl: uu.href, fetchUrl };
}

function rewriteWvUrl(raw, baseUrl) {
  const v = String(raw || "").trim();
  if (!v || v.startsWith("#") || /^(data:|blob:|javascript:|mailto:|tel:|uniwebview:|\/wv\?)/i.test(v)) return null;
  try {
    const abs = new URL(v, baseUrl);
    if (abs.protocol === "file:" && abs.href.startsWith("file:///android_asset/")) {
      return "/wv?u=" + encodeURIComponent(abs.href);
    }
    if ((abs.protocol === "http:" || abs.protocol === "https:") && WV_ALLOW_HOSTS.has(abs.hostname.toLowerCase())) {
      return "/wv?u=" + encodeURIComponent(abs.href);
    }
  } catch {}
  return null;
}

function injectWvHtml(html, baseUrl) {
  let doc = String(html || "");
  // Rewrite subresource URLs (src/poster, <link href>, CSS url(...)) through /wv
  // so assets load inside a sandboxed (opaque-origin) iframe without <base>.
  doc = doc.replace(/\b(src|poster)=(['"])([^'"]+)\2/gi, (m0, attr, q, u) => {
    const r = rewriteWvUrl(u, baseUrl);
    return r ? `${attr}=${q}${r}${q}` : m0;
  });
  doc = doc.replace(/<link\b[^>]*>/gi, (tag) =>
    tag.replace(/\bhref=(['"])([^'"]+)\1/i, (m0, q, u) => {
      const r = rewriteWvUrl(u, baseUrl);
      return r ? `href=${q}${r}${q}` : m0;
    })
  );
  doc = doc.replace(/url\(\s*(['"]?)([^)'"\s]+)\1\s*\)/gi, (m0, q, u) => {
    const r = rewriteWvUrl(u, baseUrl);
    return r ? `url(${q}${r}${q})` : m0;
  });
  const baseJson = JSON.stringify(String(baseUrl || "")).replace(/</g, "\\u003c");
  const inj =
    `<style>html{scrollbar-width:none}::-webkit-scrollbar{width:0;height:0;display:none}</style>` +
    `<script>(function(){var B=${baseJson};` +
    `document.addEventListener("click",function(e){` +
    `var a=e.target&&e.target.closest?e.target.closest("a"):null;if(!a)return;` +
    `var h=a.getAttribute("href")||"";if(!h||h.charAt(0)==="#")return;` +
    `if(/^uniwebview:/i.test(h)){e.preventDefault();parent.postMessage({unapkWv:"scheme",url:h},"*");return;}` +
    `var u=h;try{u=B?new URL(h,B).href:a.href;}catch(_){u=a.href||h;}` +
    `if(u){e.preventDefault();parent.postMessage({unapkWv:"nav",url:u},"*");}` +
    `},true);` +
    `window.addEventListener("message",function(e){` +
    `if(e.source!==parent||!e.data||!e.data.unapkWvCmd)return;var d=e.data;` +
    `if(d.unapkWvCmd==="eval"||d.unapkWvCmd==="addjs"){` +
    `var out="",code="0";try{var r=(0,eval)(d.js||"");out=r==null?"":String(r);}catch(err){code="-1";out=String(err);}` +
    `parent.postMessage({unapkWv:"jsres",op:d.unapkWvCmd,id:d.id||"",code:code,out:out},"*");` +
    `}else if(d.unapkWvCmd==="reload"){location.reload();}` +
    `else if(d.unapkWvCmd==="stop"){window.stop();}` +
    `else if(d.unapkWvCmd==="goback"){history.back();}` +
    `else if(d.unapkWvCmd==="gofwd"){history.forward();}` +
    `else if(d.unapkWvCmd==="scroll"){window.scrollTo(d.x|0,d.y|0);}` +
    `});})();</scr` + `ipt>`;
  return /<head[^>]*>/i.test(doc) ? doc.replace(/<head[^>]*>/i, (m0) => m0 + inj) : inj + doc;
}

async function handleWvProxy(req, res) {
  const WVHDR = {
    "Cross-Origin-Embedder-Policy": "credentialless",
    "Cross-Origin-Resource-Policy": "cross-origin",
    "Cross-Origin-Opener-Policy": "same-origin",
    "Cache-Control": "no-store",
  };
  const send = (status, ct, body, extra) => {
    res.writeHead(status, { ...WVHDR, "Content-Type": ct, ...(extra || {}) });
    res.end(body);
  };
  try {
    const u = new URL(req.url || "", "http://x").searchParams.get("u") || "";
    if (u.startsWith("file:///android_asset/")) {
      const rel = decodeURIComponent(u.slice("file:///android_asset/".length)).replace(/^\/+/, "");
      const root = path.resolve(BUILD_DIR, "work", "app", "apk_assets", "assets");
      const full = path.resolve(root, rel);
      if (!full.startsWith(root + path.sep) || !fs.existsSync(full) || !fs.statSync(full).isFile()) {
        return send(404, "text/plain", "not found");
      }
      const ext = path.extname(full);
      let body = fs.readFileSync(full);
      const ct = MIME[ext] || "application/octet-stream";
      if (/\btext\/html\b/i.test(ct)) {
        body = injectWvHtml(body.toString("utf8"), u);
      }
      return send(200, ct, body);
    }
    if (!/^https?:/i.test(u)) return send(400, "text/plain", "bad url");
    let cur = resolveWvFetchTarget(u);
    if (!cur) return send(403, "text/plain", "wv proxy: host not allowed");
    let resp;
    for (let hops = 0; hops < 5; hops++) {
      resp = await fetch(cur.fetchUrl, {
        redirect: "manual",
        headers: {
          "user-agent": "Mozilla/5.0 (Linux; Android 10) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Mobile Safari/537.36",
          "accept": req.headers["accept"] || "*/*",
        },
      });
      if (resp.status >= 300 && resp.status < 400) {
        const loc = resp.headers.get("location");
        if (!loc) break;
        const nextUrl = new URL(loc, cur.logicalUrl).href;
        cur = resolveWvFetchTarget(nextUrl);
        if (!cur) return send(403, "text/plain", "wv proxy: redirect host not allowed");
        continue;
      }
      break;
    }
    if (resp.status >= 300 && resp.status < 400 && resp.headers.get("location")) {
      return send(502, "text/plain", "wv proxy: too many redirects");
    }
    const ct = resp.headers.get("content-type") || "application/octet-stream";
    if (/\btext\/html\b/i.test(ct)) {
      const html = injectWvHtml(await resp.text(), cur.logicalUrl);
      return send(resp.status, ct, html);
    }
    const buf = Buffer.from(await resp.arrayBuffer());
    return send(resp.status, ct, buf, { "Content-Length": String(buf.length) });
  } catch (e) {
    return send(502, "text/plain", "wv proxy: " + String(e));
  }
}

const srv = http.createServer(async (req, res) => {
  const urlPath = decodeURIComponent((req.url || "/").split("?")[0]);
  if (urlPath === "/wv") {
    handleWvProxy(req, res);
    return;
  }
  if (urlPath === "/uwr" && req.method === "POST") {
    handleUwr(req, res);
    return;
  }
  if (urlPath === "/profile.json") {
    const body = JSON.stringify({
      ...profile,
      workVer: fileVer(path.join(BUILD_DIR, "work.erofs")),
      alpineVer: fileVer(path.join(BUILD_ROOT, "alpine.erofs")),
      wasmVer: fileVer(path.join(UNKERNEL_DIST, "unkernel.wasm")),
    });
    res.writeHead(200, { ...ISOLATE_HEADERS, "Content-Type": "application/json", "Content-Length": String(Buffer.byteLength(body)) });
    return res.end(body);
  }
  const full = resolveStatic(urlPath);
  if (!full) {
    res.writeHead(404, ISOLATE_HEADERS);
    return res.end("not found");
  }
  let st;
  try {
    st = fs.statSync(full);
    if (!st.isFile()) throw new Error("not file");
  } catch {
    res.writeHead(404, ISOLATE_HEADERS);
    return res.end("not found");
  }
  const ext = path.extname(full);
  const ct = MIME[ext] || "application/octet-stream";
  const cacheable = ext === ".img" || ext === ".erofs" || ext === ".wasm";
  const compressible = ext === ".wasm" || ext === ".mjs" || ext === ".js" || ext === ".html" || ext === ".json" || ext === ".css";
  const range = req.headers.range;
  const wantsGzip = !range && compressible && /\bgzip\b/i.test(req.headers["accept-encoding"] || "");
  const etag = `"${st.size}-${Math.floor(st.mtimeMs)}${wantsGzip ? "-gz" : ""}"`;
  const baseHeaders = {
    ...ISOLATE_HEADERS,
    "Cache-Control": cacheable ? "public, max-age=604800" : "no-store",
    "Content-Type": ct,
    "Accept-Ranges": "bytes",
    "ETag": etag,
    ...(urlPath === "/sw.js" ? { "Service-Worker-Allowed": "/" } : {}),
    ...(compressible ? { "Vary": "Accept-Encoding" } : {}),
  };
  if (cacheable && req.headers["if-none-match"] === etag && !range) {
    res.writeHead(304, baseHeaders);
    return res.end();
  }
  if (wantsGzip) {
    const cacheKey = `${full}:${st.size}:${Math.floor(st.mtimeMs)}`;
    let gzP = gzCache.get(cacheKey);
    if (!gzP) {
      if (gzCache.size > 32) gzCache.clear();
      gzP = fs.promises.readFile(full).then((data) => gzipAsync(data, { level: 6 }));
      gzCache.set(cacheKey, gzP);
      gzP.catch(() => gzCache.delete(cacheKey)); /* transient failures must not stick */
    }
    let gz;
    try {
      gz = await gzP;
    } catch {
      res.writeHead(500, ISOLATE_HEADERS);
      return res.end("gzip error");
    }
    const gzHeaders = { ...baseHeaders, "Content-Encoding": "gzip", "Content-Length": String(gz.length) };
    if (req.method === "HEAD") {
      res.writeHead(200, gzHeaders);
      return res.end();
    }
    res.writeHead(200, gzHeaders);
    return res.end(gz);
  }
  if (req.method === "HEAD") {
    res.writeHead(200, { ...baseHeaders, "Content-Length": String(st.size) });
    return res.end();
  }
  const pipeFile = (opts) => {
    const rs = fs.createReadStream(full, opts);
    res.on("close", () => rs.destroy());
    rs.on("error", () => { if (!res.destroyed) res.destroy(); });
    rs.pipe(res);
  };
  if (range) {
    const m = range.match(/^bytes=(\d*)-(\d*)$/);
    if (!m) {
      res.writeHead(416, { ...baseHeaders, "Content-Range": `bytes */${st.size}` });
      return res.end();
    }
    const start = m[1] ? Number(m[1]) : Math.max(0, st.size - Number(m[2]));
    const end = m[2] ? Math.min(st.size - 1, Number(m[2])) : st.size - 1;
    if (start > end || start >= st.size) {
      res.writeHead(416, { ...baseHeaders, "Content-Range": `bytes */${st.size}` });
      return res.end();
    }
    res.writeHead(206, {
      ...baseHeaders,
      "Content-Range": `bytes ${start}-${end}/${st.size}`,
      "Content-Length": String(end - start + 1),
    });
    pipeFile({ start, end });
    return;
  }
  res.writeHead(200, { ...baseHeaders, "Content-Length": String(st.size) });
  pipeFile();
});

// Prevent keep-alive close races behind Go/HTTP2 reverse proxies (e.g. Tailscale Funnel)
srv.keepAliveTimeout = 65000;
srv.headersTimeout = 66000;
srv.requestTimeout = 0;

// ---- Minimal RFC6455 binary WebSocket -> local TCP raw byte pipe on /tcp/<port> ----
function sendWsFrame(sock, opcode, payload) {
  const len = payload.length;
  let hdr;
  if (len < 126) hdr = Buffer.from([0x80 | opcode, len]);
  else if (len < 65536) { hdr = Buffer.alloc(4); hdr[0] = 0x80 | opcode; hdr[1] = 126; hdr.writeUInt16BE(len, 2); }
  else { hdr = Buffer.alloc(10); hdr[0] = 0x80 | opcode; hdr[1] = 127; hdr.writeBigUInt64BE(BigInt(len), 2); }
  if (!sock.destroyed) sock.write(Buffer.concat([hdr, payload]));
}

srv.on("upgrade", (req, sock) => {
  const m = (req.url || "").match(/^\/tcp\/(\d+)/);
  const key = req.headers["sec-websocket-key"];
  if (!m || !key) { sock.end("HTTP/1.1 404 Not Found\r\n\r\n"); return; }
  const gport = Number(m[1]);
  const tport = PORTMAP[gport];
  if (!tport) { sock.end("HTTP/1.1 403 Forbidden\r\n\r\n"); return; }

  const accept = crypto.createHash("sha1").update(key + WS_MAGIC).digest("base64");
  sock.write(
    "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n" +
      `Sec-WebSocket-Accept: ${accept}\r\n\r\n`,
  );

  const tcp = net.connect(tport, "127.0.0.1");
  let pending = [];
  let connected = false;
  let rxBuf = Buffer.alloc(0);
  const pingTimer = setInterval(() => {
    if (!sock.destroyed) sendWsFrame(sock, 0x9, Buffer.alloc(0));
  }, 20000);
  const stopPing = () => clearInterval(pingTimer);

  tcp.on("connect", () => {
    connected = true;
    for (const chunk of pending) tcp.write(chunk);
    pending = [];
  });
  tcp.on("data", (d) => sendWsFrame(sock, 0x2, d));
  tcp.on("close", () => { stopPing(); sendWsFrame(sock, 0x8, Buffer.alloc(0)); sock.end(); });
  tcp.on("error", (e) => {
    stopPing();
    console.error(`[ws-tcp] :${gport}->:${tport} err=${e.code || e.message}`);
    sendWsFrame(sock, 0x8, Buffer.alloc(0));
    sock.destroy();
  });

  sock.on("data", (d) => {
    rxBuf = Buffer.concat([rxBuf, d]);
    while (rxBuf.length >= 2) {
      const b0 = rxBuf[0], b1 = rxBuf[1];
      const opcode = b0 & 0x0f;
      const masked = (b1 & 0x80) !== 0;
      let plen = b1 & 0x7f, off = 2;
      if (plen === 126) { if (rxBuf.length < 4) return; plen = rxBuf.readUInt16BE(2); off = 4; }
      else if (plen === 127) { if (rxBuf.length < 10) return; plen = Number(rxBuf.readBigUInt64BE(2)); off = 10; }
      const mlen = masked ? 4 : 0;
      if (rxBuf.length < off + mlen + plen) return;
      const mask = masked ? rxBuf.subarray(off, off + 4) : null;
      const data = Buffer.from(rxBuf.subarray(off + mlen, off + mlen + plen));
      rxBuf = rxBuf.subarray(off + mlen + plen);
      if (mask) for (let i = 0; i < data.length; i++) data[i] ^= mask[i & 3];
      if (opcode === 0x8) { stopPing(); tcp.end(); sock.end(); return; }
      else if (opcode === 0x9) sendWsFrame(sock, 0xa, data);
      else if (opcode === 0x1 || opcode === 0x2 || opcode === 0x0) {
        if (connected) tcp.write(data);
        else pending.push(data);
      }
    }
  });
  sock.on("close", () => { stopPing(); tcp.destroy(); });
  sock.on("error", () => { stopPing(); tcp.destroy(); });
});

srv.listen(PORT, "127.0.0.1", () => {
  console.log(`[unapk] profile=${PROFILE} http://localhost:${PORT}/ (raw-relay=:${rawPort}, portMap=${JSON.stringify(PORTMAP)})`);
});
