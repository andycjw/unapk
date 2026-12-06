// WebGL2 setup, guest-GL state/resource tables, frame-atomic OP_SWAP dispatch and
// op replay (zero-alloc uniform views, OP_UPLOAD_ATTRIB), pixel readback API.
// Extracted from web/index.html — native ES module, no build step.
import { opNames, EMPTY_U8 } from "./gl_ops.mjs";

export const glStats = { calls: 0, draws: 0, drawsFb0: 0, swaps: 0, progsOk: 0, progsFail: 0, shFail: 0, texUploads: 0, exceptions: 0, glMs: 0 };
export const netStats = { conns: 0, tls443: 0, http80: 0, uwr9500: 0, txBytes: 0, rxBytes: 0 };
export const audioStats = { connected: false, chunks: 0, nonZeroChunks: 0, bytes: 0, sampleRate: 0, channels: 0, bits: 0, peakAmp: 0, muted: false, acState: "init" };
export const state = {
  ready: false,
  bootMs: 0,
  gtype: -1,
  frame: 0,
  softInputOpen: false,
  softInputText: "",
  uwrDone: 0,
  lastUi: "",
  glStats,
  netStats,
  audioStats,
};

export const td = new TextDecoder();
export const te = new TextEncoder();

// ---- module-scope GL/context state, initialized by initGl ----
export let gl = null;
export let preserveDB = false;
export let dispW = 720;
export let dispH = 1280;
let exts, glObjs, bufShadow, locName, progLocs, fbColorTex, unitTex;
let actUnit, curFb, curTex2d, curAB, curEB;
let fbShadow, fbShadowW, fbShadowH;
let hostCapDepth, disableFb0Depth;
let MVP0_ORTHO, CLIP0_SCALE;
let gldbg = false;
const opHist = new Uint32Array(128), opPrev = new Uint32Array(128);
let opSwapN = 0;
// app-owned utilities mirrored at init (same names as the original single-script scope)
let params, profile, isMobileDevice, log, setBootStatus, showBootError, hideBootOverlay;

export function initGl(d) {
  params = d.params; profile = d.profile; isMobileDevice = d.isMobileDevice;
  log = d.log; setBootStatus = d.setBootStatus; showBootError = d.showBootError; hideBootOverlay = d.hideBootOverlay;
  const cv = document.getElementById("cv");
  preserveDB = params.get("test") === "1" || !!profile.preserveDrawingBuffer;
  gl = cv.getContext("webgl2", {
    alpha: false,
    antialias: !isMobileDevice,
    depth: true,
    stencil: true,
    preserveDrawingBuffer: preserveDB,
    powerPreference: "high-performance",
  });
  if (!gl) {
    log("ERROR: WebGL2 unavailable");
    showBootError("WebGL2 unavailable in this browser");
    throw new Error("WebGL2 unavailable");
  }
  exts = {};
  for (const n of [
    "EXT_texture_filter_anisotropic", "WEBGL_compressed_texture_astc",
    "WEBGL_compressed_texture_etc", "WEBGL_compressed_texture_s3tc",
    "WEBGL_compressed_texture_s3tc_srgb", "WEBGL_compressed_texture_etc1",
    "EXT_sRGB", "OES_texture_float_linear", "WEBGL_depth_texture",
  ]) exts[n] = gl.getExtension(n);

  glObjs = { tex: new Map(), buf: new Map(), prog: new Map(), sh: new Map(), loc: new Map(), fb: new Map(), rb: new Map(), vao: new Map() };
  bufShadow = new Map();
  locName = new Map();
  progLocs = new Map(); // progId -> Set<locId>, for stale uniform-location cleanup on DEL_PROG
  fbColorTex = new Map();
  unitTex = new Array(16).fill(0);
  actUnit = 0, curFb = 0, curTex2d = 0, curAB = 0, curEB = 0;
  fbShadow = null, fbShadowW = 0, fbShadowH = 0;
  hostCapDepth = false;
  disableFb0Depth = !!profile.disableFb0Depth;
  dispW = profile.width || 720;
  dispH = profile.height || 1280;
  MVP0_ORTHO = new Float32Array([2/dispW,0,0,0, 0,2/dispH,0,0, 0,0,-1,0, -1,-1,0,1]);
  CLIP0_SCALE = new Float32Array([1/dispW,0,0,0, 0,1/dispH,0,0, 0,0,1,0, 0,0,0,1]);
  gldbg = params.get("gldbg") === "1";
}

