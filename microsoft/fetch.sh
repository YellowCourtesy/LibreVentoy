#!/bin/bash
# Download the Microsoft files in files.tsv from Microsoft, check them, and put
# them where the packaging script expects them. Any failed check stops the script.
# Needs: curl, openssl, osslsigncode, xz.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")

# Microsoft public symbol server, which also serves Windows binaries:
# https://learn.microsoft.com/windows-hardware/drivers/debugger/microsoft-public-symbols
SERVER=https://msdl.microsoft.com/download/symbols
ROOT_URL=http://www.microsoft.com/pki/certs/MicRooCerAut_2010-06-23.crt
# openssl x509 -fingerprint -sha256 of Microsoft Root Certificate Authority 2010.
ROOT_SHA256=DF:54:5B:F9:19:A2:43:9C:36:98:3B:54:CD:FC:90:3D:FA:4F:37:D3:99:6D:8D:84:B4:C3:1E:EC:6F:3C:16:3E

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

curl -fsSL --retry 3 -o "$tmp/root.crt" "$ROOT_URL"
openssl x509 -inform der -in "$tmp/root.crt" -out "$tmp/root.pem"
got=$(openssl x509 -in "$tmp/root.pem" -noout -fingerprint -sha256 | cut -d= -f2)
[ "$got" = "$ROOT_SHA256" ] || { echo "Microsoft root certificate does not match: $got" >&2; exit 1; }

while IFS=$'\t' read -r name key sha dest; do
    case "$name" in ''|'#'*) continue ;; esac
    file="$tmp/$name"
    curl -fsSL --retry 3 -o "$file" "$SERVER/$name/$key/$name"
    echo "$sha  $file" | sha256sum -c --quiet -

    # The signing certificates have expired, so check the signature as of the
    # moment Microsoft timestamped it.
    info=$(osslsigncode verify -in "$file" 2>&1 || true)
    stamp=$(sed -n 's/^[[:space:]]*Timestamp time: //p' <<<"$info" | head -1)
    [ -n "$stamp" ] || { echo "$name: no timestamp in its signature" >&2; exit 1; }
    osslsigncode verify -time "$(date -u -d "$stamp" +%s)" \
        -CAfile "$tmp/root.pem" -TSA-CAfile "$tmp/root.pem" -in "$file" > "$tmp/log" 2>&1 \
        || { cat "$tmp/log" >&2; echo "$name: signature check failed" >&2; exit 1; }

    # Same xz check type as INSTALL/ventoy_pack.sh.
    mkdir -p "$(dirname "$repo/$dest")"
    xz --check=crc32 -c "$file" > "$repo/$dest"
    echo "$name: from Microsoft, signature valid, written to $dest"
done < "$here/files.tsv"
