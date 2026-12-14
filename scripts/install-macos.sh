#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="$ROOT_DIR/dist"
APPS_DIR="/Applications"
IM_DIR="$HOME/Library/Input Methods"
RELEASE_BASE_URL="https://github.com/PotatoMan-VN/bo-go-tieng-vet/releases/latest/download"

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "Error: macOS installation can only run on macOS (Darwin)." >&2
    exit 1
fi

if ! "$ROOT_DIR/scripts/build-macos.sh"; then
    echo ""
    echo "==> Local Swift compilation failed (for example on standalone CLT without full Xcode)."
    echo "==> Falling back to prebuilt GitHub Release bundles..."
    rm -rf "$DIST_DIR"
    mkdir -p "$DIST_DIR"

    curl -fL "$RELEASE_BASE_URL/BoGoTiengViet-macOS.zip" -o "$DIST_DIR/BoGoTiengViet-macOS.zip"
    curl -fL "$RELEASE_BASE_URL/BoGoTiengVietIM-macOS.zip" -o "$DIST_DIR/BoGoTiengVietIM-macOS.zip"

    unzip -q -o "$DIST_DIR/BoGoTiengViet-macOS.zip" -d "$DIST_DIR"
    unzip -q -o "$DIST_DIR/BoGoTiengVietIM-macOS.zip" -d "$DIST_DIR"

    xattr -cr "$DIST_DIR/BoGoTiengViet.app" "$DIST_DIR/BoGoTiengVietIM.app" || true
    codesign --force --deep --sign - "$DIST_DIR/BoGoTiengVietIM.app"
    codesign --force --deep --sign - "$DIST_DIR/BoGoTiengViet.app"
fi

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
   - Switch macOS keyboard in the top-right menu bar to "ABC" (disable Apple's built-in Vietnamese Telex/Simple Telex).
   - Grant Accessibility permission when prompted in:
     System Settings -> Privacy & Security -> Accessibility -> BoGoTiengViet.

2. Optional InputMethodKit System Input Source:
   - Log out and log back in (or restart) so macOS registers ~/Library/Input Methods/BoGoTiengVietIM.app.
   - Add it in: System Settings -> Keyboard -> Input Sources -> "+" -> Vietnamese -> BoGoTiengViet (Telex).
EOF
