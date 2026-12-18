#!/bin/sh
# A PR must compare both files against the same base as its tested merge.
set -eu
if [ "${GITHUB_EVENT_NAME:-}" != pull_request ]; then
    python3 tests/check_v12_pinned.py
    exec python3 benchmark/ledger/ledger.py build/kolmo
fi

base=${PR_BASE_SHA:-}
case "$base" in
    *[!0-9a-f]*|'') echo 'Invalid or missing PR base SHA' >&2; exit 1 ;;
esac
if [ "${#base}" -ne 40 ]; then
    echo 'Expected a full PR base commit SHA' >&2
    exit 1
fi
if ! git cat-file -e "$base^{commit}" 2>/dev/null; then
    git fetch --quiet --no-tags --depth=1 origin "$base"
fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
git show "$base:tests/v12.sha256" > "$tmp/pins"
git show "$base:benchmark/ledger/sizes.tsv" > "$tmp/sizes"
if [ ! -s "$tmp/pins" ] || [ ! -s "$tmp/sizes" ]; then
    echo "Empty CI baseline at $base" >&2
    exit 1
fi
echo "Comparing v12 pins and size ledger with $base"
python3 tests/check_v12_pinned.py --base "$tmp/pins"
python3 benchmark/ledger/ledger.py build/kolmo --base "$tmp/sizes"
