# PDF layout reservation experiment

**Research only, no promotion.** A large first stream can spend most of the
layout allowance and displace a more useful stream. This demonstrates a
mechanism suggested by [#57](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7668049166).
The historical misses remain unattributed. No holdout or timing was used.

## Complete frames

T1, explicit 512 MiB encoding and limited decoding, bytes including headers.
All four inputs are engineered. AB, BA and AC are stream wrappers only.
The one-page PDF uses the same A and B as AB under an EmbeddedFiles name tree.
These are dependent controls. They give no estimate of typical PDF gains.

| Input | Input bytes | Plain -U | Stock -Ue | Reservation -Ue | Result |
| --- | ---: | ---: | ---: | ---: | --- |
| One page with attachments | 83,391 | 17,845 | 17,845 | 708 | PDF route after retry |
| AB | 82,454 | 17,483 | 17,483 | 401 | PDF route after retry |
| BA | 82,454 | 17,499 | 402 | 402 | PDF route, no retry |
| AC | 163,508 | 30,727 | 30,727 | 30,727 | Ordinary fallback after fruitless retry |

The first-fit probe reproduced the independently linked stock -Ue bytes in
all four cases. All 16 complete frames decoded exactly at the same limit.
The stock binary also decoded all four reservation frames, comparing every
byte. Poppler pdfinfo identified one page and pdfdetach recovered both
attachments exactly. Input, attachment and frame hashes are in
[results.txt](results.txt). The PDX1 body budget excludes recipe and header.

## Cause and counterexample

- A is zero fill, 1,305 stored bytes expanding to 1,323,795. B is deliberately
  regular invoice text, 80,987 expanding to 687,500. Each matches exactly in
  isolation at the same 1,708,208-byte body ceiling. Both pass the 1,024-byte
  stream gate. Neither needs a reconstruction diff.
- AB and BA need exactly 2,011,457 body bytes for both. One byte below that
  ceiling only the first stream fits. At equality and one byte above, both
  match and the retry stays off. The default ceiling takes only A on AB, too
  little stored coverage for the production 1/8 done-share check.
- In AC the second stream contains B twice. Both exceed half the available
  expansion allowance. Reservation **regresses** coverage from 1,305 to zero
  stored bytes, repeats work and saves nothing. The normal guard remains on.
- The public tests/pdfflate/zlib_strategies.pdf fixture had no retry. Both
  policies rebuilt 16 of 20 streams covering 360,259 bytes. A synthetic mixed
  dictionary with a dummy DCT payload also kept first fit. Both are layout
  controls only. All 28 layout checks passed byte-exact inversion.

## Intervention

[replay.c](replay.c) links the unchanged main archive. In the probe only, a
second build of main's pdfflate.c renames the forward function so a wrapper
can call it. Stock first fit runs first. Consider just one retry when it
rebuilds one of multiple streams, misses the 1/8 check, and the chosen
inflated length exceeds half of (body ceiling minus input). Keep first fit
for nonstandard gates, trials, detected mixed kinds, reconstruction diffs or
inconsistent counts. The census is a heuristic. The wrapper frees the first
layout before retrying and uses the existing trial callback to decline
contents larger than half the allowance. It does not increase the budget.
The native census, nested coder, frame size comparison with plain -U,
declarations and decoder stay in place.

This is a narrow Flate experiment. A second forward pass costs extra work.
It can skip useful streams and its allocation failures were not exercised.
No physical memory, speed, concurrency, cross-architecture or independent
qualification claims. Revisit only with measured incidence on fresh data,
especially mixed and ordinary documents, plus all acceptance gates.

## Reproduce

From the integration root with a C11 compiler, Python 3 (zlib 1.2.12 here)
and Poppler pdfinfo and pdfdetach. Use a fresh scratch directory. On the
shared Mac the queue must be idle and the guard must remain active.
The checked-in public fixture is read from the integration root. A prepared
build of the same pinned main can replace the archive and make steps.

```sh
P=research/native59/phase4cdef
export BASE="$PWD/build/pdf-budget/main"
python3 "$P/guard.py" sh -ec '
  mkdir -p "$BASE"
  git archive 8e2d15029a09eebb9060f473a774c944774304c8 Makefile experimental.mk src | tar -xf - -C "$BASE"
  make -C "$BASE" -j1 CC=cc build/libkolmo.a
  sh research/native59/phase4cdef/pdf-budget/run.sh
'
diff -u "$P/pdf-budget/results.txt" build/pdf-budget/results.txt
```

The recorded run reused the existing pinned main static archive with SHA-256
`bf2ca9739b9172ea5e9b1b956ad8bb603853283cb7b5c71c626e6ab2ecccda88`.
Archive metadata may vary. The test generator and both C binaries require
background QoS on Darwin. The sandbox refused nice, so the run used that
verified QoS instead. Python rejects disabled assertions. The C checks are
unconditional. An initial 9,500-line input missed the 64 KiB gate and was
discarded before any compression comparison. The fixed 12,500-line fixture
is used throughout these measurements. Other zlib versions may differ.
