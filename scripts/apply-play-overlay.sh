#!/usr/bin/env bash
# Copy PES pad-injection overlay into vendor/Play- (pinned checkout).
# Re-checks out patched upstream files each run so patches stay deterministic.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PLAY_SRC="$ROOT/vendor/Play-"
OVERLAY="$ROOT/play-overlay/files"
PIN_FILE="$ROOT/scripts/play-pin.txt"
MARKER="$PLAY_SRC/.pes-pad-overlay-applied"
OVERLAY_VERSION="ios-touch-sideload-v1"

if [[ ! -f "$PLAY_SRC/CMakeLists.txt" ]]; then
  echo "error: Play! missing. Run: bash scripts/fetch-play.sh" >&2
  exit 1
fi

PIN="$(tr -d '[:space:]' < "$PIN_FILE")"
HEAD="$(cd "$PLAY_SRC" && git rev-parse HEAD)"
if [[ "$HEAD" != "$PIN" ]]; then
  echo "warning: Play! HEAD $HEAD != pin $PIN — overlay may not apply cleanly" >&2
fi

echo "Applying PES Play! overlay ($OVERLAY_VERSION) → $PLAY_SRC"

# Fresh upstream baselines for files we patch (keeps re-apply idempotent).
(
  cd "$PLAY_SRC"
  git checkout --quiet -- \
    Source/CMakeLists.txt \
    Source/PH_Generic.cpp \
    Source/ui_qt/CMakeLists.txt \
    Source/ui_qt/mainwindow.cpp \
    Source/ui_qt/mainwindow.h \
    Source/ui_qt/main.cpp \
    Source/ui_ios/CMakeLists.txt \
    Source/ui_ios/EmulatorViewController.mm \
    Source/ui_ios/AppDelegate.mm \
    Source/input/PH_GenericInput.cpp \
    2>/dev/null || true
)

copy_file() {
  local rel="$1"
  local src="$OVERLAY/$rel"
  local dst="$PLAY_SRC/$rel"
  mkdir -p "$(dirname "$dst")"
  cp "$src" "$dst"
  echo "  overlay: $rel"
}

copy_file "Source/input/PesPadInjection.h"
copy_file "Source/input/PesPadInjection.cpp"
copy_file "Source/input/PesPadTouchModel.h"
copy_file "Source/input/PesPadTouchModel.cpp"
copy_file "Source/input/PH_GenericInput.cpp"
copy_file "Source/PH_Generic.cpp"
copy_file "Source/ui_qt/PesPadMacBridge.h"
copy_file "Source/ui_qt/PesPadMacBridge.cpp"
copy_file "Source/ui_ios/PesPadIOSBridge.h"
copy_file "Source/ui_ios/PesPadIOSBridge.mm"
copy_file "Source/ui_ios/PesPad.entitlements"

# --- CMake: core input ---
python3 - <<'PY' "$PLAY_SRC/Source/CMakeLists.txt"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()
needle = "\tinput/PH_GenericInput.h\n"
insert = needle + "\tinput/PesPadInjection.cpp\n\tinput/PesPadInjection.h\n\tinput/PesPadTouchModel.cpp\n\tinput/PesPadTouchModel.h\n"
if "PesPadInjection.cpp" not in text:
    if needle not in text:
        raise SystemExit("error: could not find PH_GenericInput.h in Source/CMakeLists.txt")
    text = text.replace(needle, insert, 1)
elif "PesPadTouchModel.cpp" not in text:
    needle2 = "\tinput/PesPadInjection.h\n"
    if needle2 not in text:
        raise SystemExit("error: PesPadInjection present but unexpected in Source/CMakeLists.txt")
    text = text.replace(needle2, needle2 + "\tinput/PesPadTouchModel.cpp\n\tinput/PesPadTouchModel.h\n", 1)
path.write_text(text)
print("  patched: Source/CMakeLists.txt")
PY

# --- CMake: ui_qt ---
python3 - <<'PY' "$PLAY_SRC/Source/ui_qt/CMakeLists.txt"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()
needle = "\tInputProviderQtMouse.h\n"
insert = needle + "\tPesPadMacBridge.cpp\n\tPesPadMacBridge.h\n"
if "PesPadMacBridge.cpp" not in text:
    if needle not in text:
        raise SystemExit("error: could not find InputProviderQtMouse.h in ui_qt/CMakeLists.txt")
    path.write_text(text.replace(needle, insert, 1))