function glIds(pay) {
  const v = new DataView(pay.buffer, pay.byteOffset, pay.byteLength);
  const r = [];
  for (let i = 0; i + 4 <= pay.byteLength; i += 4) r.push(v.getUint32(i, true));
  return r;
}
function glTyped(t, pay) {
  const C = (t === 0x1403 || t === 0x8363 || t === 0x8033 || t === 0x8034) ? Uint16Array
    : t === 0x1405 ? Uint32Array
    : t === 0x1406 ? Float32Array
    : null;
  if (!C) return pay;
  const es = C.BYTES_PER_ELEMENT, cnt = Math.floor(pay.byteLength / es);
  if (pay.byteOffset % es === 0) return new C(pay.buffer, pay.byteOffset, cnt);
  const buf = new ArrayBuffer(cnt * es);
  new Uint8Array(buf).set(pay.subarray(0, cnt * es));
  return new C(buf);
}
function glCstr(pay) {
  const z = pay.indexOf(0);
  return td.decode(z >= 0 ? pay.subarray(0, z) : pay);
}
function glCompOk(f) {
  if (f === 0x8d64) return exts.WEBGL_compressed_texture_etc1;
  if (f >= 0x9270 && f <= 0x927d) return exts.WEBGL_compressed_texture_etc;
  if (f >= 0x93b0 && f <= 0x93bd) return exts.WEBGL_compressed_texture_astc;
  if ((f >= 0x83f0 && f <= 0x83f3) || (f >= 0x8c4c && f <= 0x8c4f)) return exts.WEBGL_compressed_texture_s3tc || exts.WEBGL_compressed_texture_s3tc_srgb;
  return true;
}
function glBindBuf(tgt, id) {
  if (id === 0) { gl.bindBuffer(tgt, null); if (tgt === 0x8892) curAB = 0; else curEB = 0; return; }
  const cls = tgt === 0x8893 ? "e" : "a";
  const key = `${id}:${cls}`;
  let h = glObjs.buf.get(key);
  if (h === undefined) {
    h = gl.createBuffer();
    glObjs.buf.set(key, h);
    gl.bindBuffer(tgt, h);
    const bytes = bufShadow.get(id);
    if (bytes && bytes.byteLength > 0) {
      gl.bufferData(tgt, bytes, gl.STATIC_DRAW);
    }
  } else {
    gl.bindBuffer(tgt, h);
  }
  if (tgt === 0x8892) curAB = id; else curEB = id;
}

export function readCanvasPixels() {
  const t = document.createElement("canvas");
  t.width = cv.width; t.height = cv.height;
  const c = t.getContext("2d");
  c.drawImage(cv, 0, 0);
  const d = c.getImageData(0, 0, t.width, t.height).data;
  let sum = 0, nz = 0;
  for (let i = 0; i < d.length; i += 4) { const s = d[i]+d[i+1]+d[i+2]; sum += s; if (s > 24) nz++; }
  return { w: cv.width, h: cv.height, nz, sum, total: d.length / 4 };
}
export const pendingPixelResolvers = [];

// Zero-alloc uniform upload plumbing: bufI32/bufF32 alias the GLES stream buffer
// (rebound inside handleGlesConn whenever it regrows) so UNI vector/matrix ops can
// use WebGL2 typed-array offset overloads instead of per-call view construction.
let bufI32 = null, bufF32 = null;
let uniScr = new Uint8Array(1024);
let uniScrI = new Int32Array(uniScr.buffer);
let uniScrF = new Float32Array(uniScr.buffer);
function uniAlignedCopy(pay) {
  if (pay.byteLength > uniScr.length) {
    let cap = uniScr.length;
    while (cap < pay.byteLength) cap <<= 1;
    uniScr = new Uint8Array(cap);
    uniScrI = new Int32Array(uniScr.buffer);
    uniScrF = new Float32Array(uniScr.buffer);
  }
  uniScr.set(pay);
}

