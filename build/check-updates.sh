#!/bin/bash
# Report what is new in Ventoy since the version that this fork is based on, and
# newer versions of the other parts. Prints Markdown. Changes nothing.
# Usage: check-updates.sh [REF]     REF is a tag or branch of Ventoy. Without it,
#                                   the newest release.
# The build workflow runs this when it is started with "check_updates".
# Needs git, curl and python3. See UPDATING.md for what to do with the result.
set -euo pipefail
cd "$(dirname "$0")/.."
VENTOY=https://github.com/ventoy/Ventoy
# The release and the commit of Ventoy that this fork has taken over.
read -r base_tag base < build/ventoy-base

newest() { # newest PATTERN: highest version among the lines that fit
    grep -E "$1" | sort -V | tail -n 1
}
tags() { git ls-remote --tags --refs "$1" | sed 's|.*refs/tags/||'; }
list() { # list TITLE TEXT_IF_EMPTY: a heading and the lines from the input
    local lines
    lines=$(cat)
    printf '\n## %s\n\n' "$1"
    if [ -z "$lines" ]; then echo "$2"; else sed 's/^/- /' <<<"$lines"; fi
}

ref=${1:-$(tags "$VENTOY" | newest '^v[0-9.]+$')}
echo "# Updates, $(date -u +%F)"
echo
if [ "$ref" = "$base_tag" ]; then
    echo "Ventoy: no release after $base_tag, which this fork is based on."
else
    git fetch -q --depth 1 "$VENTOY" "$ref"
    new=$(git rev-parse FETCH_HEAD)
    git cat-file -e "$base^{commit}" 2>/dev/null || git fetch -q --depth 1 "$VENTOY" "$base"
    tmp=$(mktemp -d)
    git diff --no-renames --numstat "$base" "$new" > "$tmp/changes"
    git diff --no-renames --name-status "$base" "$new" | awk '$1 != "D"' | cut -f2 | sort > "$tmp/present"
    # What this fork changed, apart from the name.
    mkdir "$tmp/old" "$tmp/new" "$tmp/head"
    git archive "$base" | tar x -C "$tmp/old"
    git archive "$new" | tar x -C "$tmp/new"
    git archive HEAD | tar x -C "$tmp/head"
    python3 build/rename.py "$tmp/old" > /dev/null || echo "Warning: build/rename.py failed on $base_tag" >&2
    { (cd "$tmp" && diff -rq --no-dereference old head || true) |
        sed -nE 's|^Files old/(.*) and head/.* differ$|\1|p; s|^Only in old/?([^:]*): (.*)$|\1/\2|p' | sed 's|^/||' | sort; } > "$tmp/ours-changed"

    echo "Ventoy: **$ref** ($new) is new. This fork is based on $base_tag ($base)."
    echo "$(wc -l < "$tmp/changes") files changed. Changes of source: $VENTOY/compare/$base...$new"

    # "-" as the number of lines means that git sees the file as binary.
    awk -F'\t' '$1 == "-" {print $3}' "$tmp/changes" | sort | comm -12 - "$tmp/present" > "$tmp/binary"
    while read -r f; do
        if grep -qF "\`$f\`" REMOVED.md; then echo "\`$f\`: already replaced or left out here, see REMOVED.md"
        elif [ -e "$f" ]; then echo "\`$f\`: changed. This fork has the old one."
        else echo "**\`$f\`: NEW**"; fi
    done < "$tmp/binary" | list "Binary files, new or changed" "None."

    # Only addresses that were nowhere in the old version.
    git diff --no-renames -U0 "$base" "$new" -- '*.sh' '*.yml' '*.py' '*.bat' '*.txt' '*Dockerfile*' '*akefile*' |
        sed -nE 's|^\+[^+].*(https?://[^][ "'"'"'<>)]+).*|\1|p' | sort -u |
        while read -r url; do git grep -qF -- "$url" "$base" || echo "$url"; done |
        list "New addresses in scripts and instructions" "None."

    comm -12 "$tmp/present" "$tmp/ours-changed" | sed 's/.*/`&`/' |
        list "Files that Ventoy changed and this fork changed too" "None."

    while IFS=$'\t' read -r name _ _ paths; do
        case $name in '#'*) continue ;; esac
        for p in $paths; do
            if cut -f3 "$tmp/changes" | grep -q "^$p\(/\|$\)"; then echo "$name"; break; fi
        done
    done < build/components.tsv | list "Parts that have to be built again" "None."

    # A new place for a file or a changed text stops the script that renames.
    { python3 build/rename.py "$tmp/new" 2>&1 || true; } | list "Trying build/rename.py on the new version" "No output."
fi

# Parts that this fork takes from elsewhere. "Used" comes from sources.tsv.
used() { sed -nE "s/^$1.*/\1/p" build/sources.tsv | head -n 1; }
row() { # row NAME USED NEWEST
    local note=
    [ -n "$3" ] || note='could not be checked'
    [ -z "$3" ] || [ "$2" = "$3" ] || note='**newer version**'
    echo "| $1 | $2 | $3 | $note |"
}
printf '\n## Other parts\n\n| Part | Used | Newest | |\n|---|---|---|---|\n'
row 'Rocky Linux shim (Secure Boot)' "$(used 'shim-x64-([^\t]*)\.x86_64\.rpm')" \
    "$(curl -fsSL https://dl.rockylinux.org/pub/rocky/9/BaseOS/x86_64/os/Packages/s/ | grep -oE 'shim-x64-[^"<>]*\.x86_64\.rpm' |
        sed 's/^shim-x64-//; s/\.x86_64\.rpm$//' | newest . || true)"
row 7-Zip "$(used '7z([0-9]+)-src\.tar\.xz')" "$(tags https://github.com/ip7z/7zip | newest '^[0-9.]+$' | tr -d . || true)"
row zlib "$(used 'zlib-([0-9.]+)\.tar')" "$(tags https://github.com/madler/zlib | sed 's/^v//' | newest '^[0-9.]+$' || true)"
row 'zstd (partition tools)' "$(sed -nE 's/^zstd-([0-9.]+)\.tar.*/\1/p' build/sources.tsv | sort -V | tail -n 1)" \
    "$(tags https://github.com/facebook/zstd | sed 's/^v//' | newest '^1\.[0-9.]+$' || true)"
row 'GNU Unifont' "$(used 'unifont-([0-9.]+)\.tar')" \
    "$(curl -fsSL https://ftp.gnu.org/gnu/unifont/ | grep -oE 'unifont-[0-9.]*[0-9]/' | sed 's/unifont-//; s|/||' | newest . || true)"
echo
echo "The other sources have the versions that Ventoy uses, or belong to one system that they are made for."
