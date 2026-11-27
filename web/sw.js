// unapk Service Worker: persistent local Cache API for unkernel.wasm, alpine.erofs, and work.erofs Range chunks.
const CACHE_NAME = "unapk-assets-v1";

self.addEventListener("install", (ev) => {
  ev.waitUntil(self.skipWaiting());
});

self.addEventListener("activate", (ev) => {
  ev.waitUntil(
    (async () => {
      const names = await caches.keys();
      await Promise.all(names.filter((n) => n !== CACHE_NAME).map((n) => caches.delete(n)));
      await self.clients.claim();
    })(),
  );
});

self.addEventListener("message", (ev) => {
  const msg = ev.data;
  if (!msg || typeof msg !== "object") return;
  if (msg.type === "prune" && Array.isArray(msg.keep)) {
    ev.waitUntil(
      (async () => {
        const keep = msg.keep.filter(Boolean);
        const cache = await caches.open(CACHE_NAME);
        const keys = await cache.keys();
        let removed = 0;
        for (const req of keys) {
          const u = new URL(req.url);
          const v = u.searchParams.get("v");
          if (v && !keep.includes(v)) {
            await cache.delete(req);
            removed++;
          }
        }
        ev.source?.postMessage?.({ type: "pruned", removed, kept: keys.length - removed });
      })(),
    );
  } else if (msg.type === "clear") {
    ev.waitUntil(caches.delete(CACHE_NAME));
  }
});

function isCacheablePath(pathname) {
  return (
    pathname === "/unkernel/unkernel.wasm" ||
    pathname === "/alpine.erofs" ||
    pathname.startsWith("/build/") && (pathname.endsWith(".erofs") || pathname.endsWith(".img"))
  );
}

function makeRangeCacheKey(url, range) {
  const u = new URL(url.href);
  u.searchParams.set("__r", range);
  return u.href;
}

function buildRangeResponse(buf, headers) {
  const out = new Headers();
  for (const k of ["content-type", "content-range", "etag", "accept-ranges", "cache-control"]) {
    const v = headers.get(k);
    if (v) out.set(k, v);
  }
  out.set("content-length", String(buf.byteLength));
  out.set("cross-origin-opener-policy", "same-origin");
  out.set("cross-origin-embedder-policy", "require-corp");
  out.set("cross-origin-resource-policy", "same-origin");
  return new Response(buf, { status: 206, statusText: "Partial Content", headers: out });
}

async function handleRange(req, url, range) {
  const cache = await caches.open(CACHE_NAME);
  const key = makeRangeCacheKey(url, range);
  const hit = await cache.match(key);
  if (hit) {
    const buf = await hit.arrayBuffer();
    const res = buildRangeResponse(buf, hit.headers);
    return res;
  }
  const net = await fetch(req);
  if (net.status === 206) {
    const buf = await net.arrayBuffer();
    // Cache API rejects status 206, so persist the chunk bytes as 200 and reconstruct 206 on read.
    const storeHeaders = new Headers();
    for (const k of ["content-type", "content-range", "etag", "accept-ranges", "cache-control"]) {
      const v = net.headers.get(k);
      if (v) storeHeaders.set(k, v);
    }
    storeHeaders.set("content-length", String(buf.byteLength));
    try {
      await cache.put(key, new Response(buf.slice(0), { status: 200, headers: storeHeaders }));
    } catch {
      // QuotaExceededError or private browsing — still return the network response
    }
    return buildRangeResponse(buf, net.headers);
  }
  return net;
}

async function handleFull(req, url) {
  const cache = await caches.open(CACHE_NAME);
  const key = url.href;
  const hit = await cache.match(key);
  if (hit) return hit;
  const net = await fetch(req);
  if (net.status === 200) {
    try {
      await cache.put(key, net.clone());
    } catch {}
  }
  return net;
}

self.addEventListener("fetch", (ev) => {
  const req = ev.request;
  if (req.method !== "GET") return;
  const url = new URL(req.url);
  if (url.origin !== self.location.origin) return;
  if (!isCacheablePath(url.pathname)) return;
  const range = req.headers.get("range");
  if (range) {
    ev.respondWith(handleRange(req, url, range));
  } else {
    ev.respondWith(handleFull(req, url));
  }
});
