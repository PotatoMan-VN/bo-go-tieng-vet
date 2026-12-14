#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="$ROOT_DIR/dist"

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "Error: macOS app bundles can only be built on macOS (Darwin)." >&2
    exit 1
fi

echo "==> Running C11 core test suite..."
make -C "$ROOT_DIR" test

echo "==> Building Swift release targets (BoGoTiengViet & BoGoTiengVietIM)..."
cd "$ROOT_DIR"
swift test
swift build -c release

BIN_DIR="$(swift build -c release --show-bin-path)"
rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR"

package_app() {
    local name="$1"
    local plist_src="$2"
    local app_dir="$DIST_DIR/${name}.app"

    mkdir -p "$app_dir/Contents/MacOS" "$app_dir/Contents/Resources"
    cp "$BIN_DIR/$name" "$app_dir/Contents/MacOS/$name"
    chmod +x "$app_dir/Contents/MacOS/$name"
    cp "$plist_src" "$app_dir/Contents/Info.plist"
    printf "APPL????" > "$app_dir/Contents/PkgInfo"
}

echo "==> Packaging BoGoTiengViet.app and BoGoTiengVietIM.app..."
package_app "BoGoTiengViet" "$ROOT_DIR/Resources/MenuBar/Info.plist"
package_app "BoGoTiengVietIM" "$ROOT_DIR/Resources/InputMethod/Info.plist"

# Embed BoGoTiengVietIM.app inside BoGoTiengViet.app/Contents/Resources/ for 1-click install from Settings UI
cp -R "$DIST_DIR/BoGoTiengVietIM.app" "$DIST_DIR/BoGoTiengViet.app/Contents/Resources/BoGoTiengVietIM.app"

echo "==> Applying ad-hoc codesign..."
codesign --force --deep --sign - "$DIST_DIR/BoGoTiengVietIM.app"
codesign --force --deep --sign - "$DIST_DIR/BoGoTiengViet.app"

echo "Build complete:"
echo "  - $DIST_DIR/BoGoTiengViet.app"
echo "  - $DIST_DIR/BoGoTiengVietIM.app"
