#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Exchange N4 fixtures from the reviewed snapshot using its own adapters.
set -eu
fail() { echo "N4 exchange: $*" >&2; exit 1; }
case "${1:-}:$#" in
    produce:3|consume:5) ;;
    *) fail "expected produce CHECKOUT OUTPUT or consume CHECKOUT PEER1 PEER2 PEER3" ;;
esac
pin=569061161275d4bf40fb8d5a78e2804c9eec4867
mode=$1
root=$(CDPATH='' cd "$2" && pwd -P)
shift 2
[ "$(git -C "$root" rev-parse HEAD)" = "$pin" ] || fail "unexpected checkout"
git -C "$root" diff --quiet HEAD -- research/native59 src/algo || fail "modified archive"
untracked=$(git -C "$root" ls-files --others -- research/native59 src/algo)
[ -z "$untracked" ] || fail "unexpected files in archived source"
d="$root/research/native59/phase4"
export P4_FLAGS='-O3 -ffp-contract=off'

if [ "$mode" = produce ]; then
    case "$(uname -s)-$(uname -m)" in
        Darwin-arm64) host=Darwin-arm64 ;;
        Linux-aarch64|Linux-arm64) host=Linux-arm64 ;;
        Linux-x86_64) host=Linux-x86_64 ;;
        *) fail "unexpected producer platform" ;;
    esac
    mkdir -p "$1"
    out=$(CDPATH='' cd "$1" && pwd -P)
    [ ! -e "$out/origin.txt" ] || fail "use a fresh fixture directory"
    "$d/check.sh" "$out"
    printf '%s %s\n' "$pin" "$host" > "$out/origin.txt"
    exit 0
fi

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for peer do
    origin=$(cat "$peer/origin.txt")
    case "$origin" in
        "$pin Darwin-arm64"|"$pin Linux-arm64"|"$pin Linux-x86_64") ;;
        *) fail "invalid producer metadata" ;;
    esac
    printf '%s\n' "$origin" >> "$tmp/origins"
    cmp "$peer/native.n4" "$peer/scalar.n4"
    cmp "$1/native.n4" "$peer/native.n4"
done
printf '%s %s\n' "$pin" Darwin-arm64 "$pin" Linux-arm64 "$pin" Linux-x86_64 > "$tmp/expected"
LC_ALL=C sort "$tmp/origins" > "$tmp/actual"
cmp "$tmp/expected" "$tmp/actual" || fail "incomplete or duplicate producer set"

"$d/build.sh" "$tmp/native" exercise.c
"$d/build.sh" "$tmp/scalar" exercise.c -DP4_SCALAR -DKLZP_NO_SIMD
for peer do
    "$tmp/native" read "$peer/scalar.n4"
    "$tmp/scalar" read "$peer/native.n4"
done
