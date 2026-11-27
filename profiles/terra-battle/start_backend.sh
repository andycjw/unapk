#!/usr/bin/env bash
set -euo pipefail

PROFILE_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$PROFILE_DIR/../.." && pwd)"
RETB_DIR="${RETB_DIR:-$PROFILE_DIR/reTB}"
BUILD_DIR="${UNAPK_BUILD_DIR:-$ROOT_DIR/build/terra-battle}"

HTTP_PORT="${RETB_HTTP_PORT:-$(python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(d.get("portMap",{}).get("80",8080))' "$PROFILE_DIR/profile.json")}"
TLS_PORT="${RETB_TLS_PORT:-$(python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(d.get("portMap",{}).get("443",9443))' "$PROFILE_DIR/profile.json")}"
if [ -n "${UNAPK_PORTMAP:-}" ]; then
  for pair in ${UNAPK_PORTMAP//,/ }; do
    case "$pair" in
      80:*)  HTTP_PORT="${pair#80:}" ;;
      443:*) TLS_PORT="${pair#443:}" ;;
    esac
  done
fi

port_listening() {
  lsof -nP -iTCP:"$1" -sTCP:LISTEN >/dev/null 2>&1
}

if port_listening "$HTTP_PORT" && port_listening "$TLS_PORT"; then
  echo "[terra-battle] reTB already listening on :$HTTP_PORT (HTTP) and :$TLS_PORT (TLS)"
  exit 0
fi

if [ ! -f "$RETB_DIR/tb_server/server.py" ]; then
  echo "[terra-battle] ERROR: reTB submodule not found at $RETB_DIR"
  echo "  Run: git submodule update --init --recursive"
  echo "  Or set RETB_DIR=/path/to/existing/reTB"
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

mkdir -p "$BUILD_DIR/logs"

if ! port_listening "$HTTP_PORT"; then
  echo "[terra-battle] Starting reTB HTTP server on :$HTTP_PORT..."
  (cd "$RETB_DIR" && RETB_HTTP_PORT="$HTTP_PORT" RETB_TLS_PORT="$TLS_PORT" \
    nohup "$PY" tb_server/server.py > "$BUILD_DIR/logs/retb_http.log" 2>&1 &)
  # Wait for HTTP server to initialize SQLite WAL before starting TLS edge
  for _ in $(seq 1 30); do
    port_listening "$HTTP_PORT" && break
    sleep 0.3
  done
fi

if ! port_listening "$TLS_PORT"; then
  echo "[terra-battle] Starting reTB TLS edge on :$TLS_PORT..."
  (cd "$RETB_DIR" && RETB_HTTP_PORT="$HTTP_PORT" RETB_TLS_PORT="$TLS_PORT" \
    nohup "$PY" tb_server/tls_server.py > "$BUILD_DIR/logs/retb_tls.log" 2>&1 &)
fi

for _ in $(seq 1 30); do
  if port_listening "$HTTP_PORT" && port_listening "$TLS_PORT"; then
    echo "[terra-battle] reTB ready on :$HTTP_PORT and :$TLS_PORT"
    exit 0
  fi
  sleep 0.5
done

echo "[terra-battle] ERROR: reTB failed to bind :$HTTP_PORT / :$TLS_PORT (see $BUILD_DIR/logs/)"
exit 1
