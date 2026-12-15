"""Paired, forced word probes on the six exposed 4I edge texts.

These are transform diagnostics. They never enter the production planner
score or imply the automatic encoder reached the word trial.
"""
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import sys

from edge import CASES, generate
from lab import P, N, I, L, PINS, load, buf, readbuf, encode, sha


def bind(lib):
    for name, result, args in (
        ("word_encode_pub", L, [P,N,P,N]),
        ("word_decode_pub", I, [P,N,P,N]),
        ("kolmo_klzh_bound", N, [N]),
        ("kolmo_klzh2_compress", N, [P,N,P,N,I]),
        ("kolmo_klzh2_decompress", I, [P,N,P,N]),
    ):
        fn = getattr(lib, name)
        fn.argtypes, fn.restype = args, result
    return lib


def inverse(libs, stream, original, method):
    checks = {}
    n = len(original)
    for pin, lib in libs.items():
        dst = buf(n)
        assert getattr(lib, method)(stream,len(stream),dst,n) == 0
        data = readbuf(dst,n)
        assert data == original
        checks[pin] = sha(data)
    return checks


def probe(libs, pin, x):
    # src/core/common.h kprobe_size_l(..., 3). Retain raw and coded
    # lengths separately, even when the probe substitutes the input size.
    lib = libs[pin]
    cap = lib.kolmo_klzh_bound(len(x))
    dst = buf(cap)
    z = lib.kolmo_klzh2_compress(x,len(x),dst,cap,3)
    wire = readbuf(dst,z)
    return dict(n=len(x),source=sha(x),cap=cap,z=z,price=min(z,len(x)) if z else len(x),
                wire=sha(wire) if z else None,
                restored=inverse(libs,wire,x,"kolmo_klzh2_decompress") if z else {})


def trial(libs, pin, x):
    n = len(x)
    assert 65535 <= n <= 65537
    dst = buf(n+64)
    z = libs[pin].word_encode_pub(x,n,dst,n+64)
    if n < 65536:
        assert z == -1
        return dict(status="below window",rc=z)
    if z <= 0:
        return dict(status="declined",rc=z)
    word = readbuf(dst,z)
    checks = inverse(libs,word,x,"word_decode_pub")
    count_at = word[0]+2
    count = int.from_bytes(word[count_at:count_at+4],"little")
    entries = word[count_at+4:].split(b"\n",count)
    assert len(entries) == count+1
    dictionary = z-len(entries[-1])
    plain = probe(libs,pin,x)
    transformed = probe(libs,pin,word)
    high = sum(v>=128 for v in x)
    bar = 85 if high*20>=n else 99
    return dict(status="ok",rc=z,high_bytes=high,threshold=bar,word_sha=sha(word),
                dictionary_B=dictionary,entries=count,high_entries=sum(
                    any(v>=128 for v in w) for w in entries[:-1]),restored=checks,
                plain=plain,transformed=transformed,
                passes_probe=100*transformed["price"]<bar*plain["price"],
                delta_with_length=transformed["price"]+4-plain["price"])


def main(libdir, output):
    libs = {pin:bind(load(libdir/(pin+"-clean"))) for pin in PINS}
    with output.open("x") as dst:
        for name in CASES:
            if not name.startswith(("xml-", "sql-")):
                continue
            item,x,_ = generate(name)
            for pin in ("M","R"):
                row = dict(key=item["id"],system=pin,n=len(x),source=sha(x))
                try:
                    row.update(trial(libs,pin,x))
                except Exception as exc:
                    row.update(status="failed",reason=repr(exc))
                dst.write(encode(row))
                print(name,pin,row["status"],row.get("plain",{}).get("price"),
                      row.get("transformed",{}).get("price"),row.get("passes_probe"),
                      row.get("delta_with_length"),row.get("high_entries"))
                if row["status"] == "failed":
                    raise RuntimeError(row["reason"])


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Assertions required")
    main(*map(Path,sys.argv[1:]))
