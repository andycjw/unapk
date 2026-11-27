#!/usr/bin/env bash
set -euo pipefail

OUT_DER="${1:?usage: prepare_ca.sh <out_ca.der>}"
PROFILE_DIR="$(cd "$(dirname "$0")" && pwd)"
RETB_DIR="${RETB_DIR:-$PROFILE_DIR/reTB}"

if [ ! -f "$RETB_DIR/tools/make_certs.py" ]; then
  echo "[terra-battle] ERROR: reTB submodule not found at $RETB_DIR (run: git submodule update --init --recursive)" >&2
  exit 1
fi

PY="$RETB_DIR/.venv/bin/python3"
if [ ! -x "$PY" ] || ! "$PY" -c "import fastapi, uvicorn, cryptography, dotenv" >/dev/null 2>&1; then
  echo "[terra-battle] Setting up Python venv (reTB[prod]) in $RETB_DIR/.venv..."
  [ -x "$PY" ] || python3 -m venv "$RETB_DIR/.venv"
  "$RETB_DIR/.venv/bin/pip" install -q --upgrade pip
  "$RETB_DIR/.venv/bin/pip" install -q -e "$RETB_DIR[prod]"
fi

if [ ! -f "$RETB_DIR/tb_server/certs/ca.pem" ]; then
  echo "[terra-battle] Generating reTB local CA & TLS certificates..."
  (cd "$RETB_DIR" && "$PY" tools/make_certs.py)
fi

openssl x509 -in "$RETB_DIR/tb_server/certs/ca.pem" -outform DER -out "$OUT_DER"
echo "[terra-battle] Exported CA cert -> $OUT_DER"
