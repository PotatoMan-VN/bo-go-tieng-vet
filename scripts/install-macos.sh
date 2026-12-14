#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="$ROOT_DIR/dist"
APPS_DIR="/Applications"
IM_DIR="$HOME/Library/Input Methods"

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "Error: macOS installation can only run on macOS (Darwin)." >&2
    exit 1
fi

"$ROOT_DIR/scripts/build-macos.sh"

if [[ ! -w "$APPS_DIR" ]]; then
    APPS_DIR="$HOME/Applications"
    mkdir -p "$APPS_DIR"
fi

echo "==> Installing BoGoTiengViet.app to $APPS_DIR..."
pkill -x BoGoTiengViet || true
rm -rf "$APPS_DIR/BoGoTiengViet.app"
cp -R "$DIST_DIR/BoGoTiengViet.app" "$APPS_DIR/BoGoTiengViet.app"

echo "==> Installing BoGoTiengVietIM.app to $IM_DIR..."
pkill -x BoGoTiengVietIM || true
mkdir -p "$IM_DIR"
rm -rf "$IM_DIR/BoGoTiengVietIM.app"
cp -R "$DIST_DIR/BoGoTiengVietIM.app" "$IM_DIR/BoGoTiengVietIM.app"

echo "==> Launching BoGoTiengViet.app..."
open "$APPS_DIR/BoGoTiengViet.app"

cat <<'EOF'

Installation complete!

1. Menu Bar Mode (Recommended - Active Now):
   - Keep your system keyboard set to "ABC" (remove Apple's built-in Vietnamese input source).
   - When prompted, allow Accessibility in:
     System Settings -> Privacy & Security -> Accessibility -> BoGoTiengViet.

2. Optional InputMethodKit System Input Source:
   - Log out and log back in (or restart) so macOS registers ~/Library/Input Methods/BoGoTiengVietIM.app.
   - Add it in: System Settings -> Keyboard -> Input Sources -> "+" -> Vietnamese -> BoGoTiengViet (Telex).
EOF
