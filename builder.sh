#!/bin/sh
# ---------------------------------------------------------------------------
#  Markdown Author — packaging builder for macOS and Linux.
#
#    ./builder.sh                  Release build, then package for this system
#    ./builder.sh Debug            Debug build
#    ./builder.sh clean            wipe build/ and this platform's dist/ folder
#    ./builder.sh --universal      macOS only: x86_64 + arm64 in one bundle
#    ./builder.sh --no-sign        macOS only: skip the ad-hoc code signature
#    ./builder.sh --no-zip         leave only the bundle / directory, no archive
#
#  macOS produces "dist/macos/Markdown Author.app" with Contents/MacOS/Markdown-Author,
#  the generated Info.plist, Contents/Resources/app.icns built from
#  res/Markdown-Author.png, a PkgInfo file and an ad-hoc signature (Apple silicon
#  refuses to start an unsigned arm64 binary). Linux produces a relocatable tree
#  under dist/linux/ holding the binary, the desktop entry, the hicolor icon and the
#  documentation, plus a .tar.gz of that tree.
#
#  On Windows use dist.bat instead; that script also builds the installer.
# ---------------------------------------------------------------------------

set -eu

cd "$(dirname "$0")"

usage() {
    cat <<'EOF'
 Usage: ./builder.sh [Release|Debug] [clean] [--universal] [--no-sign] [--no-zip]

   Release       optimised build (default)
   Debug         symbols, no optimisation
   clean         remove build/ and this platform's dist/ folder before building
   --universal   macOS only: build x86_64 and arm64 into one universal bundle
   --no-sign     macOS only: do not ad-hoc sign the bundle
   --no-zip      do not create the archive next to the bundle or directory
EOF
}

CONFIG=Release
DO_CLEAN=0
DO_SIGN=1
DO_ZIP=1
MACOS_UNIVERSAL=0
OSX_DEPLOYMENT_TARGET=11.0

for arg in "$@"; do
    case "$arg" in
        Release|release|RELEASE)   CONFIG=Release ;;
        Debug|debug|DEBUG)         CONFIG=Debug ;;
        clean|Clean|CLEAN|--clean) DO_CLEAN=1 ;;
        --universal|universal|-u)  MACOS_UNIVERSAL=1 ;;
        --no-sign|nosign)          DO_SIGN=0 ;;
        --no-zip|nozip)            DO_ZIP=0 ;;
        -h|--help|help)            usage; exit 0 ;;
        *)
            echo " [ERROR] Unknown argument: $arg" >&2
            echo >&2
            usage >&2
            exit 2
            ;;
    esac
done

echo
echo " Markdown Author - builder"
echo " ========================="
echo

if [ ! -f CMakeLists.txt ]; then
    echo " [ERROR] CMakeLists.txt was not found next to this script." >&2
    exit 1
fi

case "$(uname -s)" in
    Darwin)                 PLATFORM=macos ;;
    Linux)                  PLATFORM=linux ;;
    MINGW*|MSYS*|CYGWIN*)   PLATFORM=windows ;;
    *)                      PLATFORM=other ;;
esac

if [ "$PLATFORM" = windows ]; then
    echo " [ERROR] This is the macOS/Linux packaging script; on Windows run dist.bat instead." >&2
    exit 1
fi
if [ "$PLATFORM" = other ]; then
    echo >&2
    echo " [ERROR] Unsupported system: $(uname -s). The X11 backend builds on Linux," >&2
    echo "         other systems are untested." >&2
    exit 1
fi
if [ "$MACOS_UNIVERSAL" = 1 ] && [ "$PLATFORM" != macos ]; then
    echo " [ERROR] --universal builds a macOS fat binary and only works on macOS." >&2
    exit 2
fi

VERSION=$(sed -n 's/.*project(MarkdownAuthor VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt | head -n 1)
[ -n "$VERSION" ] || VERSION=0.0.0
ARCH=$(uname -m)

echo " Version:  $VERSION"
echo " Config:   $CONFIG"

if ! command -v cmake >/dev/null 2>&1; then
    echo >&2
    echo " [ERROR] CMake was not found in PATH." >&2
    echo "         Install CMake 3.16 or newer: https://cmake.org/download/" >&2
    exit 1
fi

if [ "$PLATFORM" = macos ]; then
    if ! xcode-select -p >/dev/null 2>&1; then
        echo >&2
        echo " [ERROR] No macOS SDK was found; the developer tools are not installed." >&2
        echo "         Install them with:  xcode-select --install" >&2
        exit 1
    fi
    echo " Platform: macOS $(sw_vers -productVersion 2>/dev/null || echo unknown) ($ARCH)"
else
    echo " Platform: Linux ($ARCH)"
fi
echo

BUILD_DIR=build
# Each platform writes to its own folder so builds never overwrite each other.
case "$PLATFORM" in
    macos) DIST_DIR="dist/macos" ;;
    linux) DIST_DIR="dist/linux" ;;
