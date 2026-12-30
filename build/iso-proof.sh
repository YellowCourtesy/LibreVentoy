#!/bin/bash
# Check that the workflow on GitHub made the list of known ISO files, and nobody
# changed it since. Needs gh, from https://cli.github.com.
# Usage: iso-proof.sh
# The proof is an attestation: GitHub and Sigstore confirm which workflow, run and
# commit made a file with this SHA-256. ci.yml makes it in the job iso-list, and
# no build starts without it.
set -euo pipefail
cd "$(dirname "$0")/.."
repo=${GITHUB_REPOSITORY:-YellowCourtesy/LibreVentoy}
# iso-support.txt may be missing: then "Check ISOs" does not say until when a version has updates.
for f in INSTALL/ventoy/iso_known.txt build/iso-done.txt build/iso-support.txt; do
    if [ ! -f "$f" ]; then
        [ "$f" != build/iso-support.txt ] || continue
        echo "There is no $f. Run the workflow with \"Only update the list of known ISO files\" first." >&2
        exit 1
    fi
    if ! gh attestation verify "$f" -R "$repo" --signer-workflow "$repo/.github/workflows/ci.yml" --deny-self-hosted-runners; then
        echo "$f has no proof that the workflow made it." >&2
        exit 1
    fi
done
