#!/bin/sh
# ---------------------------------------------------------------------------
#  Configure and compile Markdown Author on macOS and Linux.
#
#    ./build.sh                 Release build in build/
#    ./build.sh Debug           Debug build in build/
#    ./build.sh Release clean   wipe build/ first, then build
#
#  On macOS this builds the Cocoa app bundle (MACOSX_BUNDLE, named after the
#  target) and reports the architectures and code signature of the result.
#  Use ./builder.sh instead to get a signed "dist/Markdown Author.app" with an
#  icon. On Linux it builds build/Markdown-Author (X11 backend).
#  On Windows use build.bat instead.
#
#    ./build.sh --universal     macOS only: build x86_64 + arm64 in one bundle
# ---------------------------------------------------------------------------

set -eu

cd "$(dirname "$0")"

usage() {
    cat <<'EOF'
 Usage: ./build.sh [Release|Debug] [clean] [--universal]

   Release       optimised build (default)
   Debug         symbols, no optimisation
   clean         remove build/ before configuring
   --universal   macOS only: build x86_64 and arm64 into one universal binary
EOF
}

CONFIG=Release
DO_CLEAN=0
MACOS_UNIVERSAL=0

for arg in "$@"; do
    case "$arg" in
        Release|release|RELEASE)      CONFIG=Release ;;
        Debug|debug|DEBUG)            CONFIG=Debug ;;
        clean|Clean|CLEAN|--clean)    DO_CLEAN=1 ;;
        --universal|universal|-u)     MACOS_UNIVERSAL=1 ;;
        -h|--help|help)               usage; exit 0 ;;
        *)
            echo " [ERROR] Unknown argument: $arg" >&2
            echo >&2
            usage >&2
            exit 2
            ;;
    esac
done

echo
echo " Markdown Author - build"
echo " ======================="
echo

if [ ! -f CMakeLists.txt ]; then
    echo " [ERROR] CMakeLists.txt was not found next to this script." >&2
    exit 1
fi

VERSION=$(sed -n 's/.*project(MarkdownAuthor VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt | head -n 1)
if [ -n "$VERSION" ]; then
    echo " Version: $VERSION"
fi
echo " Config:  $CONFIG"

case "$(uname -s)" in
    Darwin)                 PLATFORM=macos ;;
    Linux)                  PLATFORM=linux ;;
    MINGW*|MSYS*|CYGWIN*)   PLATFORM=windows ;;
    *)                      PLATFORM=unix ;;
esac

if [ "$PLATFORM" = windows ]; then
    echo >&2
    echo " [ERROR] This is the macOS/Linux build script; on Windows run build.bat instead." >&2
    echo "         (build.bat also handles the MinGW or Visual Studio toolchain.)" >&2
    exit 1
fi

if [ "$MACOS_UNIVERSAL" = 1 ] && [ "$PLATFORM" != macos ]; then
    echo >&2
    echo " [ERROR] --universal builds a macOS fat binary and only works on macOS." >&2
    exit 2
fi

if ! command -v cmake >/dev/null 2>&1; then
    echo >&2
    echo " [ERROR] CMake was not found in PATH." >&2
    echo "         Install CMake 3.16 or newer: https://cmake.org/download/" >&2
    exit 1
fi

# --- macOS: the Cocoa bundle needs the command line tools and an SDK --------
OSX_DEPLOYMENT_TARGET=11.0

if [ "$PLATFORM" = macos ]; then
    if ! xcode-select -p >/dev/null 2>&1; then
        echo >&2
        echo " [ERROR] No macOS SDK was found; the developer tools are not installed." >&2
        echo "         Install them with:  xcode-select --install" >&2
        exit 1
    fi
    if ! command -v clang++ >/dev/null 2>&1; then
        echo >&2
        echo " [ERROR] clang++ was not found in PATH." >&2
        echo "         Install the command line tools with:  xcode-select --install" >&2
        exit 1
    fi

    MACOS_VERSION=$(sw_vers -productVersion 2>/dev/null || echo unknown)
    MACOS_SDK=$(xcrun --show-sdk-version 2>/dev/null || echo unknown)
    echo " Platform: macOS $MACOS_VERSION ($(uname -m), SDK $MACOS_SDK)"

    if [ "$MACOS_UNIVERSAL" = 1 ]; then
        echo " Arch:    universal (x86_64 + arm64)"
    else
        echo " Arch:    native ($(uname -m))"
    fi
    echo " Target:  macOS $OSX_DEPLOYMENT_TARGET minimum"
elif [ "$PLATFORM" = linux ]; then
    echo " Platform: Linux ($(uname -m))"
else
    echo " Platform: $(uname -s) ($(uname -m))"
fi
echo

BUILD_DIR=build
ARTIFACT_APP="$BUILD_DIR/Markdown Author.app"
ARTIFACT_BIN="$BUILD_DIR/Markdown-Author"

