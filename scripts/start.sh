#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROFILE="${1:-terra-battle}"
PROFILE_DIR="$ROOT/profiles/$PROFILE"
BUILD_ROOT="${UNAPK_BUILD_ROOT:-$ROOT/build}"

if [ ! -f "$PROFILE_DIR/profile.json" ]; then
  echo "ERROR: profile '$PROFILE' not found at $PROFILE_DIR" >&2
  exit 1
fi

if [ ! -f "$BUILD_ROOT/$PROFILE/work.erofs" ]; then
  echo "ERROR: $BUILD_ROOT/$PROFILE/work.erofs not found. Run ./scripts/setup.sh $PROFILE <path/to/app.apk> first." >&2
  exit 1
fi

if [ -x "$PROFILE_DIR/start_backend.sh" ]; then
  UNAPK_BUILD_DIR="$BUILD_ROOT/$PROFILE" "$PROFILE_DIR/start_backend.sh"
fi

echo "[unapk] Launching web server for profile '$PROFILE'..."
exec env UNAPK_PROFILE="$PROFILE" UNAPK_BUILD_ROOT="$BUILD_ROOT" node "$ROOT/web/server.mjs"
