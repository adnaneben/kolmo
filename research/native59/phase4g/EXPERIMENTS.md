# Replay guide and experiment register

Run from the repository root on an idle, cleared development machine. Every experiment is untimed. On macOS use the existing [quiet-window guard](../phase4cdef/guard.py) on each command, including builds. If the guard reports active or uncertain state, stop. Run one workload at a time. Only Claude controls Mac timing and the independent holdout. Nothing here submits work. No timing package is included.

Use the pinned Git objects in [lineage.json](lineage.json). Full history and original PR objects are needed for the historical trace. With only a checkout, the package manifest and lane evidence remain readable independently. No dependency installation or publication is part of the replay.

~~~sh
set -eu
p=research/native59/phase4g
g=research/native59/phase4cdef/guard.py
python3 -B "$g" python3 -B "$p/trace.py"
python3 -B "$g" python3 -B "$p/verify.py"
~~~

The first command inspects local Git objects, the second checks tracked file content and selected numeric invariants. Neither compiles codecs or repeats a historical timing session. Use the lane instructions below to reconstruct individual development experiments from scratch. Do not set Python optimization or disable C assertions. Keep original evidence intact and write new output in fresh scratch directories.

| Lane | Development comparison | Replay and evidence | Limits of the result |
|---|---|---|---|
| A | A and duplicate, H, compact alias map, sparse feature products, no MIX, pinned main -9 and bare codec 18. Fresh generated samples. | [H](h/README.md) · [whole frames](h/panel.csv) · [model audit](h/audit.log) | One model heap request, scatter and loop counts. Model audit uses ASan/UBSan. Independent frames cannot be silently introduced as a new format. |
| B | Pinned main -3, -U and -Ue, instrumented original, prior retry/cache controls, conservative in-scan displacement and positive reconstruction reuse. | [PDF](pdf/README.md) · [complete anchors](pdf/evidence/anchors.csv) · [threads](pdf/evidence/threads.csv) · [public](pdf/evidence/public.csv) · [layout controls](pdf/evidence/layouts.csv) | A verified PDX1 layout is only an intermediate result. Count final kept frames and all ordinary fallbacks separately. Constructed variants share content. |
| C | Original KRANS, prior reverse staging and exact slice, stock P4B1 and KLZH2 readers. Full KRC1 search vs lower-bound pruning and restricted widths. | [K](k/README.md) · [transcript](k/evidence.txt) | Direct payloads, complete frames, fault injection and retained heap are different scopes. Added recurrence and prefix work have no measured speed verdict. |
| D | Every nested content/stream cut compared against a conservative duplicate-elision overlay on generated Parquet and Arrow. | [Specialists](specialists/README.md) · [route review](specialists/ROUTES.md) · [nested rows](specialists/evidence/traced-nested.csv) | Count attempted calls, equal refusals, retained winners and distinct alternatives. No blanket cut removal. |
| E | Generated table expansion, live M4 jobs and cooperating B4 workers under one atomic pool. Staging, direct, exact and short capacities. | [Memory](memory/README.md) · [schedules](memory/schedules.csv) · [frames](memory/frames.csv) | Full 23 rows optimized. Bounded 17-row ASan/UBSan and TSan subsets. Seven same-cap stock reference reads on the extended harness. No physical peak inference. |
| F | Offline Cargo export and fresh downstream consumer, two nested 58/18 fixtures, Mac sdist pair, altered metadata control and unpacked wheel. | [Distribution](distribution/README.md) · [Rust](distribution/rust.tsv) · [wheel](distribution/wheel.tsv) · [sdist](distribution/sdist.tsv) | Previews only. Prior reference originals reconstructed separately. The package metadata does not identify installed historical capabilities. |

H uses the original research reader. Production formats use their unchanged readers as documented in each lane. No new encoder, graph id, defaults or input plan were installed. These are deterministic screens and falsification tests. They do not meet the physical and independent [qualification protocol](QUALIFICATION.md).

The integrated source checkpoints are 71bb03a8 (Git trace), 967e03d6 (offline packaging), 182027a2 (K primitives), ff6632e3 (memory), 1f3fd1c0 (columnar), 400eb74c (KRANS race check), 0a2759e8 (H) and d34ab6ae (PDF). Detached lane tips are local build references only. The tracked manifest identifies the integrated files.
