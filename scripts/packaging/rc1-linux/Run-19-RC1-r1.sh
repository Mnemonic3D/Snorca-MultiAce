#!/usr/bin/env bash
set -euo pipefail
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
# The testing release must not modify stable release profiles.
profile="${XDG_DATA_HOME:-$HOME/.local/share}/Snorca Multi-Ace/testing/19 RC1-r1"
for arg in "$@"; do
    if [[ "$arg" == "--datadir" || "$arg" == --datadir=* ]]; then
        echo "This launcher uses its own 19 RC1-r1 test profile; do not override --datadir." >&2
        exit 2
    fi
done
mkdir -p -m 700 "$profile"
export DO_NOT_TRACK=1
export WEBKIT_SKIA_ENABLE_CPU_RENDERING=1
exec "$here/AppRun" --datadir "$profile" "$@"
