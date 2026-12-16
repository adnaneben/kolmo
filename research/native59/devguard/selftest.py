#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Self-test for devguard.py. Uses private temporary slots and logs only.

    python3 -B research/native59/devguard/selftest.py

It never takes the real development slots. The delegating shims are run
with a fake HOME that has no quiet-window log, or an open one, so they
refuse before any slot is opened. No codec, build or timing.
"""
import fcntl
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

HERE = Path(__file__).resolve().parent
NATIVE = HERE.parent
sys.path.insert(0, str(HERE))
import devguard  # noqa: E402

PY = sys.executable
QUIET = ("2026-12-16T07:44:21Z part 10 started (lines >= 200)\n"
         "2026-12-16T07:44:22Z start cell-a load=1.0\n"
         "2026-12-16T07:44:23Z end cell-a rc=0 load=1.0\n"
         "2026-12-16T07:44:59Z part 10 finished\n"
         "2026-12-16T08:02:59Z start noop rc=0\n"
         "2026-12-16T08:02:59Z end noop rc=0\n")
failures = []
count = 0


def check(ok, label):
    global count
    count += 1
    print(("ok  " if ok else "FAIL"), label, flush=True)
    if not ok:
        failures.append(label)


def refused(fn, *args):
    try:
        fn(*args)
    except devguard.Refused as error:
        return str(error)
    return None


def problems(text):
    return devguard.scan(text, "log")


def test_scan(real_logs):
    check(problems(QUIET) == [], "quiet log is admitted")
    check(problems("") and problems("\n\n"), "empty log is refused")
    check(problems(QUIET + "\n") != [], "trailing blank line is refused")
    check(problems("garbage\n" + QUIET) != [], "line without a timestamp is refused")
    check(problems(QUIET + "2026-12-16T09:00:00Z\n") != [], "line without a second field is refused")
    duplicate = QUIET + ("2026-12-16T09:00:00Z start bench\n2026-12-16T09:00:01Z start bench\n"
                         "2026-12-16T09:00:02Z end bench rc=0\n")
    check(any("bench x1" in p for p in problems(duplicate)), "duplicate start with one end stays open")
    check(problems(QUIET + "2026-12-16T09:00:00Z start\n2026-12-16T09:00:01Z end bench rc=0\n") != [],
          "start without a name is refused")
    check(problems(QUIET + "2026-12-16T09:00:00Z start load=1.0 2.0\n2026-12-16T09:00:01Z end x rc=0\n") != [],
          "start whose third field is a key=value is a nameless start")
    check(problems(QUIET + "2026-12-16T09:00:00Z end\n") != [], "end without a name is refused")
    check(problems(QUIET + "2026-12-16T09:00:00Z end ghost rc=0\n") != [], "end without a start is refused")
    check(problems(QUIET + "2026-12-16T09:00:00Z start other\n2026-12-16T09:00:00Z end ghost rc=0\n") != [],
          "end naming a different line is refused")
    part = QUIET + ("2026-12-16T09:00:00Z part 12 started (lines >= 450)\n"
                    "2026-12-16T09:00:01Z start c1\n2026-12-16T09:00:02Z end c1 rc=0\n")
    check(any("part(s) 12" in p for p in problems(part)), "open runner part between cells is refused")
    check(problems(part + "2026-12-16T10:00:00Z part 12 finished\n2026-12-16T10:00:01Z start n\n"
                   "2026-12-16T10:00:01Z end n\n") == [], "finished runner part is admitted")
    check(any("not an end line" in p for p in problems(QUIET + "2026-12-16T09:00:00Z part 9 finished\n")),
          "last line other than end is refused")
    check(refused(devguard.quiet, []) is not None, "missing log is refused")
    with tempfile.TemporaryDirectory() as t:
        empty = Path(t) / "quiet-window.log"
        empty.write_text("")
        check(refused(devguard.quiet, [empty]) is not None, "empty log file is refused")
        check(refused(devguard.quiet, [Path(t) / "absent.log"]) is not None, "unreadable log path is refused")
    for log in real_logs:
        found = devguard.scan(log.read_text(), str(log))
        grammar = [p for p in found if "unparsable" in p or "without" in p]
        check(not grammar, f"real log has no unparsable or unmatched lines: {log}")
        print("    current state:", "quiet" if not found else "; ".join(found), flush=True)


def held_elsewhere(path):
    fd = os.open(path, os.O_RDONLY)
    fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    return fd


def free(path):
    fd = os.open(path, os.O_RDONLY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        return True
    except BlockingIOError:
        return False
    finally:
        os.close(fd)


def test_slots(root):
    a, b = root / "canonical" / "dev.slot", root / "legacy" / "dev.slot"
    fds = devguard.acquire([a, b])
    check(not free(a) and not free(b), "both slots held after acquire")
    for fd in fds:
        os.close(fd)
    check(free(a) and free(b), "both slots released on close")
    other = held_elsewhere(a)
    message = refused(devguard.acquire, [a, b])
    check(message is not None and "busy" in message, "canonical slot busy is refused")
    check(free(b), "legacy slot untouched when the canonical one is busy")
    os.close(other)
    other = held_elsewhere(b)
    message = refused(devguard.acquire, [a, b])
    check(message is not None and "busy" in message, "legacy slot busy is refused")
    check(free(a), "canonical slot released after the legacy one was busy")
    os.close(other)
    missing = root / "canonical" / "absent.slot"
    check(refused(devguard.acquire, [missing, b]) is not None and not missing.exists(),
          "missing slot is refused and not created")
    link = root / "canonical" / "link.slot"
    link.symlink_to(a)
    check("symbolic link" in (refused(devguard.acquire, [link, b]) or ""), "symlinked slot is refused (O_NOFOLLOW)")
    loose = root / "loose"
    loose.mkdir()
    (loose / "dev.slot").touch()
    os.chmod(loose, 0o777)
    check("writable" in (refused(devguard.acquire, [loose / "dev.slot", b]) or ""),
          "slot in a world-writable directory is refused")
    os.chmod(loose, 0o775)
    check("writable" in (refused(devguard.acquire, [loose / "dev.slot", b]) or ""),
          "slot in a group-writable directory is refused")
    os.chmod(loose, 0o700)
    via = root / "via"
    via.symlink_to(root / "canonical")
    check("real directory" in (refused(devguard.acquire, [via / "dev.slot", b]) or ""),
          "slot behind a symlinked directory is refused")
    return a, b


def append(path, text):
    with open(path, "a") as stream:
        stream.write(text)


def guarded(argv, slots, logs, env=None, **kw):
    return devguard.run(argv, slots=slots, logs=logs, env=env, **kw)


def child(code):
    return [PY, "-B", "-c", code]


def test_run(root, a, b, log):
    slots = [a, b]
    check(guarded(child("import sys; sys.exit(7)"), slots, [log]) == 7, "child exit status is propagated")
    check(guarded(child("import os,signal; os.kill(os.getpid(), signal.SIGTERM)"), slots, [log]) == 128 + 15,
          "child death by signal maps to 128+N")
    probe = ("import fcntl,os,sys\n"
             f"paths={[str(a), str(b)]!r}\n"
             "fds=[int(x) for x in os.environ['P4_DEVGUARD_FDS'].split(',')]\n"
             "for p in paths:\n"
             "    fd=os.open(p,os.O_RDONLY)\n"
             "    try:\n"
             "        fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB); sys.exit(3)\n"
             "    except BlockingIOError: pass\n"
             "for fd in fds: os.fstat(fd)\n"
             "sys.exit(0 if os.environ.get('PYTHONDONTWRITEBYTECODE')=='1' else 4)\n")
    check(guarded(child(probe), slots, [log]) == 0, "slots stay held while the child runs; descriptors inherited")
    check(free(a) and free(b), "slots released after the child exits")
    nested = (f"import sys; sys.path.insert(0,{str(HERE)!r}); import devguard\n"
              f"sys.exit(devguard.run([sys.executable,'-c','pass'],slots={[str(a), str(b)]!r},logs=[{str(log)!r}]))")
    check(guarded(child(nested), slots, [log]) == 0, "nested guard reuses the inherited slots")
    fresh = (f"import sys; sys.path.insert(0,{str(HERE)!r}); import devguard\n"
             f"sys.exit(devguard.run([sys.executable,'-c','pass'],slots={[str(a), str(b)]!r},"
             f"logs=[{str(log)!r}],env={{'PATH':'/usr/bin:/bin'}}))")
    check(guarded(child(fresh), slots, [log]) == devguard.REFUSED,
          "a fresh guard inside a guarded job is refused (slot busy)")
    other = held_elsewhere(a)
    check(guarded(child("pass"), slots, [log]) == devguard.REFUSED, "busy slot refuses the command")
    os.close(other)
    bad = root / "open.log"
    bad.write_text(QUIET + "2026-12-16T09:00:00Z start bench\n")
    check(guarded(child("import sys; sys.exit(0)"), slots, [bad]) == devguard.REFUSED, "open window refuses")
    bad.write_text(QUIET + "2026-12-16T09:00:00Z start\n2026-12-16T09:00:01Z end bench\n")
    check(guarded(child("pass"), slots, [bad]) == devguard.REFUSED, "nameless start refuses")
    bad.write_text(QUIET + "2026-12-16T09:00:00Z start x\n2026-12-16T09:00:01Z start x\n"
                   "2026-12-16T09:00:02Z end x\n")
    check(guarded(child("pass"), slots, [bad]) == devguard.REFUSED, "duplicate start refuses")
    check(guarded(child("pass"), slots, []) == devguard.REFUSED, "missing log refuses")
    check(guarded(child("pass"), slots, [log, root / "absent.log"]) == devguard.REFUSED,
          "one unreadable log among several refuses")

    live = root / "live.log"
    live.write_text(QUIET)
    threading.Timer(0.6, append, (live, "2026-12-16T09:00:00Z start bench\n")).start()
    began = time.monotonic()
    status = guarded(child("import time; time.sleep(30)"), slots, [live], grace=2.0)
    check(status == devguard.REFUSED and time.monotonic() - began < 6, "window opening mid-run stops the child")
    live.write_text(QUIET)
    threading.Timer(0.6, append, (live, "2026-12-16T09:00:00Z start bench\n")).start()
    began = time.monotonic()
    stubborn = "import signal,time; signal.signal(signal.SIGTERM, signal.SIG_IGN); time.sleep(60)"
    status = guarded(child(stubborn), slots, [live], grace=1.5)
    took = time.monotonic() - began
    check(status == devguard.REFUSED and 1.5 < took < 10, f"SIGTERM escalates to SIGKILL after the grace ({took:.1f} s)")
    check(free(a) and free(b), "slots released after a forced stop")
    replaced = root / "rep"
    replaced.mkdir(mode=0o700)
    (replaced / "dev.slot").touch()
    (replaced / "spare").touch()
    threading.Timer(0.6, os.replace, (replaced / "spare", replaced / "dev.slot")).start()
    status = guarded(child("import time; time.sleep(30)"), [replaced / "dev.slot", b], [log], grace=2.0)
    check(status == devguard.REFUSED, "slot file replaced while held stops the child")


def test_skip(root, a, b, log):
    gone = [root / "nowhere" / "dev.slot", root / "nowhere2" / "dev.slot"]
    ci = {"GITHUB_ACTIONS": "true", "PATH": os.environ.get("PATH", "")}
    local = {"PATH": os.environ.get("PATH", "")}
    check(devguard.skip_reason(gone, [], ci, "darwin") is not None, "CI runner without log or slot skips")
    check(devguard.skip_reason(gone, [], local, "linux") is not None, "non-macOS host without log or slot skips")
    check(devguard.skip_reason(gone, [log], ci, "darwin") is None, "CI variable with a log present does not skip")
    check(devguard.skip_reason(gone, [log], local, "linux") is None, "non-macOS host with a log does not skip")
    check(devguard.skip_reason([a, gone[1]], [], ci, "darwin") is None, "CI variable with a slot present does not skip")
    check(devguard.skip_reason(gone, [], local, "darwin") is None, "macOS without CI variable never skips")
    check(guarded(child("import sys; sys.exit(5)"), gone, [], env=ci, platform="darwin") == 5,
          "skipped command still runs and keeps its status")
    check(guarded(child("pass"), gone, [], env=local, platform="darwin") == devguard.REFUSED,
          "macOS without CI variable and without log refuses")
    check(guarded(child("pass"), slots=[a, b], logs=[], env=ci, platform="darwin") == devguard.REFUSED,
          "CI variable on a host with slots but no log refuses")


def test_shims(root):
    home = root / "home"
    (home / "Kolmo-Reviews" / "review-x" / "evidence").mkdir(parents=True)
    env = dict(os.environ, HOME=str(home), PATH=os.environ.get("PATH", ""))
    env.pop("GITHUB_ACTIONS", None)
    env.pop("P4_DEVGUARD_FDS", None)
    marker = root / "ran"
    touch = ["touch", str(marker)]
    cases = {
        "phase4e/guard.sh": ["sh", "-c", '. ./guard.sh; run "$@"; echo after', "sh", *touch],
        "phase4d/idle.py": [PY, "-B", str(NATIVE / "phase4d/idle.py"), *touch],
        "phase4c/model/idle.sh": ["sh", str(NATIVE / "phase4c/model/idle.sh"), *touch],
        "devguard.py": [PY, "-B", str(HERE / "devguard.py"), *touch],
    }
    cwd = {"phase4e/guard.sh": NATIVE / "phase4e"}
    log = home / "Kolmo-Reviews" / "review-x" / "evidence" / "quiet-window.log"
    for state, text in (("no log", None), ("open window", QUIET + "2026-12-16T09:00:00Z start bench\n"),
                        ("quiet log but no inherited slots", QUIET)):
        if text is None:
            if log.exists():
                log.unlink()
        else:
            log.write_text(text)
        for name, argv in cases.items():
            if text == QUIET:
                break
            done = subprocess.run(argv, cwd=cwd.get(name, root), env=env, capture_output=True, text=True)
            check(done.returncode == devguard.REFUSED and not marker.exists() and "after" not in done.stdout,
                  f"{name} refuses with {state} ({done.returncode})")
        for name, module in (("anchors", NATIVE / "phase4cdef/qualification"), ("replay", NATIVE / "phase4f")):
            code = (f"import sys; sys.path.insert(0,{str(module)!r}); import {name}\n"
                    f"try:\n    {name}.idle()\nexcept BaseException as error:\n"
                    "    sys.exit(75 if 'exclusive queue' in str(error) or 'quiet window' in str(error) else 1)\n")
            done = subprocess.run([PY, "-B", "-c", code], env=env, capture_output=True, text=True)
            check(done.returncode == 75, f"{name}.idle() refuses with {state} ({done.returncode} {done.stderr[-200:]!r})")


def main():
    if not __debug__:
        raise SystemExit("selftest: run without -O")
    real_logs = devguard.default_logs()
    test_scan(real_logs)
    with tempfile.TemporaryDirectory(prefix="devguard-selftest.") as t:
        root = Path(t).resolve()
        os.chmod(root, 0o700)
        for name in ("canonical", "legacy"):
            (root / name).mkdir(mode=0o700)
            (root / name / "dev.slot").touch()
        a, b = test_slots(root)
        log = root / "quiet-window.log"
        log.write_text(QUIET)
        test_run(root, a, b, log)
        test_skip(root, a, b, log)
        test_shims(root)
    print(f"{count - len(failures)} of {count} checks passed")
    if failures:
        print("SELFTEST FAILED")
        return 1
    print("SELFTEST PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