print("  patched: Source/ui_qt/CMakeLists.txt")
PY

# --- mainwindow.h: pad HUD label ---
python3 - <<'PY' "$PLAY_SRC/Source/ui_qt/mainwindow.h"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()
changed = False
if "m_padInjectLabel" not in text:
    needle = "\tQLabel* m_fpsLabel = nullptr;\n"
    if needle not in text:
        raise SystemExit("error: could not find m_fpsLabel in mainwindow.h")
    text = text.replace(
        needle,
        needle + "\tQLabel* m_padInjectLabel = nullptr;\n\tQLabel* m_padStickLabel = nullptr;\n\tQLabel* m_padActionLabel = nullptr;\n",
        1,
    )
    changed = True
else:
    if "m_padStickLabel" not in text:
        needle = "\tQLabel* m_padInjectLabel = nullptr;\n"
        if needle not in text:
            raise SystemExit("error: m_padInjectLabel present but unexpected in mainwindow.h")
        text = text.replace(needle, needle + "\tQLabel* m_padStickLabel = nullptr;\n", 1)
        changed = True
    if "m_padActionLabel" not in text:
        needle = "\tQLabel* m_padStickLabel = nullptr;\n"
        if needle not in text:
            raise SystemExit("error: m_padStickLabel missing when adding m_padActionLabel")
        text = text.replace(needle, needle + "\tQLabel* m_padActionLabel = nullptr;\n", 1)
        changed = True
if changed:
    path.write_text(text)
    print("  patched: Source/ui_qt/mainwindow.h")
else:
    print("  skip: Source/ui_qt/mainwindow.h")
PY

# --- mainwindow.cpp hooks ---
python3 - <<'PY' "$PLAY_SRC/Source/ui_qt/mainwindow.cpp"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()

# Includes
if '#include "PesPadMacBridge.h"' not in text:
    anchor = '#include "input/PH_GenericInput.h"\n'
    if anchor not in text:
        raise SystemExit("error: missing PH_GenericInput include")
    text = text.replace(anchor, anchor + '#include "PesPadMacBridge.h"\n#include "input/PesPadInjection.h"\n', 1)

# ApplicationShortcut action (works in fullscreen; Ctrl+Shift+I reliable on Mac)
if "pesPadCycleAction" not in text:
    anchor = "\t//Add actions to window to make sure they can be activated with shortcuts in fullscreen mode.\n\taddAction(ui->actionPause_Resume);\n\taddAction(ui->actionToggleFullscreen);\n"
    insert = anchor + """
\t{
\t\tauto* pesPadCycleAction = new QAction(tr("Cycle PES Pad Inject"), this);
\t\tpesPadCycleAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
\t\tpesPadCycleAction->setShortcutContext(Qt::ApplicationShortcut);
\t\tconnect(pesPadCycleAction, &QAction::triggered, this, [this]() {
\t\t\tPesPadMacBridge::CycleMode();
\t\t\tPesPadMacBridge::AnnounceMode(this, m_msgLabel, m_padInjectLabel);
\t\t});
\t\taddAction(pesPadCycleAction);
\t\tauto* pesPadProfileAction = new QAction(tr("Cycle PES Pad Profile"), this);
\t\tpesPadProfileAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P));
\t\tpesPadProfileAction->setShortcutContext(Qt::ApplicationShortcut);
\t\tconnect(pesPadProfileAction, &QAction::triggered, this, [this]() {
\t\t\tPesPadMacBridge::CycleProfile();
\t\t\tPesPadMacBridge::AnnounceMode(this, m_msgLabel, m_padInjectLabel);
\t\t});
\t\taddAction(pesPadProfileAction);
\t\tauto* pesPadContextAction = new QAction(tr("Cycle PES Pad Context"), this);
\t\tpesPadContextAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));
\t\tpesPadContextAction->setShortcutContext(Qt::ApplicationShortcut);
\t\tconnect(pesPadContextAction, &QAction::triggered, this, [this]() {
\t\t\tPesPadMacBridge::CycleActionContext();
\t\t\tPesPadMacBridge::AnnounceMode(this, m_msgLabel, m_padInjectLabel);
\t\t});
\t\taddAction(pesPadContextAction);
\t\tif(ui->menuEdit)
\t\t{
\t\t\tui->menuEdit->addSeparator();
\t\t\tui->menuEdit->addAction(pesPadCycleAction);
\t\t\tui->menuEdit->addAction(pesPadProfileAction);
\t\t\tui->menuEdit->addAction(pesPadContextAction);
\t\t}
\t}
"""
    if anchor not in text:
        raise SystemExit("error: could not find fullscreen actions block")
    text = text.replace(anchor, insert, 1)
