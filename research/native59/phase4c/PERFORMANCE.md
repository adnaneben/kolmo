# Size and resource evidence

In this standalone comparison the emitted size includes the complete M4C1
frame. Price is the smaller of frame and raw length. The reference uses
the default codec 18 payload or raw length on a decline. Both exclude the
outer Kolmo container. A separate P4X1 exchange adds its own envelope.
Keep the [standalone prices](model/evidence/summary.csv) separate from
those exchange lengths.

| Exposed panel | Default 18 price | Mixer emitted | Mixer price | Wins / losses / ties | Worst price change |
|---|---:|---:|---:|---:|---|
| Eight synthetic | 2,109,646 | 2,043,912 | 2,043,896 | 2 / 5 / 1 | skew +7,888 |
| Nine repository | 1,315,596 | 1,246,844 | 1,246,844 | 8 / 1 / 0 | code.x86 +5,816 |
| Source archive | 722,830 | 701,808 | 701,808 | 1 / 0 / 0 | src.tar −21,022 |
| Five additional files | 73,734 | 67,148 | 67,132 | 4 / 0 / 1 | random.bin 0 |
| Fifteen prefixes | 37,326 | 34,204 | 34,204 | 15 / 0 / 0 | code.x86 16 KiB −62 |

Prefixes overlap their parents. The [backoff comparison](model/README.md)
remains useful on small cuts and simple distributions. See the
[losing cases](REGRESSIONS.md) before interpreting aggregate savings.

Both trial inverses use 4(n+1) caller scratch bytes and no additional heap
in the one-primary domain. The pair walk takes floor(n/2) transitions
plus an odd tail, with extra scans and counters. The forward trial uses
4n caller bytes plus up to 4n heap bytes. A 4 MiB block of period 253
retains 505 suffixes and needs 2,020 heap bytes for their ranks.
A full-length refinement at that size needs 16,777,216 bytes.

The model's explicit heap bound reaches 44,047,362 bytes per call.
These bounds exclude caller I/O, stack, allocator overhead and simultaneous
calls. No paired wall time, CPU, instruction counts, latency, throughput
or peak RSS were measured here. Every tier verdict remains open.
