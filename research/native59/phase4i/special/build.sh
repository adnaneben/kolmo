#!/bin/sh
# Arguments are a read-only Phase 4H A main export, and fresh private scratch.
set -eu
p=$(cd "$(dirname "$0")" && pwd)
main=${1:?absolute main export}
w=${2:?absolute scratch}
src="$main/src"
lib="$main/build/libkolmo.a"
export TMPDIR="$w"
python3 -B "$p/overlay.py" "$main" "$w"
case "$(uname -s)" in
    Darwin) flags="-mcpu=native" ;;
    *) flags="-march=native -fno-plt" ;;
esac
compile_special() {
    cc -O3 $flags -ffp-contract=off -I"$src" -I"$src/algo" -I"$p" -I"$p/../../phase4g/pdf" "$@"
}
compile_special -Wall -Wextra -Werror "$p/frame.c" "$lib" -lpthread -lm -o "$w/stock"
compile_special -c "$w/kolmo-special.c" -o "$w/kolmo.o"
compile_special -DSPECIAL -Wall -Wextra -Werror "$w/overlay.c" "$w/krf.c" "$w/kolmo.o" \
    "$lib" -lpthread -lm -o "$w/special"