elif "pesPadProfileAction" not in text:
    needle = "\t\taddAction(pesPadCycleAction);\n"
    insert = """\t\taddAction(pesPadCycleAction);
\t\tauto* pesPadProfileAction = new QAction(tr("Cycle PES Pad Profile"), this);
\t\tpesPadProfileAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P));
\t\tpesPadProfileAction->setShortcutContext(Qt::ApplicationShortcut);
\t\tconnect(pesPadProfileAction, &QAction::triggered, this, [this]() {
\t\t\tPesPadMacBridge::CycleProfile();
\t\t\tPesPadMacBridge::AnnounceMode(this, m_msgLabel, m_padInjectLabel);
\t\t});
\t\taddAction(pesPadProfileAction);
\t\tauto* pesPadContextAction = new QAction(tr("Cycle PES Pad Context"), this);
\t\tpesPadContextAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));
\t\tpesPadContextAction->setShortcutContext(Qt::ApplicationShortcut);
\t\tconnect(pesPadContextAction, &QAction::triggered, this, [this]() {
\t\t\tPesPadMacBridge::CycleActionContext();
\t\t\tPesPadMacBridge::AnnounceMode(this, m_msgLabel, m_padInjectLabel);
\t\t});
\t\taddAction(pesPadContextAction);
"""
    if needle not in text:
        raise SystemExit("error: could not upgrade pes pad profile/context actions")
    text = text.replace(needle, insert, 1)
    if "ui->menuEdit->addAction(pesPadProfileAction)" not in text:
        menu_needle = "\t\t\tui->menuEdit->addAction(pesPadCycleAction);\n"
        if menu_needle in text:
            text = text.replace(
                menu_needle,
                menu_needle
                + "\t\t\tui->menuEdit->addAction(pesPadProfileAction);\n"
                + "\t\t\tui->menuEdit->addAction(pesPadContextAction);\n",
                1,
            )

# key handlers
old_press = """void MainWindow::keyPressEvent(QKeyEvent* event)
{
\tif((event->key() != Qt::Key_Escape) && m_qtKeyInputProvider)
"""
new_press = """void MainWindow::keyPressEvent(QKeyEvent* event)
{
\tif(PesPadMacBridge::HandleKeyPress(event))
\t{
\t\tPesPadMacBridge::AnnounceMode(this, m_msgLabel, m_padInjectLabel);
\t\treturn;
\t}
\tif((event->key() != Qt::Key_Escape) && m_qtKeyInputProvider)
"""
if "PesPadMacBridge::HandleKeyPress" not in text:
    if old_press not in text:
        raise SystemExit("error: could not patch keyPressEvent")
    text = text.replace(old_press, new_press, 1)

old_release = """void MainWindow::keyReleaseEvent(QKeyEvent* event)
{
\tif(event->key() == Qt::Key_Escape)
"""
new_release = """void MainWindow::keyReleaseEvent(QKeyEvent* event)
{
\tif(PesPadMacBridge::HandleKeyRelease(event))
\t{
\t\treturn;
\t}
\tif(event->key() == Qt::Key_Escape)
"""
if "PesPadMacBridge::HandleKeyRelease" not in text:
    if old_release not in text:
        raise SystemExit("error: could not patch keyReleaseEvent")
    text = text.replace(old_release, new_release, 1)

