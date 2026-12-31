#!/usr/bin/env bash
# Build Play! (vendor/Play-) for iOS device with PES touch → DualShock overlay.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PLAY_SRC="$ROOT/vendor/Play-"
BUILD_DIR="$PLAY_SRC/build_cmake/build/ios-xcode"
TEAM_ID="${DEVELOPMENT_TEAM:-A5J93JVGZG}"
BUNDLE_ID="${PES_IOS_BUNDLE_ID:-com.afolarin.pes6play}"
SIGN_IDENTITY="${CODE_SIGN_IDENTITY:-Apple Development}"

if [[ ! -f "$PLAY_SRC/CMakeLists.txt" ]]; then
  echo "error: Play! missing. Run: bash scripts/fetch-play.sh" >&2
  exit 1
fi

command -v cmake >/dev/null || { echo "error: cmake not found (brew install cmake)" >&2; exit 1; }
command -v xcodebuild >/dev/null || { echo "error: xcodebuild not found (install Xcode)" >&2; exit 1; }

# Pad-injection + iOS touch overlay — idempotent.
bash "$ROOT/scripts/apply-play-overlay.sh"

# Upstream ios.cmake pins 12.2; Xcode 27+ only allows 15.0–27.0.x.
IOS_TOOLCHAIN="$PLAY_SRC/deps/Dependencies/cmake-ios/ios.cmake"
if [[ -f "$IOS_TOOLCHAIN" ]] && grep -q 'IPHONEOS_DEPLOYMENT_TARGET 12.2' "$IOS_TOOLCHAIN"; then
  sed -i '' 's/set(IPHONEOS_DEPLOYMENT_TARGET 12.2)/set(IPHONEOS_DEPLOYMENT_TARGET 15.0)/' "$IOS_TOOLCHAIN"
  echo "Bumped IPHONEOS_DEPLOYMENT_TARGET → 15.0 in cmake-ios toolchain"
fi

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

# OpenGL path by default (no Vulkan SDK required). Set VULKAN_SDK + CMAKE_PREFIX_PATH to enable.
CMAKE_ARGS=(
  -G Xcode
  -DCMAKE_TOOLCHAIN_FILE="$IOS_TOOLCHAIN"
  -DTARGET_IOS=ON
  -DBUILD_PSFPLAYER=OFF
  -DBUILD_TESTS=OFF
  -DBUILD_LIBRETRO_CORE=OFF
  -DIPHONEOS_DEPLOYMENT_TARGET=15.0
)

if [[ -n "${VULKAN_SDK:-}" && -d "${VULKAN_SDK}" ]]; then
  CMAKE_ARGS+=(-DCMAKE_PREFIX_PATH="$VULKAN_SDK")
  echo "Vulkan SDK: $VULKAN_SDK"
else
  echo "Building without Vulkan (OpenGL ES). Optional: export VULKAN_SDK=…"
fi

cmake "$PLAY_SRC" "${CMAKE_ARGS[@]}"

ENTITLEMENTS="$PLAY_SRC/Source/ui_ios/PesPad.entitlements"
# PES_IOS_SIGN=0 → compile only (no Apple ID / provisioning needed).
# Default: Automatic signing with personal team (needs Xcode → Settings → Accounts).
PES_IOS_SIGN="${PES_IOS_SIGN:-1}"

if [[ "$PES_IOS_SIGN" == "0" ]]; then
  echo "Building unsigned (PES_IOS_SIGN=0). Open the Xcode project to sign + Run on device."
  xcodebuild \
    -project Play.xcodeproj \
    -scheme Play \
    -configuration Release \
    -sdk iphoneos \
    -destination 'generic/platform=iOS' \
    CODE_SIGNING_ALLOWED=NO \
    CODE_SIGNING_REQUIRED=NO \
    CODE_SIGN_IDENTITY="" \
    PRODUCT_BUNDLE_IDENTIFIER="$BUNDLE_ID" \
    build
else
  # Personal-team Automatic signing (creates/refreshes a free provisioning profile).
  set +e
  xcodebuild \
    -project Play.xcodeproj \
    -scheme Play \
    -configuration Release \
    -sdk iphoneos \
    -destination 'generic/platform=iOS' \
    -allowProvisioningUpdates \
    DEVELOPMENT_TEAM="$TEAM_ID" \
    CODE_SIGN_STYLE=Automatic \
    CODE_SIGN_IDENTITY="$SIGN_IDENTITY" \
    CODE_SIGNING_ALLOWED=YES \
    CODE_SIGNING_REQUIRED=YES \
    PRODUCT_BUNDLE_IDENTIFIER="$BUNDLE_ID" \
    CODE_SIGN_ENTITLEMENTS="$ENTITLEMENTS" \
    build
  SIGN_STATUS=$?
  set -e
  if [[ $SIGN_STATUS -ne 0 ]]; then
    echo
    echo "Signed build failed (usually: Apple ID not logged into this Xcode)."
    echo "Retrying unsigned compile so the binary is still produced…"
    xcodebuild \
      -project Play.xcodeproj \
      -scheme Play \
      -configuration Release \
      -sdk iphoneos \
      -destination 'generic/platform=iOS' \
      CODE_SIGNING_ALLOWED=NO \
      CODE_SIGNING_REQUIRED=NO \
      CODE_SIGN_IDENTITY="" \
      PRODUCT_BUNDLE_IDENTIFIER="$BUNDLE_ID" \
      build
    echo
    echo "Unsigned Play.app is ready. Finish signing in Xcode (one-time):"
    echo "  open \"$BUILD_DIR/Play.xcodeproj\""
    echo "  Signing & Capabilities → Team = your Apple ID → Product → Run on iPhone"
  fi
fi

APP="$(find "$BUILD_DIR" -path '*/Release-iphoneos/Play.app' -print -quit)"
if [[ -z "$APP" || ! -d "$APP" ]]; then
  echo "error: Play.app not found under $BUILD_DIR" >&2
  exit 1
fi

echo
echo "Built: $APP"
echo "Bundle: $BUNDLE_ID"
echo "Team:   $TEAM_ID"
echo
echo "Next:"
echo "  1) Plug in iPhone, trust this Mac, enable Developer Mode if prompted"
echo "  2) Prefer Xcode Run for JIT:"
echo "       open \"$BUILD_DIR/Play.xcodeproj\""
echo "  3) Or after a signed build: bash scripts/install-play-ios.sh"
echo "  See SETUP.md (iOS section) for SideStore / ISO / JIT notes."
