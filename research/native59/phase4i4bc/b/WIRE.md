# TC private byte protocol

One tag D0 (literal only) or D1 (optional runs), followed by the interval
stream. Raw size n external, 1 through 2²⁴. Separate disjoint buffers.
tc_enc returns positive payload bytes, zero on failure. tc_dec returns
zero on success. Output may hold a prefix on failure. No CRC. Use a
trusted outer limit and integrity check before exposing bytes. For n=1
the payload is tag, byte, four zeros. Flipping the byte gives another
valid stream.

At i≥3 form key ((x[i−2]−x[i−3]) mod 256, (x[i−1]−x[i−2]) mod 256).
Look up the latest j<i with that key. Insert every position ≥3, including
each byte inside a run. Missing j, including i<3, means no copy flag, no
copy, and prediction zero. Else let s=(x[i−1]−x[j−1]) mod 256 and
prediction = (x[j]+s) mod 256. If D1 and j exists, read the copy bit
from F[previous token was copy, s≠0, i−j≤16]. Previous defaults to false.

A one means run. Read k ones then a zero through G[s≠0,depth] from depth
zero. Reject k>15. Read k lower bits as an unsigned MSB-first integer
through T[k,ordinal] starting at ordinal zero. Length = 2^k + lower.
Reject beyond n−i. Emit x[i+r]=(x[j+r]+s) mod 256 sequentially for r
from 0 to length−1. The encoder uses the longest run available up to
65535 even on a single hit. Readers accept any legal segmentation.

Otherwise emit a literal by decoding 8 MSB-first bits. Start v=1 and
update v=2v+bit. The counters before the bit are global g[j present,v]
and local l[j present,previous raw byte,v] with previous byte zero
at i=0. The byte is the low eight bits of v XOR prediction. A run
does not consume or update literal contexts.

Every counter is a pair of nonnegative counts starting at zero. For
F/G/T use p=c0+1, q=c0+c1+2. For literals use h=g0+g1+2,
p=l0·h+4(g0+1), q=(l0+l1+4)·h. After each bit increment its count in
each used counter. When a counter sum reaches 1024 halve both components
rounding up.

Inclusive interval starts [0,2³²−1]. Initialize code from four big-endian
input bytes. Split at lo+clamp(floor((hi−lo+1)·p/q),1,hi−lo). A code
below split takes bit zero with hi=split−1, otherwise bit one with
lo=split. While the top bytes of lo and hi coincide, output that common
byte when writing and shift both bounds left by eight modulo 2³²,
filling low bits of hi with 255. The reader shifts code identically and
brings in the next byte. The writer appends lo as a four-byte big-endian
integer. Require exact input consumption, code=lo and n output bytes.
Missing bytes are an error.