# Status bar: dedicated pad label + stick/action chrome + startup announce
if "m_padInjectLabel = new QLabel" not in text:
    needle = "\tstatusBar()->addWidget(m_msgLabel, 1);\n\tstatusBar()->addWidget(m_fpsLabel);\n"
    insert = """\tstatusBar()->addWidget(m_msgLabel, 1);
\tm_padStickLabel = PesPadMacBridge::EnsureStickVizLabel(this);
\tstatusBar()->addWidget(m_padStickLabel);
\tm_padActionLabel = PesPadMacBridge::EnsureActionVizLabel(this);
\tstatusBar()->addWidget(m_padActionLabel);
\tm_padInjectLabel = new QLabel(PesPadMacBridge::HudText());
\tm_padInjectLabel->setAlignment(Qt::AlignLeft);
\tm_padInjectLabel->setMinimumWidth(560);
\tstatusBar()->addWidget(m_padInjectLabel);
\tstatusBar()->addWidget(m_fpsLabel);
\tPesPadMacBridge::AnnounceMode(this, m_msgLabel, m_padInjectLabel);
\tPesPadMacBridge::RefreshStickViz(m_padStickLabel);
\tPesPadMacBridge::RefreshActionViz(m_padActionLabel);
"""
    if needle not in text:
        raise SystemExit("error: could not find statusBar addWidget block")
    text = text.replace(needle, insert, 1)
elif "EnsureActionVizLabel" not in text:
    needle = "\tm_padStickLabel = PesPadMacBridge::EnsureStickVizLabel(this);\n\tstatusBar()->addWidget(m_padStickLabel);\n"
    insert = needle + "\tm_padActionLabel = PesPadMacBridge::EnsureActionVizLabel(this);\n\tstatusBar()->addWidget(m_padActionLabel);\n"
    if needle not in text:
        raise SystemExit("error: could not insert action viz label")
    text = text.replace(needle, insert, 1)

# updateStats: always refresh pad label + stick chrome (including off)
old_stats = """\tm_fpsLabel->setText(QString(\"%1%2 f/s, %3 dc/f\").arg(frames).arg(unlockedFps ? \" (U)\" : \"\").arg(dcpf));
"""
# after restore from git there is no inject block yet
if "m_padInjectLabel->setText(PesPadMacBridge::HudText())" not in text:
    if old_stats not in text:
        raise SystemExit("error: could not find fps label update")
    insert = old_stats + """\tif(m_padInjectLabel)
\t{
\t\tm_padInjectLabel->setText(PesPadMacBridge::HudText());
\t}
\tPesPadMacBridge::RefreshStickViz(m_padStickLabel);
\tPesPadMacBridge::RefreshActionViz(m_padActionLabel);
\tif(m_msgLabel && CPesPadInjection::GetInstance().IsActive())
\t{
\t\tm_msgLabel->setText(PesPadMacBridge::HudText());
\t}
"""
    text = text.replace(old_stats, insert, 1)
elif "RefreshActionViz(m_padActionLabel)" not in text:
    needle = "\tPesPadMacBridge::RefreshStickViz(m_padStickLabel);\n"
    if needle in text:
        text = text.replace(needle, needle + "\tPesPadMacBridge::RefreshActionViz(m_padActionLabel);\n", 1)

# Pointer mode: skip fullscreen double-click
if "Mode::Pointer" not in text:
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

# Mouse hooks
if "PesPadMacBridge::HandleMouseMove" not in text:
    old = """void MainWindow::outputWindow_mouseMoveEvent(QMouseEvent* ev)
{
\tif(m_virtualMachine->HasGunListener())
"""
    new = """void MainWindow::outputWindow_mouseMoveEvent(QMouseEvent* ev)
{
\tif(PesPadMacBridge::HandleMouseMove(ev))
\t{
\t\treturn;
\t}
\tif(m_virtualMachine->HasGunListener())
"""
    if old not in text:
        raise SystemExit("error: could not patch mouseMoveEvent")
    text = text.replace(old, new, 1)

if "PesPadMacBridge::HandleMousePress" not in text:
    old = """void MainWindow::outputWindow_mousePressEvent(QMouseEvent* ev)
{
\tm_qtMouseInputProvider->OnMousePress(ev->button());
"""
    new = """void MainWindow::outputWindow_mousePressEvent(QMouseEvent* ev)
{
\tqreal padViewportWidth = m_outputwindow ? m_outputwindow->width() : 0;
\tqreal padViewportHeight = m_outputwindow ? m_outputwindow->height() : 0;
\tif(PesPadMacBridge::HandleMousePress(ev, padViewportWidth, padViewportHeight))
\t{
\t\treturn;
\t}
\tm_qtMouseInputProvider->OnMousePress(ev->button());
"""
    if old not in text:
        raise SystemExit("error: could not patch mousePressEvent")
    text = text.replace(old, new, 1)
