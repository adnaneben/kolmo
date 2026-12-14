#!/bin/sh
# Local git fixtures and stub validators. No network or compressor needed.
set -eu
check="$PWD/tests/check_ci_baselines.sh"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null
export GIT_AUTHOR_NAME=CI GIT_AUTHOR_EMAIL=ci@example.invalid
export GIT_COMMITTER_NAME=CI GIT_COMMITTER_EMAIL=ci@example.invalid
git init -q upstream
cd upstream
mkdir -p tests benchmark/ledger
commit_fixture() {
    git add -A
    git commit -qm fixture
    git rev-parse HEAD
}
echo pins > tests/v12.sha256
no_sizes=$(commit_fixture)
echo sizes > benchmark/ledger/sizes.tsv
pinned=$(commit_fixture)
rm tests/v12.sha256
no_pins=$(commit_fixture)
: > tests/v12.sha256
empty=$(commit_fixture)
echo moved > tests/v12.sha256
echo moved > benchmark/ledger/sizes.tsv
commit_fixture >/dev/null
cd ..
git clone -q --depth=1 "file://$tmp/upstream" checkout
cd checkout
cat > tests/check_v12_pinned.py <<'PY'
import pathlib, sys
if len(sys.argv) > 1:
    assert sys.argv[1] == "--base" and pathlib.Path(sys.argv[2]).read_text() == "pins\n"
    print("pinned")
else:
    print("local")
PY
cat > benchmark/ledger/ledger.py <<'PY'
import pathlib, sys
assert sys.argv[1] == "build/kolmo"
if len(sys.argv) > 2:
    assert sys.argv[2] == "--base" and pathlib.Path(sys.argv[3]).read_text() == "sizes\n"
    print("ledger")
else:
    print("self")
PY
export GITHUB_EVENT_NAME=pull_request
reject() {
    if PR_BASE_SHA="$1" sh "$check" >out 2>&1; then
        echo "Unexpected pass for '$1'" >&2
        exit 1
    fi
}
reject ''
reject HEAD
reject 1234567
reject 0000000000000000000000000000000000000000
reject "$no_sizes"
reject "$no_pins"
reject "$empty"
PR_BASE_SHA="$pinned" sh "$check" >out
printf 'pinned\nledger\n' >expected
tail -n 2 out | cmp - expected
git remote remove origin
PR_BASE_SHA="$pinned" sh "$check" >out
tail -n 2 out | cmp - expected
GITHUB_EVENT_NAME=push sh "$check" >out
printf 'local\nself\n' | cmp - out
echo 'CI base fixtures passed'
