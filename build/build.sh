#!/bin/bash
# Build one component twice and compare the results.
# Usage: build.sh COMPONENT SOURCES_FOLDER OUTPUT_FOLDER
# Needs docker and the image "libreventoy-build", made from build/Dockerfile.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
name=$1 dl=$(realpath "$2") out=$(realpath -m "$3")
line=$(grep -P "^$name\t" "$repo/build/components.tsv") || { echo "unknown component $name" >&2; exit 1; }
IFS=$'\t' read -r _ recipe _ <<<"$line"

# 7 December 2026, the date of the upstream commit this fork started from. It
# is fixed so that a cached result and a new build of the same source match.
export SOURCE_DATE_EPOCH=1796638070

tmp=$(mktemp -d)
trap 'docker run --rm -v "$tmp:/t" libreventoy-build rm -rf /t/one /t/two; rm -rf "$tmp"' EXIT
for pass in one two; do
    mkdir -p "$tmp/$pass"
    echo "== $name, pass $pass"
    # No network: everything has to come from the checked sources.
    # shellcheck disable=SC2086
    if ! docker run --rm --network none --hostname "$pass" -e SOURCE_DATE_EPOCH \
            -v "$repo:/src:ro" -v "$dl:/dl:ro" -v "$tmp/$pass:/out" \
            libreventoy-build bash /src/build/in-container.sh $recipe > "$tmp/log" 2>&1; then
        tail -n 60 "$tmp/log"
        exit 1
    fi
done
if ! diff -r "$tmp/one" "$tmp/two"; then
    echo "$name: the two builds differ, so nothing is kept" >&2
    exit 1
fi
mkdir -p "$out"
cp -r "$tmp/one/." "$out/"
echo "$name: both builds match"
(cd "$out" && find . -type f | sort | xargs sha256sum)
