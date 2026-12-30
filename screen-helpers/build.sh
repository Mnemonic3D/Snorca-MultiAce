#!/bin/sh
set -eu
cd "$(dirname "$0")"
sysroot=${1:?Provide the extracted target firmware root}
mkdir -p out
for profile in 200 212 220; do
    case "$profile" in
        200) file=libace-label.so ;;
        *) file=libace-label-$profile.so ;;
    esac
    clang -target aarch64-linux-gnu -fuse-ld=lld -fPIC -O2 -ffreestanding -fvisibility=hidden -shared -nostdlib -Wl,-z,relro,-z,now,-z,noexecstack,-z,defs -o "out/$file" "src/label$profile.c" "$sysroot/lib/libc.so.6"
done
(cd out && sha256sum *.so > SHA256SUMS)
