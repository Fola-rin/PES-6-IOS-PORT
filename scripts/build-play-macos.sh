#!/usr/bin/env bash
# Build Play! (vendor/Play-) for macOS Release on Apple Silicon.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PLAY_SRC="$ROOT/vendor/Play-"
BUILD_DIR="$PLAY_SRC/build_cmake/build/macos-ninja"

if [[ ! -f "$PLAY_SRC/CMakeLists.txt" ]]; then
  echo "error: Play! missing. Run: bash scripts/fetch-play.sh" >&2
  exit 1
fi

# Pad-injection overlay (virtual DualShock 2) — idempotent.
bash "$ROOT/scripts/apply-play-overlay.sh"

# Prefer arm64 Homebrew (Apple Silicon). Fall back to PATH cmake/ninja.
if [[ -x /opt/homebrew/bin/brew ]]; then
  eval "$(/opt/homebrew/bin/brew shellenv)"
fi

command -v cmake >/dev/null || { echo "error: cmake not found (brew install cmake)" >&2; exit 1; }
command -v ninja >/dev/null || { echo "error: ninja not found (brew install ninja)" >&2; exit 1; }

QT_PREFIX="${QT_PREFIX:-}"
if [[ -z "$QT_PREFIX" ]]; then
  if [[ -d /opt/homebrew/opt/qtbase ]]; then
    QT_PREFIX="/opt/homebrew/opt/qtbase"
  elif command -v brew >/dev/null; then
    QT_PREFIX="$(brew --prefix qtbase 2>/dev/null || brew --prefix qt 2>/dev/null || true)"
  fi
fi
if [[ -z "${QT_PREFIX}" || ! -d "$QT_PREFIX" ]]; then
  echo "error: Qt 6 not found. Install with: arch -arm64 brew install qt" >&2
  exit 1
fi

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

# QuartzCore: upstream only links it when USE_GSH_VULKAN=ON, but
# Source/ui_qt/macos/LayerFromView.mm always references CAMetalLayer.
cmake "$PLAY_SRC" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DUSE_QT=ON \
  -DBUILD_PSFPLAYER=OFF \
  -DBUILD_TESTS=OFF \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 \
  -DCMAKE_PREFIX_PATH="${QT_PREFIX};/opt/homebrew/opt/qt;/opt/homebrew" \
  -DCMAKE_EXE_LINKER_FLAGS="-framework QuartzCore"

cmake --build . --target Play -j "$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

APP="$BUILD_DIR/Source/ui_qt/Play.app"
echo
echo "Built: $APP"
echo "Smoke:  $APP/Contents/MacOS/Play --help"
echo "Boot:   $APP/Contents/MacOS/Play --disc \"$ROOT/local/iso/pes-2009.iso\""
