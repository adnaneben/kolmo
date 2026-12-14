#!/bin/sh
# Run sequentially in a fresh temporary build folder. No timed operations.
set -eu
cd "$(dirname "$0")"
here=$PWD
d=$(mktemp -d "$here/.audit.XXXXXX")
trap 'rm -rf "$d"' EXIT HUP INT TERM
root="$here/../../.."
b="$here/../phase4b"
src="$root/src"
fixtures="$root/tests/independence"
# Extract only Kolmo's round-up functions for the optional outer layer.
sed -n '/^static const uint32_t kmem_steps/,/^}/p' "$src/core/memory.c" > "$d/rounding.h"
run_checked() { python3 "$here/idle.py" "$@"; }
build_one() {
    # CFLAGS is split so callers can select sanitizers.
    # shellcheck disable=SC2086
    run_checked "${CC:-cc}" -std=c11 -Wall -Wextra -Werror ${CFLAGS:--O2} \
      -I"$src" -I"$b" -I"$d" -I"$fixtures" "$@"
}
if [ "${1:-}" = compat ]; then
    # Phase 4B requires a positive encode budget even for empty frames.
    # Zero is valid here, and a one-byte-short test requires a positive bound.
    sed -e 's/assert(eh && eh!=SIZE_MAX/assert(eh!=SIZE_MAX/' \
        -e 's/assert(!b4_pack_limited(x,n,exact,z,p,enc,eh-1));/if(eh) assert(!b4_pack_limited(x,n,exact,z,p,enc,eh-1));/' \
        "$b/frame_test.c" > "$d/compat.c"
    build_one "$here/frame.c" "$b/sort.c" "$b/inverse.c" "$src/algo/krans.c" \
      "$src/algo/par.c" "$fixtures/inputs.c" "$d/compat.c" -lpthread -o "$d/compat"
    run_checked "$d/compat" > "$d/actual.csv"
    head -66 "$b/evidence/final-threads.csv" | cmp - "$d/actual.csv"
    exit
fi
(
    cd "$d"
    build_one -c -DD4_TRACE -include "$here/probe.h" \
      -Db4_bound=old_bound -Db4_pack=old_pack -Db4_unpack=old_unpack \
      -Db4_encode_heap=old_encode_heap -Db4_decode_heap=old_decode_heap \
      -Db4_pack_limited=old_pack_limited -Db4_unpack_limited=old_unpack_limited \
      -Dkolmo_crc32c=old_crc32c "$b/frame.c" -o old.o
    build_one -c -DD4_TRACE -include "$here/probe.h" "$here/frame.c" "$b/sort.c" \
      "$b/inverse.c" "$src/algo/krans.c" "$src/algo/par.c"
    build_one "$here/audit.c" "$here/probe.c" "$fixtures/inputs.c" ./*.o -lpthread -o audit
)
run_checked "$d/audit" "$@"
