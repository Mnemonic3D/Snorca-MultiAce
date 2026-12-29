#!/usr/bin/env bash
# Run from the exact reviewed Git checkout. Build into an empty AppDir.
set -euo pipefail
root=$(git rev-parse --show-toplevel)
destination=$(realpath -m "${1:?usage: stage-resources.sh APPDIR CONNECT_ARCHIVE_CACHE}")
cache=$(realpath "${2:?supply the pinned Connect archive cache}")
if [[ -e "$destination/resources" || -L "$destination/resources" ]]; then
    echo 'The target already contains resources. Use a new AppDir.' >&2
    exit 1
fi
mkdir -p "$destination"
git -C "$root" archive HEAD resources | tar -xf - -C "$destination"
for catalog in "$root"/localization/i18n/*/Snapmaker_Orca_*.po; do
    language=$(basename "$(dirname "$catalog")")
    output="$destination/resources/i18n/$language"
    mkdir -p "$output"
    msgfmt --check-format -o "$output/FOrcaSlicer.mo" "$catalog"
done
python3 -B "$root/scripts/packaging/stage_connect_bundle.py" --gateway-only \
    --lock "$root/.github/connect-bundle.lock.json" --platform linux-x64 \
    --cache-dir "$cache" --resources-dir "$destination/resources"
