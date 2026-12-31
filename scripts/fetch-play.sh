#!/usr/bin/env bash
# Clone / update Play! into vendor/Play- at the pinned commit.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PIN_FILE="$ROOT/scripts/play-pin.txt"
DEST="$ROOT/vendor/Play-"
URL="https://github.com/jpd002/Play-.git"
PIN="$(tr -d '[:space:]' < "$PIN_FILE")"

if [[ -z "$PIN" ]]; then
  echo "error: empty pin in $PIN_FILE" >&2
  exit 1
fi

# .git may be a directory (normal clone) or a file (worktree / old submodule gitdir).
if [[ ! -e "$DEST/.git" ]]; then
  if [[ -e "$DEST" ]]; then
    echo "error: $DEST exists but is not a git checkout; remove it and re-run" >&2
    exit 1
  fi
  git clone --recurse-submodules "$URL" "$DEST"
fi
cd "$DEST"
git fetch origin
git checkout --detach "$PIN"
git submodule update --init --recursive
echo "Play! ready at $DEST @ $(git rev-parse --short HEAD)"
echo "Note: pad overlay is applied by scripts/build-play-macos.sh (or scripts/apply-play-overlay.sh)."
