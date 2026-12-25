#!/bin/bash
# Print the cache key of a component: a hash of everything that decides its
# output. If the key has not changed, the earlier result is used again.
# Usage: key.sh COMPONENT
set -euo pipefail
cd "$(dirname "$0")/.."
line=$(grep -P "^$1\t" build/components.tsv) || { echo "unknown component $1" >&2; exit 1; }
IFS=$'\t' read -r _ env recipe paths <<<"$line"
{
    echo "$line"
    # Git's own hashes of the committed files.
    case $env in
        windows) files=(build-windows.sh) ;;
        boot) files=(Dockerfile image.sh build.sh date.sh in-container.sh) ;;
        boot-arm64) files=(Dockerfile Dockerfile.boot-arm64 image.sh build.sh date.sh in-container.sh) ;;
        *) files=(Dockerfile.tools image.sh build.sh date.sh in-container.sh) ;;
    esac
    git rev-parse "${files[@]/#/HEAD:build/}" \
        "HEAD:build/recipes/${recipe%% *}.sh"
    # Name and hash only, so that a new download address changes nothing.
    build/sources-of.sh "$1" | cut -f1,2
    for p in $paths; do git rev-parse "HEAD:$p"; done
} | sha256sum | cut -c1-32
