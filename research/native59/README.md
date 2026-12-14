# Native 59 scalar checkpoint · 13 December 2026

Isolated development based on c89c88f2. Run `./research/native59/check.sh` in this clone. Clang arm64, optimized and ASan+UBSan builds produced the same summary and fingerprint. No existing codec, binding, fixture or route is changed. These are scalar research components, with no production wire format. Earlier source exposure is recorded on issue #57. No clean-room claim.

| Component | Commit | Algorithm |
|---|---|---|
| KSA | 8de798a9 | Stable radix prefix doubling |
| KBWT | bf91fe60 | Implicit sentinel and scalar LF inversion |
| KRange | c1c20d1b | Integer arithmetic coding with bit-prefix adaptation |
| KLZP | 90f1fcdc | Context prediction with bounded matches |
| KQLFC | 7b686c0c | Independently designed quantized ranks and runs |

## Reproduction and results

Each family covers 20 sizes from 0 through 262145 bytes. Each column starts from the same input. All use KSA, KBWT and KRange. Optional KLZP precedes sorting and optional KQLFC follows BWT. Raw payload totals exclude the primary index, lengths, metadata and integrity checks. The 480 pipeline cases passed in each build. Fingerprint 58fd55f1d3632e4a includes lengths, primary index and coded bytes. This is a repeatability screen on one architecture.

| Family | Neither | KLZP only | KQLFC only | Both |
|---|---:|---:|---:|---:|
| Zero |315|231|142|192|
| FF |315|205|142|184|
| Byte ramp |309031|3654|4257|3327|
| Four-symbol random |116509|129511|131064|145903|
| Random bytes |465672|496917|467333|505608|
| Repeated phrase |94145|505|506|453|

## Next decision

KSA requires 12n scratch + 4n output + 1 KiB histogram. At 128 MiB that alone costs about 2 GiB. Design and independently review a low-memory alternative before production integration. KBWT inverse allocates 4n + 1 KiB. Account for preprocessed expansion and live buffer overlap. Do not commit to a wire format until the memory plan, model selection and threading contracts have been reviewed.

Obtain Claude's baseline and scalar reviews. Check codec 59 reservation and #57 before changes. No timed runs outside the designated queue. Compare alternative entropy coders, measure complete frames including fallback, validate cross-architecture and thread determinism, and evaluate held-out families before default changes. Registration, routing, legacy retirement, native mirrors and licensing remain separate coordinated work after route integration. The eight SQLite/GIF assessments remain mandatory.

## Follow-up

[Phase 2 implementation, evidence and open decisions](PHASE2.md) supersedes the memory and next-step notes above. The original scalar results describe commit e34e898f. Reproduce them from that commit, since the packet experiment changes the current fingerprint.
