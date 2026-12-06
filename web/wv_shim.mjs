// Shared UniWebView HTML/URL rewriting shim — isomorphic ES module used by both
// web/server.mjs (Node, /wv proxy responses) and the browser overlay (srcdoc
// pages from the html op / guest file:// loads). Single source of truth for the
// subresource rewrite rules and the injected iframe shim. Pure logic only:
// no Node- or browser-only APIs at module scope.

// SSRF guard: loopback/private/link-local hostnames must never be fetched
// through the proxy (server side additionally requires the allowlist).
export function isPrivateHostname(host) {
  const h = String(host || "").toLowerCase().replace(/^\[|\]$/g, "");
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

// The allow rule shared by both sides: file:///android_asset/ is always proxied
// (served from the extracted apk), http(s) only when the host is allowlisted.
export function wvUrlAllowed(u, allowHosts) {
  const s = String(u || "");
  if (s.startsWith("file:///android_asset/")) return true;
  try {
    const uu = new URL(s);
    return (uu.protocol === "http:" || uu.protocol === "https:") && allowHosts.has(uu.hostname.toLowerCase());
  } catch {
    return false;
  }
}

// Build the URL rewriter + HTML injector for one side. Parameters:
//   allowHosts  — Set of lowercase allowlisted hostnames
//   proxyPrefix — prefix for rewritten URLs: "/wv?u=" on the server (relative),
//                 location.origin + "/wv?u=" in the browser (srcdoc iframes).
// Non-allowlisted / non-rewritable refs are left untouched (null), never stripped.
export function createWvRewriter(allowHosts, proxyPrefix) {
  const proxyFor = (abs) => proxyPrefix + encodeURIComponent(abs);

  // Resolve raw ref against base; rewrite file:///android_asset/ and allowlisted
  // http(s) through the proxy. Already-proxied (/wv?) and non-network schemes
  // (data/blob/javascript/mailto/tel/uniwebview) are never rewritten.
  function rewriteWvUrl(raw, baseUrl) {
    const v = String(raw || "").trim();
    if (!v || v.startsWith("#") || /^(data:|blob:|javascript:|mailto:|tel:|uniwebview:|\/wv\?)/i.test(v)) return null;
    try {
      const abs = new URL(v, baseUrl || undefined).href;
      if (wvUrlAllowed(abs, allowHosts)) return proxyFor(abs);
    } catch {}
    return null;
  }

  // Hide scrollbars, intercept link clicks, handle postMessage commands, and
  // rewrite allowlisted subresource refs (src/poster, <link href>, CSS url(...))
  // through /wv so pages work inside a sandboxed opaque-origin iframe.
  function injectWvHtml(html, baseUrl) {
    let doc = String(html || "");
    const base = baseUrl ? String(baseUrl) : "";
    doc = doc.replace(/\b(src|poster)=(['"])([^'"]+)\2/gi, (m0, attr, q, u) => {
      const r = rewriteWvUrl(u, base);
      return r ? `${attr}=${q}${r}${q}` : m0;
    });
    doc = doc.replace(/<link\b[^>]*>/gi, (tag) =>
      tag.replace(/\bhref=(['"])([^'"]+)\1/i, (m0, q, u) => {
        const r = rewriteWvUrl(u, base);
        return r ? `href=${q}${r}${q}` : m0;
      })
    );
    doc = doc.replace(/url\(\s*(['"]?)([^)'"\s]+)\1\s*\)/gi, (m0, q, u) => {
      const r = rewriteWvUrl(u, base);
      return r ? `url(${q}${r}${q})` : m0;
    });
    const baseJson = JSON.stringify(base).replace(/</g, "\\u003c");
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

  return { rewriteWvUrl, injectWvHtml };
}
