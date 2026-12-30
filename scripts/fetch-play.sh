#!/usr/bin/env bash
# Clone / update Play! into vendor/Play- at the pinned commit.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PIN_FILE="$ROOT/scripts/play-pin.txt"
DEST="$ROOT/vendor/Play-"
URL="https://github.com/jpd002/Play-.git"
PIN="$(tr -d '[:space:]' < "$PIN_FILE")"

if [[ ! -d "$DEST/.git" ]]; then
  git clone --recurse-submodules "$URL" "$DEST"
fi
cd "$DEST"
git fetch origin
git checkout --detach "$PIN"
git submodule update --init --recursive
echo "Play! ready at $DEST @ $(git rev-parse --short HEAD)"
