#!/usr/bin/env bash
# Copy PES pad-injection overlay into vendor/Play- (pinned checkout).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PLAY_SRC="$ROOT/vendor/Play-"
OVERLAY="$ROOT/play-overlay/files"
PIN_FILE="$ROOT/scripts/play-pin.txt"
MARKER="$PLAY_SRC/.pes-pad-overlay-applied"

if [[ ! -f "$PLAY_SRC/CMakeLists.txt" ]]; then
  echo "error: Play! missing. Run: bash scripts/fetch-play.sh" >&2
  exit 1
fi

PIN="$(tr -d '[:space:]' < "$PIN_FILE")"
HEAD="$(cd "$PLAY_SRC" && git rev-parse HEAD)"
if [[ "$HEAD" != "$PIN" ]]; then
  echo "warning: Play! HEAD $HEAD != pin $PIN — overlay may not apply cleanly" >&2
fi

copy_file() {
  local rel="$1"
  local src="$OVERLAY/$rel"
  local dst="$PLAY_SRC/$rel"
  mkdir -p "$(dirname "$dst")"
  cp "$src" "$dst"
  echo "  overlay: $rel"
}

echo "Applying PES Play! overlay → $PLAY_SRC"

# New / replaced sources
copy_file "Source/input/PesPadInjection.h"
copy_file "Source/input/PesPadInjection.cpp"
copy_file "Source/input/PH_GenericInput.cpp"
copy_file "Source/ui_qt/PesPadMacBridge.h"
copy_file "Source/ui_qt/PesPadMacBridge.cpp"

# --- CMake: core input ---
CMAKE_CORE="$PLAY_SRC/Source/CMakeLists.txt"
if ! grep -q "PesPadInjection.cpp" "$CMAKE_CORE"; then
  python3 - <<'PY' "$CMAKE_CORE"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()
needle = "\tinput/PH_GenericInput.h\n"
insert = needle + "\tinput/PesPadInjection.cpp\n\tinput/PesPadInjection.h\n"
if needle not in text:
    raise SystemExit("error: could not find PH_GenericInput.h in Source/CMakeLists.txt")
if "PesPadInjection.cpp" not in text:
    path.write_text(text.replace(needle, insert, 1))
print("  patched: Source/CMakeLists.txt")
PY
else
  echo "  skip: Source/CMakeLists.txt already lists PesPadInjection"
fi

# --- CMake: ui_qt ---
CMAKE_QT="$PLAY_SRC/Source/ui_qt/CMakeLists.txt"
if ! grep -q "PesPadMacBridge.cpp" "$CMAKE_QT"; then
  python3 - <<'PY' "$CMAKE_QT"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()
needle = "\tInputProviderQtMouse.h\n"
insert = needle + "\tPesPadMacBridge.cpp\n\tPesPadMacBridge.h\n"
if needle not in text:
    raise SystemExit("error: could not find InputProviderQtMouse.h in ui_qt/CMakeLists.txt")
if "PesPadMacBridge.cpp" not in text:
    path.write_text(text.replace(needle, insert, 1))
print("  patched: Source/ui_qt/CMakeLists.txt")
PY
else
  echo "  skip: Source/ui_qt/CMakeLists.txt already lists PesPadMacBridge"
fi

# --- mainwindow.cpp hooks ---
python3 - <<'PY' "$PLAY_SRC/Source/ui_qt/mainwindow.cpp"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()
changed = False

include = '#include "PesPadMacBridge.h"\n'
if include not in text:
    anchor = '#include "input/PH_GenericInput.h"\n'
    if anchor not in text:
        raise SystemExit("error: missing PH_GenericInput include in mainwindow.cpp")
    text = text.replace(anchor, anchor + include, 1)
    changed = True

key_press_hook = """void MainWindow::keyPressEvent(QKeyEvent* event)
{
\tif(PesPadMacBridge::HandleKeyPress(event))
\t{
\t\treturn;
\t}
\tif((event->key() != Qt::Key_Escape) && m_qtKeyInputProvider)
"""
if "PesPadMacBridge::HandleKeyPress" not in text:
    old = """void MainWindow::keyPressEvent(QKeyEvent* event)
{
\tif((event->key() != Qt::Key_Escape) && m_qtKeyInputProvider)
"""
    if old not in text:
        raise SystemExit("error: could not patch keyPressEvent")
    text = text.replace(old, key_press_hook, 1)
    changed = True

key_release_hook = """void MainWindow::keyReleaseEvent(QKeyEvent* event)
{
\tif(PesPadMacBridge::HandleKeyRelease(event))
\t{
\t\treturn;
\t}
\tif(event->key() == Qt::Key_Escape)
"""
if "PesPadMacBridge::HandleKeyRelease" not in text:
    old = """void MainWindow::keyReleaseEvent(QKeyEvent* event)
{
\tif(event->key() == Qt::Key_Escape)
"""
    if old not in text:
        raise SystemExit("error: could not patch keyReleaseEvent")
    text = text.replace(old, key_release_hook, 1)
    changed = True

mouse_move_hook = """void MainWindow::outputWindow_mouseMoveEvent(QMouseEvent* ev)
{
\tif(PesPadMacBridge::HandleMouseMove(ev))
\t{
\t\treturn;
\t}
\tif(m_virtualMachine->HasGunListener())
"""
if "PesPadMacBridge::HandleMouseMove" not in text:
    old = """void MainWindow::outputWindow_mouseMoveEvent(QMouseEvent* ev)
{
\tif(m_virtualMachine->HasGunListener())
"""
    if old not in text:
        raise SystemExit("error: could not patch mouseMoveEvent")
    text = text.replace(old, mouse_move_hook, 1)
    changed = True

