#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Reads the timeline events of probes-e1/tl.h (one .tsv per
# run) and prints, per run, where the wall time of thread 0 (the block's thread) goes: frame stages, and inside the
# block sort each SA-IS stage by level, split into time on the team (inside kolmo_crew_run) and time on one thread
# (outside it, plus thread 0's one-thread windows inside the threaded sweeps); the model's segment tasks; P5's
# prefilter thread and the join; the CRC thread. Measurement only.
#   tl.py FILE.tsv...            one table per file
#   tl.py -sum FILE.tsv...       one line per file (the step-0 summary of E1.md), seconds
import sys
from collections import defaultdict

PS = ["shell", "frame", "trial", "sort", "model", "trialrun", "prefilter", "copytrial", "crc", "move", "alloc", "lane",
      "krans", "autocount", "exacttrial", "trialsort", "expand"]
PST = ["alloc", "classify", "lmsbits", "seed", "induceL", "induceS", "compact", "lengths", "naming", "reduced",
       "recount", "mapback", "fseed", "finduceL", "finduceS", "free", "column"]
K = {1: "seqL", 2: "seqR", 3: "prerun", 4: "join", 5: "crcth", 6: "dcol", 7: "dinv", 8: "dcrc"}
IN, OUT, MARK, ENTER, B, E, BAR_B, BAR_E, RUN_B, RUN_E, TASK_B, TASK_E, CREW_B, CREW_E = range(1, 15)


def load(path):
    ev = []
    for l in list(open(path))[1:]:
        t, tid, kind, a, b = l.split("\t")
        ev.append((int(t), int(tid), int(kind), int(a), int(b)))
    ev.sort(key=lambda e: e[0])  # stable: equal clock ticks (41.7 ns) keep the recording order
    return ev


def spans(ev, tid, kb, ke, key=None):
    """[(start, end, a, b)] of begin/end pairs of one thread (properly nested by kind)"""
    st, out = [], []
    for t, td, k, a, b in ev:
        if td != tid and tid is not None: continue
        if k == kb and (key is None or a == key): st.append((t, a, b, td))
        elif k == ke and (key is None or a == key) and st:
            t0, a0, b0, td0 = st.pop()
            out.append((t0, t, a0, b0, td0))
    return out


def overlap(a0, a1, segs):
    return sum(max(0, min(a1, e) - max(a0, s)) for s, e in segs)


def analyse(path):
    ev = load(path)
    r = defaultdict(float)
    tend = max(e[0] for e in ev)
    r["wall"] = tend
    # frame stages on thread 0 (exclusive)
    stack, cur, last = [], 0, 0
    for t, tid, k, a, b in ev:
        if tid != 0 or k not in (IN, OUT): continue
        r["ps." + PS[cur]] += t - last
        last = t
        if k == IN: stack.append(cur); cur = a
        else: cur = stack.pop() if stack else 0
    crews = [(s, e) for s, e, *_ in spans(ev, 0, CREW_B, CREW_E)]
    seqs = [(s, e) for s, e, *_ in spans(ev, 0, B, E, 1)] + [(s, e) for s, e, *_ in spans(ev, 0, B, E, 2)]
    bars0 = [(s, e) for s, e, *_ in spans(ev, 0, BAR_B, BAR_E)]
    # sort stages of the block sort(s): marks after an ENTER with n >= 1 MiB
    big, lastm = False, None
    for t, tid, k, a, b in ev:
        if tid != 0: continue
        if k == ENTER:
            big = b >= (1 << 20); lastm = t
            if big: r["sort.n"] = b
        elif k == MARK and big and lastm is not None:
            key = "L%d.%s" % (min(b, 3), PST[a])
            tot = t - lastm
            team = overlap(lastm, t, crews)
            seq = overlap(lastm, t, seqs)
            bar = overlap(lastm, t, bars0)
            r["sort." + key + ".tot"] += tot
            r["sort." + key + ".one"] += tot - team + seq
            r["sort." + key + ".seqwin"] += seq
            r["sort." + key + ".bar0"] += bar
            lastm = t
    # model segments: tasks inside PS_MODEL (kolmo_par_for tasks with ntasks = K)
    tasks = spans(ev, None, TASK_B, TASK_E)
    for s, e, a, b, td in tasks:
        r["task.n%d" % b] += 1
    # P5
    for s, e, a, b, td in spans(ev, None, B, E, 3): r["prerun"] += e - s
    for s, e, a, b, td in spans(ev, None, B, E, 4): r["join"] += e - s
    for s, e, a, b, td in spans(ev, None, B, E, 5): r["crcth"] += e - s
    for kk in (6, 7, 8):
        for s, e, a, b, td in spans(ev, None, B, E, kk): r[K[kk]] += e - s
    # per-thread busy inside crew runs, and barrier waits
    runs = spans(ev, None, RUN_B, RUN_E)
    bars = spans(ev, None, BAR_B, BAR_E)
    for s, e, a, b, td in runs: r["run.t%d" % td] += e - s
    for s, e, a, b, td in bars: r["bar.t%d" % td] += e - s
    return r, ev, tasks