elif "padViewportHeight" not in text:
    old = """\tqreal padViewportWidth = m_outputwindow ? m_outputwindow->width() : 0;
\tif(PesPadMacBridge::HandleMousePress(ev, padViewportWidth))
"""
    new = """\tqreal padViewportWidth = m_outputwindow ? m_outputwindow->width() : 0;
\tqreal padViewportHeight = m_outputwindow ? m_outputwindow->height() : 0;
\tif(PesPadMacBridge::HandleMousePress(ev, padViewportWidth, padViewportHeight))
"""
    if old not in text:
        raise SystemExit("error: could not upgrade mousePressEvent height arg")
    text = text.replace(old, new, 1)

if "PesPadMacBridge::HandleMouseRelease" not in text:
    old = """void MainWindow::outputWindow_mouseReleaseEvent(QMouseEvent* ev)
{
\tm_qtMouseInputProvider->OnMouseRelease(ev->button());
"""
    new = """void MainWindow::outputWindow_mouseReleaseEvent(QMouseEvent* ev)
{
\tif(PesPadMacBridge::HandleMouseRelease(ev))
\t{
\t\treturn;
\t}
\tm_qtMouseInputProvider->OnMouseRelease(ev->button());
"""
    if old not in text:
        raise SystemExit("error: could not patch mouseReleaseEvent")
    text = text.replace(old, new, 1)

# After boot retitles the window, re-announce so pad status stays visible in the title.
old_exec = """\tauto titleString = QString("Play! - [ %1 ] - %2").arg(m_virtualMachine->m_ee->m_os->GetExecutableName(), QString(PLAY_VERSION));
\tsetWindowTitle(titleString);
\tui->bootablesView->AsyncResetModel(true);
"""
new_exec = """\tauto titleString = QString("Play! - [ %1 ] - %2").arg(m_virtualMachine->m_ee->m_os->GetExecutableName(), QString(PLAY_VERSION));
\tsetWindowTitle(titleString);
\tPesPadMacBridge::AnnounceMode(this, m_msgLabel, m_padInjectLabel);
\tui->bootablesView->AsyncResetModel(true);
"""
if new_exec not in text:
    if old_exec not in text:
        raise SystemExit("error: could not patch HandleOnExecutableChange title block")
    text = text.replace(old_exec, new_exec, 1)

# Need QAction include if not present
if '#include <QAction>' not in text and 'QAction' in text:
    text = text.replace('#include <QShortcut>\n', '#include <QShortcut>\n#include <QAction>\n', 1)

path.write_text(text)
print("  patched: Source/ui_qt/mainwindow.cpp")
PY

# --- main.cpp CLI ---
python3 - <<'PY' "$PLAY_SRC/Source/ui_qt/main.cpp"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()

if '#include "PesPadMacBridge.h"' not in text:
    text = text.replace('#include "mainwindow.h"\n', '#include "mainwindow.h"\n#include "PesPadMacBridge.h"\n', 1)

if 'pes-pad-inject' not in text:
    anchor = '\tQCommandLineOption disc_image_option("disc", "Boot any supported disc image", "disc_image");\n\tparser.addOption(disc_image_option);\n'
    insert = anchor + '\n\tQCommandLineOption pes_pad_inject_option("pes-pad-inject", "PES virtual pad: off|hardcoded|pointer", "mode");\n\tparser.addOption(pes_pad_inject_option);\n\n\tQCommandLineOption pes_pad_profile_option("pes-pad-profile", "PES touch profile: match|bal", "profile");\n\tparser.addOption(pes_pad_profile_option);\n'
    if anchor not in text:
        raise SystemExit("error: could not find disc option in main.cpp")
    text = text.replace(anchor, insert, 1)
elif 'pes-pad-profile' not in text:
    anchor = '\tQCommandLineOption pes_pad_inject_option("pes-pad-inject", "PES virtual pad: off|hardcoded|pointer", "mode");\n\tparser.addOption(pes_pad_inject_option);\n'
    insert = anchor + '\n\tQCommandLineOption pes_pad_profile_option("pes-pad-profile", "PES touch profile: match|bal", "profile");\n\tparser.addOption(pes_pad_profile_option);\n'
    if anchor not in text:
        raise SystemExit("error: could not insert pes-pad-profile option")
    text = text.replace(anchor, insert, 1)

