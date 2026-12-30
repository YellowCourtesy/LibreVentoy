#!/bin/bash
# Print the text of a release: release.md with the part of CHANGELOG.md about
# the version in it. Fails if the changelog has nothing about the version.
# Usage: release-notes.sh VERSION
set -euo pipefail
cd "$(dirname "$0")/.."
version=$1
changes=$(awk -v heading="## $version" '$0 == heading {on = 1; next} /^## / {on = 0} on' CHANGELOG.md)
[ -n "$(tr -d '[:space:]' <<<"$changes")" ] || { echo "CHANGELOG.md has no text under \"## $version\"" >&2; exit 1; }
while IFS= read -r line; do
    if [ "$line" = '@CHANGES@' ]; then
        sed -e '/./,$!d' <<<"$changes"
    else
        printf '%s\n' "${line//@VERSION@/$version}"
    fi
done < build/release.md