def model_tasks(ev, tasks):
    """the model's segment tasks: those inside a PS_MODEL interval of thread 0"""
    mod, stack, cur, last = [], [], 0, None
    for t, tid, k, a, b in ev:
        if tid != 0 or k not in (IN, OUT): continue
        if k == IN:
            stack.append(cur); cur = a
            if a == 4: last = t
        else:
            if cur == 4 and last is not None: mod.append((last, t))
            cur = stack.pop() if stack else 0
    out = []
    for s0, e0 in mod:
        ts = [(s, e, td) for s, e, a, b, td in tasks if s >= s0 and e <= e0]
        out.append((e0 - s0, ts))
    return out


def ms(x): return "%.1f" % (x / 1e6)


def main():
    args = sys.argv[1:]
    summ = args and args[0] == "-sum"
    if summ: args = args[1:]
    if summ:
        print("\t".join("file wall frame shell trial join prerun prefilter copytrial sortT sort1T sort1T_L0 sort1T_L1+ seqwin "
                        "model K mtask_max mtask_sum crc move alloc other".split()))
    for p in args:
        r, ev, tasks = analyse(p)
        mt = model_tasks(ev, tasks)
        mwall = sum(w for w, _ in mt)
        mK = max((len(ts) for _, ts in mt), default=0)
        mmax = max((max((e - s for s, e, _ in ts), default=0) for _, ts in mt), default=0)
        msum = sum(sum(e - s for s, e, _ in ts) for _, ts in mt)
        sortT = sum(v for k, v in r.items() if k.startswith("sort.") and k.endswith(".tot"))
        sort1 = sum(v for k, v in r.items() if k.startswith("sort.") and k.endswith(".one"))
        sort1L0 = sum(v for k, v in r.items() if k.startswith("sort.L0") and k.endswith(".one"))
        seqw = sum(v for k, v in r.items() if k.startswith("sort.") and k.endswith(".seqwin"))
        frame = r["ps.frame"] + sum(r["ps." + s] for s in PS[2:])
        if summ:
            known = (r["ps.trial"] + r["ps.trialsort"] + r["ps.trialrun"] + r["ps.prefilter"] + r["ps.copytrial"] +
                     r["ps.sort"] + r["ps.model"] + r["ps.crc"] + r["ps.move"] + r["ps.alloc"])
            row = [p.split("/")[-1], ms(r["wall"]), ms(frame), ms(r["wall"] - frame),
                   ms(r["ps.trial"] + r["ps.trialsort"] + r["ps.trialrun"]), ms(r["join"]), ms(r["prerun"]),
                   ms(r["ps.prefilter"]), ms(r["ps.copytrial"]), ms(sortT), ms(sort1), ms(sort1L0),
                   ms(sort1 - sort1L0), ms(seqw), ms(r["ps.model"]), str(mK), ms(mmax), ms(msum), ms(r["ps.crc"]),
                   ms(r["ps.move"]), ms(r["ps.alloc"]), ms(frame - known)]
            print("\t".join(row))
            continue
        print("==", p)
        print("wall %s ms; frame %s; shell %s" % (ms(r["wall"]), ms(frame), ms(r["wall"] - frame)))
        for s in PS:
            if r["ps." + s]: print("  ps %-11s %8s" % (s, ms(r["ps." + s])))
        print("  sort n=%d total %s, one thread %s (of which one-thread windows in threaded sweeps %s)" %
              (r["sort.n"], ms(sortT), ms(sort1), ms(seqw)))
        keys = sorted({k.rsplit(".", 1)[0] for k in r if k.startswith("sort.L")})
        for k in keys:
            print("    %-18s tot %7s one %7s seqwin %7s bar0 %7s" % (k[5:], ms(r[k + ".tot"]), ms(r[k + ".one"]),
                                                               ms(r[k + ".seqwin"]), ms(r[k + ".bar0"])))
        for w, ts in mt:
            print("  model wall %s, %d tasks: %s" % (ms(w), len(ts), " ".join("t%d:%s" % (td, ms(e - s)) for s, e, td in ts)))
        for k in ("prerun", "join", "crcth", "dcol", "dinv", "dcrc"):
            if r[k]: print("  %-7s %s" % (k, ms(r[k])))
        th = sorted({int(k.split(".t")[1]) for k in r if k.startswith("run.t") or k.startswith("bar.t")})
        print("  crew busy (run - barrier) per thread: " +
              " ".join("t%d %s/%s" % (t, ms(r["run.t%d" % t] - r["bar.t%d" % t]), ms(r["run.t%d" % t])) for t in th))


main()
