#!/bin/sh
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$script_dir"

for target in ADV2 ADV-P42A ADV-DG40 GTV PintV XRV; do
    echo "=== Building $target ==="
    make TARGET="$target" all
done
