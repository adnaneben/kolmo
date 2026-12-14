# GIF experiments on 8e2d1502

The December 10 panel (21 fixed files, one additional motion control) is a replay. Files seen in earlier screens, including the labels example used to select palette ordering, cannot establish generalisation.

Freeze the candidate and the following validation rule before measuring the separate sample. Use six distinct GIFs by increasing SHA-256 from the existing LZW holdout directory, inclusive 2,048–24,576 input bytes. Exclude every hash in the December 10 task-4 manifest and gif-unseen-manifest.csv. Do not tune on these files. This is a separate validation sample from a known corpus. It is not a new sealed release set and two GIFs can depict the same image. Pin all inputs by hash. The motion control is scored separately.

With the stock executable compare -U and -Ue. For the experimental build use -U with all probes enabled, -Ue without probes, then -Ue in the modes below.

| Candidate | Control | Change |
|---|---|---|
| seq | stock -Ue | Try CMI 0/1/4/5 for a single raster in scan order. Otherwise add levels 5 and 7 to the existing nested-codec comparison. |
| display | seq | Also try the CMI sequence after reversing interlace order. |
| palette | display | Also try colour ranks, with palette deltas and CMI 0. |
| motion | stock -Ue | Try previous-frame XOR, shifted XOR and local shifts with palette pairs. |
| all | stock -Ue | Union of these trials. |

The size metric is the whole file, including all nested headers and side data. A trial cannot replace a tie. Preserve negative trials. Test exact restoration, equality with stock for both off paths, the plain-level size bound, and explicit caps on representative inputs. Compare the candidate's changed frames against the historical decoder. Keep any experimental format extensions out of production. A size win in this screen alone cannot pass ACCEPTANCE §3c. Exclusive paired performance trials belong to Claude's queue.

The build uses local Apple Silicon, make -j1 ARCH= build/kolmo and this isolated patch. Compiler and binary hashes are in the evidence. No GPU path or custom dictionaries.
