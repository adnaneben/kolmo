#!/usr/bin/env python3
"""Add the kjpg (codec 52) frames and test vectors to the frozen corpus. Run once; it never rewrites a file.

usage: python3 tests/make_kjpg_frames.py --kolmo BUILD --tool KJPG_TOOL --commit SHA

tests/v12/codecs/kjpg/: frames written by `kolmo -U -T1` from JPEG files of tests/jpeg that carry a restart interval
(the only files the encoder gives to kjpg, FORMAT.md 25), with the originals in in/ and a frames.json in the layout of
r0.0.2 (tests/make_v12_frames.py). tests/vectors/kjpg/: bare codec-52 streams written by kjpg_compress through
benchmark/jpeg/kjpg_tool.c for the JPEG variants the routed encoder does not send to kjpg (no restart interval), each
decoding to the file of tests/jpeg that vectors.json names. tests/kjpg_reference.py decodes both sets;
tests/check_v12_frames.py decodes the frames through the CLI. tests/v12/MANIFEST is pinned and is not extended: the
"frame original" pairs (paths from tests/v12) are in tests/v12/codecs/kjpg/MANIFEST.

After it: python3 tests/check_v12_pinned.py --write
"""
import argparse, hashlib, json, os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from make_v12_frames import frame_summary

FRAMES = ["rst_rows", "rst_1b", "rst_7b", "prog_rst", "prog_rst5b", "tran_opt_rst", "trunc_rst", "damaged_rst_number",
          "no_eoi", "cmyk_adobe"]
VECTORS = ["gray", "base420", "base444", "base411", "base_mixed", "two_images", "prog_deep_approx", "tiny_1x1",
           "q3_16bit_tables", "trunc_prog", "fill_bytes", "trailing"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kolmo", required=True); ap.add_argument("--tool", required=True); ap.add_argument("--commit", required=True)
    a = ap.parse_args()
    src = os.path.join(HERE, "jpeg")
    out = os.path.join(HERE, "v12", "codecs", "kjpg"); ind = os.path.join(out, "in"); os.makedirs(ind, exist_ok=True)
    jpath = os.path.join(out, "frames.json")
    man = json.load(open(jpath)) if os.path.exists(jpath) else {"release": "0.0.3 (written before the release, see written_by)", "frames": []}
    have = {e["file"] for e in man["frames"]}
    ver = subprocess.run([a.kolmo, "--version"], capture_output=True, text=True).stdout.strip()
    ver = "%s, commit %s of branch claude/jpeg-recompress (kjpg stream version 1)" % (ver, a.commit)
    with tempfile.TemporaryDirectory() as tmp:
        back = os.path.join(tmp, "back")
        for name in FRAMES:
            fn = name + ".jpg.LU.kolmo"
            if fn in have: continue
            orig = os.path.join(ind, name + ".jpg")
            if not os.path.exists(orig): shutil.copyfile(os.path.join(src, name + ".jpg"), orig)
            data = open(orig, "rb").read(); dst = os.path.join(out, fn)
            subprocess.run([a.kolmo, "-U", "-q", "-f", "-T1", orig, "-o", dst], check=True)
            subprocess.run([a.kolmo, "-d", "-q", "-f", dst, "-o", back], check=True)
            if open(back, "rb").read() != data: sys.exit("round trip failed: " + fn)
            f = open(dst, "rb").read(); s = frame_summary(f)
            if [b[0] for b in s["blocks"]] != [52]: sys.exit("not one kjpg block: " + fn)
            man["frames"].append({"file": fn, "input": "in/" + name + ".jpg", "options": "-U", "written_by": ver,
                                  "frame_sha256": hashlib.sha256(f).hexdigest(), "frame_bytes": len(f),
                                  "decoded_sha256": hashlib.sha256(data).hexdigest(), "decoded_bytes": len(data), "summary": s})
            print("%-36s %7d -> %7d" % (fn, len(data), len(f)))
        man["frames"].sort(key=lambda e: e["file"])
        json.dump(man, open(jpath, "w"), indent=1); open(jpath, "a").write("\n")
        with open(os.path.join(out, "MANIFEST"), "w") as m:
            for e in man["frames"]: m.write("codecs/kjpg/%s codecs/kjpg/%s\n" % (e["file"], e["input"]))
        vdir = os.path.join(HERE, "vectors", "kjpg"); os.makedirs(vdir, exist_ok=True)
        vpath = os.path.join(vdir, "vectors.json")
        vec = json.load(open(vpath)) if os.path.exists(vpath) else {
            "note": "bare codec-52 streams (FORMAT.md 25) written by kjpg_compress; each decodes to tests/jpeg/<original>",
            "written_by": ver, "vectors": []}
        have = {v["file"] for v in vec["vectors"]}
        for name in VECTORS:
            fn = name + ".c52.z"
            if fn in have: continue
            dst = os.path.join(vdir, fn); data = open(os.path.join(src, name + ".jpg"), "rb").read()
            subprocess.run([a.tool, "c", os.path.join(src, name + ".jpg"), dst], check=True, capture_output=True)
            subprocess.run([a.tool, "d", dst, back, str(len(data))], check=True, capture_output=True)
            if open(back, "rb").read() != data: sys.exit("round trip failed: " + fn)
            z = open(dst, "rb").read()
            vec["vectors"].append({"file": fn, "original": name + ".jpg", "bytes": len(z), "sha256": hashlib.sha256(z).hexdigest(),
                                   "decoded_bytes": len(data), "decoded_sha256": hashlib.sha256(data).hexdigest()})
            print("%-36s %7d -> %7d" % (fn, len(data), len(z)))
        vec["vectors"].sort(key=lambda v: v["file"])
        json.dump(vec, open(vpath, "w"), indent=1); open(vpath, "a").write("\n")


if __name__ == "__main__":
    main()
