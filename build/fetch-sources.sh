#!/bin/bash
# Download the files in sources.tsv into a folder and check each SHA-256.
# Usage: fetch-sources.sh FOLDER
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
while IFS=$'\t' read -r name sha url; do
    case "$name" in ''|'#'*) continue ;; esac
    if ! echo "$sha  $1/$name" | sha256sum -c --status - 2>/dev/null; then
        curl -fsSL --retry 5 -o "$1/$name" "$url"
        echo "$sha  $1/$name" | sha256sum -c -
    fi
done < "$here/sources.tsv"