function glDispatch(op, x, fv, pay, p, pl) {
  glStats.calls++;
  if (gldbg) opHist[op]++;
  switch (op) {
    case 1: for (const id of glIds(pay)) glObjs.tex.set(id, gl.createTexture()); return; // GEN_TEX
    case 2: for (const id of glIds(pay)) glObjs.buf.set(id, gl.createBuffer()); return; // GEN_BUF
    case 3: for (const id of glIds(pay)) glObjs.fb.set(id, gl.createFramebuffer()); return; // GEN_FB
    case 4: for (const id of glIds(pay)) glObjs.rb.set(id, gl.createRenderbuffer()); return; // GEN_RB
    case 5: for (const id of glIds(pay)) glObjs.vao.set(id, gl.createVertexArray()); return; // GEN_VAO
    case 6: for (const id of glIds(pay)) { gl.deleteTexture(glObjs.tex.get(id)); glObjs.tex.delete(id); } return; // DEL_TEX
    case 7: for (const id of glIds(pay)) { for (const c of ["a", "e"]) { gl.deleteBuffer(glObjs.buf.get(`${id}:${c}`)); glObjs.buf.delete(`${id}:${c}`); } glObjs.buf.delete(id); bufShadow.delete(id); } return; // DEL_BUF
    case 8: for (const id of glIds(pay)) { gl.deleteFramebuffer(glObjs.fb.get(id)); glObjs.fb.delete(id); } return; // DEL_FB
    case 9: for (const id of glIds(pay)) { gl.deleteRenderbuffer(glObjs.rb.get(id)); glObjs.rb.delete(id); } return; // DEL_RB
    case 10: for (const id of glIds(pay)) { gl.deleteVertexArray(glObjs.vao.get(id)); glObjs.vao.delete(id); } return; // DEL_VAO
    case 11: glObjs.sh.set(x[1], gl.createShader(x[0])); return; // CREATE_SHADER
    case 12: glObjs.prog.set(x[0], gl.createProgram()); return; // CREATE_PROG
    case 13: gl.shaderSource(glObjs.sh.get(x[0]), td.decode(pay).replace(/\0/g, "\n")); return; // SHADER_SRC
    case 14: { // COMPILE_SHADER
      const sh = glObjs.sh.get(x[0]);
      gl.compileShader(sh);
      if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) {
        glStats.shFail++;
        log(`[gl] shader fail: ${gl.getShaderInfoLog(sh)?.slice(0, 200)}`);
      }
      return;
    }
    case 15: gl.attachShader(glObjs.prog.get(x[0]), glObjs.sh.get(x[1])); return; // ATTACH_SHADER
    case 16: gl.detachShader(glObjs.prog.get(x[0]), glObjs.sh.get(x[1])); return; // DETACH_SHADER
    case 17: gl.deleteShader(glObjs.sh.get(x[0])); glObjs.sh.delete(x[0]); return; // DEL_SHADER
    case 18: { // DEL_PROG
      gl.deleteProgram(glObjs.prog.get(x[0]));
      glObjs.prog.delete(x[0]);
      const ls = progLocs.get(x[0]);
      if (ls) { for (const lid of ls) { glObjs.loc.delete(lid); locName.delete(lid); } progLocs.delete(x[0]); }
      return;
    }
    case 19: { // LINK_PROG
      const p = glObjs.prog.get(x[0]);
      gl.linkProgram(p);
      if (gl.getProgramParameter(p, gl.LINK_STATUS)) glStats.progsOk++;
      else { glStats.progsFail++; log(`[gl] link fail ${x[0]}: ${gl.getProgramInfoLog(p)?.slice(0, 200)}`); }
      return;
    }
    case 20: gl.useProgram(glObjs.prog.get(x[0]) ?? null); return; // USE_PROG
    case 21: { const nm = glCstr(pay), p = glObjs.prog.get(x[0]); if (nm && p) gl.bindAttribLocation(p, x[1], nm); return; } // BIND_ATTRIB_LOC
    case 22: { // GET_UNI_LOC
      const prog = glObjs.prog.get(x[0]);
      const name = glCstr(pay);
      const l = (prog && name) ? gl.getUniformLocation(prog, name) : null;
      glObjs.loc.set(x[1], l);
      locName.set(x[1], `${x[0]}:${name}`);
      let ls = progLocs.get(x[0]);
      if (!ls) { ls = new Set(); progLocs.set(x[0], ls); }
      ls.add(x[1]);
      return;
    }
    case 23: // BIND_TEX
      if (x[0] === 0x0de1) { curTex2d = x[1]; unitTex[actUnit] = curTex2d; }
      gl.bindTexture(x[0], glObjs.tex.get(x[1]) ?? null);
      return;
    case 24: actUnit = x[0] - 0x84c0; gl.activeTexture(x[0]); return; // ACTIVE_TEX
    case 25: glBindBuf(x[0], x[1]); return; // BIND_BUF
    case 26: case 27: { // BUF_DATA / BUF_SUB_DATA (CPU-side shadow avoids GPU readbacks)
      const tgt = x[0];
      const gid = tgt === 0x8892 ? curAB : curEB;
      const ocls = tgt === 0x8892 ? "e" : "a";
      const sib = gid ? glObjs.buf.get(`${gid}:${ocls}`) : undefined;
      const otgt = tgt === 0x8892 ? 0x8893 : 0x8892;
      const prevOid = tgt === 0x8892 ? curEB : curAB;
      const prevOh = prevOid ? (glObjs.buf.get(`${prevOid}:${ocls}`) ?? null) : null;
      if (op === 26) {
        const arg = pay.byteLength ? pay : x[1];
        gl.bufferData(tgt, arg, x[2]);
        if (gid) {
          if (pay.byteLength) {
            const copy = new Uint8Array(pay.byteLength);
            copy.set(pay);
            bufShadow.set(gid, copy);
          } else if (x[1] > 0) {
            bufShadow.set(gid, new Uint8Array(x[1]));
          } else {
            bufShadow.delete(gid);
          }
        }
        if (sib) {
          gl.bindBuffer(otgt, sib); gl.bufferData(otgt, arg, x[2]); gl.bindBuffer(otgt, prevOh);
        }
      } else {
        gl.bufferSubData(tgt, x[1], pay);
        if (gid && pay.byteLength) {
          const sh = bufShadow.get(gid);
          if (sh && x[1] + pay.byteLength <= sh.byteLength) sh.set(pay, x[1]);
        }
        if (sib) {
          gl.bindBuffer(otgt, sib); gl.bufferSubData(otgt, x[1], pay); gl.bindBuffer(otgt, prevOh);
        }
      }
      return;
    }
    case 28: gl.enableVertexAttribArray(x[0]); return; // ENABLE_VAA
    case 29: gl.disableVertexAttribArray(x[0]); return; // DISABLE_VAA
    case 30: gl.vertexAttribPointer(x[0], x[1] | 0, x[2], !!x[3], x[4] | 0, x[5]); return; // VERTEX_ATTRIB_PTR
    case 105: gl.vertexAttribDivisor(x[0], x[1]); return; // VERTEX_ATTRIB_DIVISOR
    case 106: { // UPLOAD_ATTRIB: bind + bufferData + vertexAttribPointer in one packet
      glBindBuf(0x8892, x[0]);
      gl.bufferData(gl.ARRAY_BUFFER, pay, x[6]);
      gl.vertexAttribPointer(x[1], x[2] | 0, x[3], !!x[4], x[5] | 0, 0);
      if (bufShadow.has(x[0]) && pay.byteLength) {
        const copy = new Uint8Array(pay.byteLength);
        copy.set(pay);
        bufShadow.set(x[0], copy);
      }
      return;
    }
    case 31: case 32: case 103: case 104: { // DRAW_ELEMS / DRAW_ARRAYS (+ instanced)
      glStats.draws++;
      if (curFb === 0) glStats.drawsFb0++;
      const attId = curFb !== 0 ? fbColorTex.get(curFb) : undefined;
      let patched = null;
      if (attId !== undefined) {
        for (let u = 0; u < 8; u++) {
          if (unitTex[u] !== attId) continue;
          if (!fbShadow) {
            fbShadow = gl.createTexture();
            gl.bindTexture(gl.TEXTURE_2D, fbShadow);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
          }
          gl.activeTexture(gl.TEXTURE0 + u);
          gl.bindTexture(gl.TEXTURE_2D, fbShadow);
          const w = gl.drawingBufferWidth, h = gl.drawingBufferHeight;
          if (fbShadowW !== w || fbShadowH !== h) {
            gl.copyTexImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 0, 0, w, h, 0);
            fbShadowW = w; fbShadowH = h;
          } else gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
          if (!patched) patched = [];
          patched.push(u);
        }
        if (patched) gl.activeTexture(gl.TEXTURE0 + actUnit);
      }
      const quirkDepthOff = disableFb0Depth && curFb === 0 && hostCapDepth;
      if (quirkDepthOff) gl.disable(gl.DEPTH_TEST);
      if (op === 31) gl.drawElements(x[0], x[1] | 0, x[2], x[3]);
      else if (op === 32) gl.drawArrays(x[0], x[1] | 0, x[2] | 0);
      else if (op === 103) gl.drawElementsInstanced(x[0], x[1] | 0, x[2], x[3], x[4] | 0);
      else gl.drawArraysInstanced(x[0], x[1] | 0, x[2] | 0, x[3] | 0);
      if (quirkDepthOff) gl.enable(gl.DEPTH_TEST);
      if (patched) {
        const orig = glObjs.tex.get(attId) ?? null;
        for (let i = 0; i < patched.length; i++) {
          gl.activeTexture(gl.TEXTURE0 + patched[i]);
          gl.bindTexture(gl.TEXTURE_2D, orig);
        }
        gl.activeTexture(gl.TEXTURE0 + actUnit);
      }
      return;
    }
    case 33: // TEX_IMG_2D
      glStats.texUploads++;
      gl.texImage2D(x[0], x[1] | 0, x[2] | 0, x[3] | 0, x[4] | 0, x[5] | 0, x[6], x[7], pay.byteLength ? glTyped(x[7], pay) : null);
      return;
    case 34: // TEX_SUB_IMG_2D
      gl.texSubImage2D(x[0], x[1] | 0, x[2] | 0, x[3] | 0, x[4] | 0, x[5] | 0, x[6], x[7], glTyped(x[7], pay));
      return;
    case 35: { // COMP_TEX_IMG_2D
      glStats.texUploads++;
      const f = x[2] === 0x8d64 ? 0x9274 : x[2];
      if (glCompOk(f)) gl.compressedTexImage2D(x[0], x[1] | 0, f, x[3] | 0, x[4] | 0, x[5] | 0, pay);
      else gl.texImage2D(x[0], 0, gl.RGBA, Math.max(4, x[3] | 0), Math.max(4, x[4] | 0), 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      return;
    }
    case 36: { // COMP_TEX_SUB_IMG_2D
      const f = x[6] === 0x8d64 ? 0x9274 : x[6];
      if (glCompOk(f)) gl.compressedTexSubImage2D(x[0], x[1] | 0, x[2] | 0, x[3] | 0, x[4] | 0, x[5] | 0, f, pay);
      return;
    }
    case 37: gl.copyTexImage2D(x[0], x[1] | 0, x[2], x[3] | 0, x[4] | 0, x[5] | 0, x[6] | 0, x[7] | 0); return; // COPY_TEX_IMG_2D
    case 38: gl.copyTexSubImage2D(x[0], x[1] | 0, x[2] | 0, x[3] | 0, x[4] | 0, x[5] | 0, x[6] | 0, x[7] | 0); return; // COPY_TEX_SUB_IMG_2D
    case 39: gl.texParameteri(x[0], x[1], x[2] | 0); return; // TEX_PARAM_I
    case 40: gl.texParameterf(x[0], x[1], fv[0]); return; // TEX_PARAM_F
    case 41: gl.texStorage2D(x[0], x[1] | 0, x[2] === 0x8d64 ? 0x9274 : x[2], x[3] | 0, x[4] | 0); return; // TEX_STOR_2D
    case 42: gl.texStorage3D(x[0], x[1] | 0, x[2], x[3] | 0, x[4] | 0, x[5] | 0); return; // TEX_STOR_3D
    case 43: gl.generateMipmap(x[0]); return; // GEN_MIPMAP
    case 44: gl.clear(x[0]); return; // CLEAR
    case 45: gl.clearColor(fv[0], fv[1], fv[2], fv[3]); return; // CLEAR_COLOR
    case 46: gl.clearDepth(fv[0]); return; // CLEAR_DEPTH
    case 47: gl.clearStencil(x[0] | 0); return; // CLEAR_STENCIL
    case 48: gl.viewport(x[0] | 0, x[1] | 0, x[2] | 0, x[3] | 0); return; // VIEWPORT
    case 49: gl.scissor(x[0] | 0, x[1] | 0, x[2] | 0, x[3] | 0); return; // SCISSOR
    case 50: if (x[0] === gl.DEPTH_TEST) hostCapDepth = true; gl.enable(x[0]); return; // ENABLE
    case 51: if (x[0] === gl.DEPTH_TEST) hostCapDepth = false; gl.disable(x[0]); return; // DISABLE
    case 52: gl.depthMask(!!x[0]); return; // DEPTH_MASK
    case 53: gl.depthFunc(x[0]); return; // DEPTH_FUNC
    case 54: gl.colorMask(!!x[0], !!x[1], !!x[2], !!x[3]); return; // COLOR_MASK
    case 55: gl.blendFunc(x[0], x[1]); return; // BLEND_FUNC
    case 56: gl.blendFuncSeparate(x[0], x[1], x[2], x[3]); return; // BLEND_FUNC_SEP
    case 57: gl.blendEquation(x[0]); return; // BLEND_EQ
    case 58: gl.blendEquationSeparate(x[0], x[1]); return; // BLEND_EQ_SEP
    case 59: gl.blendColor(fv[0], fv[1], fv[2], fv[3]); return; // BLEND_COLOR
    case 60: gl.stencilFunc(x[0], x[1] | 0, x[2]); return; // STENCIL_FUNC
    case 61: gl.stencilFuncSeparate(x[0], x[1], x[2] | 0, x[3]); return; // STENCIL_FUNC_SEP
    case 62: gl.stencilOp(x[0], x[1], x[2]); return; // STENCIL_OP
    case 63: gl.stencilOpSeparate(x[0], x[1], x[2], x[3]); return; // STENCIL_OP_SEP
    case 64: gl.stencilMask(x[0]); return; // STENCIL_MASK
    case 65: gl.stencilMaskSeparate(x[0], x[1]); return; // STENCIL_MASK_SEP
    case 66: gl.cullFace(x[0]); return; // CULL_FACE
    case 67: gl.frontFace(x[0]); return; // FRONT_FACE
    case 68: gl.lineWidth(fv[0]); return; // LINE_WIDTH
    case 69: gl.pixelStorei(x[0], x[1] | 0); return; // PIXEL_STORE_I
    case 70: gl.polygonOffset(fv[0], fv[1]); return; // POLY_OFFSET
    case 71: gl.sampleCoverage(fv[0], !!x[0]); return; // SAMPLE_COV
    case 72: gl.hint(x[0], x[1]); return; // HINT
    case 73: curFb = x[1]; gl.bindFramebuffer(x[0], glObjs.fb.get(x[1]) ?? null); return; // BIND_FB
    case 74: // FB_TEX_2D
      if (x[1] === 0x8ce0) fbColorTex.set(curFb, x[3]);
      gl.framebufferTexture2D(x[0], x[1], x[2], glObjs.tex.get(x[3]) ?? null, x[4] | 0);
      return;
    case 75: gl.bindRenderbuffer(x[0], glObjs.rb.get(x[1]) ?? null); return; // BIND_RB
    case 76: gl.renderbufferStorage(x[0], x[1], x[2] | 0, x[3] | 0); return; // RB_STOR
    case 77: gl.renderbufferStorageMultisample(x[0], x[1] | 0, x[2], x[3] | 0, x[4] | 0); return; // RB_STOR_MS
    case 78: gl.framebufferRenderbuffer(x[0], x[1], x[2], glObjs.rb.get(x[3]) ?? null); return; // FB_RB
    case 79: gl.bindVertexArray(glObjs.vao.get(x[0]) ?? null); return; // BIND_VAO
    case 80: { // BLIT_FB
      const c = (pay.byteOffset & 3) === 0 ? new Int32Array(pay.buffer, pay.byteOffset, 8) : new Int32Array(pay.slice().buffer);
      gl.blitFramebuffer(c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], x[0], x[1]);
      return;
    }
    case 81: gl.readBuffer(x[0]); return; // READ_BUF
    case 82: gl.drawBuffers(glIds(pay)); return; // DRAW_BUFS
    case 83: // SWAP
      glStats.swaps++;
      if (gldbg && ++opSwapN % 300 === 0) {
        const rows = [];
        let uniD = 0;
        for (let o = 0; o < opHist.length; o++) {
          const d = opHist[o] - opPrev[o];
          opPrev[o] = opHist[o];
          if (o >= 84) uniD += d;
          else if (d > 0) rows.push([d, opNames[o] || `op${o}`]);
        }
        if (uniD > 0) rows.push([uniD, "UNI*"]);
        rows.sort((a, b) => b[0] - a[0]);
        log(`[glops] ${rows.slice(0, 15).map(([d, n]) => `${n}=${(d / 300).toFixed(1)}`).join(" ")}`);
      }
      if (glStats.swaps === 1) hideBootOverlay();
      if (pendingPixelResolvers.length) {
        const snap = readCanvasPixels();
        for (const r of pendingPixelResolvers.splice(0)) r(snap);
      }
      return;
    default: {
      if (op < 84 || op > 102) return;
      const loc = glObjs.loc.get(x[0]);
      if (loc === undefined || loc === null) return;
      switch (op) {
        case 84: gl.uniform1i(loc, x[1] | 0); return;
        case 85: gl.uniform2i(loc, x[1] | 0, x[2] | 0); return;
        case 86: gl.uniform3i(loc, x[1] | 0, x[2] | 0, x[3] | 0); return;
        case 87: gl.uniform4i(loc, x[1] | 0, x[2] | 0, x[3] | 0, x[4] | 0); return;
        case 88: gl.uniform1f(loc, fv[0]); return;
        case 89: gl.uniform2f(loc, fv[0], fv[1]); return;
        case 90: gl.uniform3f(loc, fv[0], fv[1], fv[2]); return;
        case 91: gl.uniform4f(loc, fv[0], fv[1], fv[2], fv[3]); return;
        case 92: { if ((p & 3) === 0) gl.uniform1iv(loc, bufI32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniform1iv(loc, uniScrI, 0, pl >> 2); } return; }
        case 93: { if ((p & 3) === 0) gl.uniform2iv(loc, bufI32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniform2iv(loc, uniScrI, 0, pl >> 2); } return; }
        case 94: { if ((p & 3) === 0) gl.uniform3iv(loc, bufI32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniform3iv(loc, uniScrI, 0, pl >> 2); } return; }
        case 95: { if ((p & 3) === 0) gl.uniform4iv(loc, bufI32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniform4iv(loc, uniScrI, 0, pl >> 2); } return; }
        case 96: { if ((p & 3) === 0) gl.uniform1fv(loc, bufF32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniform1fv(loc, uniScrF, 0, pl >> 2); } return; }
        case 97: { if ((p & 3) === 0) gl.uniform2fv(loc, bufF32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniform2fv(loc, uniScrF, 0, pl >> 2); } return; }
        case 98: { if ((p & 3) === 0) gl.uniform3fv(loc, bufF32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniform3fv(loc, uniScrF, 0, pl >> 2); } return; }
        case 99: { if ((p & 3) === 0) gl.uniform4fv(loc, bufF32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniform4fv(loc, uniScrF, 0, pl >> 2); } return; }
        case 100: { if ((p & 3) === 0) gl.uniformMatrix2fv(loc, !!x[1], bufF32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniformMatrix2fv(loc, !!x[1], uniScrF, 0, pl >> 2); } return; }
        case 101: { if ((p & 3) === 0) gl.uniformMatrix3fv(loc, !!x[1], bufF32, p >> 2, pl >> 2); else { uniAlignedCopy(pay); gl.uniformMatrix3fv(loc, !!x[1], uniScrF, 0, pl >> 2); } return; }
        case 102: {
          const aligned = (p & 3) === 0;
          if (!aligned) uniAlignedCopy(pay);
          const vw = aligned ? bufF32 : uniScrF;
          const eo = aligned ? p >> 2 : 0;
          let bad = (pl >> 2) !== 16;
          if (!bad) {
            let allZero = true;
            for (let i = 0; i < 16; i++) {
              const v = vw[eo + i];
              if (!isFinite(v)) { bad = true; break; }
              if (v !== 0) allZero = false;
            }
            if (allZero) bad = true;
          }
          if (bad) {
            const nm = locName.get(x[0]) || "";
            gl.uniformMatrix4fv(loc, !!x[1], nm.includes("GUIClipTexture") ? CLIP0_SCALE : MVP0_ORTHO);
          } else {
            gl.uniformMatrix4fv(loc, !!x[1], vw, eo, 16);
          }
          return;
        }
      }
    }
  }
}