esac

if [ "$DO_CLEAN" = 1 ]; then
    for d in "$BUILD_DIR" "$DIST_DIR"; do
        if [ -d "$d" ]; then
            echo " Removing $d/ ..."
            rm -rf "$d"
        fi
    done
fi

# Build in parallel where we can count the CPUs.
JOBS=""
if command -v nproc >/dev/null 2>&1; then
    JOBS=$(nproc)
elif command -v sysctl >/dev/null 2>&1; then
    JOBS=$(sysctl -n hw.ncpu 2>/dev/null || true)
fi
case "$JOBS" in
    ''|*[!0-9]*) JOBS=2 ;;
esac

echo " [1/4] Configuring $CONFIG for $PLATFORM ..."
if [ "$PLATFORM" = macos ]; then
    if [ "$MACOS_UNIVERSAL" = 1 ]; then
        cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$CONFIG" \
              -DCMAKE_OSX_DEPLOYMENT_TARGET="$OSX_DEPLOYMENT_TARGET" \
              -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"
    else
        cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$CONFIG" \
              -DCMAKE_OSX_DEPLOYMENT_TARGET="$OSX_DEPLOYMENT_TARGET"
    fi
else
    cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$CONFIG"
fi

echo " [2/4] Compiling with $JOBS jobs ..."
if ! cmake --build "$BUILD_DIR" --parallel "$JOBS"; then
    echo >&2
    echo " [ERROR] Compilation failed. Review the messages above." >&2
    if [ "$PLATFORM" = linux ]; then
        echo "         Debian/Ubuntu needs: sudo apt install build-essential cmake libx11-dev" >&2
        echo "         Fedora needs:        sudo dnf install gcc-c++ cmake libX11-devel" >&2
    fi
    exit 1
fi

mkdir -p "$DIST_DIR"

if [ "$PLATFORM" = macos ]; then
    # --- macOS: assemble the app bundle ------------------------------------
    # CMake names the bundle after the target; accept either spelling, since
    # generators differ and the distributed name is fixed below anyway.
    BUILT_APP="$BUILD_DIR/Markdown-Author.app"
    if [ ! -d "$BUILT_APP" ] && [ -d "$BUILD_DIR/Markdown Author.app" ]; then
        BUILT_APP="$BUILD_DIR/Markdown Author.app"
    fi
    APP="$DIST_DIR/Markdown Author.app"
    if [ ! -d "$BUILT_APP" ]; then
        echo >&2
        echo " [ERROR] The build produced no app bundle in '$BUILD_DIR/'." >&2
        exit 1
    fi

    echo " [3/4] Assembling '$DIST_DIR/Markdown Author.app' ..."
    rm -rf "$APP"
    ditto "$BUILT_APP" "$APP"

    BUNDLE_BIN="$APP/Contents/MacOS/Markdown-Author"
    PLIST="$APP/Contents/Info.plist"
    if [ ! -f "$BUNDLE_BIN" ] || [ ! -f "$PLIST" ]; then
        echo >&2
        echo " [ERROR] The bundle is missing its executable or Info.plist." >&2
        exit 1
    fi

    # Icon: build an .icns from the artwork the other platforms already use.
    if [ -f res/Markdown-Author.png ] && command -v sips >/dev/null 2>&1 \
       && command -v iconutil >/dev/null 2>&1; then
        ICONSET="$BUILD_DIR/AppIcon.iconset"
        rm -rf "$ICONSET"
        mkdir -p "$ICONSET"
        for size in 16 32 128 256 512; do
            big=$((size * 2))
            sips -z "$size" "$size" res/Markdown-Author.png \
                 --out "$ICONSET/icon_${size}x${size}.png" >/dev/null 2>&1 || true
            sips -z "$big" "$big" res/Markdown-Author.png \
                 --out "$ICONSET/icon_${size}x${size}@2x.png" >/dev/null 2>&1 || true
        done
        if iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/app.icns" \
               >/dev/null 2>&1; then
            echo "         icon: Contents/Resources/app.icns"
        else
            echo "         icon: could not be built (sips/iconutil failed)" >&2
        fi
        rm -rf "$ICONSET"
    else
        echo "         icon: skipped (res/Markdown-Author.png or sips/iconutil missing)"
    fi

    # Bundle type and creator, the pre-Info.plist way Finder reads them.
    printf 'APPL????' > "$APP/Contents/PkgInfo"

    # Keep the declared minimum in step with what was actually built.
    if [ -x /usr/libexec/PlistBuddy ]; then
        /usr/libexec/PlistBuddy -c "Set :LSMinimumSystemVersion $OSX_DEPLOYMENT_TARGET" \
            "$PLIST" >/dev/null 2>&1 || true
    fi

    if [ "$DO_SIGN" = 1 ]; then
        if codesign --force --sign - "$APP" >/dev/null 2>&1; then
            echo "         signed: ad-hoc"
        else
            echo "         [WARNING] Ad-hoc signing failed; arm64 will refuse to start it." >&2
        fi
    else
        echo "         signed: no (--no-sign)"
    fi

    echo " [4/4] Self-test ..."
    if ! "$BUNDLE_BIN" --self-test; then
        echo >&2
        echo " [ERROR] The bundled application failed its self-test." >&2
        exit 1
    fi

    ARCH_LABEL=$ARCH
    if [ "$MACOS_UNIVERSAL" = 1 ]; then
        ARCH_LABEL=universal
    fi
    ZIP_NAME="Markdown-Author-$VERSION-macos-$ARCH_LABEL.zip"
    if [ "$DO_ZIP" = 1 ] && command -v ditto >/dev/null 2>&1; then
        rm -f "$DIST_DIR/$ZIP_NAME"
        ditto -c -k --sequesterRsrc --keepParent "$APP" "$DIST_DIR/$ZIP_NAME"
    fi

    APP_ABS="$(cd "$DIST_DIR" && pwd)/Markdown Author.app"
    SIZE_KB=$(du -sk "$APP" | awk '{print $1}')

    echo
    echo " Bundle ready:"
    echo "   $APP_ABS  ($((SIZE_KB / 1024)) MB on disk)"
    echo "   architectures: $(lipo -archs "$BUNDLE_BIN" 2>/dev/null || echo "$ARCH")"
    if [ "$DO_ZIP" = 1 ] && [ -f "$DIST_DIR/$ZIP_NAME" ]; then
        echo "   archive:       $DIST_DIR/$ZIP_NAME"
    fi
    echo
    echo " Open it with:  open \"$APP_ABS\""
    echo " The bundle is ad-hoc signed only, so a copy downloaded from the internet"
    echo " still needs right-click > Open (or an Apple Developer signature) the first time."
    echo
    exit 0
