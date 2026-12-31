#!/usr/bin/env bash
# Install the Release-iphoneos Play.app onto a connected iPhone (dev signing).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT/vendor/Play-/build_cmake/build/ios-xcode"
APP="$(find "$BUILD_DIR" -path '*/Release-iphoneos/Play.app' -print -quit 2>/dev/null || true)"

if [[ -z "${APP:-}" || ! -d "$APP" ]]; then
  echo "error: Play.app missing. Run: bash scripts/build-play-ios.sh" >&2
  exit 1
fi

if ! command -v xcrun >/dev/null; then
  echo "error: xcrun not found" >&2
  exit 1
fi

DEVICE_ID="${IOS_DEVICE_ID:-}"
if [[ -z "$DEVICE_ID" ]]; then
  # Prefer first connected physical device from devicectl / instruments.
  if xcrun devicectl list devices 2>/dev/null | grep -qi iphone; then
    DEVICE_ID="$(xcrun devicectl list devices 2>/dev/null | awk '/iPhone/ && /available/ {print $NF; exit}')"
  fi
fi

echo "Installing: $APP"
if command -v ios-deploy >/dev/null 2>&1; then
  ios-deploy --bundle "$APP" ${DEVICE_ID:+--id "$DEVICE_ID"}
elif xcrun devicectl device install app --help >/dev/null 2>&1; then
  if [[ -z "$DEVICE_ID" ]]; then
    echo "Connected devices:"
    xcrun devicectl list devices || true
    echo
    echo "Set IOS_DEVICE_ID to your device UDID, then re-run." >&2
    echo "Or open Xcode → Window → Devices and drag Play.app onto the phone." >&2
    exit 1
  fi
  xcrun devicectl device install app --device "$DEVICE_ID" "$APP"
else
  echo "No ios-deploy / devicectl install helper found."
  echo "Open Xcode and Run on device for the best JIT path:"
  echo "  open \"$BUILD_DIR/Play.xcodeproj\""
  echo "Or drag $APP onto the device in Window → Devices and Simulators."
  exit 1
fi

echo
echo "Installed. Trust the developer cert on the phone if prompted"
echo "(Settings → General → VPN & Device Management)."
echo "JIT: launch from Xcode (Debug → Attach/Run) or enable AltServer JIT in Play! Settings."
echo "ISO: Files app → On My iPhone → Play!  (see SETUP.md)."
