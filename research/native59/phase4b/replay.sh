#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
dir=research/native59/phase4b
d=build/p4b
sh "$dir/build.sh" panel
git archive --format=tar 8e2d15029a09eebb9060f473a774c944774304c8 src > "$d/src.tar"
echo 'panel,name,n,fnv,c18_rc,c18,small_frame,small,small_hash,small_mode,large_frame,large,large_hash,large_mode,auto_frame,auto,auto_hash,auto_mode,copy_frame,copy,copy_hash,copy_mode,predict_frame,predict,predict_hash,predict_mode,mean_frame,mean,mean_hash,mean_mode,verified'
run_one() {
    row=$("$d/panel" "$2")
    printf '%s,%s,%s\n' "$1" "$2" "$row"
}
for s in text:1048576:17 binary:1048576:14 lzp:1048576:19 runs:1048577:16 skew:3000000:20 random:1048576:13 period:1048576:17 zero:1048576; do run_one synthetic "$s"; done
for f in FORMAT.md src/cli/cli.c bigprog-arm64 code.x86 bundle.tar events.jsonl derived.csv gray-big.pgm mixed.bin; do
    case "$f" in FORMAT.md|src/*) ;; *) f=tests/v12/r0.0.2/in/$f ;; esac
    run_one repository "$f"
done
run_one archive "$d/src.tar"
