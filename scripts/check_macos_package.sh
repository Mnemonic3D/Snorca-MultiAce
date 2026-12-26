#!/bin/bash
# Expendable GitHub runner only. No printer pairing or print commands.
set -euo pipefail
EVIDENCE="$PWD/package-test-results"
mkdir -p "$EVIDENCE"
(cd dist && shasum -a 256 -c ./*.sha256)
DMG=$(find dist -name '*.dmg' -print -quit)
MOUNT="$RUNNER_TEMP/snorca-check-dmg"
mkdir -p "$MOUNT"
hdiutil attach "$DMG" -nobrowse -readonly -mountpoint "$MOUNT"
APP="$RUNNER_TEMP/Snorca checked install/SnorcaMultiAce.app"
mkdir -p "$(dirname "$APP")"
ditto "$MOUNT/SnorcaMultiAce.app" "$APP"
hdiutil detach "$MOUNT"
codesign --verify --deep --strict --verbose=2 "$APP"
if test "${WEB_DIAGNOSTICS:-false}" = true; then
  python3 scripts/instrument_macos_web.py "$APP" "$EVIDENCE" &
  RECORDER_PID=$!
  for attempt in {1..20}; do
    kill -0 "$RECORDER_PID" || { echo 'Web instrumentation failed'; exit 1; }
    test -f "$EVIDENCE/recorder-ready" && break
    sleep 0.5
  done
  test -f "$EVIDENCE/recorder-ready"
  codesign --force --deep --sign - "$APP"
fi
PROFILE="$RUNNER_TEMP/snorca-check-empty-profile"
test ! -e "$PROFILE"
mkdir -p "$PROFILE"
printf '%s\n' '{"app":{"log_severity_level":"trace"}}' > "$PROFILE/FOrcaSlicer.conf"
"$APP/Contents/MacOS/SnorcaMultiAce" --datadir "$PROFILE" >"$EVIDENCE/stdout.txt" 2>"$EVIDENCE/stderr.txt" &
PID=$!
trap 'kill "$PID" ${RECORDER_PID:-} 2>/dev/null || true' EXIT
sleep 30
screencapture -x "$EVIDENCE/home-30s.png"
sleep 60
screencapture -x "$EVIDENCE/home-90s.png"
# Standard hosted runners use different desktop/window sizes. These coordinates
# were checked against their captured startup images; all resulting images still
# require review (a process exit code does not prove that a tab rendered).
if test "$(uname -m)" = x86_64; then
  PREPARE_X=480; HOME_X=380; TAB_Y=130
else
  PREPARE_X=110; HOME_X=20; TAB_Y=48
fi
swift scripts/macos_test_click.swift "$PREPARE_X" "$TAB_Y"
sleep 10
screencapture -x "$EVIDENCE/prepare.png"
swift scripts/macos_test_click.swift "$HOME_X" "$TAB_Y"
sleep 5
screencapture -x "$EVIDENCE/home-return.png"
ps -axo pid,ppid,command | grep -E 'SnorcaMultiAce|snapmaker_control' >"$EVIDENCE/processes.txt" || true
if test -d "$PROFILE/log"; then cp -R "$PROFILE/log" "$EVIDENCE/app-log"; fi
ls -l "$APP/Contents/Resources"/snapmaker_control_macos_* >"$EVIDENCE/helper-modes.txt"
kill "$PID" 2>/dev/null || true
sleep 3
kill -9 "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null || true
pkill -f '/Contents/Resources/snapmaker_control_macos_' || true
if test "$PACKAGE_ARCH" = arm64; then HELPER=snapmaker_control_macos_arm64; else HELPER=snapmaker_control_macos_x64; fi
codesign --verify --verbose=2 "$APP/Contents/Resources/$HELPER" >"$EVIDENCE/helper-signature.txt" 2>&1 || true
"$APP/Contents/Resources/$HELPER" --locale=en_US --orca >"$EVIDENCE/helper-stdout.txt" 2>"$EVIDENCE/helper-stderr.txt" &
HELPER_PID=$!
sleep 15
ps -p "$HELPER_PID" -o pid,comm >"$EVIDENCE/direct-helper-process.txt" || true
kill "$HELPER_PID" 2>/dev/null || true
wait "$HELPER_PID" 2>/dev/null || true
echo 'Diagnostic run only; screenshots and helper logs require review, not an automatic release pass.' >"$EVIDENCE/scope.txt"