if [ "$DO_CLEAN" = 1 ] && [ -d "$BUILD_DIR" ]; then
    echo " Removing $BUILD_DIR/ ..."
    rm -rf "$BUILD_DIR"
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

configure() {
    if ! cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$CONFIG" "$@"; then
        echo >&2
        echo " [ERROR] Configuration failed." >&2
        if [ "$PLATFORM" = linux ]; then
            echo "         On Debian/Ubuntu the X11 headers are required:" >&2
            echo "           sudo apt install build-essential cmake libx11-dev" >&2
            echo "         On Fedora: sudo dnf install gcc-c++ cmake libX11-devel" >&2
        elif [ "$PLATFORM" = macos ]; then
            echo "         Check that the Xcode command line tools are current:" >&2
            echo "           xcode-select --install && sudo xcodebuild -license accept" >&2
        fi
        exit 1
    fi
}

echo " [1/4] Configuring $CONFIG for $PLATFORM ..."
if [ "$PLATFORM" = macos ]; then
    if [ "$MACOS_UNIVERSAL" = 1 ]; then
        configure -DCMAKE_OSX_DEPLOYMENT_TARGET="$OSX_DEPLOYMENT_TARGET" \
                  -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"
    else
        configure -DCMAKE_OSX_DEPLOYMENT_TARGET="$OSX_DEPLOYMENT_TARGET"
    fi
else
    configure
fi

echo " [2/4] Compiling with $JOBS jobs ..."
if ! cmake --build "$BUILD_DIR" --parallel "$JOBS"; then
    echo >&2
    echo " [ERROR] Compilation failed. Review the messages above." >&2
    exit 1
fi

echo " [3/4] Checking the result ..."
if [ "$PLATFORM" = macos ]; then
    # CMake names the bundle after the target; accept either spelling.
    if [ ! -d "$ARTIFACT_APP" ] && [ -d "$BUILD_DIR/Markdown-Author.app" ]; then
        ARTIFACT_APP="$BUILD_DIR/Markdown-Author.app"
    fi
    if [ ! -d "$ARTIFACT_APP" ]; then
        echo >&2
        echo " [ERROR] The build succeeded but '$ARTIFACT_APP' was not produced." >&2
        exit 1
    fi
    BUNDLE_BIN="$ARTIFACT_APP/Contents/MacOS/Markdown-Author"
    if [ ! -f "$BUNDLE_BIN" ]; then
        echo >&2
        echo " [ERROR] The bundle is missing '$BUNDLE_BIN'." >&2
        exit 1
    fi
    if [ ! -f "$ARTIFACT_APP/Contents/Info.plist" ]; then
        echo >&2
        echo " [ERROR] The bundle is missing Contents/Info.plist." >&2
        exit 1
    fi
    ARTIFACT="$ARTIFACT_APP"
    SIZE_KB=$(du -sk "$ARTIFACT" | awk '{print $1}')
    SIZE="$((SIZE_KB / 1024)) MB on disk"
elif [ -f "$ARTIFACT_BIN" ]; then
    ARTIFACT="$ARTIFACT_BIN"
    SIZE="$(wc -c <"$ARTIFACT" | tr -d ' ') bytes"
else
    echo >&2
    echo " [ERROR] The build succeeded but no application was produced." >&2
    echo "         Looked for '$ARTIFACT_APP' and '$ARTIFACT_BIN'." >&2
    exit 1
fi

cd "$(dirname "$ARTIFACT")"
ARTIFACT_ABS="$(pwd)/$(basename "$ARTIFACT")"
cd "$OLDPWD"

echo " [4/4] Reporting ..."
if [ "$PLATFORM" = macos ]; then
    ARCHS=$(lipo -archs "$BUNDLE_BIN" 2>/dev/null || true)
    if [ -z "$ARCHS" ]; then
        ARCHS=$(file -b "$BUNDLE_BIN" 2>/dev/null || echo unknown)
    fi
    SIGNATURE=""
    if command -v codesign >/dev/null 2>&1; then
        SIGNATURE=$(codesign -dv "$ARTIFACT_APP" 2>&1 | sed -n 's/^Signature=//p' || true)
        [ -z "$SIGNATURE" ] && SIGNATURE="unsigned"
    fi
fi

echo
echo " Build succeeded:"
echo "   $ARTIFACT_ABS  ($SIZE)"
if [ "$PLATFORM" = macos ]; then
    echo "   architectures: $ARCHS"
    if [ -n "$SIGNATURE" ]; then
        echo "   signature:     $SIGNATURE"
    fi
    echo
    echo " Open it with:  open \"$ARTIFACT_APP\""
    echo " Self-test:     \"$ARTIFACT_APP/Contents/MacOS/Markdown-Author\" --self-test"
else
    echo
    echo " Run it with:   $ARTIFACT_BIN"
    echo " Self-test:     $ARTIFACT_BIN --self-test"
fi
echo
