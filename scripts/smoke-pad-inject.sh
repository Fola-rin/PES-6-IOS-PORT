#!/usr/bin/env bash
# Smoke-check that the built Play! binary exposes PES pad injection.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PLAY="$ROOT/vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play"

if [[ ! -x "$PLAY" ]]; then
  echo "error: Play binary missing. Run: bash scripts/build-play-macos.sh" >&2
  exit 1
fi

help_out="$("$PLAY" --help 2>&1 || true)"
if ! grep -q 'pes-pad-inject' <<<"$help_out"; then
  echo "error: --pes-pad-inject missing from --help (overlay not applied?)" >&2
  exit 1
fi

# Avoid `nm | grep -q` under pipefail: early grep exit SIGPIPEs nm.
if ! nm "$PLAY" 2>/dev/null | grep 'CPesPadInjection' >/dev/null; then
  echo "error: CPesPadInjection symbols not found in Play binary" >&2
  exit 1
fi

if ! grep -q 'pes-pad-profile' <<<"$help_out"; then
  echo "error: --pes-pad-profile missing from --help (overlay not applied?)" >&2
  exit 1
fi

# Avoid `nm | grep -q` under pipefail: early grep exit SIGPIPEs nm.
if ! nm "$PLAY" 2>/dev/null | grep 'EnsureActionVizLabel' >/dev/null; then
  echo "error: EnsureActionVizLabel symbol not found (contextual actions missing?)" >&2
  exit 1
fi

echo "OK: --pes-pad-inject / --pes-pad-profile present; injection + action viz linked."
echo "Verify hardcoded:"
echo "  PES_PAD_INJECT=hardcoded \"$PLAY\" --pes-pad-inject hardcoded --disc \"\$HOME/Documents/PES2009EU.iso\""
echo "Verify stick + contextual actions:"
echo "  PES_PAD_INJECT=pointer \"$PLAY\" --pes-pad-inject pointer --disc \"\$HOME/Documents/PES2009EU.iso\""
echo "Verify BaL profile:"
echo "  PES_PAD_INJECT=pointer PES_PAD_PROFILE=bal \"$PLAY\" --pes-pad-inject pointer --pes-pad-profile bal --disc \"\$HOME/Documents/PES2009EU.iso\""
echo "Expect: '[PES] pad-inject:… | match|bal / attack|defend … act:…'; F5 context, F6 profile."
