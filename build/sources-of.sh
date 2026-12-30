#!/bin/bash
# Print the lines of sources.tsv that a component needs: the files its recipe
# reads from /dl.
# Usage: sources-of.sh COMPONENT
set -euo pipefail
cd "$(dirname "$0")"
recipe=$(grep -P "^$1\t" components.tsv | cut -f3) || { echo "unknown component $1" >&2; exit 1; }
{ grep -o '/dl/[A-Za-z0-9._-]*' "recipes/${recipe%% *}.sh" || true; } | sort -u | while read -r f; do
    grep -P "^\Q${f#/dl/}\E\t" sources.tsv || { echo "$f is not in sources.tsv" >&2; exit 1; }
done