fi

# --- Linux: relocatable tree plus tarball ---------------------------------
ROOT_REL="Markdown-Author-$VERSION-linux-$ARCH"
ROOT="$DIST_DIR/$ROOT_REL"

echo " [3/4] Staging '$ROOT_REL' ..."
if [ ! -f "$BUILD_DIR/Markdown-Author" ]; then
    echo >&2
    echo " [ERROR] The build produced no binary at '$BUILD_DIR/Markdown-Author'." >&2
    exit 1
fi
rm -rf "$ROOT"
mkdir -p "$ROOT/bin" \
         "$ROOT/share/applications" \
         "$ROOT/share/icons/hicolor/256x256/apps" \
         "$ROOT/share/doc/markdown-author" \
         "$ROOT/share/markdown-author"

install -m 755 "$BUILD_DIR/Markdown-Author" "$ROOT/bin/Markdown-Author"
install -m 644 res/Markdown-Author.desktop "$ROOT/share/applications/"
install -m 644 res/Markdown-Author.png \
    "$ROOT/share/icons/hicolor/256x256/apps/Markdown-Author.png"
install -m 644 README.md CHANGES.md LICENSE "$ROOT/share/doc/markdown-author/"
cp -R samples docs "$ROOT/share/markdown-author/"

echo " [4/4] Self-test ..."
if ! "./$ROOT/bin/Markdown-Author" --self-test; then
    echo >&2
    echo " [ERROR] The packaged application failed its self-test." >&2
    exit 1
fi

TARBALL="Markdown-Author-$VERSION-linux-$ARCH.tar.gz"
if [ "$DO_ZIP" = 1 ]; then
    rm -f "$DIST_DIR/$TARBALL"
    tar -czf "$DIST_DIR/$TARBALL" -C "$DIST_DIR" "$ROOT_REL"
fi

echo
echo " Directory ready:"
echo "   $(cd "$DIST_DIR" && pwd)/$ROOT_REL"
if [ "$DO_ZIP" = 1 ]; then
    echo "   archive: $DIST_DIR/$TARBALL"
fi
echo
echo " Install for the current account:"
echo "   cp -r \"$ROOT_REL/bin/.\" ~/.local/bin/"
echo "   cp -r \"$ROOT_REL/share/.\" ~/.local/share/"
echo "   update-desktop-database ~/.local/share/applications 2>/dev/null || true"
echo " Or system-wide into /usr/local with the same bin/ and share/ layout."
echo
