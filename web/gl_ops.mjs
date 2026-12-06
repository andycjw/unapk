// GL opcode constants & metadata shared by the replay engine and debug tooling.
// Extracted from web/index.html — no build step, native ES module.

export const opNames = { 23: "BIND_TEX", 24: "ACTIVE_TEX", 25: "BIND_BUF", 26: "BUF_DATA", 27: "BUF_SUB", 28: "EN_VAA", 29: "DIS_VAA", 30: "VAPTR", 31: "DRAW_E", 32: "DRAW_A", 33: "TEX_IMG", 34: "TEX_SUB", 39: "TEXP_I", 40: "TEXP_F", 44: "CLEAR", 48: "VIEWPORT", 50: "ENABLE", 51: "DISABLE", 55: "BLENDF", 73: "BIND_FB", 79: "BIND_VAO", 83: "SWAP", 103: "DRAW_EI", 104: "DRAW_AI", 105: "VADIV", 106: "UPL_ATTR" };

// zero-length view shared by replay paths that must avoid per-call allocation
export const EMPTY_U8 = new Uint8Array(0);
