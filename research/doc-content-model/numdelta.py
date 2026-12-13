# usage: python3 -I numdelta.py IN OUT [mode]
# Prototype of a numeric transform for page content streams: every numeric operand is rewritten as its difference from
# the operand in the same place of the previous use of the same operator (mode "op", the default) or from the number
# two back (mode "axis": x against x, y against y). A number that does not survive the round trip keeps its text
# with a '=' in front. Mode "abs": as "op", for the operators that take absolute positions only (Tm re m l c v y cm). Strings are skipped. Each rewritten number is checked to round-trip; no inverse pass is written (a measurement prototype).
import re, sys
from decimal import Decimal
data = open(sys.argv[1], "rb").read(); mode = sys.argv[3] if len(sys.argv) > 3 else "op"
NUM = re.compile(rb"[+-]?(\d+\.?\d*|\.\d+)$")
WS = b" \t\r\n\x00\x0c"; DELIM = b"()<>[]{}/%"
def tokens(b):
    i = 0; n = len(b)
    while i < n:
        c = b[i]
        if c == 0x28:
            j = i + 1; depth = 1
            while j < n and depth and j - i < 4096:
                if b[j] == 0x5C: j += 2; continue
                if b[j] == 0x28: depth += 1
                elif b[j] == 0x29: depth -= 1
                j += 1
            yield ("s", i, min(j, n)); i = min(j, n)
        elif c in WS or c in DELIM:
            j = i + 1
            if c == 0x2F:
                while j < n and b[j] not in WS and b[j] not in DELIM: j += 1
            yield ("o", i, j); i = j
        else:
            j = i
            while j < n and b[j] not in WS and b[j] not in DELIM: j += 1
            yield ("t", i, j); i = j
def fmt(d, dec):
    s = ("%." + str(dec) + "f") % d if dec else "%d" % d
    return s.encode()
def forward(b):
    out = []; last = {}; pend = []; hist = []
    def flush(op):
        if mode == "abs" and op not in (b"Tm", b"re", b"m", b"l", b"c", b"v", b"y", b"cm"): pend.clear(); return
        for k, (tok, idx) in enumerate(pend):
            key = (op, k, len(pend)) if mode != "axis" else None
            txt = tok; dec = len(tok.split(b".")[1]) if b"." in tok else 0
            prev = last.get(key) if mode != "axis" else (hist[-2] if len(hist) >= 2 else None)
            v = Decimal(tok.decode())
            if prev is not None and dec <= 6:
                d = v - prev[0]
                dt = fmt(d, dec)
                back = fmt(prev[0] + Decimal(dt.decode()), dec)
                if back == tok: txt = dt
                else: txt = b"=" + tok
            else: txt = b"=" + tok
            if mode != "axis": last[key] = (v, dec)
            else: hist.append((v, dec))
            out[idx] = txt
        pend.clear()
    for kind, i, j in tokens(b):
        tok = b[i:j]
        if kind == "t" and NUM.match(tok) and len(tok) <= 14: pend.append((tok, len(out))); out.append(tok)
        elif kind == "t": flush(tok); out.append(tok)
        else:
            out.append(tok)
            if kind == "o" and tok[:1] == b"/": pass
    flush(b"")
    return b"".join(out)
t = forward(data)
open(sys.argv[2], "wb").write(t)
print(len(data), len(t))
