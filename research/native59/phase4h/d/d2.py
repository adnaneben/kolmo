# SPDX-License-Identifier: Apache-2.0
"""Generate exactly one D2 variant in scratch. Never edit D or mix formats."""
import csv
import ctypes as c
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import sys
import study

C = r"""
        uint16_t *weights=m->weights[k];
        unsigned expert[4][16], factor[4], total=0;
        unsigned norm[4]={16,base,level1,level1*(prior2+b->sum)};
        for (unsigned j=0;j<16;j++) {
            expert[0][j]=1;
            expert[1][j]=1+2*count(g,j);
            expert[2][j]=expert[1][j]*prior1+base*count(a,j);
            expert[3][j]=expert[2][j]*prior2+level1*count(b,j);
        }
        unsigned mass[16]={0};
        for (unsigned j=0;j<4;j++) {
            if (skip<16) {
                norm[j]-=expert[j][skip];
                expert[j][skip]=0;
            }
            factor[j]=((uint32_t)weights[j]<<21)/norm[j];
            total+=norm[j]*factor[j];
            for (unsigned l=0;l<16;l++) mass[l]+=factor[j]*expert[j][l];
        }
"""
UPDATE = r"""
        uint64_t cumulative=0;
        unsigned previous=0;
        for (unsigned e=0;e<4;e++) {
            cumulative+=factor[e]*expert[e][nib];
            unsigned upto=(unsigned)(1008*cumulative/mass[nib]);
            weights[e]=(uint16_t)(4+upto-previous);
            previous=upto;
        }
"""
READER = """
            uniform = [1]*16
            zero = [2*c+1 for c in common]
            order1 = combine(zero, one)
            experts = [uniform, zero, order1, combine(order1, two)]
            if depth and prediction is not None and prediction // 16 == number:
                for hist in experts:
                    hist[prediction % 16] = 0
            weighted = [[value * ((2**21 * w) // sum(hist)) for value in hist]
                        for hist,w in zip(experts, weights[depth])]
            dist = list(map(sum, zip(*weighted)))
            symbol = stream.read(dist)
            contributions = [r[symbol] for r in weighted]
            cuts = [sum(contributions[:x])*1008 // sum(contributions) for x in range(5)]
            weights[depth] = [4+b-a for a,b in zip(cuts,cuts[1:])]
"""


def generate(scratch):
    def insert(text, marker, prefix):
        assert text.count(marker) == 1
        return text.replace(marker, prefix + marker)
    def block(text, begin, end, new):
        assert text.count(begin) == text.count(end) == 1
        return text[:text.index(begin)] + new + text[text.index(end):]

    lab = study.LAB
    text = insert((lab/"d.c").read_text(), "    Slot two", "    uint16_t weights[2][4];\n")
    text = insert(text, "    uint32_t history", "    for (unsigned k=0;k<2;k++)\n"
                  "        for (unsigned j=0;j<4;j++) m->weights[k][j]=256;\n")
    text = block(text, "        unsigned total=level1", "        unsigned start=0, nib=0;", C)
    text = insert(text, "        x=16*x+nib;", UPDATE)
    (scratch/"d.c").write_text(text)
    shutil.copy(lab/"d_lab.c", scratch)
    reader = insert((lab/"ref.py").read_text(), "    run = 0\n    for pos",
                    "    weights = [[256]*4 for _ in range(2)]\n")
    reader = block(reader, "            dist = combine(", "            number = 16*", READER)
    (scratch/"d2ref.py").write_text(reader)


def build(scratch):
    generate(scratch)
    spec = importlib.util.spec_from_file_location('d2ref', scratch/"d2ref.py")
    reader = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(reader)
    binaries = {}
    for arm, src in [("D", "d_lab.c"), ("plain_D", "d.c")]:
        file = scratch/(arm+".so")
        subprocess.run([study.CC, *study.FLAGS, "-I"+str(study.LAB),
                        scratch/src, "-lm", "-o", file], check=True)
        binaries[arm] = c.CDLL(str(file))
    binaries["D"].study.restype = c.c_size_t
    study.arms = lambda: [("D","D",0,0)]
    study.decode = reader.decode
    return binaries


def main(scratch):
    if not __debug__ or not scratch.is_absolute() or any(scratch.iterdir()):
        raise ValueError("use assertions and fresh absolute scratch")
    libs = build(scratch)
    rows = list(study.rows(libs))
    with (scratch/"d2.csv").open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0], lineterminator="\n")
        writer.writeheader()
        for r in rows:
            writer.writerow(dict(r, arm="D2"))
    files = {p.name:study.sha(p.read_bytes()) for p in scratch.glob("*") if p.is_file()}
    files["d2.py"] = study.sha(Path(__file__).read_bytes())
    (scratch/"d2.json").write_text(json.dumps(files, indent=2, sort_keys=True)+"\n")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
