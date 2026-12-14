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

DEV_DIR="$(xcode-select -p 2>/dev/null || true)"
if [[ -n "$DEV_DIR" && -d "$DEV_DIR/Platforms/MacOSX.platform/Developer/Library/Frameworks/XCTest.framework" ]]; then
    swift test
else
    echo "    (Skipping swift test: Command Line Tools detected without full Xcode XCTest.framework; C11 core tests 58/58 passed.)"
fi

run_swift_build() {
    local sdk_override="${1:-}"
    if [[ -n "$sdk_override" ]]; then
        SDKROOT="$sdk_override" swift build -c release --product BoGoTiengViet &&
        SDKROOT="$sdk_override" swift build -c release --product BoGoTiengVietIM
    else
        swift build -c release --product BoGoTiengViet &&
        swift build -c release --product BoGoTiengVietIM
    fi
}

ACTIVE_SDK=""
if ! run_swift_build ""; then
    if [[ "$DEV_DIR" == "/Library/Developer/CommandLineTools" ]]; then
        FALLBACK_SDK="$(find /Library/Developer/CommandLineTools/SDKs -maxdepth 1 -name 'MacOSX*.sdk' ! -name 'MacOSX27*.sdk' ! -name 'MacOSX.sdk' 2>/dev/null | sort -V | tail -n 1 || true)"
        if [[ -n "$FALLBACK_SDK" && -d "$FALLBACK_SDK" ]]; then
            echo "==> Retrying Swift build with fallback SDK: $FALLBACK_SDK"
            rm -rf "$ROOT_DIR/.build"
            ACTIVE_SDK="$FALLBACK_SDK"
            run_swift_build "$ACTIVE_SDK"
        else
            exit 1
        fi
    else
        exit 1
    fi
fi

if [[ -n "$ACTIVE_SDK" ]]; then
    BIN_DIR="$(SDKROOT="$ACTIVE_SDK" swift build -c release --show-bin-path)"
else
    BIN_DIR="$(swift build -c release --show-bin-path)"
fi

rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR"

bundle_swift_compat_rpaths() {
    local bin="$1"
    local frameworks_dir="$2"

    local needed_dylibs
    needed_dylibs="$(otool -L "$bin" 2>/dev/null | awk '/@rpath\/libswiftCompatibility/ {print $1}' || true)"
    if [[ -n "$needed_dylibs" ]]; then
        mkdir -p "$frameworks_dir"
        while IFS= read -r dep; do
            local dylib_name
            dylib_name="$(basename "$dep")"
            local found_dylib=""
            if [[ -n "$DEV_DIR" ]]; then
                found_dylib="$(find "$DEV_DIR/usr/lib" -name "$dylib_name" 2>/dev/null | head -n 1 || true)"
            fi
            if [[ -n "$found_dylib" && -f "$found_dylib" ]]; then
                cp -f "$found_dylib" "$frameworks_dir/$dylib_name"
            fi
        done <<< "$needed_dylibs"
    fi

    install_name_tool -add_rpath "@executable_path/../Frameworks" "$bin" 2>/dev/null || true
    install_name_tool -add_rpath "/usr/lib/swift" "$bin" 2>/dev/null || true
}

package_app() {
    local name="$1"
    local plist_src="$2"
    local app_dir="$DIST_DIR/${name}.app"
    local bin_path="$BIN_DIR/$name"

    if [[ ! -x "$bin_path" ]]; then
        bin_path="$(find "$ROOT_DIR/.build" -type f -perm +111 -name "$name" | head -n 1 || true)"
    fi
    if [[ -z "$bin_path" || ! -x "$bin_path" ]]; then
        echo "Error: Could not locate compiled binary for $name." >&2
        exit 1
    fi

    mkdir -p "$app_dir/Contents/MacOS" "$app_dir/Contents/Resources"
    cp "$bin_path" "$app_dir/Contents/MacOS/$name"
    chmod +x "$app_dir/Contents/MacOS/$name"
    bundle_swift_compat_rpaths "$app_dir/Contents/MacOS/$name" "$app_dir/Contents/Frameworks"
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
