#!/bin/bash
# Downloads Go modules into deps/gomod inside the container, network connections traced.
# Usage: fetch-mods.sh <go args...>
set -euo pipefail
W="$(cd "$(dirname "$0")/.." && pwd)"
go_root="$(realpath "${COMPANION_GO_ROOT:?Set COMPANION_GO_ROOT to the installed Go toolchain directory}")"
selected=$(GOTOOLCHAIN=local "$go_root/bin/go" env GOVERSION)
source_dir="$W/src"
required=$(awk '$1 == "toolchain" { print $2; exit }' "$source_dir/go.mod")
if [[ -z "$required" || "$selected" != "$required" ]]; then
  printf 'Patch Installer 19 requires %s; selected %s.\n' "$required" "$selected" >&2
  exit 1
fi

podman run --rm -v "$go_root:/opt/companion-go:ro" -v "$W:/w" -w /w/src \
  -e GOMODCACHE=/w/deps/gomod -e GOPATH=/tmp/gopath -e GOCACHE=/tmp/gocache -e GOTOOLCHAIN=local \
  -e GOFLAGS=-modcacherw -e GOTELEMETRY=off -e HOME=/tmp \
  localhost/u1li-build:1 bash -c '
export PATH=/opt/companion-go/bin:$PATH
go telemetry off 2>/dev/null || true
n=$(date +%H%M%S)
strace -f -qq -e trace=connect -o /w/deps/logs/go-connect-$n.strace go "$@"
' bash "$@"
