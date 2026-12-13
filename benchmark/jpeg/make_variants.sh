#!/bin/sh
# JPEG variants for the coverage test of kjpg, from one source image, with libjpeg-turbo's cjpeg/jpegtran and sips.
#   benchmark/jpeg/make_variants.sh <source.jpg | source.ppm> <out dir>
# tests/jpeg was made with: python3 -I benchmark/jpeg/synth_ppm.py 200 152 7 src.ppm; make_variants.sh src.ppm tests/jpeg
# The files exercise: baseline / extended / progressive, 4:4:4 4:2:2 4:4:0 4:2:0 4:1:1 and grayscale, optimised
# tables, restart intervals, scan scripts (separate component scans, spectral selection, successive approximation),
# 16-bit quantisation tables, odd sizes, CMYK with an Adobe marker, trailing bytes, two images in one file,
# truncation, damage, and arithmetic coding (which kjpg must leave to the normal path).
set -e
src=$1; o=$2; mkdir -p "$o"
case "$src" in *.ppm) cp "$src" "$o/src.ppm";; *) djpeg -pnm "$src" > "$o/src.ppm";; esac
P="$o/src.ppm"
cjpeg -quality 75 "$P" > "$o/base420.jpg"
cjpeg -quality 90 -sample 1x1 "$P" > "$o/base444.jpg"
cjpeg -quality 85 -sample 2x1 "$P" > "$o/base422.jpg"
cjpeg -quality 85 -sample 1x2 "$P" > "$o/base440.jpg"
cjpeg -quality 85 -sample 4x1 "$P" > "$o/base411.jpg"
cjpeg -quality 85 -sample 2x2,2x1,1x1 "$P" > "$o/base_mixed.jpg"
cjpeg -quality 60 -optimize "$P" > "$o/opt420.jpg"
cjpeg -quality 80 -grayscale "$P" > "$o/gray.jpg"
cjpeg -quality 80 -progressive "$P" > "$o/prog420.jpg"
cjpeg -quality 92 -progressive -sample 1x1 "$P" > "$o/prog444.jpg"
cjpeg -quality 80 -progressive -grayscale "$P" > "$o/prog_gray.jpg"
cjpeg -quality 80 -restart 1 "$P" > "$o/rst_rows.jpg"
cjpeg -quality 80 -restart 7B "$P" > "$o/rst_7b.jpg"
cjpeg -quality 80 -restart 1B -sample 1x1 "$P" > "$o/rst_1b.jpg"
cjpeg -quality 80 -progressive -restart 2 "$P" > "$o/prog_rst.jpg"
cjpeg -quality 80 -progressive -restart 5B -sample 2x1 "$P" > "$o/prog_rst5b.jpg"
# optimised tables and a restart interval: a file the planner stores at once at ultra, which must stay stored
cjpeg -quality 92 -optimize -restart 8 "$P" > "$o/rst_opt_stored.jpg"
cjpeg -quality 3 "$P" > "$o/q3_16bit_tables.jpg"
cjpeg -quality 100 -sample 1x1 "$P" > "$o/q100.jpg"
# quality 100 with a restart interval: all-ones quantisation tables, which the route's gate leaves to the normal path
cjpeg -quality 100 -restart 4 -sample 1x1 "$P" > "$o/q100_rst.jpg"
cjpeg -quality 10 -baseline "$P" > "$o/q10.jpg"
printf '0: 0-63 0 0;\n1: 0-63 0 0;\n2: 0-63 0 0;\n' > "$o/s_sep.txt"
cjpeg -quality 80 -scans "$o/s_sep.txt" "$P" > "$o/seq_separate_scans.jpg"
printf '0: 0-63 0 0;\n1 2: 0-63 0 0;\n' > "$o/s_y_cc.txt"
cjpeg -quality 80 -scans "$o/s_y_cc.txt" "$P" > "$o/seq_y_then_cbcr.jpg"
printf '0 1 2: 0-0 0 0;\n0: 1-5 0 0;\n0: 6-63 0 0;\n1: 1-63 0 0;\n2: 1-63 0 0;\n' > "$o/s_spec.txt"
cjpeg -quality 80 -scans "$o/s_spec.txt" "$P" > "$o/prog_spectral_only.jpg"
printf '0 1 2: 0-0 0 3;\n0: 1-63 0 3;\n1: 1-63 0 3;\n2: 1-63 0 3;\n0 1 2: 0-0 3 2;\n0: 1-63 3 2;\n1: 1-63 3 2;\n2: 1-63 3 2;\n0 1 2: 0-0 2 1;\n0: 1-63 2 1;\n1: 1-63 2 1;\n2: 1-63 2 1;\n0 1 2: 0-0 1 0;\n0: 1-63 1 0;\n1: 1-63 1 0;\n2: 1-63 1 0;\n' > "$o/s_sa.txt"
cjpeg -quality 95 -scans "$o/s_sa.txt" "$P" > "$o/prog_deep_approx.jpg"
printf '0: 0-0 0 1;\n1: 0-0 0 1;\n2: 0-0 0 1;\n0: 1-63 0 0;\n1: 1-63 0 0;\n2: 1-63 0 0;\n' > "$o/s_noref.txt"
cjpeg -quality 80 -scans "$o/s_noref.txt" "$P" > "$o/prog_missing_refinement.jpg"
jpegtran -progressive "$o/base444.jpg" > "$o/tran_prog444.jpg"
jpegtran -optimize -restart 3 "$o/base420.jpg" > "$o/tran_opt_rst.jpg"
jpegtran -crop 91x61+16+16 "$o/base420.jpg" > "$o/odd_91x61.jpg"
jpegtran -crop 9x9+0+0 -progressive "$o/base444.jpg" > "$o/tiny_9x9_prog.jpg"
jpegtran -crop 1x1+0+0 "$o/base444.jpg" > "$o/tiny_1x1.jpg"
jpegtran -arithmetic "$o/base420.jpg" > "$o/arith_fallback.jpg"
if command -v sips >/dev/null 2>&1 && [ -f "/System/Library/ColorSync/Profiles/Generic CMYK Profile.icc" ]; then
    sips -m "/System/Library/ColorSync/Profiles/Generic CMYK Profile.icc" "$o/base444.jpg" --out "$o/cmyk_adobe.jpg" >/dev/null 2>&1 || true
    sips -s format jpeg -s formatOptions 70 "$o/base444.jpg" --out "$o/sips_q70.jpg" >/dev/null 2>&1 || true