mouse_press_hook = """void MainWindow::outputWindow_mousePressEvent(QMouseEvent* ev)
{
\tqreal padViewportWidth = m_outputwindow ? m_outputwindow->width() : 0;
\tif(PesPadMacBridge::HandleMousePress(ev, padViewportWidth))
\t{
\t\treturn;
\t}
\tm_qtMouseInputProvider->OnMousePress(ev->button());
"""
if "PesPadMacBridge::HandleMousePress" not in text:
    old = """void MainWindow::outputWindow_mousePressEvent(QMouseEvent* ev)
{
\tm_qtMouseInputProvider->OnMousePress(ev->button());
"""
    if old not in text:
        raise SystemExit("error: could not patch mousePressEvent")
    text = text.replace(old, mouse_press_hook, 1)
    changed = True

mouse_release_hook = """void MainWindow::outputWindow_mouseReleaseEvent(QMouseEvent* ev)
{
\tif(PesPadMacBridge::HandleMouseRelease(ev))
\t{
\t\treturn;
\t}
\tm_qtMouseInputProvider->OnMouseRelease(ev->button());
"""
if "PesPadMacBridge::HandleMouseRelease" not in text:
    old = """void MainWindow::outputWindow_mouseReleaseEvent(QMouseEvent* ev)
{
\tm_qtMouseInputProvider->OnMouseRelease(ev->button());
"""
    if old not in text:
        raise SystemExit("error: could not patch mouseReleaseEvent")
    text = text.replace(old, mouse_release_hook, 1)
    changed = True

if "CPesPadInjection::GetInstance().GetMode() == CPesPadInjection::Mode::Pointer" not in text:
    if '#include "input/PesPadInjection.h"\n' not in text:
        text = text.replace('#include "PesPadMacBridge.h"\n', '#include "PesPadMacBridge.h"\n#include "input/PesPadInjection.h"\n', 1)
        changed = True
    old = """void MainWindow::outputWindow_doubleClickEvent(QMouseEvent* ev)
{
\tif((!m_virtualMachine->HasGunListener() && !m_virtualMachine->HasTouchListener()) && (ev->button() == Qt::LeftButton))
"""
    new = """void MainWindow::outputWindow_doubleClickEvent(QMouseEvent* ev)
{
\tif(CPesPadInjection::GetInstance().GetMode() == CPesPadInjection::Mode::Pointer)
\t{
\t\treturn;
\t}
\tif((!m_virtualMachine->HasGunListener() && !m_virtualMachine->HasTouchListener()) && (ev->button() == Qt::LeftButton))
"""
    if old not in text:
        raise SystemExit("error: could not patch doubleClickEvent")
    text = text.replace(old, new, 1)
    changed = True

# Status HUD in updateStats
if "PesPadMacBridge::HudText" not in text:
    if '#include "input/PesPadInjection.h"\n' not in text:
        text = text.replace('#include "PesPadMacBridge.h"\n', '#include "PesPadMacBridge.h"\n#include "input/PesPadInjection.h"\n', 1)
        changed = True
    anchor = "\tm_fpsLabel->setText(QString(\"%1%2 f/s, %3 dc/f\").arg(frames).arg(unlockedFps ? \" (U)\" : \"\").arg(dcpf));\n"
    if anchor not in text:
        raise SystemExit("error: could not find fps label update")
    insert = anchor + "\tif(m_msgLabel && CPesPadInjection::GetInstance().IsActive())\n\t{\n\t\tm_msgLabel->setText(PesPadMacBridge::HudText());\n\t}\n"
    text = text.replace(anchor, insert, 1)
    changed = True

if changed:
    path.write_text(text)
    print("  patched: Source/ui_qt/mainwindow.cpp")
else:
    print("  skip: Source/ui_qt/mainwindow.cpp already patched")
PY

# --- main.cpp CLI ---
python3 - <<'PY' "$PLAY_SRC/Source/ui_qt/main.cpp"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()
changed = False

if '#include "PesPadMacBridge.h"' not in text:
    text = text.replace('#include "mainwindow.h"\n', '#include "mainwindow.h"\n#include "PesPadMacBridge.h"\n', 1)
    changed = True

if 'pes-pad-inject' not in text:
    anchor = '\tQCommandLineOption disc_image_option("disc", "Boot any supported disc image", "disc_image");\n\tparser.addOption(disc_image_option);\n'
    insert = anchor + '\n\tQCommandLineOption pes_pad_inject_option("pes-pad-inject", "PES virtual pad: off|hardcoded|pointer", "mode");\n\tparser.addOption(pes_pad_inject_option);\n'
    if anchor not in text:
        raise SystemExit("error: could not find disc option in main.cpp")
    text = text.replace(anchor, insert, 1)
    changed = True

if 'PesPadMacBridge::BootstrapFromEnvironment' not in text:
    anchor = '\tparser.process(a);\n\n\tMainWindow w;\n'
    insert = (
        '\tparser.process(a);\n\n'
        '\tPesPadMacBridge::BootstrapFromEnvironment();\n'
        '\tif(parser.isSet(pes_pad_inject_option))\n'
        '\t{\n'
        '\t\tPesPadMacBridge::ApplyCliMode(parser.value(pes_pad_inject_option));\n'
        '\t}\n\n'
        '\tMainWindow w;\n'
    )
    if anchor not in text:
        raise SystemExit("error: could not find parser.process in main.cpp")
    text = text.replace(anchor, insert, 1)
    changed = True

if changed:
    path.write_text(text)
    print("  patched: Source/ui_qt/main.cpp")
else:
    print("  skip: Source/ui_qt/main.cpp already patched")
PY

echo "$PIN" > "$MARKER"
echo "PES Play! overlay applied."
