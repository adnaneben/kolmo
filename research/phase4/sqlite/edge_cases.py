"""Untimed regressions for KSQL v2 literal and period boundaries."""
from pathlib import Path
import csv, hashlib, os, sqlite3, subprocess, sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
import sqlite_reference as ref  # tests/ must be on PYTHONPATH
exe,log=sys.argv[1:]
def run(args,data):
    if " end " not in Path(log).read_text().splitlines()[-1]:
        raise SystemExit("Timing queue in use")
    return subprocess.run([exe,"-q","-c",*args],input=data,capture_output=True,
                          check=True,env=dict(os.environ,P4_SQL_MASK="6")).stdout

def modes(t):
    g,i=ref.leb(t,80,len(t))
    for _ in range(g):
        _,i=ref.leb(t,i,len(t))
    num,i=ref.leb(t,i,len(t))
    m=[]
    for _ in range(num):
        _,i=ref.leb(t,i,len(t))
        m.append(t[i])
        _,i=ref.leb(t,i+1,len(t))
    return m

writer=csv.writer(sys.stdout,lineterminator="\n")
writer.writerow("fixture T sha256 frame_sha256 raw coded codec mode3 mode4 restored".split())
for title,value in [("empty",""),("multiline","same\nsecond"),("nul","same\0second"),("utf8","ملف")]:
    p=Path("build")/("edge-"+title+".db")
    if p.exists():p.unlink()
    con=sqlite3.connect(p)
    con.execute("create table t(k text,f real)")
    con.executemany("insert into t values (?,?)",((value,(3.25,3.25,-7.125)[i%3]) for i in range(1700)))
    con.commit()
    con.close()
    raw=p.read_bytes()
    for threads in [1,4,10]:
        a=run(["-Ue","-T%d"%threads],raw)
        if threads==1: first=a
        assert a==first and run(["-d","-T1"],a)==raw
        assert a[44]==53
        t=run(["-d","-T1"],a[52:])
        assert ref.inverse(t,len(raw))==raw
        m=modes(t)
        assert 3 in m and ((4 in m)==(title!="multiline"))
        writer.writerow([title,threads,hashlib.sha256(raw).hexdigest(),hashlib.sha256(a).hexdigest(),
                         len(raw),len(a),a[44],m.count(3),m.count(4),1])
