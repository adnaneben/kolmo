# Matched production and standalone controls

**Independent timing still required.** The first controlled P4X1 screen compared research arms only. This bridge adds actual main and codec 18 against the *unchanged* H executable. It does not launch a timed run, change production code or decide a release. Claude owns the queue and holdout. Keep G excluded and the [two-encoder size trial](../portfolio/README.md) separate.

| Arm | Input and service | Output used for comparison |
|---|---|---|
| A, A2 | Original reference, policy 4 | PREFIX.A.p4x |
| H | Original conservative routing | PREFIX.H.p4x |
| M, M2 | Main, level 9, default memory policy, public one-shot buffer API | PREFIX.M.kolmo, complete production frame |
| C, C2 | Main's standalone kolmo_bwt_compress with KOLMO_BWT_DEFAULTS and capacity 2n+1024, as in the earlier block panel | PREFIX.C.block, bare codec 18 payload |

Only M includes production container services. The P4X1 arms use their own 20-byte header. The bare C stream even relies on an externally supplied original length. Do not cite the payload as an archive. When C reports KB_NOT_COMPRESSIBLE (-3), prep exits 77 and writes no file. Record the decline, omit both C and C2 in *both* directions and preserve all M and H comparisons on that input. Never charge a memcpy as a codec decode. All other nonzero results, including any decline during a check or locked measurement, are errors.

## Verified preflight on exposed data

[All rows](evidence/preflight.csv) · [Binary identities](evidence/binaries.sha256) · [Original timing adapter](../measurement/HANDOFF.md)

| Input | H bytes | M bytes | H minus M | C bytes |
|---|---:|---:|---:|---:|
| runs | 1,653 | 2,488 | −835 | 2,436 |
| skew | 406,390 | 417,532 | −11,142 | 417,480 |
| random | 1,048,596 | 1,048,628 | −32 | decline |
| code.x86 | 393,020 | 334,439 | +58,581 | 369,996 |
| events.jsonl | 14,684 | 13,448 | +1,236 | 17,442 |
| gray-big.pgm | 370,727 | 345,929 | +24,798 | 360,326 |
| source tar | 701,828 | 722,882 | −21,054 | 722,830 |
| long copy with trailer | 1,073,775 | 1,084,023 | −10,248 | 1,088,872 |

H is 41,304 bytes larger than main in total on this deliberately selected regression panel. The JSONL win relative to research reference A reverses against M. This is a diagnostic sample. Input selection, modes and services rule out an overall competitiveness conclusion.

The Mac arm64 pilot passed 96 untimed checks after preparation. Each eligible M and C frame was prepared at T1, then verified at T4 and T10 in both directions. Its identical second executable checked both directions at T1. A, A2 and H also checked both directions at T2 on events.jsonl. For other cases, H prices come from the hash-pinned original manifest. Seven M hashes match the [previous CLI outputs](../qualification/anchors/frames.tsv) and the new trailer hash matches the CLI built alongside the library. All earlier C lengths and the decline agree. The pilot and frozen package have byte-identical binary manifests. macOS refused the requested nice change. The guarded workers required background QoS and executed outside active windows. No timing, latency, peak memory, scaling or independent holdout evidence is implied.

## Package pins

- H, A and A2 came from 189f637392c3a23ee45e6ba3f54c48ef11b15787. The verified SHA-256 of the input package's SHA256SUMS is `a8d9e5312ca103c9c713732694e6694ed53fdcb6934cdec49db4d43b11263748`. Only those binaries and their commit sidecars are copied into the new directory.
- Main and C18 library sources came from 8e2d15029a09eebb9060f473a774c944774304c8. The executable sidecars for M/M2 and C/C2 identify the bridge revision, which pins this second revision. The CLI sidecar identifies the main revision. The adapter adapts the existing P4X1 process driver and uses the same input hash helper.
- At bridge commit 26f05d49effd58661d66f21ab6c4b6599e680aeb the Mac control package SHA256SUMS digest is `8b50bfaf6697b4eba9130e26be4d03470ce9585477cb918ec3ada4f370c9bf33`. The preflight CSV digest is `9d1d10469c8304387005f8704ab0cc29e3008531f2fed2d53b1c7b5c22373c86`. Later builds have their own digests.
- In a scratch directory, reconstruct the two source roots for source.sha256 with git archive, using exactly the main and bridge path lists from [freeze.sh](freeze.sh). Check the frozen source hashes there, never against integration's possibly different production sources.

## Reproduce on the Mac

From a committed checkout, set PANEL to the existing exposed P4X1 input directory containing cells.tsv, inputs.sha256, the raw files and its original package/ subdirectory. Set OUT to a fresh absolute directory. The builder uses a single compiler job and keeps the original package unchanged. The panel verifier checks the original manifest pins and only runs prep and check. Use the existing queue guard.

```sh
set -eu
p=research/native59/phase4cdef
sh "$p/controls/freeze.sh" "$PANEL/package" "$OUT"
(cd "$OUT" && shasum -a 256 -c SHA256SUMS && shasum -a 256 SHA256SUMS)
python3 "$p/guard.py" nice -n 19 python3 -B "$p/controls/preflight.py" "$OUT" "$PANEL" > "$OUT/preflight.csv"
cmp "$p/controls/evidence/preflight.csv" "$OUT/preflight.csv"
```

## Exclusive comparison design

The wrapper takes ARM, mode, x4_enc or x4_dec, PREFIX, T and RAW. The same mode names and locked-controller opt-in as the [original adapter](../measurement/HANDOFF.md) apply. For the requested comparison prepare each eligible H/M/C once at T1 with a fresh per-input prefix. Clones share their primary frame. Check all preparation hashes against the corresponding manifest, verify clone identities externally and keep prepared files immutable. The adapter does not acquire any lock or authorize timing. Record the outer arm label because each second executable reports its primary label.

The [acceptance standard](../../../../docs/ACCEPTANCE.md) applies in full. The [active request](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7712481482) asks Claude to rotate and interleave H, M, M2, C and C2 in each group over five or more valid rounds, T1/4/10 and separate directions. With C/C2 excluded on random, five rounds yield 1,140 cells on these eight exposed inputs. Require exact reconstruction and unchanged executable, prepared-frame and raw hashes. Use the same load checks, fixed shuffle seed, UTC and noise flags as the original controller. Keep failures and partial groups visible. Evaluate paired H/M and H/C independently against their own within-round clone spread. H/A has its own [completed five-round audit](../s58/README.md). Do not pool older timings. This matrix alone cannot satisfy all release gates.

Measured regions wrap the single API call, including production planning in M, C's internal codec allocations and routing in H. Input read, caller buffer allocation, bounds, setup and verification are outside the interval. Each process serves one cell. Encode compares its full output to the preparation and decodes that output. Decode restores the prepared bytes. Both compare the original input. Process peak RSS includes resident inputs, runtime and process setup. These cells do not measure streaming, disk transport, random access, per-request tail latency under concurrent traffic or memory governor correctness.
