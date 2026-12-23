#!/bin/bash
# Expendable matching macOS CI runner only. No printer, no upload, no owner Mac profile.
set -euo pipefail
[[ ${#@} == 3 ]] || { echo "usage: $0 path.dmg expected_sha256 arm64|x86_64" >&2; exit 64; }
DMG=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
HASH=$2
ARCH=$3
[[ $(uname -s) == Darwin && $(uname -m) == "$ARCH" ]] || { echo "Not the exact native target architecture" >&2; exit 64; }
[[ "$ARCH" == arm64 || "$ARCH" == x86_64 ]]
[[ "$HASH" =~ ^[0-9a-f]{64}$ ]]
[[ $(shasum -a 256 "$DMG" | awk '{print $1}') == "$HASH" ]]
[[ -x /usr/bin/sandbox-exec ]] || { echo "Expected network isolation unavailable" >&2; exit 64; }
QA=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d "${TMPDIR:-/tmp}/snorca-mac-native-qa.XXXXXX")
MOUNT="$WORK/mount"; mkdir "$MOUNT"
echo "Evidence: $WORK"
ATTACHED=0
cleanup() { if [[ $ATTACHED == 1 ]]; then hdiutil detach "$MOUNT" >/dev/null || true; fi; }
trap cleanup EXIT
hdiutil attach "$DMG" -nobrowse -readonly -mountpoint "$MOUNT"
ATTACHED=1
ditto "$MOUNT/FOrcaSlicer.app" "$WORK/FOrcaSlicer.app"
hdiutil detach "$MOUNT"; ATTACHED=0
APP="$WORK/FOrcaSlicer.app"
BIN="$APP/Contents/MacOS/FOrcaSlicer"
[[ $(lipo -archs "$BIN") == "$ARCH" ]]
codesign --verify --deep --strict --verbose=2 "$APP" > "$WORK/codesign.log" 2>&1
codesign -dv --verbose=4 "$APP" > "$WORK/codesign-identity.log" 2>&1
shasum -a 256 "$BIN" > "$WORK/binary.sha256"
sw_vers > "$WORK/sw_vers.txt"
mkdir "$WORK/home"
cp -R "$QA/3mf-4-known16-125" "$WORK/"
FIX="$WORK/3mf-4-known16-125"
[[ ! -e "$FIX/sliced.3mf" && ! -e "$WORK/profile" ]]
python3 - "$BIN" "$WORK" <<'PY'
import os,pathlib,subprocess,sys
bin,work=sys.argv[1:]
w=pathlib.Path(work); fixture=w/'3mf-4-known16-125'
env={'HOME':str(w/'home'),'TMPDIR':str(w/'home'),'PATH':'/usr/bin:/bin','LANG':'en_US.UTF-8','LC_ALL':'en_US.UTF-8','DO_NOT_TRACK':'1','OMP_NUM_THREADS':'2','TBB_NUM_THREADS':'2'}
# All network traffic denied; no printer pairing, no credential access or live data files.
cmd=['/usr/bin/nice','-n','15','/usr/bin/sandbox-exec','-p','(version 1) (allow default) (deny network*)',bin,'--datadir',str(w/'profile'),'--debug','2','--mstpp','90','--slice','0','--export-3mf',str(fixture/'sliced.3mf'),str(fixture/'input.3mf')]
with (w/'offline-slicing.log').open('w') as f:
    result = subprocess.run(cmd, cwd=w,env=env,stdout=f,stderr=subprocess.STDOUT,timeout=120)
assert result.returncode == 0,result.returncode
assert (fixture/'sliced.3mf').stat().st_size>0
PY
python3 "$QA/verify_slices.py" "$WORK"
python3 - "$WORK/slice-verification.json" <<'PY'
import json,sys
r=json.load(open(sys.argv[1])); assert len(r)==1
x=r[0]; assert x['actual_all_valid'] and x['logical_colors']==4 and x['layers']==5 and x['actual_distinct_transitions']==15 and x['positive_xy_extrusion_moves_verified_positions']>0
print('PASS: exact 4-color generated offline slice, all tools on every layer, 15 verified transitions')
PY
echo "Evidence retained: $WORK"