fi
# trailing bytes, two images, truncation, damage
{ cat "$o/base420.jpg"; printf 'trailing bytes after the end marker \377\332 \377\330 xyz'; } > "$o/trailing.jpg"
cat "$o/base420.jpg" "$o/prog444.jpg" > "$o/two_images.jpg"
n=$(wc -c < "$o/base420.jpg"); head -c $((n * 6 / 10)) "$o/base420.jpg" > "$o/trunc_base.jpg"
n=$(wc -c < "$o/prog420.jpg"); head -c $((n * 6 / 10)) "$o/prog420.jpg" > "$o/trunc_prog.jpg"
n=$(wc -c < "$o/rst_rows.jpg"); head -c $((n / 2)) "$o/rst_rows.jpg" > "$o/trunc_rst.jpg"
head -c 300 "$o/base420.jpg" > "$o/trunc_header.jpg"
head -c $((n - 2)) "$o/rst_rows.jpg" > "$o/no_eoi.jpg"
python3 -I - "$o" <<'EOF'
import sys, os
o = sys.argv[1]
def rd(n): return bytearray(open(os.path.join(o, n), "rb").read())
def wr(n, d): open(os.path.join(o, n), "wb").write(bytes(d))
d = rd("base420.jpg"); d[len(d) // 2] ^= 0x5A; d[len(d) // 2 + 1] = 0x00; wr("damaged_base.jpg", d)
d = rd("prog420.jpg"); d[len(d) * 2 // 3] ^= 0xFF; wr("damaged_prog.jpg", d)
d = rd("rst_rows.jpg"); i = d.find(b"\xff\xd3", 700); d[i + 1] = 0xD5; wr("damaged_rst_number.jpg", d)
d = rd("base420.jpg"); i = d.find(b"\xff\xc4"); d[i + 5] = 0xFF; wr("damaged_dht.jpg", d)
d = rd("base420.jpg"); i = d.find(b"\xff\xc0"); d[i + 5] = 0xFF; d[i + 6] = 0xFF; wr("damaged_sof_huge.jpg", d)
d = rd("base420.jpg"); i = d.find(b"\xff\xda"); wr("fill_bytes.jpg", d[:i] + b"\xff\xff\xff" + d[i:])
d = rd("base420.jpg"); wr("eoi_twice.jpg", d + b"\xff\xd9")
# pad bits 0 instead of 1 in the last byte of the scan (when the last byte has pad bits)
d = rd("gray.jpg"); wr("garbage_only.jpg", b"\xff\xd8" + bytes(range(256)) * 4)
EOF
# flat tiles, optimised tables, restart markers: 1.7 KB that the general model codes smaller than kjpg (the
# direct-path test of the route must send it there, tests/test_kjpg.sh)
python3 -I "$(dirname "$0")/smooth_ppm.py" steps 512 384 "$o/smooth.ppm"
cjpeg -quality 85 -optimize -restart 1 "$o/smooth.ppm" > "$o/smooth_steps_rst.jpg"
rm -f "$o"/s_*.txt "$o/src.ppm" "$o/smooth.ppm"
ls "$o" | wc -l
