"""Instrument only pin-checked temporary copies. Compare every result to clean."""
# SPDX-License-Identifier: Apache-2.0
from hashlib import sha256
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
from cases import ROOT

H = ROOT/"research/native59/phase4h"
sys.path.insert(0, str(H/"a"))
from build import FLAGS, ENV, PINS

def file_sha(path):
    return sha256(path.read_bytes()).hexdigest()


def build(stock, dest, pin):
    assert (stock/".commit").read_text().strip() == PINS[pin]
    dest.mkdir()
    shutil.copytree(stock/"src", dest/"src")
    code = {}
    def inject(file, src, edit):
        if file not in code:
            raw = subprocess.check_output(["git","show",PINS[pin]+":src/core/"+file],cwd=ROOT)
            assert raw == (dest/"src/core"/file).read_bytes()
            code[file] = raw.decode()
        assert code[file].count(src) == 1, (file,src)
        code[file] = code[file].replace(src,edit)
    def before(file, src, label, *expressions):
        line = 'fprintf(stderr, "special '+label+' '+(' '.join(['%lld']*len(expressions)))+'\\n", '
        line += ', '.join('(long long)('+x+')' for x in expressions)+');\n'
        inject(file,src,line+src)
    c,b = "compress.c","blocks.c"
    before(b, "if (az && az < cur)", "pcm", "len", "az", "cur", "J->aud_prof", "f1-f0")
    before(c, "size_t tn; uint8_t *t = kv_transform", "video_probe","n")
    before(c, "if (z <= 0 || (tot = HDR + IDX + 4 + (size_t)z) >= n)", "video", "n", "tn", "z")
    if pin == "M":
        before(b, "if (k3_ref_log) fprintf", "mp3", "len", "kz", "ref")
        before(b, "if (kz && !kjpg_cap_after", "jpeg", "len", "kz", "ref","lost","!lost && kjpg_try(ref,len)")
        pc = "size_t pc = full ? codec_compress(xp, codec, level, raw, len, alt, cap) : 0;"
        inject(b, pc, pc + r' fprintf(stderr, "special tensor %zu %zu %zu %d %zu\n", len, cl, pc, full, w);')
        before(b, "size_t cl = kg_encode_fast(xp,", "tensor_probe", "len", "w")
        before(c, "if (!force && (able * 256", "census", "n", "ck.flate", "ck.dct_gated", "ck.dct_other", "ck.lzw")
        before(c, "if (fr || !(st.rebuilt", "pdf", "n", "fr", "fr ? 0 : tn", "st.deflate_bytes", "st.jpeg_in",
               "st.lzw_in", "st.inflated_bytes", "st.diff_bytes", "st.fonts", "st.jpeg", "st.lzw")
        before(c, "if (pl && kolmo_pdf_net_fail == 2)", "pdf_net", "n", "tot", "pz", "sc")
        before(c, "if (kc_test_fail != 1 && kc_probe", "column_probe", "n")
        before(c, "if (z < 0 && z != KOLMO_ERR_MEMORY)", "column", "n", "z", "tn", "cut", "q->mode")
        before(c, "if (zn < 0 || (size_t)zn <= tot", "column_net", "n", "tot", "zn")
        before(c, "if (zp <= 0) { ret = zp", "font", "n", "z", "zp", "tn")
        cmd="if (!so.max_layout || srb_forward(s, n, &so, &t, &tn, &st))"
        inject(c,cmd, r'''int srbrc = so.max_layout ? srb_forward(s,n,&so,&t,&tn,&st) : -3;
    if (srbrc >= 0) fprintf(stderr, "special srb %zu %d %zu %llu %llu %u %u %u\n", n, srbrc, tn, (unsigned long long)st.comp_bytes, (unsigned long long)st.raw_bytes, st.found[1], st.found[2], st.found[3]);
    if (srbrc)''')
        before(c, "if (in9 && (z <= 0", "srb_net", "n", "z", "z9", "b", "tn", "rl")
    for file, text in code.items():
        (dest/"src/core"/file).write_text(text)
    extra = "-Wl,-dead_strip" if platform.system()=="Darwin" else "-Wl,--gc-sections"
    cmd = ["cc",*FLAGS,"-Isrc","-c","src/kolmo.c","-o","observed.o"]
    subprocess.run(cmd, cwd=dest, env=ENV, check=True)
    link = ["cc",*FLAGS,"-Isrc",str(stock/"driver.c"),"observed.o",str(stock/"build/libkolmo.a"),
            "-o","observed", extra,"-lpthread","-lm"]
    subprocess.run(link, cwd=dest, env=ENV, check=True)
    return dict(pin=PINS[pin],flags=FLAGS, clean=file_sha(stock/"clean"), driver=file_sha(stock/"driver.c"),
                observed=file_sha(dest/"observed"), edited={f:file_sha(dest/"src/core"/f) for f in code})


def main(stock, dest):
    dest.mkdir()
    result = {pin:build(stock/pin,dest/pin,pin) for pin in PINS}
    result["host"] = dict(cpu=platform.machine(), os=platform.system(),
                          compiler=subprocess.check_output(["cc","--version"],text=True).splitlines()[0])
    (dest/"observers.json").write_text(json.dumps(result,sort_keys=True,indent=2)+"\n")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    main(*(Path(a).resolve() for a in sys.argv[1:]))
