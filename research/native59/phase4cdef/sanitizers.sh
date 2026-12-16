set -eu
i=research/native59/phase4cdef
for san in address,undefined thread; do
    export P4X_BUILD=build/p4x-$san
    sh $i/build.sh -O1 -g -fsanitize=$san -fno-omit-frame-pointer -fno-sanitize-recover=all
    python3 $i/peers.py produce "$P4X_BUILD/frames"
    cmp "$P4X_BUILD/frames/frames.csv" "$i/evidence/peers-canonical.csv"
    echo "$san passed"
done