export async function handleGlesConn(conn) {
  log("[vsock:5000] GLES connected (v2 binary)");
  setBootStatus("Loading game assets...");
  let buf = new Uint8Array(65536);
  let bufLen = 0;
  let dv = new DataView(buf.buffer);
  bufI32 = new Int32Array(buf.buffer);
  bufF32 = new Float32Array(buf.buffer);
  const x = new Uint32Array(8);
  const fv = new Float32Array(4);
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
        bufI32 = new Int32Array(buf.buffer);
        bufF32 = new Float32Array(buf.buffer);
      }
      buf.set(value, bufLen);
      bufLen = need;

      const tDisp0 = performance.now();
      // Frame-atomic dispatch: scan complete commands and dispatch only up to the
      // last complete OP_SWAP, so an entire frame renders in one JS turn and the
      // compositor never presents a half-drawn frame. The protocol has no
      // synchronous-reply opcodes (guest glGetError/glReadPixels/glFinish &c are
      // guest-local stubs; nothing ever reads back on vsock:5000), so buffering
      // until SWAP cannot deadlock the guest — the host keeps reading regardless.
      // Boot-phase uploads (before swap #1) and buffering beyond 4 MiB flush all
      // complete commands to avoid unbounded growth on huge texture streams.
      let scan = 0, lastSwapEnd = 0;
      while (scan + 4 <= bufLen) {
        const scanOp = buf[scan];
        const scanHdr = 4 + ((buf[scan + 1] + buf[scan + 2]) << 2) + (buf[scan + 3] ? 4 : 0);
        if (scan + scanHdr > bufLen) break;
        const scanPl = buf[scan + 3] ? dv.getUint32(scan + scanHdr - 4, true) : 0;
        const scanEnd = scan + scanHdr + scanPl;
        if (scanEnd > bufLen) break;
        scan = scanEnd;
        if (scanOp === 83) lastSwapEnd = scanEnd;
      }
      const dispatchEnd = (glStats.swaps === 0 || bufLen >= 4 * 1024 * 1024) ? scan : lastSwapEnd;
      let off = 0;
      while (off < dispatchEnd) {
        const op = buf[off];
        const nx = buf[off + 1];
        const nf = buf[off + 2];
        const hasPay = buf[off + 3];
        const hdrLen = 4 + ((nx + nf) << 2) + (hasPay ? 4 : 0);
        const pl = hasPay ? dv.getUint32(off + hdrLen - 4, true) : 0;

        let p = off + 4;
        for (let i = 0; i < nx; i++) { x[i] = dv.getUint32(p, true); p += 4; }
        for (let i = 0; i < nf; i++) { fv[i] = dv.getFloat32(p, true); p += 4; }
        if (hasPay) p += 4;
        const pay = pl > 0 ? buf.subarray(p, p + pl) : EMPTY_U8;
        off = p + pl;
        try { glDispatch(op, x, fv, pay, p, pl); }
        catch (err) {
          glStats.exceptions++;
          if (glStats.exceptions <= 10) log(`[gl] op#${op} threw ${err}`);
        }
      }
      glStats.glMs += performance.now() - tDisp0;
      if (off > 0) {
        if (off < bufLen) buf.copyWithin(0, off, bufLen);
        bufLen -= off;
      }
    }
  } finally {
    reader.releaseLock();
  }
  log("[vsock:5000] GLES closed");
}
