# Untimed model validation protocol

Freeze the M4 filter, coder and routing at 2c391ed3. Apply unchanged to the twelve whole repository development files listed in phase3/validation/inputs.txt at c89c88f2. These are the published Phase 3 transfer cases, outside the nine development blocks above. No file-specific tuning, added exclusions or new selection rules. Match all source hashes to the saved P3 adaptive comparison. Use the verified P3 envelope and codec 18 sizes in phase3/validation/cross.tsv. Include all header costs, price against an external raw fallback and report every loss. Require an M4 round trip on ARM64 and Rosetta, exact compressed frame bytes across builds, cross-decodes and comparison against original data. These are diagnostics only. Retain discrepancies and failures.

## Results

Run `./screen.py transfer` after setting REVIEW as in the README, on an idle arm64 Mac with Rosetta. The protocol was committed at fd0b2f25 before evaluation. `transfer.tsv` records one row per input. The M4 encoder on ARM64 and x86-64 via Rosetta produced the same full frame for all 12. Both decoded each other's frame exactly. Physical x86 performance and correctness remain unverified. SHA-256 of all 12 rebuilt P3 adaptive frames matched the saved P3 evidence.

| Candidate | Bytes, raw fallback allowed | Wins / losses / ties vs P3 | Wins / losses / ties vs codec 18 |
|---|---:|---:|---:|
| Reference codec 18 | 292,779 | | |
| P3 adaptive | 298,061 | | 3 / 8 / 1 |
| Sparse-only diagnostic | 320,594 | 4 / 1 / 7 | 5 / 6 / 1 |
| M4, sparse + lag rANS | 320,920 | 4 / 1 / 7 | 5 / 6 / 1 |

**Reject global substitution.** The sparse-only control added after the first screen isolates the loss. On the 62,744-byte cells.csv file P3 used filter 1 and wrote 13,025 bytes. The new matcher failed to shorten enough for admission and exposed the existing record heuristic. It chose filter 2 and coder 6, writing 37,421 bytes. M4 added a further 326 bytes, ending at 37,747. Four small gains totalled 1,863 bytes. They did not cover the CSV loss of 24,722 bytes. M4 was 9.61% larger than codec 18 on aggregate. The combined 12-case rows were identical before and after adding the sparse-only control. No change to the candidate was made after seeing these results. Keep the variants isolated for future timing, and require fresh validation before choosing a routing policy.
