# kreflate: evaluation tools

Research tools for `src/algo/kreflate.c` (exact reconstruction of deflate streams). Nothing here is built by `make`
or shipped. No timing is recorded by any of them; timing is still to be done.

| file | what it does |
|---|---|
| `krfeval.c` | runs the analysis over a pack of streams, rebuilds each result once more and compares, prints one row per stream |
| `extract.py` | collects streams from PDF, gzip, PNG and zip-shaped files, and marks the zlib streams that a plain zlib setting reproduces (stdlib only, run with `python3 -I`) |
| `gen.py` | generates streams with the encoders that are installed: zlib, and when present libdeflate, zopfli and zlib-ng (through `imagecodecs`), 7-Zip (`7zz`), Node's zlib, Apple libcompression (`applez.c`) |
| `agg.py` | per-family table from `krfeval` rows |
| `endtoend.py` | per family: raw content through `kolmo -9` and `xz -9e`, plus the diffs, against the streams |

```sh
cc -O2 -Isrc research/reflate/krfeval.c src/algo/kreflate.c -o krfeval
python3 -I research/reflate/extract.py out/dev corpus/dev/*.pdf          # out/dev.pack, .idx, .files
./krfeval -p 1000000 out/dev.pack out/dev.idx > out/dev.tsv              # -p: diff bound in 1/1000 (default 100)
python3 research/reflate/agg.py out/dev.tsv out/dev.files
python3 research/reflate/endtoend.py ./krfeval build/kolmo workdir out/dev
```

Results of the first run are in the pull request that added the module.
