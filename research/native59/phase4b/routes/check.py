"""Exact bytes, stock decoding and same-cap replay. No timing."""
# Changed 2026-12-16 (finding B153-3): the checks were asserts and the CSV printed
# stock_decode and thread_equal as literal 1. Each row now records the comparison
# results, and any failed check stops the run after its row is written. The committed
# max-only.csv and ultra-only.csv were written by the earlier version.
import csv, hashlib, os, pathlib, struct, subprocess, sys
root=pathlib.Path(__file__).resolve().parents[4]
d=root/"build/p4b"
os.environ.pop("KOLMO_REBUILD",None)
def run(arm,args,data):
    if arm=="route" and "--ultra-only" in sys.argv: arm="ultra"
    return subprocess.run([d/arm,"-q","-c",*args],input=data,stdout=subprocess.PIPE,check=True).stdout
def sha(data):
    return hashlib.sha256(data).hexdigest()
scope={"struct":struct}
text=(root/"tests/test_srb.py").read_text()
exec(text[text.index("def image("):text.index("def packbits(")],scope)
def inputs():
    for p in sorted([*(root/"tests/sqlite").glob("*.db"),*(root/"tests/v12/codecs/sqlite/in").glob("*.db")]):
        yield "sql",p.name,p.read_bytes()
    yield "gif","s.gif",(root/"fuzz/corpus/srb/fwd_s.gif").read_bytes()
    for w,h in [(130,96),(200,128),(300,200)]:
        gif=scope["gif"](w,h)
        yield "gif",f"{w}x{h}.gif",gif
        if w==200: yield "gif","repeat.gif",gif[:-1]+gif[61:]
    yield "control","README.md",(root/"README.md").read_bytes()
writer=csv.writer(sys.stdout,lineterminator="\n")
writer.writerow("kind name input_sha256 level cap stock_B trial_B delta stock_codec trial_codec trial_sha256 stock_decode thread_equal".split())
for kind,name,data in inputs():
    if "--ultra-only" in sys.argv and kind!="gif": continue
    tests=[("-Ue","auto")]
    if name in ["adv-counter.db","adv-repeat.db","300x200.gif","repeat.gif","README.md"]:
        tests.extend([("-U","auto"),("-9e","auto"),("-Ue","256M"),("-Ue","512M")])
    if "--ultra-only" in sys.argv and ("-9e","auto") not in tests: tests.append(("-9e","auto"))
    for level,cap in tests:
        lim=[] if cap=="auto" else ["-M",cap]
        args=[level,*lim]
        base=run("stock",["-T1",*args],data)
        trial=run("route",["-T1",*args],data)
        stock_decode=int(run("stock",["-d",*lim],base)==data and run("stock",["-d",*lim],trial)==data
                         and run("route",["-d",*lim],trial)==data)
        thread_equal=int(run("route",["-T4",*args],data)==trial)
        same=base==trial or not ("--ultra-only" in sys.argv or kind!="gif" or level!="-Ue")
        writer.writerow([kind,name,sha(data),level,cap,len(base),len(trial),len(trial)-len(base),base[44],trial[44],sha(trial),stock_decode,thread_equal])
        sys.stdout.flush()
        if not (stock_decode and thread_equal and same):
            raise SystemExit(f"check failed for {kind} {name} {level} {cap}: "
                             f"stock_decode={stock_decode} thread_equal={thread_equal} unchanged_where_required={int(same)}")
