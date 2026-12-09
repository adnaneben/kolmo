"""Tool configurations for the performance graph.

A configuration runs on a fixed number of threads (1 by default; --threads on run.py adds
4, 10, ...). Thread-count-1 config ids keep their original names; others end in -T<n>.
Tools that cannot use more than one thread here (MT_TOOLS below) only get thread-1 configs;
the plotter shows their thread-1 points on the multi-thread charts, marked "1T".
A configuration is a dict with:
  tool    - colour key in the plot (one colour per tool)
  config  - stable id, used as the checkpoint key
  label   - short text for the chart
  enc/dec - argv templates; {in} {out} {rt} {arch} {kolmo} {dir} {name} are substituted
  stdin   - (enc, dec): feed {in} / {out} on stdin instead of as an argument
  stdout  - (enc, dec): capture stdout into {out} / {rt}
  rt_path - where the decoder leaves the restored file (default {rt})
  kind    - "file": compressed output is the single file {out}
"""

KOLMO_LEVELS = [str(n) for n in range(1, 10)] + ["ultra"]


# Tools whose CLI here uses more than one thread when asked. brotli's CLI has no thread
# option, the Homebrew bsc 3.4.0 is built without OpenMP, and 7-Zip's PPMd coder is
# single-threaded, so those three run at one thread only.
MT_TOOLS = {"kolmo", "lz4", "zstd", "xz", "7z-lzma2", "bzip3", "zpaq"}


def _tsuf(t):
    return "" if t == 1 else f"-T{t}"


def kolmo_configs(snapshot, binary, threads=1):
    t = str(threads)
    out = []
    for lv in KOLMO_LEVELS:
        lvarg = ["--level", "ultra"] if lv == "ultra" else ["-" + lv]
        out.append(dict(
            tool="kolmo", snapshot=snapshot, binary=binary, level=lv,
            config=f"kolmo-{snapshot}-L{lv}{_tsuf(threads)}", label=("U" if lv == "ultra" else lv),
            enc=["{kolmo}", "-q", "-T", t, *lvarg, "-c", "{in}"],
            dec=["{kolmo}", "-q", "-d", "-T", t, "-c", "{out}"],
            stdout=(True, True), threads=threads))
    return out


def _pipe(tool, cid, label, enc, dec, level):
    return dict(tool=tool, config=cid, label=label, level=level, enc=enc, dec=dec, stdout=(True, True))


def competitor_configs(threads=1):
    """Competitors at `threads`; tools outside MT_TOOLS only at threads == 1."""
    t, x = str(threads), _tsuf(threads)
    out = [
        _pipe("lz4", f"lz4-1{x}", "lz4", ["lz4", "-q", "-1", f"-T{t}", "-c", "{in}"], ["lz4", "-q", "-d", "-c", "{out}"], "1"),
        *[_pipe("zstd", f"zstd-{lv}{x}", f"zstd -{lv}",
                ["zstd", "-q", f"-T{t}", *(["--ultra"] if lv == "22" else []), f"-{lv}", "-c", "{in}"],
                ["zstd", "-q", "-d", "-c", "{out}"], lv) for lv in ("1", "3", "9", "19", "22")],
        *[_pipe("brotli", f"brotli-{q}", f"brotli -{q}", ["brotli", "-q", q, "-c", "{in}"],
                ["brotli", "-d", "-c", "{out}"], q) for q in ("1", "5", "9", "11")],
        _pipe("xz", f"xz-6{x}", "xz -6", ["xz", "-6", f"-T{t}", "-c", "{in}"], ["xz", "-d", f"-T{t}", "-c", "{out}"], "6"),
        _pipe("xz", f"xz-9e{x}", "xz -9e", ["xz", "-9e", f"-T{t}", "-c", "{in}"], ["xz", "-d", f"-T{t}", "-c", "{out}"], "9e"),
        dict(tool="7z-lzma2", config=f"7z-lzma2-mx9{x}", label="7z LZMA2", level="9",
             enc=["7zz", "a", "-t7z", "-m0=LZMA2", "-mx9", f"-mmt{t}", "-bso0", "-bsp0", "{out}", "{in}"],
             dec=["7zz", "e", f"-mmt{t}", "-so", "-bsp0", "{out}"], stdout=(False, True)),
        dict(tool="7z-ppmd", config="7z-ppmd-mx9", label="7z PPMd", level="9",
             enc=["7zz", "a", "-t7z", "-m0=PPMd", "-mx9", "-mmt1", "-bso0", "-bsp0", "{out}", "{in}"],
             dec=["7zz", "e", "-mmt1", "-so", "-bsp0", "{out}"], stdout=(False, True)),
        _pipe("bzip3", f"bzip3{x}", "bzip3", ["bzip3", "-e", "-j", t, "-c", "{in}"], ["bzip3", "-d", "-j", t, "-c", "{out}"], "-"),
        # bsc 3.4.0 from Homebrew is not linked with OpenMP: single-threaded by construction.
        dict(tool="bsc", config="bsc", label="bsc", level="-",
             enc=["bsc", "e", "{in}", "{out}"], dec=["bsc", "d", "{out}", "{rt}"], stdout=(False, False)),
        # zpaq stores the member name: archive the file by its bare name from its own directory.
        *[dict(tool="zpaq", config=f"zpaq-m{m}{x}", label=f"zpaq -m{m}", level=m,
               enc=["zpaq", "a", "{out}", "{name}", f"-m{m}", f"-t{t}"],
               dec=["zpaq", "x", "{out}", "-to", "{rtdir}", f"-t{t}"],
               stdout=(False, False), enc_cwd="{dir}", rt_path="{rtdir}/{name}")
          for m in ("4", "5")],
    ]
    for c in out:
        c["threads"] = threads
    return [c for c in out if threads == 1 or c["tool"] in MT_TOOLS]


COMPETITORS = competitor_configs(1)
