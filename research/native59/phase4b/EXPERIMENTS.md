# SQLite and GIF decisions for the current candidate

These decisions combine the [individual size checks](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7689628453) with [Claude’s §54–55 timings](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7694635539). Exclude all eight experimental changes from the current production candidate. Keep the existing main routes. The GIF costs apply to the combined arm, so they cannot be attributed to a single stage. These are decisions on the tested variants and do not waive either [freeze requirement](../../../docs/ACCEPTANCE.md#8d-003-release-candidate-freeze-gates).

| Variant | Disposition and evidence |
| --- | --- |
| SQLite affine/periodic | Exclude. Four of seven timed files grew by 1–7 bytes. |
| SQLite exact floats | Exclude this revision. Only 16 bytes saved on the initial 11. The favorable timed size direction needs separate review on a wider sample. |
| SQLite repeated text | Exclude this revision. One initial gain of 46 bytes. Combined-mask gains do not establish the isolated benefit. |
| SQLite early stop | Exclude the diagnostic build. Identical frames and T1 tall.db encode time at 23–36% of stock merit a clean trial. RSS rose 2.1–3.6 MiB and 42/42 T1 encodes emitted diagnostics. Parallel and capped paths did not use it. |
| GIF codec sequence | Exclude the changed representation. Initial saving of 9,866 bytes on 21 files, but the combined arm fails stock reads. |
| GIF display order | Exclude. An extra 6,135 bytes saved on two interlaced files and no gain on the separate sample. |
| GIF palette | Exclude. A single studied file contributed 643 of 734 bytes saved. |
| GIF temporal/motion | Exclude. Two initial wins totaling 2,045 bytes. The combined motion control took 7× stock decode time. |

In §55 changed-file encoding took 2.1–11.9× stock time. Decode RSS rose 5–8.8× and favicon decode took 87.7× stock time. The tested format did not run under explicit caps in that window. The [Linux trials](RESULTS.md#route-follow-ups-on-pinned-main) are separate controls. Their selected cap checks cannot qualify the earlier overlays.
