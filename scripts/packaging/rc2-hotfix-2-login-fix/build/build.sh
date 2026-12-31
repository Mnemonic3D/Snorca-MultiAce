#!/bin/bash
# Build the same installer source for both platforms using existing offline images.
set -euo pipefail
candidate="$(cd "$(dirname "$0")/.." && pwd)"
dependencies="$(realpath "${1:-$candidate/deps}")"
cache="$(realpath "${2:-$candidate/../scratch}")"
mkdir -p "$candidate/out" "$cache/linux-cache" "$cache/windows-cache"
go_root="$(realpath "${COMPANION_GO_ROOT:?Set COMPANION_GO_ROOT to the installed Go toolchain directory}")"
selected=$(GOTOOLCHAIN=local "$go_root/bin/go" env GOVERSION)
source_dir="$candidate/src"
required=$(awk '$1 == "toolchain" { print $2; exit }' "$source_dir/go.mod")
if [[ -z "$required" || "$selected" != "$required" ]]; then
  printf 'RC2 Hotfix 2 requires %s; selected %s.\n' "$required" "$selected" >&2
  exit 1
fi


build() {
  local platform=$1 cc=$2 cxx=$3 image=$4 name=$5 flags=$6
  podman run --rm --cpus=4 --pull=never -e GOMAXPROCS=4 --network=none     -v "$candidate:/w" -v "$dependencies:/w/deps:ro" -v "$cache/$platform-cache:/cache"     -v "$go_root:/opt/companion-go:ro"     -w /w/src -e GOMODCACHE=/w/deps/gomod -e GOPATH=/tmp/gopath -e GOCACHE=/cache     -e GOTOOLCHAIN=local -e GOPROXY=off -e GOFLAGS=-mod=mod -e GOTELEMETRY=off -e HOME=/tmp     -e GOOS="$platform" -e GOARCH=amd64 -e CGO_ENABLED=1 -e CC="$cc" -e CXX="$cxx"     "$image" bash -c '
      set -eu
      export PATH=/opt/companion-go/bin:$PATH
      go vet -tags netgo,osusergo ./...
      go build -tags netgo,osusergo -trimpath -buildvcs=false -ldflags "$1" -o "/w/out/$2" .
    ' build "$flags" "$name"
}

linux=Snorca-RC2-Hotfix-2-r1-Login-Fix-linux-x64
windows=Snorca-RC2-Hotfix-2-r1-Login-Fix-windows-x64.exe
build linux gcc g++ localhost/u1li-build-bullseye:1 "$linux" '-s -w -extldflags "-static-libgcc -static-libstdc++"'
build windows x86_64-w64-mingw32-gcc-posix x86_64-w64-mingw32-g++-posix localhost/u1li-build:1 "$windows" '-s -w -H windowsgui -extldflags "-static"'
cd "$candidate/out"
file "$linux" "$windows"
sha256sum "$linux" "$windows" > SHA256SUMS
cat SHA256SUMS
