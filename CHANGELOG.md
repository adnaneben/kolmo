# Changelog

## Unreleased

### Added

- **SQLite databases and write-ahead logs (route R14, codec 53).** A file that starts with `SQLite format 3` (or a WAL
  header) is split by page: b-tree headers and cell pointers, each table's and index's records cut into per-column
  type codes, integers, floats, text and blobs, the unused bytes, overflow and other pages. The layout is coded as a
  nested frame in two parts, structure and values (FORMAT.md §7.5). Only behind the `e` switch at ultra (`-Ue`,
  `KOLMO_T_REBUILD`; ultra+ includes it): every level without `e`, `-U` included, writes the same bytes as before, and
  `-1e` to `-9e` write their plain level's. With `-Ue`, a size probe sends a database to the route when its
  layout probes at most 0.90 of the file, the normal path is coded first and the route's frame kept only when smaller
  (a database never comes out larger than without the route), and the encoder checks that the layout rebuilds the
  file byte for byte; reserved bytes per page, partial pages and odd page sizes keep the normal path. Coding both
  paths costs encode time (0.50-0.65x the speed of `-U` on the measured corpus), which is why it is not plain `-U`.
  Under `-M` the route runs only when the cap covers it beside ultra's floor, codes its layout under the cap less what
  it holds (the governor's budget leaves those bytes out too), and keeps the normal frame when its rounded decode
  figure would exceed the cap, so a frame decodes under the `-M` it was written with. The decoder refuses a codec-53
  frame that needs more than it declares. Codec 53 has no function in the codec table: only the frame decoder runs
  it, so a graph leaf naming it is refused. The nested frame decodes on one thread (one context-mixing model in memory at a
  time). `tests/sqlite_reference.py`, an independent Python decoder written from FORMAT.md §7.5, rebuilds the frozen
  codec-53 frames (`tests/v12/codecs/sqlite/`) in `make check`. Sizes, time and memory on a generated corpus
  (benchmark/sqlite): see the pull request.
- **PDF frames with `-Ue`: a PDF's compressed streams held in a form the coder can model and re-created byte for
  byte on decode.** A route behind the rebuild switch `e` (`KOLMO_T_REBUILD`, docs/ACCEPTANCE.md 3c), at
  ultra: `kolmo -Ue file.pdf`. Without `e` every level, ultra included, writes the bytes it wrote before; with it,
  levels 1-9 and every input that is not such a PDF do too. Why behind the switch and not in `-U` itself: timed at
  ultra, 12 of the route's 13 routed development PDFs failed ultra's speed and memory rules (decode at 0.14 to
  0.72 of the ordinary frame's speed, encode at 0.13 to 0.48, peak memory up to 2.8 times), and an earlier state
  that also routed levels 4-9 failed every level. What the route does: a PDF's
  content streams are already deflated, so a compressor sees noise. For a PDF of 64 KiB and more whose bytes are
  mostly in Flate streams (or JPEG streams the JPEG coder takes), the encoder codes the file with its streams
  (1 KiB and more) rewritten, as a nested frame (the PDX1 layout, `src/algo/pdfflate.c`):
  - *FlateDecode, written by zlib*: the inflated bytes plus the zlib setting (level, strategy, memLevel, window; or
    stored blocks) that reproduces the stream exactly with a transcription of zlib 1.2.12's deflate.
  - *FlateDecode, any other encoder*: the inflated bytes plus a diff against a reference encoder (kreflate,
    `src/algo/kreflate.c`), tried after the zlib setting and kept when the diff is small.
  - *Type 1 font programs*: the eexec section and the charstrings decrypted, when re-encryption gives the same bytes.
  - *TrueType, OpenType and CFF font programs*: the font transform's layout (`src/transforms/font.c`).
  - *DCTDecode (JPEG)*, only a stream whose headers define a restart interval (the JPEG coder's own gate): the
    JPEG coder's stream (`src/codecs/kjpg.c`), kept only under that coder's own direct-path test (`kjpg_direct`):
    the fast LZ coder leaves the stream at 95% of its size or more, and the JPEG coder's output is at most 78% of
    what the LZ coder made. On such streams the general model was never under 85% of the LZ size, so the kept
    stream is the smaller one; a smooth synthetic JPEG, which the general model codes far better, fails the test
    and stays as it is.
  - *LZWDecode*: the decoded bytes plus the LZW variant (`src/algo/klzw.c`).
  Anything else stays verbatim. Which PDFs the route works on is decided before any coding: a census of the
  stream dictionaries, then the share of the file the rewritten streams held. **Never larger than `-U`**: a PDF
  frame is compared with the frame ultra writes without the switch, and the smaller is written, so a routed PDF
  costs ultra's own coding time once more; when the comparison cannot be made (no memory for it, or an error), the
  ordinary frame is written. Under an explicit memory limit (`-M`) a PDF frame that would declare
  more than the limit is not written. With `e`, 29 development PDFs at ultra: 30,439,381 to
  21,930,406 bytes (-28.0%; 13 files routed, each 21% to 70% smaller, the others unchanged); 6 held-out PDFs:
  11,489,622 to 8,448,685 (-26.5%; 4 routed). (An earlier count of 7 held-out PDFs, -25.4%, included
  d18_cups_letter.pdf, which is a gzip file around a PDF: the route never sees a PDF there, so it is kept as a wrapper
  control of the ordinary path, unchanged at 476,656 bytes, and no longer counted with the PDFs.) The nested frame is coded in 2 MiB blocks under a 256 MiB limit,
  which shapes the frame; how many blocks are in work at once is left to the caller's threads and memory limit.
  **Both directions use the threads they are given**: the encoder codes the nested frame's blocks side by side,
  the decoder decodes them side by side and then rebuilds the streams (deflate, the JPEG coder, fonts) on the same
  workers, a batch at a time, written in order. The frame and the output are the same at any thread count.
  **What a routed PDF costs** (timed against `-U`: 13 routed development PDFs, five rounds, 1, 4 and 10 threads;
  the 16 PDFs the route does not take, and every level without `e`, gave the plain bytes at the plain speed and
  memory):
  - *Size*: 0.30 to 0.79 of `-U` per file, 0.685 in total (27.0 MB to 18.5 MB). No file larger.
  - *Encode*: 2.4 to 4.0 times slower in total (per file 0.13 to 0.56 of `-U`'s speed): the forward pass, the
    nested coding, and `-U`'s own coding once more for the comparison.
  - *Decode*: slower on 12 of the 13 files. With one thread 0.14 to 0.62 of `-U`'s speed: the worst, a 4.5 MB
    PDF, takes 29 s where its `-U` frame takes 4 s; small PDFs take two to three times as long. More threads help
    the PDFs whose layout is several blocks (the same file: 0.45 with four threads, 0.71 with ten). One 16 MB PDF
    of JPEG pages decodes 2.7 to 14 times faster than its `-U` frame.
  - *Memory*: encode 1.1 to 2.0 times `-U`'s peak with one thread and up to 3.8 times with ten (1.05 GiB on the
    4.5 MB PDF); decode up to 5.8 times with ten threads (927 MiB on the same file, where its `-U` frame takes
    160 MiB at any count). Decode memory grows with the thread count because the nested frame's blocks decode side
    by side, each with its own model tables; with one thread it is near or under `-U`'s. A memory limit (`-M`,
    `max_memory`) bounds it: the decoder then runs fewer blocks and rebuild workers at once and stays within the
    limit; under the figure the frame declares (one worker's working set) it refuses the frame before writing any
    output (`KOLMO_ERR_MEMORY`; the command line exits 1 and names what it needs). This decode memory is accepted
    for 0.0.3 (owner, 2026-12-13); lowering it is tracked in [#146](https://github.com/adnaneben/kolmo/issues/146).
    Peak memory and decode time under `-M 256M`, `512M` and `1G` on the worst-case PDFs are measured before release
    (benchmark/pdf/RESULTS.md).
  - *With `KOLMO_T_COLUMNS`* (the library's column-split bit) the route stands aside and the columns path writes its own frame.
  Format: plan type 12 and tflag 15 on a codec-20 block (FORMAT.md 7.8); 0.0.1 and 0.0.2 refuse such a frame, and
  every earlier frame decodes as before. The route's output does not depend on the thread count.
  `tests/test_pdfroute.c` pins five frames (the committed frames of `fuzz/corpus/pdf` must be the bytes the
  encoder writes, and decode to their fixtures) and checks that no level takes the route without the switch;
  `tests/test_rebuild_switch.py` lists the route's input in its `ROUTED` table; `tests/test_pdfroute.c` and
  `tests/test_cli.py` check decoding under limits at and below the declared figure at 1, 4 and 10 threads (refused
  cleanly, nothing written), and that a nested frame holding a whole frame of any kind, or ending short of its
  block, is corrupt; `benchmark/pdf/sweep.py` reports raw and guarded totals (the guarded one, per file the smaller
  of the PDF frame and the ordinary frame, is what the library writes); the
  fuzz target (`fuzz_pdfflate`) covers the frames and the threaded rebuild. `tests/format_reference.py` reads the
  five layouts from FORMAT.md 7.8 alone and writes the zlib-setting and stored-block streams again with Python's
  zlib; the frame's declared working set is checked before the decoder allocates from the nested header. The
  determinism set and the size ledger hold the PDF fixtures as ordinary frames.

### Fixed

- **The stream decoder now refuses every frame the one-shot decoder refuses: it checks zero-length blocks.** A block
  whose index entry says raw 0 is decoded by `kolmo_decompress`, so its payload, codec and checksum must give no
  bytes. `kolmo_stream_decompress` (and `-d` on a stream or a frame member) decoded a frame in windows of whole blocks
  read as byte ranges, and the range reader skips a zero-length block at either end of its range. A frame with a
  block forged to raw 0 (the original size lowered to match, the header CRC recomputed, so every index check still
  passes) was then accepted when that block fell at a window's edge, and its output lacked the block's bytes, while
  the one-shot and file-to-file decoders refused it. The windows are now blocks by index, every one decoded, and the
  stream decoder also checks that it wrote exactly the header's original size. Valid frames decode as before on every
  path, and no frame changes: the only zero-length blocks an encoder wrote are 0.0.2's empty inputs, one stored block
  of raw 0 (`tests/v12/r0.0.2/empty.*`), which still decode to nothing. `kolmo_read_range` still decodes only the
  blocks that overlap its range (FORMAT.md §3). Phase 4 review, lane A, finding A1; `tests/test_stream_zero.c` (in
  `make check` and `make check-sanitizers`) builds such frames from encoder output and decodes them on every path.
- **A frame written under `--memlimit X` now always decodes under `--memlimit X`.** 37 MB of text compressed with
  `-U -M 1100M` was refused by `-d -M 1100M` ("needs 1.1 GiB to decode (limit 1.1 GiB)"); 0.0.2 does the same. Cause:
  the header declares the decode figure rounded up to a step of about 9% (byte 11) and the decoder compares that
  with its limit, but the encoder sized the ultra tables and the blocks of levels 8, 9 and ultra against the exact
  limit. A limit between two steps (1100M lies between 1024 and 1116.7 MiB) could keep tables that need less than
  the limit and declare more. The encoder now sizes against the limit rounded down to a step (`kmem_cap_step`), and
  a Y4M file's nested frame is coded again under what the video layout's own buffers leave when the sum would
  pass the limit. The decoder is unchanged. Frames written without an explicit limit, or under a limit that is a
  step value (256M, 512M, 1G, 2G, ...), are byte-identical. Under other limits ultra frames can be larger where the
  old ones were refused or sat within 9% of the limit (the 37 MB file under 1100M: as under 1024M). Frames 0.0.2
  wrote this way are valid: they decode under the next step up or `--memlimit max`. `tests/test_memlimit_roundtrip.c`
  (in `make check`) sweeps non-step limits at ultra and levels 8 and 9.
- **A forged kimg block no longer makes the decoder ask for tens of gigabytes.** A kimg block (codec 31, level 9
  and ultra) sized its two error rows by the row width its header claims: 48 bytes per byte of width, however few
  pixels the block holds. A fuzzed frame claiming rows of 1,145,241,632 bytes and no pixels asked calloc for 55 GB.
  ASan aborted, and a normal build could fail the allocation or be killed. The rows now cover only the columns the
  block's pixels reach, at most 48 bytes per pixel byte (plus 24). The decoder reads the same values, so every frame
  decodes to the same bytes. Rows above the call's memory limit (`max_memory`, `--memlimit`, or auto) fail with
  `KOLMO_ERR_MEMORY`. The figure a frame declares (header byte 11) does not count these rows, so a valid image with
  very wide rows is now refused under a limit between the two, where it used to decode above the limit. Decoder
  only: no frame changes. The fuzzer's input is in `fuzz/regressions/fuzz_ext` (and its frame in `fuzz/corpus/v12`).
  CI's fuzz-smoke now replays `fuzz/regressions` for fuzz_codecs, fuzz_ext and fuzz_profile.
  `tests/test_decoder_hardening.c` round-trips 692 run shapes under ASan and checks the limit.
- **Levels 8 and 9 are no longer larger than 0.0.2 on bf16 weights.** A 47 MB bf16 safetensors file came out at
  27,186,418 bytes at -9 (0.0.2: 26,168,919, +3.9%) and 26,942,578 at -8 (0.0.2: 26,234,980, +2.7%). Cause: the
  KLZH2 chunk spans chosen by estimate (levels 1-4, from the encoder weak-spot changes below) also changed the
  planner's KLZH2 size probe. On this tensor that tipped a close call between a byte shuffle and the float layout
  (scores 0.6351 and 0.6357) to the shuffle. Under KLZMA the shuffle codes 3.9% larger than the plain bytes. The
  float layout was coded as plain KLZMA by the block's own check. Now, at levels 8 and 9 and ultra, a shuffle
  that beat the float layout by less than 2% (`KOLMO_STRONG_SHUF_FLOAT_PCT`) is a marked plan: each block is also
  coded without the shuffle, and the smaller is kept. Output can only shrink against the shuffle alone. Levels 1-7
  are unchanged. Encoder only: 0.0.1 and 0.0.2 read the output. The bf16 file is now 26,168,919 bytes at -9 and
  26,218,539 at -8. The size ledger has a new generated input, `gen/weights-bf16.st` (9.4 MB, bf16, levels 1-9),
  of this file class.

- **`kolmo -d`, `-t`, `-l` and `--range` refuse a `kolmo archive` file** instead of writing its internal chunk store
  and exiting 0. The frame of such a file is the store (the distinct chunks of all its files, without their order),
  never the files. The error names `kolmo extract` and `kolmo contents`. Python's `decompress` and `read_range` refuse
  it the same way. The C library is unchanged: `kolmo_decompress` still returns the store, as every reader of a
  version-12 frame does (review 40, R20 #88).
- **`kolmo extract` never writes outside its directory.** It used to follow a symbolic link that was already there,
  so `ln -s ../../victim.txt tree/a.txt` made it overwrite `victim.txt`. Now every directory on the way is opened
  without following links (a name through a symbolic link is skipped with an error, exit 1), and an existing file
  at the name is unlinked and created again, as tar does. Absolute names and names with a `..` component are still
  skipped (R25 #107).
- **`kolmo archive` and `kolmo --index` no longer overwrite an existing output without `-f`.** The output is staged
  and published like the main command line's: refused when it exists, replaced atomically with `-f` (`--force`),
  and never left half-written (R25 #107).
- **`kolmo archive` reports what it cannot store.** Symbolic links, FIFOs, sockets, devices, empty directories and
  directories deeper than 64 levels used to be dropped silently. Each one now gets a warning, the archive is still
  written, and the run exits with status 1. A path with a leading `/` or `../` is stored without it, with a warning,
  as tar stores it. Before this, `../a.txt` was stored as is and `extract` then refused it.
- **`kolmo extract` restores the stored mtime**, which it used to ignore.
- **`-T`, `--chunk` and `--token-bits` of `archive`, `extract`, `--index`, `cat` and `grep` refuse what is not a
  number** (exit 2). `-T abc` used to mean "all cores".
- Tests: `tests/test_archive_safety.sh` (in `make check`) covers each case, using `tests/mkarchive.c` to write
  archives with unsafe names. `bindings/python/test_kolmo.py` checks the refusal.

- **Tables with a field over 64 KiB now decompress.** 0.0.2 compressed them without error but could not decompress
  them ("corrupt or unsupported input"). This affected any CSV or TSV whose rows all have the same number of fields
  and that holds one field longer than 65,535 bytes, at levels 3 to 9 (the table transform).
  - Cause: the decoder's fast path for such tables kept field lengths in 16 bits and refused longer fields, and the
    general row path was never tried (`src/transforms/table.c`).
  - Fix: it now falls back to the row path, which decodes them to the original. No frame that decoded before decodes
    differently, and the format is unchanged.
  - Files written by 0.0.2 become readable with the next release. They stay unreadable with 0.0.2 itself.
  - **0.0.1 is affected the same way.** Its `balanced`, `eco`, `hc` and `ratio` write these blocks (byte-identical to
    0.0.2's levels 3, 5, 7 and 9) and it cannot read them. This build reads them.
  - **Space-separated logs are affected too.** The planner can treat them as tables, and the last field runs to the
    end of the line, so a single log line over 64 KiB in a block of otherwise regular lines is enough.
  - **The encoder no longer writes such blocks:** a block with a field over 65,535 bytes is compressed without the
    table transform. Files written from now on stay readable by 0.0.1 and 0.0.2. Output on other inputs is
    unchanged.
  - Two such 0.0.2 frames are in the corpus (`tests/v12/r0.0.2/longfield.csv.*`), so `make check` covers the fix
    (FORMAT.md 20.5). `test-levels` round-trips such tables at every level, with the long field in a text column and
    in a numeric column, and checks that none is written as a table block.
  - **The yanked 1.0.0 and 1.0.1 are affected too**, in every mode but `ultra`. 0.0.x does not read 1.x files, so the
    README's recipe for moving 1.x files now sets `CZN_OLDTBL=1`, which makes kolmoc 1.0.1 decode such tables through
    its row path.
- **Decoder hardening from the 40-reviewer review (SYNTHESIS.md bugs 6, 7, 8, 10, 16).** Every frame the corpus holds
  and every frame 0.0.1 and 0.0.2 can write decodes as before (`tests/v12`); only frames no encoder writes are refused.
  Regression tests in `make check` (`test-decoder-hardening`, with the reviewers' frames in `tests/vectors/review40/`).
  - **The library no longer calls `abort()`.** The audio coder (codec 19) stopped the host process when an allocation
    failed; every allocation in it now unwinds (decode: an error; encode: the block takes another codec).
    `tests/check_no_abort.sh` keeps `abort`/`exit` out of the library. The KAU1 stream's chunk size is capped at the
    2^18 sample frames every encoder writes: a forged 2^30 chunk asked for 16 GiB (SPEC.md, *Audio blocks*).
  - **Video frames (codec 20) obey `max_memory`.** They were decoded before the frame was admitted: a 1,483-byte frame
    peaked at 353 MiB under a 64 MiB limit. Now refused at 1 MiB; the nested frame decodes under what the outer
    buffers leave of the limit.
  - **FASTQ family blocks (codec 16) obey `-M` with several threads.** A block ran up to `threads / blocks` model jobs
    at once but counted one (702 MB under `-M 240M` at `-T 8`). Each extra job is now reserved with the memory
    governor and runs only if it fits; at `-M 240M -T 8` the peak is 160 MB, as at `-T 1`. Output is unchanged.
  - **A frame's mode now bounds its decode cost class.** A graph block with a context-mixing leaf in a frame whose
    header is not ultra is refused (FORMAT.md 7.4): only ultra level 2 writes such leaves. A 1,558-byte "fast" frame
    took 4.7 s; it is now refused at once.
  - **Stricter blocks.** A stored block whose plan is not `0,0,0,0` or whose tflag is not 0 (FORMAT.md 7.1, which
    already said so) and codecs 14 (rANS) and 27 (khuf) as block codecs (FORMAT.md 8.1) are refused. Plan 7's
    parameters stay ignored on read, because the 0.0.x planners could write a losing shuffle plan's `a, b, c` there;
    the encoder now writes `7,0,0,0` (FORMAT.md 19.3).

- **Data after a `--stream` file is no longer dropped.** 0.0.2 stopped at the end of the first CZNS stream and
  exited 0, so `kolmo -dc` of two appended `--stream` outputs, or of a stream followed by a frame, returned only the
  first part; `-t` and `-l` reported success. Pipes over 256 MiB are written as streams by default, so
  `cat big | kolmo >> a.kolmo` was enough (review R30 #125).
  - The rule (FORMAT.md 10.1): a file is one or more members, CZNS streams or CZN1 frames, decoded in order, as gzip,
    xz and zstd decode concatenated files and as `kolmo -d` already decoded concatenated frames. Any other bytes after
    a member are an error (exit 1), never skipped.
  - `kolmo -d`, `-t` and `-l` and `kolmo_stream_decompress` read every member: stream then stream, stream then frame,
    frame then stream (refused as corrupt before), and a frame with container extensions followed by another
    member. `-l` counts the frames and streams. A `kolmo archive` frame is refused before or after a stream, as
    it is alone.
  - No file decodes to different bytes: files that were cut short now decode in full, and the bytes after a member
    that starts no member, ignored before, are refused.
- **Stream decoding stays inside `-M`.** The CZNS decoder held one output window of a block per thread outside the
  memory limit: 1,283 MiB peak under `-M 256M` at `-T 10` for a stream of 64 MiB blocks (review R23 #114 B2). The
  window and the blocks decoding at once now share the limit (fewer threads and a smaller window under a tight
  limit); the same file peaks at 130 MiB. Without `-M`, the default limit (half the machine) applies as before.

### Added

- **`e`: an opt-in rebuild switch on every level** (owner decision, 2026-12-10). `e` after any level (`-1e` … `-9e`,
  `-Ue`), `-e` alone (level 3), `--rebuild`, xz's `--extreme` and `KOLMO_REBUILD=1` in the environment set
  `KOLMO_T_REBUILD` (512) on `kolmo_params.transforms`; Python: `compress(..., rebuild=True)`; Rust:
  `Level::MAX.rebuild()`. As with xz's `-e`, the switch stays on when a later option changes the level. With it,
  compressed data found inside the input may be coded as its decoded content plus a recipe that rebuilds it byte for
  byte, where a rebuild route takes it. The rules (`docs/ACCEPTANCE.md` section 3c):
  - without `e`, every frame is byte-identical to before;
  - with `e`, a file without embedded compressed data gives the plain level's bytes at the same speed;
  - otherwise the output is never larger than the plain level, stays within the level's memory cap and `-M`, and
    does not depend on the thread count; rebuilt parts may decode more slowly;
  - ultra+ always includes `e`.

  The switch itself needs no format change, and on inputs no route takes `-Ne` writes exactly what `-N` writes.
  `tests/test_rebuild_switch.py` (in `make check`) checks this for every level on 25 inputs (the
  tests/v12 originals, three MP3 files, a tar, and gzip, bzip2, zlib, PDF, tar, zip and SQLite files made for the
  routes) and 25 spellings; its `ROUTED` table is where each route declares the inputs it may change. Because the
  frames are the same either way, it also reads the parameters the command line parsed (`-vvv` prints them; `-v` and
  `-vv` are unchanged) and checks that every spelling sets bit 512 and that plain levels and other `KOLMO_REBUILD`
  values leave it clear; the Python and Rust tests check the parameters they pass down against that line.
  `tests/test_levels.c` checks the same through the library, at 1 and 4 threads. The routes land behind the switch one by one, each after its effect map: LZW, bzip2
  and PackBits rebuilds (#128), the levels 8-9 segment merge (#117), SQLite pages kept when smaller (#127) and the
  MP3 ultra+ path. Frames in which a route took part need 0.0.3 or later to decode.

  **Intentional change:** `-e` and `--extreme` were first accepted with no effect (`-9e` was `-9`, for scripts written
  for xz). They now turn on rebuilds. No release shipped the old meaning: 0.0.2 refused `-e`.
- **JPEG files with restart markers are recompressed at ultra (kjpg, codec 52).** A block that starts a JPEG file
  whose headers define a restart interval is decoded to its quantised DCT coefficients, which are coded with a context
  model (edge-continuity predictions from the blocks above and to the left, the co-located block of the component
  before, mixed counters at two rates); the decoder writes the Huffman-coded scans again and gives the file back byte
  for byte. It replaces the context-mixing attempt on those blocks. Covered: baseline, extended and progressive
  Huffman JPEG, 8-bit, grey/YCbCr/CMYK, any sampling, multiple scans, trailing bytes, several images in one file;
  truncated or damaged files are coded up to the damage. Anything the codec cannot reproduce exactly takes the normal
  path as before: the encoder checks the exact bytes before it keeps a kjpg block. The codec is used only where it
  is sure to be smaller without the general model being run as well: a block the planner stores at once stays
  stored; a fast LZ pass must find under 5% in the block, or the codec is not run; and the kjpg stream must be at
  most 78% of that pass (on the 174 such files measured the general model was never below 85%), or it is dropped.
  Every other block is coded exactly as before, so no file is larger. One kind of block pays for two coders: one
  that passes the LZ test and whose kjpg stream then comes out above the bar. The codec's pass is given up where the
  stream passes the bar, but that is near its end (no stream measured was above 85% of the LZ pass), so most of the
  pass is paid before the block is coded as before. No corpus file with a restart interval is such a block. A
  generated quality-100 4:4:4 file of 57 KB was (stream at 80.8% of the LZ pass, given up 96.6% of the way through:
  main's bytes at 0.72 to 0.75 times main's encode speed, timings jpeg-kjpg4 and jpeg-kjpg5). The bar was not moved
  for it. Instead **a JPEG whose quantisation tables are all ones (quality 100) is left to the normal path**, read
  from the headers before anything is run. That is a carve-out for the one kind of file seen on this path, not a
  rule about quality 100: the 57 corpus files with such tables (none has a restart interval, so none was routed and
  no corpus frame changes) span 61% to 84% of the LZ pass, and of the 34 that pass the LZ test 18 are at or under
  the bar and 16 above it. A damaged file can still pay for the codec's pass
  (`tests/jpeg/damaged_rst_number.jpg`, 5.9 KB: 0.87 to 0.89 times main's encode speed in jpeg-kjpg5). Of the 48 corpus
  files with a restart interval, 34 (17.3 of 18.1 MB) are coded by kjpg; 12 that the LZ pass shortens (logos, icons,
  near-empty pages; 0.7 MB) and 2 that were stored keep their old bytes. The 12 pay for the LZ pass on the way to
  their old bytes: 0.4 to 0.5% of their encode time, timed inside the encoder. On a block of 64 KiB or more the
  first quarter goes through the LZ coder alone first, and where that already settles the test the whole pass is
  not run: on the six logos (85 to 115 KB) the route's extra work falls from 0.35-0.41% to 0.09-0.11% of the
  instructions main spends on the file. Coding those 14 with kjpg as well would
  take 22% and 26% off them, for twice the encode time and more memory than the general model, or several times
  the time of storing: that is left for a mode beyond ultra.
  **Why only restart markers, and only ultra:** timed on 16 files, the codec is about 26% smaller than main but codes
  about 1 MB/s. Main stores most JPEG files in milliseconds (level 9, and ultra on files without restart markers), so
  there the codec is 50 to 100 times slower and does not belong in a level; it would fit an archive mode. On the files
  with a restart interval main's ultra already runs its general model, and against that the codec was smaller and
  about 2.5 times faster to decode. Run in place of that model, and timed again (1, 4 and 10 threads) on 9 files of
  0.4 to 0.8 MB that the route sends to the codec: frames 0.62 to 0.76 times main's ultra (0.735 in total), encode
  0.98 to 1.27 times as fast, decode 2.1 to 2.4 times as fast, peak memory 0.45 to 0.80 times (encode) and 0.57 to
  0.74 times (decode). With the LZ pass in front, on 3 routed files of 39 to 791 KB: encode 0.93 to 1.23 times as
  fast, decode 1.8 to 2.3 times, memory 0.52 to 0.92 and 0.57 to 0.72 times. Without the gate the same build fails
  on the JPEG files main stores (100 times slower) and passes the memory rule on only 6 of the 8 others, so the gate
  stays. The restart interval is the header property that separated the two groups on the 16 timed files (8 and 8);
  in the whole corpus main's ultra ends in context mixing on 46 of the 48 files that have one, and the two it stores
  stay stored. Frame bytes at -U, one thread, 296 JPEG files in a fixed split (`benchmark/jpeg`):

  | | dev (145 files, 24,263,261 B) | held-out (151 files, 14,100,839 B) |
  |---|---:|---:|
  | Kolmo -U before | 22,855,662 | 13,245,866 |
  | **Kolmo -U now** | **18,912,289** | **12,836,179** |
  | files routed to kjpg | 31 (16,081,396 B: 15,294,578 -> 11,351,205) | 3 (1,246,288 B: 1,161,236 -> 751,549) |

  No file is larger than before, and levels 1-9 write the same bytes as before on all 296. With the gate off, the codec
  alone takes the corpus to 69.6% / 69.4% (`cjxl --lossless_jpeg=1` 78.8% / 76.7%, paq8px -8 66.6% / 64.6%). Format:
  codec id 52 is new; 0.0.1 and 0.0.2 refuse a frame that holds it (FORMAT.md section 26 gives the model bit by
  bit; `tests/kjpg_reference.py`, an independent Python decoder written from it, decodes ten pinned frames,
  `tests/v12/codecs/kjpg`, and twelve vectors, `tests/vectors/kjpg`, in `make check`).
  Decoder memory is known from the block header (`kolmo_frame_cost` counts kjpg as model bytes): 132 bytes per 8x8
  block of the picture, the metadata and 11.9 MB, whatever the size of the file. Two consequences are handled.
  A large picture in a small file (2822x2822 in 0.5 MB) peaked 6.6 MiB above main's encode on one thread (timing
  jpeg-kjpg4): the codec's large arrays are now mapped and given back to the system when freed, so the arrays of the
  check decode no longer come on top of the encoder's, and the metadata tables (3.4 MiB) are freed before the
  coefficients are coded, in the decoder too. And under an explicit memory limit (`-M`), where the frame must decode
  within the limit, a block whose picture needs more than the limit is not given to the codec (asked from the JPEG
  headers before the codec runs, and again for the stream written): before this a generated 16.8 MB JPEG of 20000x17440
  compressed with `-U -M 256M` gave a frame that needed 724 MiB and did not decode with `-M 256M`. Frames written
  without a limit are the same bytes as before. A safety review of the codec before it merged found three more
  things, fixed here with no frame changed. The decoder took its arrays from the frame in a part's metadata before
  it compared that frame with the block count in the part's header, the count the declared figure is computed from:
  a 93-byte stream that declared one block over the metadata of a 4096x4096 picture made it take 42.7 MB against
  11.97 MB declared before it refused the part (2.2 GiB against 20 MB with a larger frame). The count is now compared
  first, a part of no blocks is not a stream, and `tests/test_decoder_hardening.c` counts every allocation of the
  codec against the declared figure (`fuzz/regressions/fuzz_kjpg`). The encoder's arrays follow the picture's blocks
  too, while the block coder's planner counts 24 n + 32 MiB for the codec: a flat 8.4 MB JPEG of 2^24 blocks would
  have taken 2.2 GiB. The codec is now given that figure (or what `-M` leaves) and leaves a picture that needs more
  to the general coder, from its headers and before it allocates; a second picture in the same block is counted
  beside the first, which is still held while it is read. The photographs routed to the codec take up to 0.84 of the
  figure. And the parts of one stream (one per picture of the file) are bounded together as one part is: at most
  `16 + n / 4096` parts, `2 n + 65536` blocks and `64 n + 2^20` MCUs of scans for n bytes of file (FORMAT.md 26.1).
  Each part is decoded with 11.8 MB of tables of its own and could be 30 bytes long and still declare 65536 blocks,
  20 ms and more of decoding. Entry points for a
  container route (PDF `DCTDecode`): `kjpg_compress`, `kjpg_decompress`, `kjpg_need` in `src/codecs/kjpg.c`.
- **Fonts behind `-Ue`: the font table transform (codec 54, route R19)** (owner decision, 2026-12-10). At ultra with
  the rebuild switch (`-Ue`, `-U --rebuild`, `KOLMO_REBUILD=1`), a TrueType font (`.ttf`, a `.ttc` whose first font is
  TrueType, a TrueType program taken from a PDF) is also coded as a WOFF2-style layout: glyf split into its streams,
  loca rebuilt from glyf, hmtx side bearings derived from the glyph boxes, every other table its own stream, each
  large stream its own nested frame (`FORMAT.md` §7.6). The file is coded the normal way as well and the smaller
  frame is written, so the output is never larger than `-U`. On 419 dev fonts (231.9 MB) `-Ue` is 5.7% smaller than
  `-U`, on 98 holdout fonts 9.5% (`benchmark/fonts/RESULTS.md`). Encoding takes about twice `-U`'s time on these
  files; on 14 timing fonts the encode peak is 0.97-1.05x `-U`'s and the decode peak 0.52-1.00x. Under a memory limit
  too tight for both codings and the route's buffers (`-M`), the font takes the plain `-U` path. Plain `-U`, `-9e` and
  below, OpenType/CFF fonts and every other file write the bytes they wrote before. The decoder bounds the layout's
  tables by the frame's declared memory figure. Frames with codec 54 need 0.0.3 or later to decode.
- **Stream rebuilds of bzip2 and LZW (codec 58, FORMAT.md §7.7; `-8e`, `-9e`, `-Ue`).** A route behind the
  `e` switch (`KOLMO_T_REBUILD`): without `e` every level writes the bytes it wrote before. With it, a file that
  holds bzip2 streams (`.bz2`, and inside tar or zip), GIF images or TIFF strips and tiles coded with LZW is coded as its decoded data plus the few parameters that rebuild every stream
  byte for byte (`src/algo/srb.c`, `kbz2.c`, `klzw.c`).
  bzip2 streams are rebuilt when libbzip2 wrote them (block sizes 1-9, `bzip2`, Python's `bz2`); LZW in its GIF,
  TIFF and PDF (EarlyChange 0 and 1) forms from any encoder, by listing the codes where it differs from a greedy one.
  A stream that cannot be rebuilt stays as it is, and the frame is written only when it is smaller than the normal
  one. A bzip2 stream whose first block bzip2 already codes to more than 65% of its length (60% for a stream that
  does not start the file, such as a tar or zip member; ultra: 80% for every stream) is left as it is after a count of
  that block's symbols (`kbz2_probe`: no buffers, no move-to-front), before any analysis, and no layout is made when
  the streams kept hold less than an eighth of the file: a file the route declines costs the normal frame and that
  count. On files of incompressible bzip2 members that count is the whole cost: `corpus-holdout.members-bz2.tar`
  encodes at -9e at 0.65 of -9's speed with identical bytes, an exception the owner accepted for `e` only
  (docs/ACCEPTANCE.md §3c). The route's memory is bounded: its buffers and the nested frame stay within the mode's floor (levels 8-9:
  1 GiB, also the nested frame's explicit cap; ultra: the nested frame under a 256 MiB cap, the buffers within 64 MiB),
  the layout is limited to what fits (about 35 MiB at levels 8-9, 24 MiB at ultra) and streams past it stay as they
  are (the limit counts the layout itself: the file with each kept stream's decoded bytes and recipe in its place).
  The phases run one after another, the normal frame first, and freed memory is handed back between them where the
  allocator allows it (glibc; macOS 27 keeps freed large blocks, which the nested frames' smaller tables then reuse).
  Under an explicit `-M` the route's budget is what the cap leaves beside the normal frame's encode estimate (one
  block's, as the governor reserves it; the whole cap when the input spans several blocks), so the phases fit the cap
  together even where the allocator keeps one phase's memory during the next; when nothing is left the route declines
  and the file gets the plain level's frame; the cap is read rounded down to a step, as the normal path reads it
  (#139), and a frame whose declaration (rounded up) would pass the cap is not written: the normal frame is. With
  `KOLMO_T_COLUMNS` the route steps aside and the file gets the columns frame. At ultra the level-9 nested frame is also made, on one thread, when its
  estimate fits beside the buffers (layouts up to 16 MiB), and kept when smaller.
  Decoding is bounded by the frame's declared figure (byte 11: the nested frame's, twice the original, the layout and
  32 MiB for the re-encoders, `SRB_DEC_WORK`): a frame that needs more than it declares is corrupt, and the checks
  against the declaration and the caller's limit come before any allocation sized by the stream; the rebuilt output
  never grows past the original size, and each stream's re-encoding stops at what is left of it.
  PackBits and PSD RLE rebuilds (`kpackbits.c`, kinds 4 and 5) are decoded but not written by default
  (`KOLMO_SRB_KINDS`): they gained 0-2%. Levels 1-7 ignore the bit (`KOLMO_SRB_MODES`). Codec-58 frames are read
  with or without the bit; 0.0.2 cannot read them. New fuzz target `fuzz_srb`.
- **Level 2 on tensor files: a float route for 16-bit floats and PyTorch float32 (route R12, #133).** At level 2 the
  float16 and bfloat16 parts of safetensors, GGUF, TFLite and PyTorch files, and the float32 parts of PyTorch files,
  are coded with the existing FLOAT graph node (exponents in a plane of their own) and Huffman or stored leaves, on
  main's block grid; each block is checked against the plain block where a probe says it may be close, and the
  smaller is kept. PyTorch `data.pkl` is read by a bounded opcode reader and never executed. Every other level, and
  every file with no such part, is coded as before (the owner's no-regression condition for level 2). No format
  change: only existing node and leaf ids are written. The size ledger's `gen/weights-bf16.st -2` goes from 7,366,179
  to 6,281,545 bytes. `tests/test_weights.c` (in `make check`) and the new fuzz target `fuzz_weights`.
- **`kolmo_frame_cost`: decode work before decoding** (`kolmo.h`, SECURITY.md *Decode work*). Decoding time follows
  the decoded bytes of each coder family, not the compressed size: a valid 5,978-byte context-mixing frame decodes
  16 MiB in about 21 s. The function walks one frame (graph leaves and video frames included) and reports its decoded
  bytes as fast (LZ, Huffman, rANS, store), sort (BWT, KLZMA, audio profile 0) and model (context mixing, FASTQ
  family, GR6+, kimg, audio profile 1). A service bounds work by refusing frames over its model-byte budget.

### `-8e` and `-9e`: neighbouring segments that share content are merged (rebuild tier)

Without `e` nothing changes: levels 1-9 and ultra write the same bytes as before at every thread count (1,400 frames
checked by SHA-256 on the review corpora and six real tars, `benchmark/segments/RESULTS.md`).

- With `e` (`KOLMO_T_REBUILD`, docs/ACCEPTANCE.md 3c), levels 8 and 9 merge neighbouring segments with equal plans,
  as levels 3-7 already do: two neighbours merge when both are at most 8 MiB, or when a sampled 32-byte repeat probe
  finds at least 0.4% of the later one in the earlier one; at level 8 a merged unit stays at most 2 MiB. -9e against
  -9: mozilla -3.85%, samba -1.48%, mix2g.tar -1.71%. A merge counts only if it joins two parts of at least 1 KiB;
  otherwise (silesia.tar: runs of tar headers) the file is not taken and gives the -9 bytes at -9's speed (R03 #10/#34).
- Never larger than the plain level: when the merge changes the layout, the plain layout is also sized (a count-only
  pass, nothing written) and kept if it is smaller. Frames do not depend on the thread count.
- Cost where it merges: more encode time and memory, slower decode of the merged blocks (mozilla -9e: encode +31% at
  `-T 1`, +149% at `-T 10`; decode +344% at `-T 10`; peak memory under `-M 1G` 583 MiB against 360 at `-T 1`, 797 against
  769 at `-T 10`), always within the level's cap and `-M`: a frame written under `-M X` decodes under `-M X` (accepted by the
  owner, 2026-12-10; docs/ACCEPTANCE.md 3c). If the sizing pass fails, the plain frame is written.

### KLZMA parse: composite path (review40 #93)

- **`-9` is smaller on x86 code** (ooffice -0.52%). KLZMA has a strong parse, an encoder-only opt-in
  (`KOLMO_KLZMA_STRONG`) for levels 6-9. After the longest match it also prices "match, literal, rep 0", as
  LZMA-class optimisers do. `-9` uses it only in the coding a block keeps, never in trials and probes, and only on x86
  code streams, the one type where it gained at least 0.5% and never made a file larger. Every other input runs the
  same code as before, both bytes and instructions. The payload format is unchanged, and 0.0.1 and 0.0.2 decode the
  new frames. Results are in `benchmark/klzma/RESULTS.md`; the timing is queued (`R19-93c`).

### Encoder routing: nine planner and coder fixes from the 40-reviewer review (and two more)

Encoder-only changes: every frame is still container version 12, and the 0.0.1 and 0.0.2 decoders read every frame
written (checked by SHA-256 round trips on every changed frame). Each fix was measured on the reviewers' files for its
data class and on the screening, held-out and domain corpora (48 files, 791 MB) at every level. Over those corpora
nine of the fixes change no frame at all; the others change level 8 (-2.2%) and two files at level 7 (-0.06%).
Tables, per file and level, are in `benchmark/routing/RESULTS.md`. The CI size ledger (`benchmark/ledger/sizes.tsv`)
changes in 14 entries, all smaller. `benchmark/determinism/expected.sha256` is regenerated for the 14 settings these
fixes change.

- **Logs that look like tables get the log template** (#76). A log whose head splits into space-separated fields was
  planned as a table before the template transform was tried. Both are now scored on one slice, and the template
  wins when 10% smaller. Loghub BGL 10 MB: -3 -55.7%, -9 -35.0%, ultra -13.4%, and about twice as fast to compress.
- **Record layouts must hold across the file** (#144). The record transform was chosen on one middle slice, which
  in columnar files (Arrow IPC, ORC, Parquet) can be a single column buffer. It must now also win on 7 of 8 spread
  slices. GHCN Arrow IPC -9 -39.5%, ORC -3/-9 -34%/-35%, Parquet -9 -7.7%.
- **KLZH2's literal floor is chosen per input** (#148, levels 5-7). The 2-bit floor that the code comment described
  was never applied, and a uniform 2 bits costs raw video 2.8%. Two warm-up passes on the first 256 KiB now compare
  the floors. Where 2 bits estimates at least 2% smaller, its statistics seed the parse; otherwise the parse starts as
  before. kennedy.xls -7 132,595 -> 69,546 B (-47.5%); Canterbury -5..-7 -4.6% to -10.8%; corpora unchanged except two
  frames at -7 (-0.06%). The warm-up costs up to twice the parse time on inputs under 256 KiB.
- **Level 8 no longer forces block sorting on binary blocks** (#149). BWT is kept only where it is 2% smaller than
  KLZMA 1, on the whole block up to 2 MiB and on a 512 KiB slice above. Corpora at -8: -2.2% (mozilla -9.8%, bf16
  weights -10.9%, sao -5.5%), and -8 is no longer larger than -7 on them. Binary blocks coded with KLZMA 1 decode
  several times faster than BWT, but compress more slowly.
- **Floats whose mantissas are not random get the float graph** (#64). The trial required a random-looking mantissa,
  so fp16 converted from bf16 and f32 upcast from bf16 were coded as bytes. fp16 weights -12% (-3) to -14% (-5..-7),
  f32 upcast -6.0% at -3.
- **Non-Latin UTF-8 is text** (#61). The text test now counts UTF-8 continuation bytes, and at levels 3-7 the word
  transform tokenizes UTF-8 letters (text with 5% or more bytes >= 0x80, kept when the dictionary saves 15% on the
  probe). Cyrillic prose -5 -24%, -7 -9%; Wikimedia pageviews -3..-7 -10..-15%; ultra -2..-4% on every UTF-8 file
  measured (the context-mixing text mask). Levels 8-9 are unchanged for UTF-8 text.
- **A text prefix no longer hides the machine code behind it** (#60). An input of 256 KiB or more whose head is text
  but whose spread slices are not takes the binary route when its middle holds x86 call/jump opcodes. Text-headed
  executables -9 -11.6%/-12.8%, -3..-7 -9..-13%. Other mixtures, such as a tar of text, a table and a number series,
  keep the text route.
- **DEC64 no longer skips the record trial** (#141). NCEP air float32 (exact and computed time slices interleaved)
  at -3: 17.5 -> 13.7 MB (-21.8%). Levels 4-5 take other routes and are unchanged. Coding the two kinds of slices
  apart inside one graph would gain more, but it needs a graph change.
- **The wide-table veto at levels 8, 9 and ultra is checked on 2 MiB** (#62). A 384 KiB BWT slice vetoed a table
  graph that is 14% smaller on 2 MiB. wide3.csv -8/-9 -21.8% (now below -7), ultra -9.2%.
- **Tables with long rows are found** (#83). Fewer than 51 lines in the 64 KiB head meant no table at all, so the
  field count is taken again on 1 MiB. A 200-column CSV: -37% to -63% at levels 3-9, ultra -13.5%.
- **Small executables get their branch filters** (#82). The Mach-O, ELF and PE parsers now start at 4 KiB instead
  of 1 MiB, and inputs under 256 KiB get the x86 call/jump trial. 75 macOS x86-64 tools of 32-256 KiB: -3.4% at -3 and
  -9; 75 arm64 tools -0.9% (a content-based ARM64 detector is not done).

- **The Python and Rust bindings read every file the command line writes.** `decompress`, `original_size` and
  `read_range` failed with "corrupt or unsupported input" on `kolmo --stream` output (CZNS), which the CLI also
  writes for any pipe over 256 MiB, and on concatenated frames (`cat a.kolmo b.kolmo`). They now decode one frame,
  frames one after another and CZNS streams, in any order. Trailing bytes, truncated frames and a stream without its
  terminator are still refused. Tests decode files written by the CLI (review40 synthesis, bug 11).
- **A forged frame can no longer abort a Rust program or make Python reserve gigabytes.** A frame with a valid header
  and index can claim up to 4 GiB per 16-byte index entry. Rust's `decompress` allocated the claim with
  `vec![0u8; n]`, so a 1.3 MB frame claiming 2^48 bytes aborted the process. Python zero-filled the claim, so a 74-byte
  frame cost 2 GiB of memory before it was refused. Both bindings still check every frame first. Rust then reserves
  the output with `try_reserve_exact` (a refusal is error -4, `KOLMO_ERR_ALLOC`), and Python decodes into an
  anonymous mapping. Neither touches the buffer before the decoder writes it, so a lying claim costs the pages
  actually decoded: peak memory is 13 MiB instead of 1.8 GiB on the 74-byte frame. `read_range` does the same
  (review40 synthesis, bug 5).
- **`read_range` past the end gives error -16 (`KOLMO_ERR_RANGE`)** in both bindings, as in the C library, instead of
  "corrupt or unsupported input".
- **Rust: two versions of the crate can no longer share one C core.** The crate now declares `links = "kolmo"`, so
  cargo refuses a dependency graph that holds two versions of it. Before, both linked one copy of the C core, silently,
  which is undefined behaviour once `kolmo_params` changes (bug 12). `bindings/rust/links-check.sh` checks it in CI.
- **Rust: cross builds compile the C core for the target.** `build.rs` ran the host's `cc` without a target, so
  `cargo build --target x86_64-apple-darwin` on Apple silicon failed in `immintrin.h` (bug 15). It now uses the `cc`
  crate as a build dependency. That crate passes the target triple, honours `CC_<target>`, `CFLAGS_<target>` and
  `AR_<target>`, and follows cargo's jobserver. Frames are unchanged: the CLI cross-check is byte-identical at every
  level. CI cross-builds the crate on each runner (x86-64 macOS from arm64, aarch64 Linux from x86-64, and the
  reverse).

### Small inputs (review 40, item 8, phase 1)

Encoder only. Apart from the empty input, every level writes the same bytes as before: all 648 settings of the new
`benchmark/small` match (six data kinds, items of 64 B to 64 KiB, levels 1-9, one and ten threads), and so does the
size ledger. Every frame keeps version 12, and 0.0.1 and 0.0.2 decode it.

- **The empty input is a 32-byte frame**: the header with nblocks 0, as FORMAT.md §4 already specified. It used to be
  52 bytes, with one stored empty block. 0.0.1 and 0.0.2 decode it, and a 32-byte output buffer is enough.
- **Small blocks no longer fill a large hash table per call.** At levels 4-7, and in KLZH2's fast parse (levels 1-2
  and the planner's size probe), every call allocated and filled 0.4-4 MiB whatever the input.
  - A block much shorter than the table now takes a per-thread table that is kept clean between calls. After the
    parse, only the entries its own positions can have written are reset.
  - It is the same table, so the output is the same.
  - The level-4 chain is sized to the block. That gives exactly the same matches.
  - Each thread keeps what one call used to allocate (at most 4 MiB), freed when the thread exits.
- **The planner counts delimited fields faster.** A line without quotes or brackets is counted in one vectorised pass,
  with the same counts, so the output is unchanged.
- Per-call speed: an earlier revision of this work, measured in a quiet window, compressed 3-7x faster at 64 B at levels
  4-7, and 1.3x faster at 4 KiB at level 3. That revision sized the tables to the block, which changed a few bytes.
  This revision's effect map is queued.
- Levels 8-9 also have a trial that codes plain blocks under 64 KiB with both KLZMA and BWT and keeps the smaller. It
  is 1-33% smaller and decodes 1.1-13x faster, but encodes at about half of main's speed, so it is **off**
  (`-DKOLMO_MAX_SMALL_BLOCK=65536` turns it on for measurement).
- `benchmark/small`: the harness (`smallbench.c`, `run.sh`, `compare.sh`, `effectmap.py`, `summarize.py`), with sizes,
  per-call encode and decode time, heap and RSS, and round trips. `docs/proposals/small-inputs.md`: the compact frame
  (`CZM1`) and the small-block entropy stage, with measured gains and proposed identifiers, for the owner. The size
  ledger is refreshed for the empty file (32 bytes).

### Format

- **Codec 56, kmp3: lossless MP3 recompression at ultra (FORMAT.md section 25).** A block of MPEG-1/2/2.5 Layer III
  frames is coded as its quantised lines under a context-mixing model, and the decoder rebuilds the exact Huffman
  bitstream. The side information, CRCs, reservoir layout and stuffing are kept, and tags, Xing/LAME frames, junk and
  frames that do not parse stay as raw bytes. On the MP3 lane corpus (generated and public MP3s) ultra output is
  81.71% of the original on holdout (stock ultra 92.19%, paq8px -8 90.58%, xz -9e 93.73%). Levels 1-9 are unchanged.
  Ultra does not try kmp3 on a block whose frame headers show mostly streams it gains little on (no bit reservoir,
  mono at 22.05 kHz or less, or CRC-protected). Otherwise a block takes kmp3 only when kmp3 is at most 90% of a quick LZ
  reference, and is coded as before when it is not. An input over 8 MiB takes kmp3 only when MP3 frames cover it and
  kmp3 wins on the first MiB of its first stretch the gate passes, and is then coded in 8 MiB blocks (one thread each),
  each gated on its own headers. Codec 56 is a block codec only: a graph leaf naming it is refused. Earlier releases refuse the codec id. `tests/kmp3_reference.py` is an independent decoder. `tests/v12/codecs/kmp3/` holds
  three kmp3 frames. Codec folders (`tests/v12/codecs/<name>/`, own `MANIFEST` and `frames.json`) freeze a new codec's
  frames before its release; the corpus tests read them. `tests/make_v12_frames.py --codec NAME --add FILE:LEVELS`
  writes them.

- **Codec 57, kcol: Parquet and Arrow IPC files as a column layout, with `-Ue` only (FORMAT.md section 27).** The
  A route behind the rebuild switch. With `e` at ultra, a whole Parquet file (data pages uncompressed or Snappy,
  V1 and V2) or uncompressed Arrow IPC file is coded as one block: its pages and buffers regrouped per column (values,
  lengths, bytes, levels, headers, the footer), Snappy pages stored uncompressed with the one of eight compressor
  variants that writes the original page byte for byte, and pages no variant re-creates kept as they are. The layout
  is then a nested Kolmo frame. The route's frame is written only when it is smaller than the frame `-U` writes for
  the same input and flags, which is coded for the comparison: `-Ue` is never larger than `-U`, and a file the footer
  check declines (gzip, zstd, LZ4, encrypted, damaged, ORC) costs two 6-byte reads and gets `-U`'s bytes. If any
  coding inside the route fails, the frame is `-U`'s; if the comparison frame cannot be coded, its error is returned.
  Without `e`, and with `e` at levels 1-9, every frame is as before. On the columnar lane corpus (78 files, 633 MB:
  Parquet, Feather and ORC written by pyarrow 20 in ten settings) `-Ue` takes 21 files, none is larger and the other
  57 are byte-identical to `-U`; sizes against `-U`: Snappy Parquet V1 81.1% (8 files), Snappy V2 without
  dictionaries 68.0% (8 files), uncompressed Feather 98.2% (5 of 8 taken); all 78 files 94.5%.
  Encoding costs more time and memory than `-U`, because the layout (the file's uncompressed content, up to 8 times
  the file on this corpus) is what ultra codes: a 2.0 MB Snappy V2 file with a 15.9 MB layout peaked at 947 MB against
  109 MB for `-U`. Timings are queued (`benchmark/columnar/timing_e.py`).
  Memory: the frame declares the nested frame's figure plus the layout, twice the file and the scratch of its largest
  Snappy page, and the decoder checks the layout's size and each page's scratch against that figure before it
  allocates (a frame whose figure does not cover them is corrupt). Under `-M` the route is taken only when the figure
  it would declare, rounded as the header rounds it, is within the cap; otherwise the frame is `-U -M`'s.
  A frame written under `-M X` decodes under `-M X` (`tests/test_memlimit_roundtrip.c`). The encoder's own peak is
  not bounded by `-M`, as for `-U` on main: a 2.0 MB Snappy V2 file peaks at 724-791 MiB under `-M 512M` (T1-T10;
  main's `-U -M 512M` on its 16.8 MB uncompressed sibling: 715-732 MiB) and within 1 GiB under `-M 1G`.
  A whole frame (video, SQLite, font, columnar, stream rebuild) whose payload holds bytes after the nested frame is
  corrupt, and the decoder checks a page's level and value lengths each against the layout before adding them.
  Codec 57 is a block codec of single-block frames only: a graph leaf naming it and a nested whole frame of any kind
  are refused. Earlier releases refuse the codec id. `tests/kcol_reference.py` is an independent decoder (layout
  inverse and the Snappy compressor), `tests/v12/codecs/kcol/` holds four frames (Parquet V1, V2, mixed codecs with
  kept pages, Arrow IPC), `tests/test_kcol.py` checks the switch, the levels, thread counts, `-M` and damaged files
  through the CLI, `tests/kolmoresource.c` the forced failures, `fuzz/fuzz_kcol.c` the transform and its inverse.

- **Files of several members (FORMAT.md 10.1), and the `CZNS` header's reserved bytes (section 10).** A file is
  one or more CZNS streams and CZN1 frames, decoded in order; other bytes after a member are an error. The stream
  header's three reserved bytes and `segment_bytes` are ignored by decoders, as reserved frame header bytes are
  (COMPATIBILITY.md rule 2 now names them); the stream version must be 1. `tests/format_reference.py` follows both
  rules and checks 16 member and header cases built from corpus files.
- **`FORMAT.md`: the specification of container version 12.** It is complete for the container layer: header, index,
  CRC-32C, `kolmo_khash64` written out with test vectors (`tests/khash64_vectors.txt`), plan prefix and transform flag
  rules, stored, self-contained, video and graph blocks, extensions, the `CZNS` stream and the declared decode working
  set. It has a registry of every codec id with the status of its specification. Coders whose bytes are not yet
  written out are specified by the reference implementation at `v0.0.2` (FORMAT.md section 13). The format itself is
  unchanged.
- **`COMPATIBILITY.md`: the format promise.** Every release reads every version-12 frame written by 0.0.1 or later,
  to the same bytes. Identifiers never change meaning. New features use identifiers older releases refuse. Reading
  version 12 is never removed.
- **Frozen corpus of 0.0.2 frames.** `tests/v12/r0.0.2/` adds 246 frames written by the 0.0.2 release binary, with
  their originals: every level, the format-changing options, the stream wrapper, and inputs that reach most block
  codecs and transforms 0.0.2 writes (COMPATIBILITY.md).
  - `make check` decodes them through the library (`test-v12-corpus`) and the CLI (`tests/check_v12_frames.py`, which
    also fails if a frozen frame changes).
  - It re-checks every frame of the corpus against FORMAT.md with an independent Python implementation of the
    container layer (`tests/format_reference.py`).
  - `tests/make_v12_frames.py` adds each release's frames (RELEASING.md).
- **FORMAT.md: Kolmo's own coders written out** (sections 14 to 19), so an independent decoder can be written from
  the text: varints and match copy, khuf (codec 27), krans (static rANS inside KLZH2), KLZ (28), KLZH2 (32) and the
  read-only KLZH (29). Every field, bit order, table construction and refusal rule is given. Section 19 adds the
  inverses of the byte-plane shuffle (plan 2, tflag 1) and the x86 call/jump filter (plan 7, tflag 8). The registry
  and section 13 point to the new sections. No decoder changed and no frame changed.
  - One 0.0.2 behaviour is recorded as it is: KLZH2 computes a match length modulo 2^32. Match-length code 71 with
    extra bits of at least 2^30 − 3 then gives a match of 0, 1 or 2 bytes, which the decoder accepts. No encoder
    writes it (FORMAT.md 18.3).
- **FORMAT.md section 20: the text and table transforms.** The inverses of the line-class (tflag 12), word dictionary
  (9), log template (5), minified-JSON (10) and table v2 (4) transforms are written out, with every refusal rule. For
  the table this includes the numeric modes, the group column, formulas evaluated in IEEE doubles, short rows and
  printing. 34 corpus blocks under them now decode to their originals in `tests/coder_reference.py`.

- **Six more 0.0.2 frames for the table transform** (`tests/v12/r0.0.2/`, from the 0.0.2 tag binary). The inputs are
  the derived-column series at levels 3 and 9, and three new inputs: a ragged CSV (short rows, text in numeric
  columns, long fields), grouped station series (modes 2, 4 and 5) and a growth table (mode 0, dropped trailing
  digits).
- **FORMAT.md sections 20.6-20.8: the typed transposes (plan 1, tflags 1 and 2), the 16-bit image (tflag 6) and
  fixed records (tflag 7)**, with Python decoders. Every corpus block under them decodes to its original. One more
  0.0.2 frame (`quoted.csv.L3`) reaches the quote-aware transpose.
- **FORMAT.md 20.9 and 20.10: table v1 (tflag 3) and the column-split table (tflag 13)**, with Python decoders.
  - Six queryable archives written by the 0.0.2 tag binary (`kolmo --index`, levels 3 and 9) join the corpus. Their
    column-split blocks decode to the originals.
  - Table v1 has no corpus frame, because no release writes it. Five vectors made by the 0.0.2 sources' encoder are
    in `tests/vectors/table_v1/`.
  - `tests/format_reference.py` no longer refuses tflag 13 under plan 3, which FORMAT.md 6.1 allows. No frame had
    used it before.
- **FORMAT.md section 22: the BWT stream (codec 18)**, the block-sorting coder of levels 8-9 and ultra. It covers the
  stream header, the QLFC range decoder, counters, mixers and both models, the MTF header, the inverse BWT and LZP.
  libbsc's QLFC tables and constants are normative data in `tests/format_tables/qlfc.json`.
  - `tests/bwt_reference.py`, in `make check` (about 25 s), decodes all 34 codec-18 blocks and leaves of the corpus.
  - On mutated streams it agrees with the C decoder, except where a stream's sampled BWT indexes no longer match its
    text. FORMAT.md 22.6 makes such samples a decoding aid: a decoder either produces the text or fails the block
    checksum.
- **FORMAT.md section 23: kimg (codec 31)**, the image coder of level 9 and ultra. It covers the header, colour
  transforms, range decoder, counters, mixer, the ten predictors and their error weights, the bias, contexts and the
  folded residual.
  - `tests/kimg_reference.py` is in `make check`.
  - Two 0.0.2 frames of three-channel images (`rgb.ppm`, `rgb-corr.ppm`, the second with the subtract-green
    transform) join the corpus.
  - All three kimg blocks of the corpus decode to their originals.
  - On mutated streams covering 1-4 channels, transforms 0-2 and the read-only version 1, the decoder agrees with
    the 0.0.2 C decoder.
- **FORMAT.md section 24: context mixing**, codecs 7 (CM, models 1-4), 17 (CM with the image model) and 25 (CM over
  parts), the coders of ultra. It covers the headers, bit histories, squash and stretch, hashed tables, mixers, priors,
  APMs, the match model, every context hash, the image contexts and the arithmetic decoder. The mixer priors are
  normative data in `tests/format_tables/cm_prior.json`. With it, every codec id is specified in FORMAT.md or SPEC.md,
  and section 13 has nothing left to write out.
  - `tests/cm_reference.py`, in `make check` (about 40 s), decodes 21 vectors in `tests/vectors/cm/` whole, and
    the first 1024 bytes of every codec 7, 17 and 25 stream in the corpus. The vectors cover the models and headers
    the 0.0.2 encoder no longer writes. They were made by the 0.0.2 encoder functions and checked by its decoders.
  - `make check-cm-reference` decodes every corpus stream whole, in about 20 minutes.
  - On 6,000 mutated streams it agrees with the 0.0.2 C decoders on every accept, refusal and output byte.
- **FORMAT.md section 21: KLZMA (codec 24)**, the LZMA-class coder of levels 8-9. It covers the range decoder (which
  differs from LZMA's at the start and the end), contexts, literals, matches and repeat matches. 12 corpus blocks and
  8 graph leaves decode in the Python reference.
- The new decoders agreed with the 0.0.2 C decoders on about 15,000 further mutated streams. `make check` now spends
  about 30 s in `tests/coder_reference.py`.
- **`tests/coder_reference.py`**: an independent Python decoder for those sections, written from the prose, in
  `make check` (about 10 s). It decodes every corpus block that uses KLZ or KLZH2:
  - blocks without a transform are compared with the original;
  - blocks under the shuffle, x86 or ARM64 filter are checked against their block checksum;
  - blocks under other transforms are checked to decode to their transformed length.

  It also decodes every khuf and KLZH2 graph leaf, and checks that broken streams are refused. On about 26,000
  mutated corpus streams it agreed with the 0.0.2 C decoders on every accept, refusal and output byte.
- **The 0.0.2 corpus reaches every block codec and default transform 0.0.2 writes.** 11 frames were added to
  `tests/v12/r0.0.2/`, written by the 0.0.2 tag binary from six new synthetic inputs in `tests/make_v12_frames.py`.
  No existing frame changed. The new inputs:
  - a 12-bit image (16-bit image transform, tflag 6);
  - a smooth 8-bit image (kimg, codec 31, level 9);
  - 1 MiB of x86-like code (x86 filter, tflag 8);
  - a words CSV (typed transpose, tflag 2);
  - a two-column CSV (CM over columns, codec 25, ultra);
  - a derived-column time series (GR6+, codec 26, ultra).

### Integrations
- **numcodecs and Zarr** (`integration/numcodecs-kolmo/`, not published): the `numcodecs-kolmo` package makes Kolmo
  the numcodecs codec `kolmo` (entry point `numcodecs.codecs`, so Zarr v2-format arrays and `numcodecs.get_codec`
  find it) and the Zarr 3 bytes-to-bytes codec `kolmo` (entry point `zarr.codecs`). Parameters `level` (1-9 or
  `"ultra"`) and `threads`; each chunk is a plain Kolmo frame. Tests over 23 dtypes and 7 shapes, Zarr stores read
  back, and a one-thread benchmark against numcodecs' Zstd, Blosc and LZ4 (`bench.py`, results in its README: level 3
  is 1.1-1.7x smaller than zstd 19 on six of seven generated scientific arrays). CI: `.github/workflows/numcodecs-kolmo.yml`.

### Tests and CI

- **Size ledger** (`benchmark/ledger/`): the compressed size and SHA-256 of every committed corpus file (the
  `tests/v12` originals: text, CSV, JSON, logs, FASTQ/FASTA, images, audio, video, numeric arrays, executables, a tar,
  mixed binaries, edge cases) at levels 1-9 and ultra, plus a generated 12.4 MB multi-block input (levels 1-9, levels
  8-9 with 4 MiB blocks, and 1 against 4 threads), 571 entries. CI fails when an entry grows or shrinks by more than
  0.1% and 16 bytes unless the PR refreshes `sizes.tsv`, and prints the change per data kind and level in the job
  summary, also against the base branch's ledger. About 20 s on an Apple M5, run on every CI platform
  (`make check-ledger`).
- **Level-order gate**, in the same run: no level is larger than the one below by more than 0.5% and 16 bytes. The 24
  inversions on main today are listed with their causes in `level_order_exceptions.txt` (KLZH2 levels 4-7, the graph
  coder's 3% rule at level 6, level 8's forced block sorting, level 9 keeping KLZMA where level 8 is 7-40% smaller,
  ultra on two small graph-coded inputs); a listed one that disappears is reported so the list can be trimmed.
- **Every file under `tests/v12` is hash-pinned** (`tests/v12.sha256`, checked by `make check`): the 0.0.1 frames at
  the top, their MANIFEST and the 0.0.2 release directory with its originals. In a pull request the pin file is also
  append-only against the base branch, so a frame and its pin cannot be rewritten together.
- The CI fuzz campaign now also seeds from the 0.0.2 release frames (`tests/v12/r0.0.2/`, less the slow level 8, 9 and
  ultra ones).

### Project

- **Contributor and governance documents.** `CONTRIBUTING.md` (build, tests, sanitizers, fuzzing, the format rules,
  the benchmark rules, commit and pull request conventions), `GOVERNANCE.md` (maintainers, decisions, becoming a
  maintainer, release policy; the parts not yet decided are marked as proposals), issue templates (wrong output or
  decode failure, bug, performance, feature, integration) and a pull request template.
- **Launch drafts** in `docs/launch/`, marked as drafts and not published: a technical post on structure detection,
  Show HN and encode.su texts, and a proposed top of the README.

### Encoder and decoder speed (weak spots of the 0.0.2 market benchmark)

Encoder-only changes: every frame is still container version 12 and every earlier decoder reads it. The decoder
change keeps the decoded bytes, and what it accepts or refuses, exactly as before. Levels 1, 2, 3 and 8 write different
(smaller or lighter) frames; `benchmark/determinism/expected.sha256` is regenerated for those settings only.

- **Level 1: a new KLZ parse.** Each table slot holds a position and its 4 bytes, on 6-byte keys, in a 2^16-slot
  table. It also tries the last offset one byte ahead, steps by misses rather than literals, and refuses 4-byte
  matches at 3-byte offsets. Screening corpus 11.7% smaller, held-out corpus 3.9% smaller. In-codec on Silesia the
  ratio goes 2.254 -> 2.333 at the same speed, and decoding is 10-15% faster. lzav -1 is still smaller: KLZ's byte
  format is the limit.
- **Levels 2 and 3: smaller on small and mixed files.** After a match, the KLZH2 fast parses try the older repeat
  offsets at the same position. Level 3 also chooses its Huffman chunk spans from sampled histograms instead of
  fixed 256 KiB spans. Canterbury tar: level 3 665.5 -> 639.6 KB (zstd -3 636.0 KB); level 2 724.0 -> 702.2 KB.
- **KLZH2 decoding about 25% faster** (levels 2-7). The repeat-offset update is branchless, and copies run 32 bytes
  at a time away from the end of the block.
- **Level 8 codes 32 MiB block-sorting blocks** instead of 128 MiB. It needs about a third less memory (enwik8 RSS
  738 -> 489 MB), and -9 is now smaller than -8 on large text (enwik8 -8 21.97 MB, -9 20.80 MB; both were 20.80 MB).
- **Threads that run out of blocks now help the blocks still running** (review40 #7). Before, each block got a fixed
  share of the threads (`threads / blocks`, so 1 whenever there are more blocks than threads), and a long block at
  levels 7-9 ran its match finder on one thread while the other threads sat idle. Now a thread that has no block left
  gives itself to a shared budget, and the KLZMA (level 9) and KLZH2 (levels 5-7) match finders take helpers from
  it while they run. Blocks also start longest first, inside a window that bounds the finished blocks held for an
  earlier one (before, that reorder buffer was unbounded), and the decoder starts its longest blocks first. The output
  is byte-identical at every level and thread count (`tests/test_elastic.c`, `benchmark/determinism`).
  silesia.tar, wall time against main (`benchmark/review40/elastic-dispatch.md`): level 7 `-T 4` 24.0 -> 14.3 s,
  `-T 10` 20.4 -> 7.9 s; level 9 `-T 4` 14.2 -> 8.4 s, `-T 10` 13.8 -> 6.6 s; level 9 decompression `-T 4`
  1.32 -> 0.96 s. A 2.25 GB tar: level 7 `-T 10` 127 -> 103 s. Files coded as one long block of one kind (enwik8)
  and `-T 1` are unchanged. The price is CPU time when helpers join (level 9 `-T 10` on silesia.tar: 28.8 -> 41.2 s
  of CPU for 2.1x less wall time) and a higher peak when more of the large blocks run at once (up to +14%).

### Command line: a drop-in for tar, xz and gzip

- **`tar -I kolmo` and pipes are tested.** `tests/test_filter.sh` (in `make check`, CI on Linux and macOS) runs GNU tar
  (`-I kolmo`, `-I 'kolmo -6'`, `--use-compress-program=kolmo`), bsdtar (`--use-compress-program`, `'kolmo -d'` to
  read), pipes, exit statuses, SIGPIPE and SIGTERM. README section "Use with tar".
- **Bounded memory for large pipes.** Standard input that is not a file is read up to 256 MiB. A pipe that ends within
  that is one frame (the same bytes as before and as the same data in a file). A longer pipe is now compressed as a
  stream of 256 MiB segments, so `tar -I kolmo` of a large tree no longer holds the whole archive in memory. The
  segments are not free in general: on that change's 424 MB input they cost nothing (102,265,009 bytes against
  102,867,009 for one frame, level 6), but on a tar of mixed members the fixed cuts cost 3.9-6.3% (two copies of
  Silesia, -3: 121,988,744 against 115,175,630 B), because a later segment starts inside a member and is not planned
  as a tar (review 40, R08 #36). `kolmo -d` and
  `-t` read a stream from a pipe segment by segment; before, they read the whole pipe into memory first.
- **xz and gzip spellings** (`docs/XZ-COMPAT.md`): `-0` and `--fast` are level 1, `--best` is level 9, `-e` and
  `--extreme` are the rebuild switch (`-9e` is level 9 plus rebuilds; see "`e`" under Added), `--uncompress`,
  `--to-stdout`, `--memory` (= `--memlimit`) and `--no-name` (no effect: frames store no name) are accepted. `-dcf` copies input that is not Kolmo's through
  unchanged, as `xz -dcf` and `zcat -f` do. Levels stay 1-9; `--level 0` and `-00` are still usage errors.
- **SIGINT, SIGTERM and SIGHUP remove the staging file.** An interrupted `kolmo FILE` left a hidden `.kolmo-XXXXXX`
  file next to the output; it is now removed, as xz and gzip remove their partial output. A signal ignored at start
  (`nohup`) stays ignored.
- **Levels 4-9 and ultra no longer hold the whole file in memory** (review40 #8). A regular file of 8 MiB or more is
  compressed through the file path at every level, as levels 1-3 already were: blocks are read from the file and
  written by offset. Before, these levels read the whole input and allocated an output buffer of the input's size.
  The frames are byte-identical. Peak memory on silesia.tar at `-T 1`: level 4 527 -> 290 MiB, level 7 672 -> 486 MiB,
  level 9 1,465 -> 1,276 MiB (`benchmark/review40/cli-bounded-memory.md`).
- **`-t` and `-dc` no longer hold the decoded output** (review40 #104). `-t` decodes into `/dev/null`, and `-dc` (or
  `-d` to standard output) writes the output in windows of whole blocks as it decodes them. Every frame is still
  checked before anything is written. silesia.tar at `-1`, `-T 1`: `-t` 305 -> 14 MB, `-dc` 305 -> 37 MB; at `-4`:
  `-t` 301 -> 70 MiB, `-dc` 301 -> 53 MiB; a 2.25 GB tar at `-4`, `-T 1`: `-t` 3,072 -> 381 MiB, `-dc` 3,072 -> 938 MiB.
  A damaged block now stops `-dc` after the blocks before it were written, as with xz and zstd.
- **macOS: files of 2 GiB or more now compress at levels 4-9 and ultra.** The in-memory path read the whole file with
  one `read()`, which macOS refuses above 2 GiB ("Invalid argument"; Linux returns a short count, which was handled).
  Reads and writes now go at most 1 GiB per call (`-c`, pipes and the library's positional I/O included).

### Integrations

- **HDF5 filter plugin** (`integration/hdf5/`): a dynamically loadable filter, found through `HDF5_PLUGIN_PATH`, that
  works from C, h5py and the HDF5 tools. One self-contained file with Kolmo linked in. On macOS it does not link libhdf5 and works inside h5py's bundled HDF5; on Linux it links the system libhdf5.
  - `cd_values`: level, element size (filled in from the dataset type), threads per chunk, layout version.
  - The filter ID is the testing-range placeholder 480 until The HDF Group registers one (`FILTER-ID-REQUEST.md`,
    draft, not sent). Draft hdf5plugin contribution: `HDF5PLUGIN-CONTRIBUTION.md`.
  - Tests: C API round trips (with h5py when installed). Single-thread benchmark against gzip, szip, zstd and shuffle:
    Kolmo 3 is 1.04-2.0x smaller than the best of them on six numeric inputs; it compresses 3-35x more slowly than
    shuffle + zstd 3 and decompresses in the same range.
  - `bench/bench_h5py.py` repeats the comparison inside h5py against hdf5plugin 7.1.0 (Zstd, LZ4, Bitshuffle, Blosc,
    Blosc2): Kolmo 3 is again 1.04-2.0x smaller than the best of them on each input.
- **Blosc2 codec plugin** (`integration/blosc2/`): `blosc2_kolmo_register()` for applications, and
  `libblosc2_kolmo.so` with the `info` symbol, which c-blosc2 loads itself for a registered external codec. A
  `blosc2_kolmo` locator package (`print_libpath`) is drafted and not published.
  - The codec ID is the user-range placeholder 244; `REGISTRY-SUBMISSION.md` (draft, not sent) asks for a global ID
    (41).
  - Tests: in-process round trips, super-chunk frames, and loading by c-blosc2 itself. Single-thread benchmark against
    blosclz, LZ4 and Zstd with shuffle or bitshuffle: Kolmo 3 with block = chunk is 1.04-2.7x smaller.
- CI: `.github/workflows/integrations.yml` builds and tests both plugins on Ubuntu 24.04 and macOS.

### Packaging

- **Distribution drafts in `packaging/`, nothing submitted yet** (`packaging/README.md` has the steps for each
  channel). They build the 0.0.2 tarball, with the version and sha256 in one place per recipe:
  - conda-forge: `libkolmo` and `kolmo` in one recipe, `kolmoc` in another
  - Debian (`kolmo`, `libkolmo0`, `libkolmo-dev`), with autopkgtests and an ITP draft
  - an AUR `PKGBUILD`
  - a nixpkgs `package.nix`
  - a homebrew-core formula, which is not eligible until the notability rule is met
- **CI workflow `packaging`.** It builds and tests each draft in a clean environment, and builds the Debian package
  from the checkout as well.

### Benchmarks

- **lzbench integration in upstream form** (`bench/lzbench/`): Kolmo's `src/` compiled by lzbench's own Makefile
  (`mk/kolmo.mk`) and called through the public C API, no `dlopen`; `install.py` adds it to an lzbench checkout as
  the upstream pull request would. lzbench levels 1-9 are `kolmo -1` … `-9`, level 10 is ultra; sizes equal the
  command line's byte for byte. `UPSTREAM-PR.md` is the draft pull request text (not sent).
- **x86-64 benchmark workflow** (`.github/workflows/bench-x86.yml`, manual): builds Kolmo generic at a given ref,
  fetches Silesia, enwik8 and Canterbury from their canonical sites with sha256 checks, runs the market report's
  lzbench settings on one thread three times per setting (median and spread reported), and the command-line
  comparison on one thread and all cores.

### Benchmarks

- **`bench/repro/`: the public benchmark in one command** (`sh bench/repro/run.sh WORK`). It fetches every input
  from its source with sha256 checks (`datasets.json`), builds Kolmo (`make ARCH=`), lzbench 2.4.1 and OpenZL at
  pinned commits, runs the single-thread lzbench comparison, the structured-data panel and the one-thread/all-core
  command-line run, and writes JSON. Needs `bench/lzbench/` (plugin and corpora) from the x86 benchmark change.
- **Fair OpenZL rematch** (`panel.py`, `suite.json`): OpenZL untrained *and* trained with `zli train` on a separate
  training split, against Kolmo with no configuration, on public holdout data new to Kolmo (NOAA GHCN-Daily CSV,
  GH Archive JSON, NASA HTTP logs, NCEP/NCAR reanalysis float32 grids; NYC TLC Parquet optional).
- **ML weights head-to-head**: Kolmo against ZipNN, OpenZL's safetensors profile, zstd and xz on GPT-2 (f32),
  SmolLM2-135M and Qwen2.5-0.5B (bf16); DFloat11's size computed from its method (`dfloat11_tool.py`; its decoder
  needs CUDA).
- **`site/`: a static benchmark page** (`python3 site/build.py`) generated from the JSON: Pareto charts of ratio
  against decode and compress speed, tables, method and caveats. Wins and losses are computed from the data, and
  losses are shown next to wins. Not published; GitHub Pages can serve `site/` as is.

### Paper

- **`docs/paper/`: draft of a DCC-style paper** (IEEE conference layout, not submitted): zero-configuration,
  structure-aware routing per block in a stable container, compared with general-purpose codecs and with OpenZL's
  format profiles. Every table, the Pareto figure and every number in the text are generated by
  `docs/paper/figures/make_figures.py` from the raw 0.0.2 measurements in `docs/paper/data/`; `make -C docs/paper`
  builds the PDF with tectonic. Red TODO boxes mark where the x86-64 rerun, the trained-OpenZL rematch and the tuned
  levels will replace numbers.
- **Paper: claims checked against the code review of main 52df50cf**: an archiver comparison (ultra against zpaq,
  paq8px and the published context-mixing leaders), and limitations for small inputs, cross-block redundancy, misrouted
  inputs, the level-9 thread cap, decode-work and memory-limit holes and platform reach.

### Security and releases

- **Continuous fuzzing.** `.github/workflows/fuzz.yml` runs ten libFuzzer targets under ASan and UBSan: 2 minutes
  each on every pull request and push to `main`, 30 minutes each nightly on the corpus earlier runs grew (kept in the
  Actions cache). Findings fail the job and are uploaded as artifacts. `fuzz/build.sh` now also builds the streaming,
  plane-leaf, block-decoder, extension and `--target` targets, and seeds the frame targets with every frozen frame of
  `tests/v12` (including `r0.0.2/`) and the round trip with their originals.
- **OSS-Fuzz application, prepared and not submitted.** `packaging/oss-fuzz/projects/kolmo/` (`project.yaml`,
  `Dockerfile`, `build.sh`) and a note on submitting it; `.github/workflows/oss-fuzz-check.yml` builds it with
  OSS-Fuzz's own helper for ASan, UBSan and MSan (MSan builds the C reference kernels) and runs `check_build`.
- **Signed release files.** `.github/workflows/release.yml` (tag push or manual run only) builds the source tarball
  and the CLI for Linux x86-64, Linux arm64 and macOS arm64, builds each twice and fails if the bytes differ, and
  attests them with GitHub build provenance. `wheels.yml` attests the PyPI files before uploading them. Users verify
  with `gh attestation verify <file> --repo adnaneben/kolmo` (RELEASING.md, section 7, which also states what is
  reproducible).
- **`SECURITY.md`**: reporting through GitHub private advisories, supported versions, fuzzing status.
- **Fix (found by the new fuzzing): the index, query and archive functions refuse frames the decoder refuses.**
  `kolmo_query_run`, `kolmo_index_info` and the DDP1 archive calls checked less of the frame header than the
  decoder: a header of an unknown version, or a version-12 header with invalid flag bits, with a valid CRC could
  claim a block of up to 4 GiB, which the query allocated before the decoder refused the frame. They now apply the
  decoder's full header and index check, and return its error instead of allocating. No valid frame is affected:
  every frame the decoder accepts is accepted as before (the frozen `tests/v12` corpus decodes unchanged).

### Outreach

- **Design-partner outreach kit in `docs/outreach/` (drafts; nothing sent).** `candidates.md` lists 20 public
  candidates (open-data portals, HDF5/Zarr science archives, log archives, dataset hosts) and 4 channels, with sources,
  fit, integration route, public contact route and priority. `message-templates.md` drafts a first message per audience and
  one follow-up. `CLAIMS.md` lists the only claims they may make, each with its numbers, method and raw data in
  `docs/outreach/evidence/`, and the claims to avoid. Its new held-out measurement: on NOAA GHCN-Daily station CSVs, level 6 is 2.1x smaller
  than gzip -6; on NASA HTTP logs, level 9 is 1.8x smaller than gzip -6, while level 3 only ties zstd -3.
  Measured before any contact on five candidates' own public files (`docs/outreach/evidence/first-wave/`): NOAA
  GHCN-Daily 2024 (level 3 1.8x and level 6 2.9x smaller than gzip -6), Backblaze Drive Stats and Loghub BGL are
  strong; ESA Gaia ECSV and Wikimedia pageviews are weak and were demoted. Final first-wave messages for Loghub, GHCN-Daily and
  Backblaze are in `docs/outreach/drafts/` (not posted).
- **`docs/outreach/sample_report.py`**: runs Kolmo -3/-6/-9, zstd -3/-19 and xz -9 (and gzip -6) on a directory of
  sample files, one thread each, verifies every round trip byte for byte, and writes the per-file and total report
  with the projected yearly storage cost for a stated volume and $/GB-month. `--from-json` re-renders a report
  without measuring again; `--exclude` skips files; `--bzip2` adds bzip2 -9. Templates for the report
  (`sample-report-template.md`) and a published case study (`case-study-template.md`).

## 0.0.2 (2026-11-23)

The level model and a new command line (`docs/LEVELS.md`, owner decisions of 2026-11-22), decoder hardening, and
match finders that use several threads inside a block. **The frame format is unchanged** (container version 12):
0.0.1 reads 0.0.2 output and 0.0.2 reads 0.0.1 output. Levels 1, 3, 5, 7 and ultra write the same bytes as 0.0.1's
`speed`, `balanced`, `eco`, `hc` and `-x`; level 9 writes the same bytes as 0.0.1's `ratio` except where block sorting
now wins on a binary block (see Performance). **The command line breaks**: 0.0.1's options are refused with a hint.

### Levels and command line

- **Levels.** One scale from `-1` (fastest) to `-9` (max), `-3` (light) the default, and `-U` (ultra) outside it.
  Named anchors with letters: `-F --fastest` (1), `-L --light` (3), `-B --balanced` (5), `-C --compact` (7),
  `-X --max` (9), `-U --ultra`; `--level N|ultra`; the last level option wins. Levels 2, 4, 6 and 8 are new settings
  (the fast KLZH2 parse with minimal analysis, KLZH2 5 with hc's planning, KLZH2 8, block sorting for every block); the table will be retuned by
  measurement, never moved across the scale.
- **Library:** `kolmo_params_for_level(level, &params)` and `KOLMO_LEVEL_MIN/MAX/DEFAULT/ULTRA/FASTEST/LIGHT/
  BALANCED/COMPACT/MAX_RATIO`; a level outside 1..10 returns the new `KOLMO_ERR_PARAM` (-15). The command line and both
  bindings use this one table, so a level gives the same bytes everywhere.
- **Command line** (gzip/xz/zstd conventions): `kolmo FILE` writes `FILE.kolmo` and keeps `FILE` (`--rm` removes it);
  `kolmo -d FILE.kolmo` writes `FILE`; no FILE or `-` is standard input to standard output; several files in one run
  (processing continues after an error); `-c`, `-o FILE` (one input), `-k`, `-f` (an existing output is never
  overwritten without it), `-t` test, `-l` list, `-q`, `-v`, `-T`, `-M`; combined short options (`-dc`, `-9T4`),
  `--opt=value`, `--`. Compressed data is not written to (or read from) a terminal without `-f`. Every output is staged
  and published atomically with the input's permissions and mtime, and a failed run never touches an existing file;
  the output is never the input file. `-d` decodes concatenated frames in order (as zstd) and fails on trailing data.
  Exit status 0, 1 (error) or 2 (usage). Expert options: `--block-size`, `--analysis`, `--stream[=SEGMiB]`,
  `--range`, `--codec-level`, with `--target`, `--calib`, `--memlimit`, `--native-leaf`, `--typed-huf`, `--gpu` and
  `--x-tables` as before.
- **Archive subcommands renamed:** `kolmo a`, `x`, `l` are now `kolmo archive`, `extract`, `contents` (recognised only
  as the first argument; a file of that name is `kolmo ./NAME` or `kolmo -- NAME`). `--index`, `archive` take levels.
- **Removed** (each prints a one-line hint naming the replacement and exits with status 2): `-m MODE`, `-x`, the old
  `-l LEVEL`, `-B MiB`, `-Q`, `-n`, `-s`, `-S`, `-r`, `-D`, `-t DICT`, `-P`, `kolmo train`, `kolmo profile`,
  `kolmo a|x|l` and the two-positional `kolmo IN OUT` / `kolmo -d IN OUT`. The old analysis option `-q` now means
  `--quiet` and cannot be detected.
- **Bindings:** Python `compress(data, level=3, threads=0, memlimit=None, block=0, ...)` with `level` 1..9, a name or
  `"ultra"`; Rust `Level` (`Level::new(1..=9)`, `FASTEST`, `LIGHT`, `BALANCED`, `COMPACT`, `MAX`, `ULTRA`,
  `Default` = light) with `compress_limited`/`decompress_limited`. `mode` / `Mode` and the dictionary calls are
  removed. Both check the frame (`kolmo_check_frame`) before allocating the output, so a hostile header cannot ask for
  a huge allocation, and take an optional bound on the decoded size (Python `max_output_size`, Rust
  `decompress_limited(..., Some(bytes))`), advisable for untrusted input. Tests cross-check that the CLI, Python and Rust give the same bytes at every level.

Upgrading from 0.0.1:

| 0.0.1 | 0.0.2 |
|---|---|
| `-m speed` | `-1` / `-F` |
| `-m balanced` (default) | `-3` / `-L` (default) |
| `-m eco` | `-5` / `-B` |
| `-m hc` | `-7` / `-C` |
| `-m ratio` | `-9` / `-X` |
| `-m max -l 1` | `-8` |
| `-x` | `-U` |
| `-x -l 1`, `-x -l 2` | `-U --codec-level 1`, `-U --codec-level 2` |
| `-m rt` | `-1 --analysis full` |
| `-q` / `-Q` / `-n` (analysis) | `--analysis quick` / `minimal` / `none` |
| `-l N`, `-B MiB` | `--codec-level N`, `--block-size MiB` |
| `-s`, `-S N`, `-r OFF:LEN` | `--stream`, `--stream=N`, `--range OFF:LEN` |
| `kolmo in out` | `kolmo in -o out` |
| `kolmo -d in out` | `kolmo -d in -o out` |
| `kolmo a`, `kolmo x`, `kolmo l` | `kolmo archive`, `kolmo extract`, `kolmo contents` |
| Python `mode="speed"` / `"balanced"` / `"ratio"` | `level=1` / `3` / `9` |
| Rust `Mode::SPEED` / `BALANCED` / `RATIO` | `Level::FASTEST` / `LIGHT` / `MAX` |

### Decoder hardening and library

From five independent reviews of 0.0.1 (memory safety, denial of service, API). No valid frame decodes differently.

- **Memory safety:** query/index threads clamped to 64 (a stack array overflowed); table v1 row counts bounded before
  allocation; KLZMA rejects a wrapped repeat distance and checks its end bound at every symbol; QLFC rejects ranks
  past its MTF table; khuf uses size_t stream offsets and bounds stream lengths; the log decoder bounds its column
  count; the Y4M header parse stays inside the header line.
- **Denial of service:** CM, GR6 and kimg stop decoding 8 bytes past the end of their input (a forged 6 KB frame cost
  17 s of CPU); graph leaves are bounded together like one stream (a forged block reserved 329 MiB, now 13 MiB); IDX1
  block flags must chain; table formula checks are capped.
- **Frames:** `kolmo_original_size` and `kolmo_check_frame` check the header and index (CRCs, block sizes) before
  any allocation (`kolmo_check_frame` takes an optional bound on the decoded size); a forged header's size claim is no longer
  returned. The decoders take exactly one frame: trailing bytes other than container extensions are
  `KOLMO_ERR_CORRUPT` (concatenations used to be truncated silently). The new `kolmo_frame_size` walks concatenated
  frames. New errors: `KOLMO_ERR_PARAM` (-15) for an out-of-range mode, level or transforms value, `KOLMO_ERR_RANGE`
  for a range read past the end; stream read/write failures are `KOLMO_ERR_IO`.
- **Threads:** after a threaded call, a forked child no longer hangs (`pthread_atfork` resets the worker pool and the
  memory governor). `kolmo_release_buffers` frees the per-thread buffers of the caller and the idle workers.
- **Tests:** a frozen corpus of 84 version-12 frames decoded in `make check`; hardening tests under ASan/UBSan, which
  now also instrument the native coders; fuzzing with version-12 seeds, a native-coder target and timed campaigns in CI.

### Performance

- **Threads inside a block:** the match finders of levels 4-9 (KLZH2's binary tree, KLZMA's binary tree and hash chain)
  split their work by hash bucket across threads, with output identical at any thread count. On 10 cores (Apple M5,
  21 held-out files): level 5 19.1 -> 30.5 MiB/s, level 7 6.7 -> 13.0, level 8 22.6 -> 32.7, level 9 11.8 -> 22.0.
  Compress memory at 10 threads rises by up to about 60 MB. One-thread speed and all decoders are unchanged.
- **Level 9:** block sorting is now tried on every binary block LZMA2 codes (it was tried only where LZMA2 reached 35%
  or less), and the full LZMA2 pass is skipped when a slice already shows block sorting ahead. On the 21 held-out files
  level 9 is 2.2% smaller and compresses 1.8x faster at one thread; only two raw videos change.
- **khuf:** the four-stream Huffman encoder codes its streams interleaved and in place (same bytes).

### Documentation

- Package READMEs (PyPI, crates.io) rewritten for the Kolmo-native line; `zstd` removed from the PyPI keywords.
- README: results re-stated for 0.0.x (21 held-out files, Apple M5, one thread; the 1.x tables are in
  `benchmark/BENCHMARKS.md`, marked as 1.x); build, install, status and layout sections corrected; a tested recipe to
  convert 1.x files.
- SPEC: the decode working set listed per native codec. Design notes written before 0.0.1 carry a banner mapping the
  old coder names to the native ones.
- New CI check, `tests/check_release_docs.py`: release-facing files must not describe removed libraries, switches or
  1.x versions as current, and every version label must match `VERSION`.

## 0.0.1 (2026-11-22)

First release of the renumbered, Kolmo-native line; supersedes 1.0.x. Same code and output as 0.0.1-rc1 below, plus:

- `kolmo -V` / `kolmo --version` prints the release and the container version.
- Homebrew formula: `version_scheme 1`, so `brew upgrade` moves 1.0.1 installs to 0.0.1.

## 0.0.1-rc1 (first release candidate of the renumbered, Kolmo-native line; branch `review/rc4-native-J62kQD`; not tagged)

Renumbered: the 1.x line (1.0.0 and 1.0.1 on PyPI, crates.io and Homebrew) used library codecs. 0.0.1 is the first line built only from Kolmo's own codecs, with a new frame format (container version 12) that does not read 1.x files.

- **No third-party codec library:** zstd, Brotli, LZ4, liblzma and xxHash are removed from the code, the build, both
  bindings and the tree (`vendor/`, `bindings/*/native/vendor`). Kolmo's own coders replace them: KLZ (speed),
  KLZH2 (balanced level 3, eco level 7, hc level 9), KLZMA (ratio's LZ coder and the -x trials), khuf (Huffman
  leaves), `kolmo_khash64` (every checksum and hash).
- **Format: container version 12.** Every frame is version 12; the decoder reads only version 12 and refuses
  versions 1-11 with the new `KOLMO_ERR_LEGACY` (-13). **Files written by earlier Kolmo versions cannot be read.**
  Codec ids 1-4, 6, 13 and 22 are retired.
- **Removed features:** dictionaries (`-D`, `-t`, `kolmo_train_dict`, `kolmo_*_dict` with a dictionary) and trained
  profiles (`kolmo train`, `kolmo profile`, `-P`, the `kolmo_*profile*` calls, CZC1 frames). The calls remain and
  return the new `KOLMO_ERR_UNSUPPORTED` (-14).
- **Planner:** the size probes use KLZH2 (level 1; level 3 where zstd -3 was used) instead of zstd and LZ4; the
  thresholds were not retuned. The zstd wide-window and hc 128 MiB-window paths are gone.

## 1.2.0-rc4 (release candidate; not tagged)

Built from C2 (`review/c2-integration-J62kQD`, 25bedda8) plus owner decisions A6 and A8 of the RC3 review (2026-11-21).

- **Format:** container v11 is written only when a native codec id is actually emitted. Plain frames written with KOLMO_NATIVE set are again readable by 1.1.0 and rc2 (finding 6).
- **New `-x` generation (W4 cm):** CM model nibble 9, with explicit refusal of reserved nibbles (SPEC.md). About 2× faster encode and decode, peak memory about 226 MiB instead of 3 GiB, output about 0.3% larger. Older decoders refuse these frames cleanly.
- **New block codec 31, kimg (lossless 8-bit images, stream v2):** used by ratio and ultra. About 14% smaller than rc3 on images, within about 3% of JPEG XL lossless (-e7). Image decode is about 0.7× of rc3's. Decoders before rc4 refuse kimg frames cleanly.
- **Encoder tuning (W4 docs):** balanced uses an 8 MiB window; hc text uses level 19 with a 128 MiB window; table prefetch. Default output bytes change for balanced and hc. The asynchronous decode writer is not included, so -T1 stays single-threaded.
- **Eco:** text block sorting (BWT) is off by default (KOLMO_ECO_TEXT_BWT=0, owner decision A6), so eco keeps its fast text decode. On the test corpus, eco text output is byte-identical to rc3 again.
- **Memory:** brotli encoder buffers of 1 MiB and above are mmapped, cutting eco encode peak from about 1.08 GB to about 160–230 MiB with identical bytes.

## Unreleased (rc3 wave 3, decmap lane: `claude/rc3w3-decmap-20261118`)

Decode maps: prebuilt decoder tables stored in the frame were measured and rejected (Huffman tables cost 4-8 KiB per
block for at most 8% of decode; more inverse-BWT sample points stay inside the noise; GR6+ and CM searches are under
5% of their decoders). Three decoder-only changes are kept. No format change, no frame changes. Measurements in
`benchmark/rc3w3/decmap/RESULTS.md`.

### Changed
- **x86 AVX2 word-transform decoder** (`src/arch/x86_64/word_avx2.c`, chosen by CPUID; the counterpart of the NEON
  kernel): text `eco`/`hc` decode +14.8% (1 thread) / +12.1% (4 threads), JSON +13.7% / +12.1% on the VM.
- **khuf (codec 27) builds one decode table instead of two**, with bit reversal from a constant table: khuf decode
  +7.6% to +8.9% on Silesia; the fixed cost of a 4 KiB block drops by 20%.
- **KLZH (codec 29) checks its codes in one pass and refills the bit buffer only when needed**: decode +10% to +17%.
  With `KOLMO_NATIVE=all`, `balanced`/`eco`/`hc` frames decode +16.3% (1 thread) / +14.2% (4 threads) faster.
## Unreleased (rc3 wave 3, phrase lane: `claude/rc3w3-phrase-20261118`)

Research only: no change to the library, the format or any frame. Measurements in `benchmark/rc3w3/phrase/RESULTS.md`.

### Research
- **Multi-item decisions (one coded decision for a whole phrase) measured and not adopted.** A deterministic per-file
  phrase dictionary (Re-Pair-style pair merging over word tokens) was tried in three ways: phrases substituted by
  codes before context mixing; phrase ids as extra CM contexts with the dictionary sent; adaptive phrase contexts
  learnt by the decoder too. A one-flag-per-row decision was tried in GR6+. Against `-x` no group gains the 0.5%
  required: JSON −0.38% (one catalogue file −14%), logs −0.09%, prose, XML and tables 0% (substitution is +0.9% to
  +140% there). The adaptive context gives −0.14% to −0.39% on 1–10 MB of prose and −0.02% on enwik8 100 MB. The GR6+
  row flag gives −0.07% to +0.29%. Study tools in `benchmark/rc3w3/phrase/` (`phr`, `g6census`, `bench.py`).
- Found on the way: codec 7's word hash applies the ASCII case fold to bytes ≥ 128, merging UTF-8 bytes. Folding
  ASCII only makes a Japanese JSON file 4.3% smaller. Recorded as a candidate for the CM owner, not changed (it would
  change `-x` frames).

## Unreleased (wave 4, BWT lane: `claude/w4-bwt-20261118`)

Block-sorting pipeline of `ratio` (codec 18) and codec 5. **No format change:** every frame is byte-identical to rc3.
Measurements: `benchmark/w4/bwt/RESULTS.md`.

### Changed
- **Huge pages for the suffix array and the inverse BWT's index array** (arrays of 4 MiB or more, Linux
  `MADV_HUGEPAGE`; `KOLMO_NO_HUGEPAGE=1` turns it off). enwik8 inverse BWT +33% on 1 thread and +40% on 4; suffix
  sort about +15% on 1 thread.
- **Codec 18 works in 4n instead of 5n+.** LZP and the BWT run in the caller's output slot, QLFC codes into the freed
  suffix array, and the decoder inverts in place in its output. enwik8 `ratio` compress peak RSS 664 → 600 MiB;
  enwik9 1857 → 1740 MiB (1 thread) and 3888 → 3546 MiB (4 threads), decompress 788 → 666 MiB (1 thread).
- **Faster LZP encoder** (four positions per 8-byte load), with output identical to the previous loop: 17/96 on
  enwik8 253 → 357+ MB/s, on dickens 216 → 580+ MB/s.
- `ratio` no longer runs the word transform on text blocks whose codec discards it (10% of `ratio`'s encode time on
  dickens; same frames).
- Result: `ratio` on 1 thread, enwik8 compress 10.1 → 11.0 MB/s, enwik9 9.1 → 12.1 MB/s, dickens 10.4 → 11.5 MB/s;
  on 4 threads, enwik8 16.6 → 19.2 MB/s and decode 47 → 61 MB/s.
## Unreleased (wave 4, CM lane: `claude/w4-cm-20261118`)

`-x` context mixing rebuilt for speed and memory: codec 7's **model 4** (`benchmark/w4/cm/RESULTS.md`). Format 2,
container version 11; frames of earlier models still decode. `-x` frames change (codec 7, codec 25 parts, `-x -l 2`
graph leaves); every other mode is byte-identical.

### Added
- **Codec 7 model 4 (stream model nibble 9).** Model 3's contexts restricted to a mask carried in the stream (17 for
  text, logs, CSV and JSON, 15 for other data, chosen by backward elimination on 1 MB samples); 16-byte nibble buckets
  of 15 one-byte bit-history states, four per 64-byte line behind a 4-byte check word (one cache line per context and
  nibble, a quarter of model 3's memory per bucket); two inputs per context (state map by state and bit position, and
  the state's run); a 16-bit mixer (`kolmo_cm_dot16`/`kolmo_cm_train16`: C reference, SSE4.1, AVX2; byte-identical,
  `tests/test_kernels.c`); mixer and APM rows set when first used; tables of any size (`n / 32` lines per context up
  to 48 MiB, `n / 64` to 128 MiB, `n / 128` beyond); a match table that follows the stream and a match chain of the last
  2^24 positions; its own shared priors (`cm_prior4`). Format in `SPEC.md`, *Model 4*. VM, one thread, against zpaq
  -m5 (full files): Silesia (its 12 files) -7.1%, structured -55%, numeric -22%, text -4.7% (xml -10.6%, reymont -8.6%, enwik8 -5.0%, webster -4.1%, dickens -0.7%), logs -14.0%,
  CSV -46% and -60%, x-ray -2.9%, mr -11.0%, sao -45.6%, nci -15.6%, ooffice -5.0%, samba -3.8%, osdb -1.6%, mozilla
  +1.2%; compression 0.98-3.3x and decompression 0.97-9.8x zpaq's speed; peak memory 0.48-1.58x zpaq's (was 5-7 GB on
  every file of 4 MB or more).
- `tests/test_cm4.c` (`make check-cm4`, in `check-rc`): model-4 round trips, the same stream at every kernel level,
  the declared decode working set, damaged headers and streams under AddressSanitizer.
- `benchmark/w4/cm/`: `cmx` (codes one file with one model, times both ways), `cmprior4` (trains the priors),
  `summarize.py`.

### Changed
- **`-x` writes model 4** for codec 7 streams and codec-25 parts (level 1 keeps model 1). Model 4 is not raced (the
  race gained it 0.05-0.15% for twice the encode time of a 1 MB stream at one thread); it takes one preset.
- **The planner's `-x` transform check codes 256 KiB samples with model 4** (was 1 MiB with model 2): the same
  decision on every file measured, a third of the time on 1 MB files; a transform that does not apply to the sample
  leaves the block plain (a 1 MB log slice was 9% larger when it kept the transform untested).
- Context mixing, every model: the match model compares 8 bytes at a time and prefetches its hash slot one bit
  ahead; model 4 hashes only the contexts it uses. Models 1-3 write the same bytes as before.

## Unreleased (rc3 wave 2, regress lane: `claude/rc3w2-regress-20261117`)

Fixes for the regressions of rc3 against rc2 measured on the Apple M5 (`benchmark/rc3/mac/RESULTS.md`). Measurements
in `benchmark/rc3w2/regress/RESULTS.md`. No format change: every frame written here was already valid rc3 output.
Frames change only in `balanced`, on files whose graph leaves take codecs 21-23.

### Changed
- **`balanced` tries the format-2 graph leaves (codecs 21-23) only where a cheap estimate says they can win.** Trying
  them on every leaf made `balanced` 7-10x slower than rc2 on DEC64 float arrays and wide CSVs (and 2-6x on small
  integer files). Now: the Huffman-then-zstd leaf on leaves up to 192 KiB, and on larger leaves only where zstd -3
  reaches less than 30% of the order-0 entropy (above 1.5% of the raw size); its zstd pass is probed at level 1 and
  runs at level 5 (was 19) only when the probe already wins; the zero-run leaf on leaves at most 1/8 non-zero (was
  1/2); inside per-plane and zero-run leaves, Huffman is skipped when the block codec is already below Huffman's
  bound. `eco`, `hc` and above keep the full trials. VM, 1 thread: OWID energy (NPY, pickle) 9.3-9.7x -> 1.3-1.5x
  rc2's compress time, keeping 67% of the format-2 gain (-3.6% instead of -5.4% vs rc2); wide CSV 7.0x -> 1.15x,
  keeping 78% (-3.5% instead of -4.5%); the small integer files keep all of it (year -34%, timestamps -24%,
  population -2.6%) at rc2's speed within a few milliseconds. `balanced` frames of such files change.
- **GR6+ (codec 26, `-x`) is tried only on tables:** at least 90% of the first 256 lines with the same number of
  fields, 3 to 100. Prose, logs and JSON (never chosen; +3% to +11% `-x` time) and wider tables (+126% on a 130-column
  CSV) skip it. The formula search stops after 2^29 rows scored (a count, not a time: same output everywhere); the
  files where GR6+ wins need at most 0.34 G. `-x` frames are unchanged on every file measured; energy_test.csv
  compresses 1.8x faster, dickens 11% faster.
- **GR6+'s formula search runs on the block's spare threads**: target columns in parallel, merged in order (the
  work cap replayed in order), so the formulas and the frame are the same for every thread count. `-x -T 4` on the
  OWID CO2 tables 1.4-2.9 s faster.
- **Video (codec 20) codes and decodes its frames on all threads**, with the SIMD strip kernels: the encoder's
  prediction runs frames in parallel, the decoder rebuilds frames as a wavefront (each frame one strip behind the
  previous). Same bytes for every thread count and ISA.
- `ratio` keeps adaptive QLFC (owner's decision). Static QLFC where adaptive gains under 1% was measured (decode
  1.35-1.9x faster on the three files it applies to, but two thirds of their adaptive gain given back and +1% to +33%
  compress time on every file) and left off; `KOLMO_BWT_STATIC_PCT=1` turns it on. `ratio` frames are unchanged.
- The zero-run split skips zero words 8 bytes at a time (same bytes).
## Unreleased (rc3, memdyn lane: `claude/rc3w2-memdyn-20261117`)

The memory model of `docs/MEMORY-MODEL.md`, dynamic as the owner approved it: **available memory changes speed and
peak memory, never the output bytes.** Every frame changes in its header (byte 11 and the CRC); `-x` frames also change
in their payloads (scaled tables). Measurements: `benchmark/rc3w2/memdyn/RESULTS.md`.

### Added
- **The frame declares its decode working set** (header byte 11, `memd`: 2^(v/8) MiB, rounded up; `SPEC.md`,
  *Decode working set*). Decoders check it before allocating anything: the index against it, it against the memory
  limit, every block and every context-mixing model against it. Frames written before rc3 (byte 11 = 0) are held to
  the limit instead. **The 8 GiB stream case of fuzzing campaign 2 is refused without any limit**: the stream decoder
  checks each frame whole before reserving output and decodes it in windows of whole blocks; stored blocks must be
  exactly their size.
- **One memory limit for encoding and decoding**: `-M SIZE` / `--memlimit SIZE` (`512M`, `8G`, `50%`, `auto`, `max`),
  `KOLMO_MEMLIMIT`; API `kolmo_params.mem_limit`, `kolmo_decode_limits.max_memory`, `kolmo_set_memlimit`,
  `kolmo_mem_parse`, `kolmo_mem_floor`, `kolmo_mem_auto`, `kolmo_decode_memory`, `kolmo_check_frame`, error
  `KOLMO_ERR_MEMORY` (-12). auto = 50% of physical memory or of the cgroup's limit. A frame that needs more stops with
  `needs X to decode (limit Y); run with --memlimit NG or --memlimit max`. An explicit limit below the mode's floor
  (speed and balanced 64 MiB, eco and hc 256 MiB, ratio 1 GiB, -x 256 MiB) is refused. An explicit limit is a format
  decision: ratio and -x use smaller blocks and -x smaller tables so the output decodes within it; auto and the free
  memory of the moment never are.
- **The memory governor** (`src/core/memory.c`): budget = min(limit, available memory + what Kolmo holds), re-read at
  most every 100 ms (Linux `MemAvailable`, cgroup v2 and v1, PSI; macOS `host_statistics64` and the memory-pressure
  source), lowered at once on pressure and raised after 1 s of calm. Block jobs of the encoder and the decoder reserve
  their working set and wait when it does not fit (one always runs); concurrent `-x` trials, codec-25 parts and the
  planner's second sample start only when their reservation fits, otherwise they run afterwards with the same result.
  `KOLMO_MEM_FORCE_BUDGET` forces the budget (tests); `benchmark/determinism/check.py --budgets` checks that frames are
  identical under 64 MiB, 512 MiB, 4 GiB and unlimited.
- `make check-memdyn` (in `check-rc`): declaration coding, hysteresis and pressure, a budget lowered mid-run (jobs fall
  to one and recover, same frame), forced budgets in every mode, forged frames refused unallocated, explicit caps and
  floors.

### Changed
- **`-x` model tables are sized to the block by default** (`--x-tables=scaled`: one bucket per 4 input bytes, 2^16 to
  2^21 per model; was opt-in). `--x-tables=full` (`kolmo_set_x_tables(0)`) restores rc2's sizing (2^22). Decoding a
  10 MB file with `-x` needs about 2.5 GiB instead of 5.4 GiB, at +0.25% on dickens and +0.8% on enwik8 against full
  tables. The first rule (tables within 16× the stream, ~200 MiB) cost +1.7% to +5.1% on 1–10 MB text (+2.6% on the
  text group, +2.4% on Silesia) and was replaced.
- The context-mixing coders' private memory budget (60% of RAM in `cm.c`) is replaced by the governor.
- Bindings: `kolmo_params` gained `mem_limit` (Python `_Params`, Rust `Params`); `native/src` resynced.
## Unreleased (rc3 wave 2, router lane: `claude/rc3w2-router-20261117`)

### Changed
- **`-x` tries its alternatives where they can win.** Every block is now also coded by block sorting (binary blocks
  too; beside context mixing when the block has a spare thread), and LZMA2 is coded in full when a 1 MiB slice comes
  within 25% of context mixing's rate (it had to be 3% below, and slices code worse than whole blocks). The smallest
  coding is kept, so frames change only where an alternative is smaller: on 56 public files (25 input types) two
  changed, Silesia osdb −0.97% (now block sorting, which also decodes 50× faster) and OWID energy CSV −0.98% (table +
  LZMA2); `-x` is no longer larger than `-m ratio` on any of them. Determinism set: `stamps.i64` at `-x` and `-x -l 2`
  (28,524 → 28,410 bytes, version 3 → 11). `check-cmpar`'s codec-25 halves case uses a new
  input, since block sorting now wins on the old one. Compression at one thread takes up to 6% longer (about 2% on text), at four threads no measurable change (`benchmark/rc3/router/RESULTS.md`).

### Fixed
- **`kolmo calibrate` wrote tables it could not read back** when a point measured under 0.05 MB/s (`-x` on a small
  corpus on a loaded machine): rates were printed with one decimal, so they read as 0.0, which the table parser
  refuses. Rates under 0.1 MB/s now keep four decimals (at least 0.0001). Seen as an intermittent `check-profile`
  failure under `make -j4 check-rc`.

### Added
- `docs/ROUTING-MAP.md`: every input type (tables, JSON, logs, prose, code, markup, arrays, weights, images, audio,
  video, FASTQ/FASTA, executables, archives, compressed data) × every level: detection signal, transform and codec,
  measured ratio and speed against the leaders, and the gaps. `docs/ROUTING-PLAN.md`: what to build next, in order,
  with expected gains (colour transform for RGB images first: −30% residual entropy, estimated).
- `benchmark/rc3/router/`: the corpus builder, the matrix runner (every level, general tools, FLAC, FFV1, JPEG XL,
  JPEG-LS), the frame route reader, and the evaluation of the 6-bit study's GR6-L3 (`lzp` phrases and level race; not
  ported: no `-x` output would change).
## Unreleased (rc3 wave 2, meta lane: `claude/rc3w2-meta-20261117`)

Structure read from the input's own headers (`docs/METADATA.md`, `benchmark/rc3w2/meta/RESULTS.md`). Decisions use
the bytes only, never a file name. Frames of other inputs are unchanged (determinism check: 122 frames identical).

### Added
- **Image headers** (binary PGM/PPM, PAM, BMP, uncompressed TIFF, as NPY before): the IMG8 node takes the width,
  channels and pixel offset from the header instead of a lag search, and such an image is never taken for text.
  −9% to −18% at `balanced`, −11% to −30% at `hc` on photographs with uncommon widths or misdetected rows.
- **Executables** (ELF, Mach-O thin and universal, PE): code sections and data are planned apart (x86 ELF −0.3% to
  −5.4%); ARM64 code takes the new **ARM64 branch filter** (BL and ADRP made position-absolute; plan type 11,
  tflag 14, container version 11): −4.9% to −7.7% `balanced`, −6.8% to −8.8% `hc`, −6.8% to −9.5% `max`.
- **AIFF** 16-bit (and AIFF-C `NONE`/`twos`): coded by the audio codec (19) like WAV, samples byte-swapped (codec 19
  plan prefix `0, 1`, version 11): −17% to −45%.
- **Archives**: tar members of 64 KiB or more with a known header get their own plan and are cut by their own format
  (mixed tar −3.6% to −4.5%); zip / NPZ stored members are planned apart, so NPY headers give dtype and shape (mixed
  NPZ −20% to −24%).
- **Packed content** (gzip, xz, zstd, bzip2, LZ4, 7z, RAR, PNG, JPEG, WebP, JPEG XL, MP4/HEIF/AVIF, FLAC, Ogg, MP3,
  Matroska, deflated zip members): no analysis, and blocks a probe finds incompressible are stored without running
  the coder: `hc` 16-46× and `max` 50-140× faster to compress on such files, same size.
- **safetensors / GGUF**: the header and each run of one tensor type are planned apart (`hc` 11.1 s → 1.0 s on a
  checkpoint mixing fp16 and uint8 tensors; sizes within 0.05%, one-dtype files unchanged).
- `make check-meta`: every parser on 3000 mutations of 18 synthetic files under ASan/UBSan, ARM64 filter bijection,
  frame round trips (part of `check-rc`).

### Changed
- `src/transforms/tar.c` moved into `src/plan/meta.c` (tar segmentation is one of the header readers).
## Unreleased (rc3 wave 2, twopass lane: `claude/rc3w2-twopass-20261117`)

Reading the whole file first: what pays and what does not (`docs/TWOPASS.md`).

### Added
- **Content segments** (balanced, eco, hc, ratio): a file that holds several kinds of data (prose, a CSV export, an
  executable, an array of doubles) gets one plan per homogeneous run of 1 MiB or more, as tar members already did.
  4.2–13.3% smaller on such files; files of one kind are unchanged (identical frames). No format change.
- **Per-stream learning settings and a shared prior for context mixing** (`-x`; format 2, container version 11):
  four presets, each starting from mixer weights pre-trained once and compiled in, are raced on the first 256 KiB of
  each CM stream up to 16 MiB and the smallest is kept (longer streams take the prior alone). 1.6–5.4% smaller at
  100 KB, 0.1–2.2% at 1 MB, 0.1–0.8% at 10 MB; decoding costs the same; encoding 100 KB–1 MB files is 2–4× slower at
  1 thread, 1.1–1.4× at 4.

### Fixed
- `-x` on numeric arrays: the plain context-mixing trial of a graph block was gated by a block-sorting slice that
  missed the cases where it wins; 10 MB of float64 values were 33.6% larger than needed (and larger than `ratio`).

## Unreleased (rc3, features-a lane: `claude/rc3-features-a-20261116`)

### Added
- **Trained profiles: `kolmo train`, `kolmo -P`.** A versioned, checksummed profile file (`KPF1`, `SPEC.md`) holds the
  setting, pinned plans per kind of file, a zstd dictionary and a raw dictionary (Brotli, LZ4), and reserves a section
  for context-mixing priors. Frames written with a profile carry its id (container version 11, header flag bit 2);
  one-block frames up to 1 MiB use a compact form (`CZC1`, 14–21 bytes of header), and their zstd leaves up to
  64 KiB are raw zstd blocks. Training measures on a held-out fifth of the samples to choose the dictionary trainer
  (zstd's fastCover or COVER), the largest leaf that takes the dictionary and, with `--target`, the setting. API:
  `kolmo_profile_train`, `kolmo_profile_load`, `kolmo_compress_profile`, `kolmo_decompress_profile`,
  `kolmo_frame_profile_id`; error `KOLMO_ERR_PROFILE`.
- **`--target`** (`size`, `decode>=R`, `encode>=R`, `cost:<formula>`, `cost:cloud[=months]`, `cost:link=R`): the
  setting of each 16 MiB chunk is chosen by trial compression and a calibrated speed table; chunk frames are joined
  into one ordinary frame. **`kolmo calibrate`** measures the table on this machine. API: `kolmo_target_parse`,
  `kolmo_compress_target`, `kolmo_calibrate`; error `KOLMO_ERR_TARGET`.

## Unreleased (on 1.2.0-rc2: branches `claude/kfam-fastq-20261116`, `claude/kbin-20261116`, `claude/simd-dispatch-20261116`)

The SIMD and build changes below change no output and no format (measurements in `benchmark/rc2/SIMD-ASM.md`). The
FASTQ family blocks add container version 10 for `-x` frames of FASTQ input only.

### Changed
- **x86-64 runtime ISA dispatch.** Release builds and wheels compile for baseline x86-64, which compiled out the AVX2
  decimal formatter (table decode), the SSE4.2 CRC32C and xxHash's AVX2 kernel. These are now chosen by CPUID at
  first use: numeric CSV decode (`-m balanced` = zstd 3 + table transform) is 19–23% faster in a generic build.
  `-DKOLMO_NO_DISPATCH` restores compile-time selection.
- **Integer inverse for 32-bit arrays** (all modes' integer graph, order 1/2, factor 1): SSE2 (baseline) and AVX2
  (dispatched) prefix-sum loops. `-m balanced` decode of an int32 array is 18% faster. Same bytes.
- **No floating-point contraction in any codec.** `-ffp-contract=off` now applies to every C/C++ file, including the
  vendored codecs and the rc2 research codecs, in the Makefile, the Python build and the Rust build. With `-mfma`,
  `-march=native` or on arm64, the Brotli encoder (`-m eco` = Brotli 8) no longer uses FMA in its cost model.
  Generic x86-64 machine code is unchanged.
- **Rust crate builds for the target's baseline ISA** (was `-march=native`); `KOLMO_NATIVE=1` opts back in.
  `bindings/*/native/` carry the dispatch code.

### Fixed
- **JSON lines and logs with fixed-width 17- or 18-digit numbers did not decode** (`balanced`, `eco`, `hc`, `ratio`; since
  after 1.0.1, in rc2). The decoder's fast path wrote the high part of such a run with an 8-digit formatter; the block
  checksum rejected the result (no silent corruption). Decoder-only fix; output of the encoder is unchanged, so files
  written by rc2 decode correctly now. Regression test for widths 9 to 19 in `tests/kolmotest.c`.
- **Tables of short numbers keep the table transform (container version 11).** Two faults turned it off on long-form
  tables such as daily counts per country (`Date,Country,Confirmed,Recovered,Deaths`, 5.5 MB). (1) The transformed
  table is a few percent larger than the CSV before coding, and a transform output above block + 16 KiB was refused, so
  every block of about 400 KiB or more was stored untransformed; table blocks may now use block + 1/8 + 16 KiB, and
  only files that need it are version 11. (2) The group (entity) column was taken only if some sampled row differed from
  the row above it, which long groups rarely show; it now only has to take more than one value across the sample.
  countries-aggregated.csv: `balanced` 4.16× → 15.94×, `ratio` 5.18× → 17.85×, `-x` 15.68× → 18.87× (xz -9e 8.42×).
  Ported from a separate session's fix on `main` (branch `claude/nice-faraday-7c4fjq`).
- `kfam` (rc2 research codec): `make kfam-check` failed with LeakSanitizer reports (the command line never freed its
  buffers). A damaged frame could make the decoder decode zeros from an exhausted stream up to the stream's claimed
  length. The family decoder (`src/kfam.inc`, also used for codec-16 blocks in `kolmo`) now reports a stream corrupt
  once it has read 8 bytes past its end; a valid stream never reads past its end. Damaged-frame test added to
  `kfam-check`.

### Added
- **GR6+ blocks at `-x`** (block codec 26, container version 11). In `ultra` (levels 0 and 2) a text block of at
  least 64 lines is also coded by GR6+: fields as one decision each (same as the line above, column and graph
  move-to-front ranks, column dictionary, numbers as residuals from the best of four column predictors including a
  derived-column formula, new text with a prefix shared with a reference field), values as 6-bit units, an integer
  context-mixing model and the CM arithmetic coder. Formula discovery adds running totals `lag(t) + a`, copies and
  products `a * b / 10^k` to the ratio and growth formulas, scored on near hits. The block keeps GR6+ only when it is
  smaller than context mixing, LZMA2 and BWT, so no file grows. Apple M5, one thread, against rc3 `-x`: covid
  countries-aggregated 18.87× → 19.48×, owid_test 12.23× → 12.70×, OWID CO2 12.84× → 12.93×, and those decode 5–11×
  faster; energy, wide table, loghub, dickens and api.json unchanged. Compression costs 3–30% more on text, and
  126% more on a 130-column table where GR6+ is tried and loses (formula search). Frames with a codec 26 block are
  version 11; every other mode and `-x -l 1` keep their bytes. From branch `claude/dazzling-maxwell-p8y4u0` (commit
  `12f0c0e`, where it was codec 15 / version 9); code `src/codecs/gr6.c`, format `SPEC.md` *GR6+ blocks*,
  measurements `benchmark/rc3/gr6/RESULTS.md`.
- **FASTQ family blocks at `-x`** (block codec 16, container version 10): at `ultra` levels 0 and 2, a block that
  is complete FASTQ text is also coded by the family coder (`src/kfam.inc`: layout, names, bases, base exceptions
  and qualities, each with a model of its own, cut into chunks coded in parallel), and that coding is kept when it
  is smaller. On three runs (SRR835775, SRR2584863, SRR1770413) it is 16.6 MB against 22.2 MB for `-x` before.
  Only such frames are version 10, so readers up to 1.2.0-rc2 refuse them at the header ("corrupt or unsupported
  input"); every other mode, `-x -l 1`, and every input that is not FASTQ keep their bytes (35 bench files compared
  at `-m balanced`, `-m hc`, `-m ratio` and `-x -l 1`). `make check-fqfam` (part of `check-rc`).
- `build/kfam`: new quality model (fqzcomp-style contexts, two mixers, a second-layer mixer, two APMs), new base
  model (orders 6 and 12 with forward, reverse-complement and local match models), faster-adapting name model,
  chunked jobs; frame `KFM2`. Results in `src/experimental/KFAM.md`.
- `make check-dispatch` (part of `check-rc`): CRC32C and XXH3 against scalar references.

## 1.2.0-rc2 (2026-11-15) — release candidate, not tagged, not published

1.2.0-rc1 plus the improvements that no branch carried yet and the research codecs, as opt-in tools.
No default output changes; no format change.

### Changed
- **Faster encoding of integer arrays** (default modes): the integer node's predictor choice evaluates its three
  orders in one sweep and its residual pass skips the division when the common factor is 1 (research P2-E2,
  P2-E9, P2-E30 on PR #7). Same bytes as rc1 (5,181 frame pairs compared with a control build). In memory on one
  thread at `-m balanced`: 1.18x to 2.20x faster compression on integer arrays; other data unchanged.
  `-DKOLMO_FORCE_GENERIC_INT_FWD` builds the old path as a control.
- **`--typed-huf`, 16-bit WAV**: clips with long repeats (a near-free repetition score of at least 0.03) get
  zstd-3 leaves on the residual instead of per-plane Huffman (research P2-E30). rc1 decodes the output.
  ESC-50, 40 clips: 3.1% smaller in total, no clip larger.

### Added (experimental, standalone, `make experimental-check`)
- KRC1, KBC1 and KBX3 research codecs (Codex), KRC1's threaded encode and decode, and its Metal GPU path with
  CPU fallback (`build/krc-auto`).
- `build/kolmo-fastq`: the four-line FASTQ prototype (Codex, 7 November) with a command line of its own.
- `build/kvid`: a lossless video front end prototype for 8-bit y4m (temporal and intra prediction per strip,
  residuals coded by the Kolmo library).
- `build/kfam`: a family-stream coder (FASTQ, CSV, or one stream) with small dedicated models per family and its
  own binary arithmetic coder; streams code in parallel.
None of these is used by `kolmo`, and none writes a Kolmo frame.

### Licence hygiene
- The context-mixing coder's squash table, its inverse and the arithmetic coder's renormalisation, which followed
  lpaq1 (GPL), are rewritten from their mathematical definitions. The bitstream is unchanged: 246 frames
  byte-identical over `-x`, `-x -l 1` and `-x -l 2`, both directions of cross-decoding checked.

## 1.2.0-rc1 (2026-11-14) — release candidate, not tagged, not published

One build that carries the best of the two integration branches: `claude/integration-20261113` (the base) and
`integration/best-features-rc-20261113` (PR #10). What came from where, what was left out and why:
`integration/rc1/FEATURES.json`; what was verified: `integration/rc1/STATUS.md`.

### Merged since 1.1.0
- **Planner record-ownership fix** (PR #6).
- **DEC64** (graph node 7): binary64 values that are short decimals are stored as decimal digits and exponents;
  dictionary columns; a typed-first order in the balanced planner (branch `claude/dec64`).
- **`ultra`: image model (block codec 17) and CM model 3** for text (branch `claude/dec64`).
- **Native plane-context leaf**, on request: `--native-leaf` / `KOLMO_T_NATIVE_LEAF` (PR #9; container version 9
  only when such a leaf is written).
- **`ultra` level 2**, on request: `-x -l 2`, context mixing on graph leaves (PR #8).
- **Fast integer inverse** in the decoder, checked against the generic inverse (144 of 144 cases); no format change.
- **Typed Huffman route**, on request: `--typed-huf` / `KOLMO_T_TYPED_HUF` (PR #10); a speed option.

### From the comparison with PR #10
- A compile-time control build for the fast inverse, `-DKOLMO_FORCE_GENERIC_INT_INV`, and the conformance test built
  three ways (sanitizers, optimised, control): `make check-fastint`.
- `make check-rc`: one target for the component tests of the merged features; CI runs it under ASan and UBSan.
- CI: leak detection and halt-on-error in the sanitizer and fuzz jobs; `fuzz_nplane` joins the fuzz job; the fast
  inverse and the opt-in routes are tested in the release build on all three runners.
- A feature manifest and status record under `integration/rc1/`.

### Format
- No change to any byte this build writes relative to `claude/integration-20261113`.
- `SPEC.md` has a new section, *Identifiers and versions*: every container version, codec id, node id and CM model,
  the first reader of each, and what older readers do. It also corrects three stale lines (the graph block is codec
  12, not 8; the highest readable version; the current version).
- Open decision, not taken here: block codec 17, graph node 7 and CM model 3 are written without raising the
  container version, as the graph section of `SPEC.md` prescribes for new identifiers. Readers 1.0.1 and 1.1.0
  refuse such frames with "corrupt or unsupported input" and return no data. Raising the version (to 10) would make
  them refuse at the header instead.

### Not in this build
- `--csv-archive` from PR #10 (never smaller than `eco`; default balanced is smaller and decodes faster on the same
  tables since DEC64).

## 1.1.0 (2026-11-10)

### Ratio
- **`ultra`: context-mixing model 2.** Two sparse contexts, three record contexts (a detected fixed record length:
  the bytes one and two records back, and the column within the record), four mixers combined by a learned final
  mixer whose learning rate decays over the block, and an order-2 APM. Silesia under lzbench: 17.91% → **17.01%**
  (5.58× → 5.88×); zpaq -5 is 19.09%. enwik8: 19.57 MB → 18.96 MB (5.27×). Files written by 1.0.0 (model 1)
  still decode.
- **`ultra -l 1`**: model 1 only, without the LZMA2/BWT alternatives: 17.99% at 0.43 / 0.45 MB/s on Silesia —
  ahead of zpaq -5 (19.09%, 0.39 / 0.39 MB/s) on ratio and on both speeds.
- **`max`**: binary blocks keep the better of LZMA2 and BWT (Silesia 19.68% → 19.34%).
- **`max -l 1`**: BWT for every block — 20.93% at 21.6 MB/s on Silesia, ahead of bsc, kanzi -7 and bzip3 -5 on
  ratio, compression and decompression speed.
- **JSON**: JSON lines and pretty-printed JSON are detected; keys and punctuation form templates and every value
  becomes a typed column (OWID data as JSON lines: −51% at `fast`, −30% at `max`). Same block format as the log
  transform, so 1.0.0 decodes these files. **Minified JSON** (one line of records) is split into records first
  (block flag 10, container version 6): OWID records as one JSON array, −51% at `fast`, −37% at `max`.
- **Integer arrays (kolmo graph INT node, branch `claude/graph`)**: 16/32/64-bit arrays, with or without a `.npy`
  header, are coded as residuals: per block the order (value, delta, delta-of-delta), signedness, common divisor and
  output width are chosen, and the residuals are stored as byte planes. Millisecond timestamps (int64): 10.6× →
  24.5× at `fast` (9.3 MB/s compress+decompress) and 27.1× at `max`; OpenZL 0.3.0 reaches 20.6× at 5.2 MB/s.
  Population counts (int64): 3.80× at `fast` (12.8 MB/s) vs OpenZL's 3.27× (10.8 MB/s). Other inputs are unchanged
  (51 reference outputs byte-identical).

- **Float arrays (graph FLOAT node + Huffman-only leaves)**: float32 words are rotated so the exponent fills one byte,
  and each byte plane becomes its own leaf, coded by Huffman alone when that is smallest (the near-random mantissa
  planes are stored). Model weights (safetensors, ONNX, GGUF): 1.17× → 1.20× at `fast`, level with OpenZL 0.3.0.
- **Merge of Codex's `codex/lossless-frontier`**: blockwise file I/O, lower fast-file memory, legacy-compatible
  wide-table lanes and the opt-in frontier build. Codex's frontier codecs keep ids 8–11; the graph codec is 12.

- **8-bit images (graph IMG8 node)**: LOCO-I median prediction per channel, row length from a `.npy` header or detected
  among common widths × 1/3/4 channels. img_camera 1.62× → 1.82× at `fast`, 1.97× at `max` (OpenZL 0.3.0: 1.75×);
  astronaut 1.63× → 1.84× at `fast`.
- **16-bit floats (bf16/fp16)** in the FLOAT node: a BF16 LLM shard 1.28× → 1.50× at `fast` (its entropy bound).
- **rANS leaf codec (14)** at hc/max/ultra: model weights 1.2007× → 1.2036× (OpenZL's best ratio).
- **Wide tables at hc/max/ultra**: the graph is kept only when it also wins with the setting's strong codec on a slice
  from the middle of the file. Fixes a regression against 1.0.0 on the UCI electricity table at `max` (8.37× → 11.26×,
  equal to 1.0.0).

### Speed
- **Fast tier, per TRADEOFFS.md (unchanged output may not be more than 5% slower than 1.0.1):** graph trials at `fast`
  use 256 KiB and are compared by their gain over plain coding of the same slice; image detection is a lag scan over
  4096 sampled bytes; float detection samples 8192 words; graph leaves are coded from three samples (stored, Huffman
  only or zstd). Unchanged binary files went from up to 40% slower than 1.0.1 to level or faster; model weights are
  now both smaller (1.169× → 1.201×) and faster (+12% combined) than 1.0.1 at `fast`.
- **CLI:** writing over an existing file replaces it atomically (rename) instead of copying the staged output over it
  — decompression onto an existing file is about 30% faster; symlinks and hard-linked files keep the copy.
- Graph decoder: table numbers print straight into rows (no column text), leaf parts are views instead of copies,
  two-digit number printing; minified JSON: newline removal by runs. Minified JSON decodes 1.8× faster, wide tables
  1.65× faster (in memory).
- Fast/hc planner: text-transform trials on 256 KiB instead of 1 MiB (same decisions on every file tested), the log
  trial reuses the JSON trial's result; wide-table column analysis at `fast` samples runs of lines (+0.05% size,
  about 1.3× faster to compress). `json_split` copies runs (1.5× faster, byte-identical).
- **Quick analysis (`-q`, `transforms = 2`)**: only the cheap structure transforms, scored with zstd -1 on a 256 KiB
  slice. `fast -l1 -q` (30.33% at ~350 MB/s) beats zstd -2; `fast -l2 -q` (28.89% at ~300 MB/s) and `fast -q`
  (27.87% at ~220 MB/s) beat zstd -3.
- **Context-mixing tables on transparent huge pages** (Linux): ultra back to 1.0.0's speed with model 2.
- `ultra` tries LZMA2/BWT on a 1 MiB slice before coding a large block with them (same output on Silesia, up to 12%
  faster).
- Log transform: one-pass tokenizer for short tokens.

### Verification
- The full test suite (round trips in every mode, range reads, corruption fuzzing, JSON and minified-JSON cases) and
  Codex's resource and parallel suites pass; the full suite is also clean under AddressSanitizer and UBSan.
- Every change that is not meant to alter output was checked against 51 reference outputs (byte-identical).

### Format
- CM streams flag model 2 in the top nibble of the size word (`f & 8`); 1.0.0 decoders reject them as corrupt input.
  Minified-JSON blocks (tflag 10) raise the container to version 6, which 1.0.0 rejects. Every other output added
  here (JSON columns, `max` choices, quick analysis, `ultra -l 1`) is readable by 1.0.0.
- `max` level 1 now means "BWT for every block" (it was LZMA2 preset 1); `ultra` level 1 selects model 1.

### Memory
- `ultra` (model 2) needs about 4.5 GB at the largest block size (1.0.0: 3.8 GB); `ultra -l 1` keeps 1.0.0's 3.8 GB.

### Benchmarks
- `benchmark/lzbench`: kolmo enters lzbench as levels 0–12, each an ordinary CLI setting; results in
  `benchmark/lzbench/results/`.

### Naming
- **The old `cz` / `czn` name is gone from the source.** `src/czn.c` and `src/czn.h` are now `src/kolmo.c` and
  `src/kolmo.h`; the C API is `kolmo_*` (was `czn_*`) and constants are `KOLMO_*` (was `CZN_*`); the static library
  is `build/libkolmo.a`; tests and the benchmark tool are `kolmotest`, `kolmoparallel`, `kolmoresource` and
  `kolmobench`. This breaks C callers of the 1.0.x `czn_*` names; the CLI, the Python package and the Rust crate
  keep their interfaces. The on-disk magic bytes (`CZN1`, `CZNS`) are unchanged, so every existing file still
  decodes and output is byte-identical to before the rename.

## Unreleased (on main, not tagged)

- **Budget rule and a typed order in the balanced planner (branch `claude/dec64`).** A change is now judged by
  whether a mode's output gets smaller while its cost stays within its competitor's (zstd -3 for `speed` and
  `balanced`, OpenZL for `hc` and `ratio`): `benchmark/accept/budget.py`, rule and status in
  `benchmark/accept/TARGETS.md`. First step in the planner: at `balanced` the typed trials for binary data (float,
  integer, decimal, 8-bit image) run before the record search, and the search is skipped when a typed plan already
  saves a fifth. Planning time over 79 files falls 29% (24.5% to 20.8% of encode); one of 83 files changes (3.7%
  smaller).
- **DEC64 sampling skips NaN and infinity (branch `claude/dec64`).** A missing value was tried against all sixteen
  exponents before being counted as not decimal. Output identical on 83 files at `balanced`, `hc -l 9` and `ratio`;
  encode instructions -5.3% on a 127-column table and -10.7% on one with many missing values.
- **DEC64: dictionary columns (branch `claude/dec64`).** A decimal or integer column of few distinct values is coded
  as indices into its sorted values (column flag bit 5; the values go to their own stream, layout bit 1). At
  `balanced` it is taken when the index saves a byte plane and the order-0 size of its planes is a tenth smaller. At
  `hc` and `ratio` a one-byte index is also tried against the residuals by coding up to 16,384 rows both ways with
  the coder that follows, because a column of repeated values keeps its repeats as an index and loses them as
  differences. massdata: -5.7% at `balanced`, -6.2% at `hc`, -6.4% at `ratio`, in every container; the ozl tables
  -1.5 to -4.2% at `hc` and `ratio`; skl_digits -2.8% at `hc`; no file larger; the large decimal tables are
  unchanged and cost 2% more instructions to encode. First item from the research on basic transforms that stack
  (`research/transforms-20261113`); the second, a byte delta inside float planes, was measured on nine float files
  and not taken (0.0% at best on seven of them).
- **`ratio`: float and decimal arrays code their planes with block sorting (branch `claude/dec64`).** The budget rule
  applied to the largest single cost found in `ratio`: LZMA2 at its extreme preset over the byte planes. On float
  arrays (model weights) block sorting gives the same size four to six times faster (a 10 MB safetensors file 5.4 to
  0.8 s). On decimal arrays LZMA2 was 10 to 12% smaller at 25 to 30 times the encode time (a 24 MB table: 8.0 s for
  1.26 MB against 0.3 s for 1.40 MB), which is 18 KB saved per CPU second where the cost model breaks even at 54
  (data kept a year) or 652 (30 days). With block sorting that table costs less than OpenZL (CPU and storage) and
  is 23% smaller; with LZMA2 it cost 3.3 times OpenZL. Decimal files at `ratio` are 2 to 12.6% larger than at the
  previous commit and still 5 to 43% smaller than with 1.0.1 (eight files checked); `-x` is unchanged. Integer arrays keep LZMA2.
  Both are kept: `ratio -l 10` (`-m max -l 10`) keeps LZMA2 on decimal planes and gives the earlier sizes.
  `hc`: float planes at zstd 9 instead of 19 (same size, up to 16 times faster); decimal planes keep zstd 19 (zstd 12
  was 3 to 36% larger).
- **More encode time off `balanced`, output unchanged (branch `claude/dec64`).** Measured by instruction counts
  (callgrind) and CPU time; every change below leaves all 83 test files byte-identical at `balanced`.
  - A plan marked "check each block" coded every block twice at the fast settings (the graph and plain zstd). The
    plain pass now runs only when three 64 KiB slices coded plain come within 35% of the graph's rate: a 31 MB
    decimal table goes from 185 to 109 ms.
  - Delimited tables (graph path): fields are found eight bytes at a time, numbers are read in one pass, and tag and
    scale streams are reserved once per block: a 316-column table 54 to 48 ms.
  - Planner: the integer trial looks at four of its sixteen sample runs first and stops a width whose estimate is a
    quarter above plain coding; plane entropies read one byte per value. On mozilla (no plan wins) total
    instructions fall 8.4%.
  - DEC64 writes only the byte planes a column reaches.
  - Planner: the 8-bit image trial runs first at `balanced`, and an image layout that saves a fifth ends the typed
    trials (the integer trial was a quarter of the encode of a 0.8 MB photograph): instructions on that file -41%.
- **Graph leaves are coded faster at `balanced` (branch `claude/dec64`).** The byte count that decides whether a
  leaf tries Huffman used one table, which stalls on runs of one byte value (most of a number plane); it now uses
  four. Huffman is not tried where it cannot win: a prefix code spends at least one bit per byte, and at `balanced`
  a leaf whose samples put Huffman a tenth behind zstd skips it. Output is byte-identical on 83 files at
  `balanced`, `hc -l 9` and `ratio -l 1`. Encode CPU on decimal arrays: 118 to 75 ms (24 MB), 323 to 205 ms (31 MB);
  a 316-column table 87 to 76 ms. With the planner order below, `balanced` encode CPU over 79 files is 13% lower
  (5,506 to 4,793 ms).
- **DEC64: second difference (branch `claude/dec64`).** A column or segment may store the difference of successive
  deltas (flag bit 4), chosen when it is 5% shorter again: running totals and steady trends. A 31 MB table with
  cumulative columns (`co2.npy`, float64 or float32): 10.6% smaller at `balanced`, 11.4% at `ratio`; other tables
  within 0.7%.
- **Graph leaves: the Huffman-only shortcut no longer misfires on sparse leaves (branch `claude/dec64`).** At
  `balanced`, three 32 KiB samples decide whether a large leaf is coded with Huffman alone. When all three fall in the
  busy part of a leaf that is mostly one byte value, Huffman was chosen and spent one bit per byte on the rest (found
  by the E02C research harness on another branch: 164 KB against 3 KB on one plane). Both coders are now tried when
  one value fills half the leaf. A 31 MB decimal table (`co2.npy`): 2,397,150 → 1,963,547 bytes (18.1% smaller); nine
  other decimal files 1.5 to 3.5% smaller; no other output in the 81-file set changed.
- **Planner: the record-plan leak is fixed the way `fix/planner-record-ownership` fixes it** (one owner, freed at the
  end), replacing this branch's site-by-site frees, and the image model's block codec moves from 15 to 17, so the two
  branches and `feat/native-residual-leaf` (graph leaf codec 15) can be brought together without clashes.
- **Decimal mapping for float32 (branch `claude/dec64`).** The DEC64 node takes 4-byte words (a per-column flag):
  binary32 values that were written in decimal are stored as the integer `m` with value = `(float)(m / 10^e)`.
  `.npy` `<f4` tables and float32 arrays inside containers. Four holdout tables converted to float32: `balanced`
  5.63 MB → 2.59 MB, `ratio` 3.79 MB → 2.11 MB (per file 3 to 58% smaller). Float64 output is unchanged.
- **`ultra` model 3: structure contexts and a better match choice.** Five more contexts for text: the key a value
  belongs to (`"key":`, `key=`, the tag after `<`) and the field of a delimited line with the byte above it in the same
  field; the match model now takes, of the last 16 places a context was seen, the one that agrees for longest. On
  top of the first model 3: CSV 4.4% smaller, JSON 2.4%, XML 2.3%, logs 2.0%. Against model 2 in all: JSON 6.7%, CSV
  5.4%, XML and logs 4.7%, Polish prose 3.4%, English prose 0.3%, at about 35% more time. Model 3 uses about 0.8 GB
  more memory than model 2, plus 4 bytes per input byte.
- **`ultra`: context-mixing model 3 for text (branch `claude/dec64`).** Model 2 plus four contexts (orders 12 and 20,
  and the byte the match model expects with orders 1 and 2), finer length classes for long matches, and a match that
  carries on past a one-byte difference. Used for text blocks; binary blocks keep model 2, where model 3 gained
  nothing (-2.2% to +0.06% on seven binary files). JSON 142,217 → 135,936 bytes (4.4% smaller), Polish prose 3.4%,
  logs 2.8%, XML 2.5%, CSV and source code about 1%; about 20% slower than model 2. Streams carry an extended header
  (flags 8, then model and table size); an older reader stops with an error.
- **`ultra`: an image model for the context mixer (block codec 17; branch `claude/dec64`).** For 8-bit images the
  mixer's hashed contexts are the pixel's neighbours (left, above, the diagonals, two back), the earlier channels of
  the same pixel, and gradient, median and inter-channel predictions with the local activity, in place of the
  preceding bytes; the mixers are selected by the prediction and the neighbours. A 512x512 grey photograph: 132,883 →
  116,664 bytes (paq8px -8: 113,869); a 512x512 RGB photograph: 404,896 → 323,467 (paq8px -8: 308,539). Encode about
  150 KB/s, as the mixer elsewhere. Files that use it need this version; an older reader stops with an error.
  `make check-cmimg` round-trips generated images and decodes damaged streams under AddressSanitizer.
- **`ratio` and `ultra`: image graphs try block-sorted leaves; `ultra` tries a transformed block plain.** Colour
  photographs are 5 to 6% smaller at `ratio` with block-sorted leaves in the image graph. At `ultra` a transformed
  block is also coded plain when plain block sorting is within 2% of it, which removes a case where `ultra` was
  larger than `ratio` (a 1 MB image array: 276,549 → 203,747; `ratio` 245,200).
- **Integer columns inside containers (branch `claude/dec64`).** The array finder of the DEC64 node also takes runs
  of small int64 values (a per-segment flag), and a whole-file numeric plan that the probes mark gives way to the
  segment plan. The int64 pickle that regressed on main: 129,908 → 98,236 bytes at `balanced` (1.0.1: 129,908), 76,398
  → 71,804 at `ratio`; a mixed pickle 8.5% smaller. Other outputs within 0.1%.
- **Regression ledger (`benchmark/accept/REGRESSIONS.md`, branch `claude/dec64`).** Every file of the corpus and
  the holdout sets measured against 1.0.1 and main at three settings: what got slower or larger, what was fixed, what
  is open, and which costs are accepted for what gain. From it: the plain attempts at `ratio` are now made only when
  a block-sorted slice says they can win (ratio encode over 81 files: 384 s → 228 s, main 262 s), and DEC64 must
  beat the next plan by 7%.
- **`ratio`: a transformed block is also tried plain (branch `claude/dec64`).** Transforms are chosen by their zstd
  score; under block sorting or LZMA2 the plain bytes are sometimes smaller. A transformed block now tries block
  sorting of the plain bytes when a slice from the middle is within reach, blocks up to 2 MiB also try plain LZMA2,
  and a plain result is kept when it is at least 3% smaller. Silesia `nci`: 1,533,927 → 1,225,386 bytes (20%
  smaller; its decode goes from about 120 to 67 MB/s, the block-sorting rate). Silesia tar: 40,996,509 → 40,687,968
  (19.34% → 19.20%), encode time unchanged, decode about 10% slower on the cloud VM. A 1 MB image array was 16%
  smaller. On 81 corpus and holdout files plain coding now beats the `ratio` plan by more than 1% on none (before: 2).
- **Mixed inputs: a numeric plan is checked away from its trial slice (branch `claude/dec64`).** A numeric graph or
  byte shuffle is chosen on one slice from the middle of the input. Four 32 KiB probes elsewhere now test that the
  rest is the same kind of data; where the plan codes a probe over 10% larger than plain coding, each block is coded
  both ways and the smaller kept. Fixes a regression of the `balanced` quick analysis that is on main: a pandas
  pickle of int64 columns followed by strings coded 69% larger than 1.0.1 (219,892 against 129,908 bytes; now
  129,908). A table of full-precision doubles that every version shuffled is 20% smaller at `balanced` and 26% at
  `ratio`. Both files are outside the test corpus; on the 81 corpus and holdout files, plain coding now beats the
  chosen plan by more than 1% on none (before: these two). No corpus output changed.
- **Decimal doubles: a new kolmo graph node (DEC64, node id 7; branch `claude/dec64`, not on main yet).** Binary
  float64 values that were written in decimal (prices, measurements, counts, most CSV data loaded into arrays) are
  stored as the integer `m` with value = `m / 10^e`: one exponent per column, the integers as zigzag byte planes with
  an optional delta, one tag byte per value. A column's most common other pattern (usually NaN for missing) is a tag;
  anything else (NaN payloads, -0.0, full-precision values) is kept verbatim as an exception, so every input round
  trips exactly. A row-major `.npy` table uses its shape for the columns. Any other input is searched for arrays of
  doubles at any byte alignment (a raw dump, a column-major `.npy`, and the columns inside a pandas pickle, an
  uncompressed `.npz` or a MATLAB `.mat` file); each array is cut into segments of 4,096 values that choose their
  own exponent, and everything between the arrays stays as plain bytes. On a holdout set built after the design was fixed (OWID CO2, three OpenZL sample tables, a
  nuclear mass table, scikit-learn digits and a telemetry table, each as `.npy` and as a raw column-major array; 14
  files, 95 MB): `balanced` 11.9 MB → 5.8 MB (every file 25 to 57% smaller), `ratio` 7.2 MB → 4.6 MB (0 to 49%
  smaller; xz -9: 8.3 MB). The three control files without decimal values are byte-identical. On the affected files
  encode takes 1.4 to 2.4 times the CPU and decode 1.3 to 1.8 times (still 120 to 240 MB/s and 420 to 770 MB/s on the
  cloud VM); other files pay one 64-value sample. At `ratio` and `ultra` the plan is scored with zstd, so each such
  block is also coded plainly and the smaller result kept. Files that use the node need this version or later; an
  older reader stops with an error at the unknown node. The inverse checks every tag and count before it writes
  (`make check-dec64`: round trips with awkward values and 59,000 damaged payloads under AddressSanitizer).
  A second holdout of containers (the same tables as pandas pickle, `.npz` and `.mat`; 12 files, 123 MB):
  `balanced` 15.5 MB → 7.8 MB, `ratio` 8.9 MB → 6.6 MB, no file larger (xz -9: 10.6 MB). Not covered yet: integer
  arrays inside containers (a pickle of int64 columns is unchanged), and doubles interleaved with other fields.
- **Line classes: a new transform for fixed-width text (block flag 12, container version 8).** Text whose lines come
  in a few fixed lengths (chemistry and geometry files, fixed-width reports and dumps) is stored column by column
  per line length. `balanced` takes it where it codes a trial slice at least as small as the template transform; it
  costs a line scan and a transpose instead of tokens and templates. Silesia `nci` at `balanced`: 2,038,889 →
  2,027,737 bytes, encode 254 → 92 ms, decode 57 → 36 ms, peak memory 54 → 14 MB. Files that use it carry version 8
  and need this version or later to decode; every other file is written as before (version 3 to 7). The decoder
  checks every length and count (`make check-lines`: round trips and 51,200 damaged inputs under AddressSanitizer).
- **`balanced` plans binary data with the quick analysis.** Trial slices of 256 KiB scored at zstd level 1, shuffle
  trials only at the byte width whose planes are most predictable and only where one is, the remaining layout trials
  skipped once a 16-bit image layout saves a fifth, and the x86 check first on code. The text trials and the integer
  trial are unchanged. Sizes on the 132-file test corpus are unchanged except one weights file (0.02% smaller).
- **Template transform: 25% less encode time on repetitive logs.** A line with the same shape as the last line of its
  length (digits in the same places, every other byte equal) reuses that line's tokens and template; runs of spaces
  are not scanned; the template table starts small. Output is byte-identical.
- Silesia as one tar, one thread, in memory, same process as zstd 1.5.7 (cloud VM, best of seven): `balanced` goes
  from 124 to 176 MB/s round trip (encode 146 → 221, decode 851 → 867) at 27.48% of the input; zstd -3 is 189 MB/s
  at 31.20%. The 11.9% size advantage is kept and the round trip is at 93% of zstd -3, up from 66%. `fast -l 2` is
  8.7% smaller than zstd -3 and 6% faster on the round trip (200 MB/s). What remains for `balanced` is planning time
  (about 130 ms on 212 MB) and the inverse transforms on decode; the LZ pass is zstd's in both.
- **Three modes.** `-m speed`, `-m balanced` (default) and `-m ratio`; `-x` selects the smallest output of all
  (`ultra`). The older names (`rt`, `fast`, `eco`, `hc`, `max`, `ultra`) remain as advanced settings.
- **`max` no longer gives up decode speed for almost nothing.** Block sorting replaces LZMA2 on a binary block only
  when it is at least 3% smaller, and is not tried at all on x86 code or where LZMA2 is above 35% of the input
  (where it lost in every test). One weights file had dropped from 508 to 29 MB/s decode for a 0.2% gain.
- **Cheaper planning.** Byte histograms in the 16-bit image detector use four counters (same result, a third less
  time); integer and image graph trials are screened on a short run first; the strong-codec check for wide tables
  uses 384 KiB.
- `benchmark/accept/`: release targets and the script that checks a results file against them.
- **Quick analysis (`-q`) is quick again.** Record layouts are searched only when the record period is clear, and the
  integer and image graph trials are skipped or shortened unless a `.npy` header names the type. Planning time on a
  browser tarball falls from 331 to about 100 ms; sizes on the test files are unchanged.
- **Faster command line at every size.** The file path with reused block buffers and staged output, which `fast`
  used for inputs of 8 MiB and more, now serves `speed` and `balanced` compression of any size and decompression in
  every mode. Output bytes are unchanged. On the Linux test machine: `speed` encodes 14 to 62% and decodes 33 to 73%
  faster; `balanced` encodes 7 to 17% and decodes 18 to 29% faster on files under 8 MiB.
- **Planning skips two searches that never paid off.** Record layouts are searched only when the record period
  stands at least 4x above the median lag, and the x86 transform is tried only where call/jump opcodes are at least
  1 in 1000 bytes. Outputs are byte-identical across the test corpus; planning time at `balanced` falls from 435 to
  about 150 ms on a browser tarball and by a third on record and database files.
- **Speed mode is speed first.** `-m speed` now uses minimal analysis (`-Q`): only the byte-plane shuffle is tried,
  and text is coded as it is. The table, record and image transforms, which made some files 2 to 4x slower to encode,
  stay in `balanced` and in the advanced `rt` setting. `-Q` also works with `fast`.
- **`max` on wide tables encodes ten times faster.** Column leaves take BWT like other text at `max`; LZMA2 on the
  leaves was 3% smaller and ran at about a tenth of the speed. Against 1.0.1 the file is 32% smaller and faster in
  both directions.
- **Speed mode plans in a fraction of a millisecond.** The entropy screen runs before any coder is set up, and a
  shuffle is skipped where LZ4 finds the input incompressible (it would trade most of LZ4's pass-through speed for
  ratio; `balanced` still takes that trade).
- **`hc` keeps its fast reads on model weights.** rANS leaves, which decode about four times slower than Huffman, are
  taken with the zstd family only when at least 3% smaller. Weights grow 0.24 to 0.35% and decode 40 to 80% faster.
- **Small arrays never lose to 1.0.1.** For blocks under 256 KiB the block's own coder on the plain bytes is compared
  with the graph, and the smaller is kept (a 93 KB integer file at `eco` had grown from 660 to 717 bytes).
- **`max` skips hopeless block-sorting attempts on large blocks.** A slice from the middle is coded both ways first;
  outputs are unchanged on the test corpus and a 21 MB source tarball encodes 9% faster.
- **`max` on minified JSON encodes nine times faster.** The record streams go straight to BWT, which had been winning
  over LZMA2 anyway; the LZMA2 pass is no longer run first. Output is unchanged.
- Smaller planning costs at the slow settings: the wide-table trial uses half a MiB from `eco` up, block sorting is
  not attempted on typed table columns at `max`, and the command-line file path applies from 8 MiB as in 1.0.1.
  Outputs are unchanged on the test corpus.
- `max`: JSON token streams (one record per line or minified) go straight to BWT, and block sorting is not attempted
  on log token streams, where it lost by 4 to 12%. JSON lines encode nine times faster at `max`; outputs unchanged.
- The minified-JSON trial runs only when the first records share a few key layouts, so a nested JSON document no
  longer pays for a trial it cannot win.
- Speed mode asks for stronger evidence before trying a shuffle, which cuts its planning on tarballs by two thirds.
- macOS builds link Homebrew's liblzma statically when the archive is present (less start-up time per run).