if 'PesPadMacBridge::BootstrapFromEnvironment' not in text:
    anchor = '\tparser.process(a);\n\n\tMainWindow w;\n'
    insert = (
        '\tparser.process(a);\n\n'
        '\tPesPadMacBridge::BootstrapFromEnvironment();\n'
        '\tif(parser.isSet(pes_pad_inject_option))\n'
        '\t{\n'
        '\t\tPesPadMacBridge::ApplyCliMode(parser.value(pes_pad_inject_option));\n'
        '\t}\n'
        '\tif(parser.isSet(pes_pad_profile_option))\n'
        '\t{\n'
        '\t\tPesPadMacBridge::ApplyCliProfile(parser.value(pes_pad_profile_option));\n'
        '\t}\n\n'
        '\tMainWindow w;\n'
    )
    if anchor not in text:
        raise SystemExit("error: could not find parser.process in main.cpp")
    text = text.replace(anchor, insert, 1)
elif 'ApplyCliProfile' not in text:
    anchor = (
        '\tif(parser.isSet(pes_pad_inject_option))\n'
        '\t{\n'
        '\t\tPesPadMacBridge::ApplyCliMode(parser.value(pes_pad_inject_option));\n'
        '\t}\n'
    )
    insert = anchor + (
        '\tif(parser.isSet(pes_pad_profile_option))\n'
        '\t{\n'
        '\t\tPesPadMacBridge::ApplyCliProfile(parser.value(pes_pad_profile_option));\n'
        '\t}\n'
    )
    if anchor not in text:
        raise SystemExit("error: could not insert ApplyCliProfile bootstrap")
    text = text.replace(anchor, insert, 1)

path.write_text(text)
print("  patched: Source/ui_qt/main.cpp")
PY

# --- CMake: ui_ios ---
python3 - <<'PY' "$PLAY_SRC/Source/ui_ios/CMakeLists.txt"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()
changed = False
if "PesPadIOSBridge.mm" not in text:
    needle = "\tVirtualPadView.mm\n"
    if needle not in text:
        raise SystemExit("error: could not find VirtualPadView.mm in ui_ios/CMakeLists.txt")
    text = text.replace(needle, needle + "\tPesPadIOSBridge.mm\n", 1)
    changed = True
if "PesPadIOSBridge.h" not in text:
    needle = "\tVirtualPadView.h\n"
    if needle not in text:
        raise SystemExit("error: could not find VirtualPadView.h in ui_ios/CMakeLists.txt")
    text = text.replace(needle, needle + "\tPesPadIOSBridge.h\n", 1)
    changed = True
if changed:
    path.write_text(text)
    print("  patched: Source/ui_ios/CMakeLists.txt")
else:
    print("  skip: Source/ui_ios/CMakeLists.txt")
PY

# --- AppDelegate: bootstrap PES inject ---
python3 - <<'PY' "$PLAY_SRC/Source/ui_ios/AppDelegate.mm"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()
if '#import "PesPadIOSBridge.h"' not in text:
    text = text.replace('#import "AppDelegate.h"\n', '#import "AppDelegate.h"\n#import "PesPadIOSBridge.h"\n', 1)
if "[PesPadIOSBridge bootstrap]" not in text:
    needle = "\t[EmulatorViewController registerPreferences];\n"
    if needle not in text:
        raise SystemExit("error: could not find registerPreferences in AppDelegate.mm")
    text = text.replace(needle, needle + "\t[PesPadIOSBridge bootstrap];\n", 1)
path.write_text(text)
print("  patched: Source/ui_ios/AppDelegate.mm")
PY

# --- EmulatorViewController: PES touch overlay, hide stock pad when inject active ---
python3 - <<'PY' "$PLAY_SRC/Source/ui_ios/EmulatorViewController.mm"
import pathlib, sys
path = pathlib.Path(sys.argv[1])
text = path.read_text()

if '#import "PesPadIOSBridge.h"' not in text:
    text = text.replace('#import "EmulatorViewController.h"\n', '#import "EmulatorViewController.h"\n#import "PesPadIOSBridge.h"\n', 1)

