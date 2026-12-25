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
    case $env in boot) dockerfile=Dockerfile ;; *) dockerfile=Dockerfile.tools ;; esac
    # Git's own hashes of the committed files.
    git rev-parse "HEAD:build/$dockerfile" "HEAD:build/image.sh" "HEAD:build/build.sh" "HEAD:build/date.sh" "HEAD:build/in-container.sh" \
        "HEAD:build/recipes/${recipe%% *}.sh"
    # Name and hash only, so that a new download address changes nothing.
    build/sources-of.sh "$1" | cut -f1,2
    for p in $paths; do git rev-parse "HEAD:$p"; done
} | sha256sum | cut -c1-32
