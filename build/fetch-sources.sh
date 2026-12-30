#!/bin/bash
# Download the sources a component needs into a folder and check each SHA-256.
# A line in sources.tsv may name several addresses, separated by spaces. They
# are tried in order.
# Usage: fetch-sources.sh FOLDER COMPONENT
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
list=$("$here/sources-of.sh" "$2")
[ -n "$list" ] || exit 0
while IFS=$'\t' read -r name sha urls; do
    if echo "$sha  $1/$name" | sha256sum -c --status - 2>/dev/null; then continue; fi
    rm -f "$1/$name"
    for url in $urls; do
        curl -fsSL --connect-timeout 20 --retry 3 --speed-limit 1000 --speed-time 60 \
            -o "$1/$name" "$url" && break
        echo "$url failed" >&2
        rm -f "$1/$name"
    done
    echo "$sha  $1/$name" | sha256sum -c -
done <<<"$list"