# Keep a property for the PES overlay via associated runtime would be heavy;
# store as ivar on the class extension if missing — use objc associated object via static.
if "pesPadOverlay" not in text:
    old = "@interface EmulatorViewController () <SaveStateDelegate>\n@property(nonatomic, strong) SaveStateViewController* saveStateViewController;\n@end\n"
    new = "@interface EmulatorViewController () <SaveStateDelegate>\n@property(nonatomic, strong) SaveStateViewController* saveStateViewController;\n@property(nonatomic, strong) PesPadTouchOverlayView* pesPadOverlay;\n@end\n"
    if old not in text:
        raise SystemExit("error: could not find EmulatorViewController class extension")
    text = text.replace(old, new, 1)

# After CreatePadHandler, ensure inject mode + overlay refresh path
if "[PesPadIOSBridge bootstrap]" not in text:
    needle = "\tg_virtualMachine->CreatePadHandler(CPH_Generic::GetFactoryFunction());\n"
    if needle not in text:
        raise SystemExit("error: could not find CreatePadHandler in EmulatorViewController.mm")
    text = text.replace(
        needle,
        needle + "\n\t[PesPadIOSBridge bootstrap];\n",
        1,
    )

# updateOnScreenWidgets: prefer PES overlay over stock DualShock virtual pad
old_vp = """\tif(CAppConfig::GetInstance().GetPreferenceBoolean(PREFERENCE_UI_SHOWVIRTUALPAD) &&
\t   !(self.gController && CAppConfig::GetInstance().GetPreferenceBoolean(PREFERENCE_UI_HIDEVIRTUALPAD_CONTROLLER_CONNECTED)))
\t{
\t\tauto padHandler = static_cast<CPH_Generic*>(g_virtualMachine->GetPadHandler());
\t\tself.virtualPadView = [[VirtualPadView alloc] initWithFrame:screenBounds padHandler:padHandler];
\t\t[self.view addSubview:self.virtualPadView];
\t\t[self.view sendSubviewToBack:self.virtualPadView];
\t\tint prefTransparency = CAppConfig::GetInstance().GetPreferenceInteger(PREFERENCE_UI_VIRTUALPADOPACITY);
\t\tself.virtualPadView.alpha = CGFloat(prefTransparency / 100.0);
\t}
"""
new_vp = """\tif(self.pesPadOverlay)
\t{
\t\t[self.pesPadOverlay removeFromSuperview];
\t\tself.pesPadOverlay = nil;
\t}

\tif([PesPadIOSBridge isActive])
\t{
\t\t// Dream League–style touch layer; suppress stock DualShock chrome.
\t\tself.pesPadOverlay = [PesPadIOSBridge attachOverlayToView:self.view];
\t\tself.pesPadOverlay.frame = screenBounds;
\t}
\telse if(CAppConfig::GetInstance().GetPreferenceBoolean(PREFERENCE_UI_SHOWVIRTUALPAD) &&
\t        !(self.gController && CAppConfig::GetInstance().GetPreferenceBoolean(PREFERENCE_UI_HIDEVIRTUALPAD_CONTROLLER_CONNECTED)))
\t{
\t\tauto padHandler = static_cast<CPH_Generic*>(g_virtualMachine->GetPadHandler());
\t\tself.virtualPadView = [[VirtualPadView alloc] initWithFrame:screenBounds padHandler:padHandler];
\t\t[self.view addSubview:self.virtualPadView];
\t\t[self.view sendSubviewToBack:self.virtualPadView];
\t\tint prefTransparency = CAppConfig::GetInstance().GetPreferenceInteger(PREFERENCE_UI_VIRTUALPADOPACITY);
\t\tself.virtualPadView.alpha = CGFloat(prefTransparency / 100.0);
\t}
"""
if "pesPadOverlay = [PesPadIOSBridge attachOverlayToView" not in text:
    if old_vp not in text:
        raise SystemExit("error: could not patch virtual pad block in updateOnScreenWidgets")
    text = text.replace(old_vp, new_vp, 1)

path.write_text(text)
print("  patched: Source/ui_ios/EmulatorViewController.mm")
PY

echo "$OVERLAY_VERSION @ $PIN" > "$MARKER"
echo "PES Play! overlay applied ($OVERLAY_VERSION)."
