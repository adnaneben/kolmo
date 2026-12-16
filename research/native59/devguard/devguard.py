#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Shared guard for untimed development work on the Mac timing host.

    python3 -B research/native59/devguard/devguard.py COMMAND [ARG...]
    python3 -B research/native59/devguard/devguard.py --check

Written 2026-12-16 for review findings B155-1 and lane E m1-m3. Every
research guard variant now delegates here. Two older files are not this
guard and are kept byte-identical because locked studies pin their bytes:
phase4cdef/guard.py (a log poll, no lock) and phase4i8store/guarded.py
(the legacy slot only). Evidence produced through them predates this guard.

Admission. The coordinator's queue runner holds both development slots with
a blocking flock(LOCK_EX) for the whole of every timed line. This guard
takes both slots non-blocking, the canonical one first, and refuses when
either is busy. Each slot is opened with O_NOFOLLOW and never created; its
directory must be a real directory owned by this user and writable by
nobody else. It then requires every quiet-window log to be quiet:

  - the log exists, is readable and is not empty;
  - every line starts with a UTC timestamp and has a second field;
  - start and end lines carry a name; a start without a name, an end
    without a name and an end without a matching start are refused;
  - open timing lines are counted as a multiset, so a second `start X`
    stays open after one `end X`;
  - a runner `part N started` (or resumed) without `part N finished` is open;
  - the last line's second field is exactly `end`.

Holding. The slot descriptors are inherited by the child, so the slots stay
held while the child or any descendant keeps them, even if this process is
killed. Logs and slot identity are re-checked every POLL seconds. When the
window opens or a slot file is replaced, the child's process group gets
SIGTERM, then SIGKILL after GRACE seconds; no wait is unbounded. A guard
started under another guard (P4_DEVGUARD_FDS) checks that the inherited
descriptors hold both slots instead of locking again.

Skip. Only when no quiet-window log and no slot file exists on this host,
and the host is a GitHub Actions runner (GITHUB_ACTIONS=true) or is not
macOS, does the command run without the guard.

Exit status: the command's own status (128+N after signal N), or 75 when
the guard refuses or stops it.
"""
from collections import Counter
import ctypes
import errno
import fcntl
import os
from pathlib import Path
import re
import signal
import stat
import subprocess
import sys
import time

REFUSED = 75
POLL = 0.25
GRACE = 10.0
REAP = 5.0
LEGACY = Path("/private/tmp/kolmo4i-7729329661/dev.slot")
REVIEW = "review-20261119T083610Z.J62kQD"
LOG_GLOB = "Kolmo-Reviews/review-*/evidence/quiet-window.log"
FDS_ENV = "P4_DEVGUARD_FDS"
LAST_ENV = "P4_DEVGUARD_LAST"
QOS_CLASS_BACKGROUND = 0x09
TIMESTAMP = re.compile(r"\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ\Z")
PART = re.compile(r"\bpart (\d+) (started|resumed|finished)\b", re.IGNORECASE)


class Refused(Exception):
    """The guard will not admit, or will no longer hold, the command."""


def canonical(env=None):
    env = os.environ if env is None else env
    value = env.get("KOLMO_DEV_SLOT")
    if value is None:
        return Path.home() / "Kolmo-Reviews" / REVIEW / "locks" / "dev.slot"
    if not value or not os.path.isabs(value):
        raise Refused("KOLMO_DEV_SLOT must be an absolute path")
    return Path(value)


def default_slots(env=None):
    return [canonical(env), LEGACY]


def default_logs():
    return sorted(Path.home().glob(LOG_GLOB))


def scan(text, name="log"):
    """Problems that make this log not quiet. An empty list means quiet."""
    if not text.strip():
        return [f"{name} is empty"]
    lines = text.split("\n")
    if lines[-1] == "":
        lines.pop()
    lines_open = Counter()
    parts = {}
    for number, line in enumerate(lines, 1):
        fields = line.split()
        where = f"{name}:{number}"
        if len(fields) < 2 or not TIMESTAMP.match(fields[0]):
            return [f"{where}: unparsable line {line[:80]!r}"]
        verb = fields[1]
        if verb in ("start", "end"):
            if len(fields) < 3 or "=" in fields[2]:
                return [f"{where}: {verb} line without a name"]
            label = fields[2]
            if verb == "start":
                lines_open[label] += 1
            elif lines_open[label] == 0:
                return [f"{where}: end {label} without a matching start"]
            else:
                lines_open[label] -= 1
        else:
            for part, state in PART.findall(line):
                parts[part] = state.lower() != "finished"
    problems = []
    active = sorted(label for label, count in lines_open.items() if count)
    if active:
        problems.append(f"{name}: open timing line(s) "
                        + ", ".join(f"{label} x{lines_open[label]}" for label in active))
    running = sorted((p for p, state in parts.items() if state), key=int)
    if running:
        problems.append(f"{name}: runner part(s) {', '.join(running)} started and not finished")
    if lines[-1].split()[1] != "end":
        problems.append(f"{name}: last line is not an end line")
    return problems


def quiet(logs):
    """Raise Refused unless every log is present and quiet. Returns the last line seen."""
    if not logs:
        raise Refused("no quiet-window log found; refusing to run unguarded")
    last = ""
    for log in logs:
        try:
            text = Path(log).read_text()
        except (OSError, UnicodeDecodeError) as error:
            raise Refused(f"cannot read {log}: {error}")
        problems = scan(text, str(log))
        if problems:
            raise Refused("timing may be active: " + "; ".join(problems))
        last = text.rstrip("\n").rsplit("\n", 1)[-1]
    return last


def check_directory(path):
    folder = Path(path).parent
    try:
        info = os.lstat(folder)
    except FileNotFoundError:
        raise Refused(f"slot directory {folder} is missing")
    if stat.S_ISLNK(info.st_mode) or not stat.S_ISDIR(info.st_mode):
        raise Refused(f"slot directory {folder} is not a real directory")
    if info.st_uid != os.getuid():
        raise Refused(f"slot directory {folder} is not owned by uid {os.getuid()}")
    if info.st_mode & 0o022:
        raise Refused(f"slot directory {folder} is group- or world-writable")


def same_file(fd, path):
    try:
        info = os.lstat(path)
    except OSError:
        return False
    held = os.fstat(fd)
    return not stat.S_ISLNK(info.st_mode) and (info.st_dev, info.st_ino) == (held.st_dev, held.st_ino)


def open_slot(path):
    check_directory(path)
    try:
        fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | getattr(os, "O_CLOEXEC", 0))
    except FileNotFoundError:
        raise Refused(f"slot {path} is missing; the guard never creates slots")
    except OSError as error:
        if error.errno in (errno.ELOOP, errno.EMLINK):
            raise Refused(f"slot {path} is a symbolic link")
        raise Refused(f"cannot open slot {path}: {error}")
    info = os.fstat(fd)
    if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid():
        os.close(fd)
        raise Refused(f"slot {path} is not a regular file owned by uid {os.getuid()}")
    return fd


def lock(fd, path):
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        raise Refused(f"development slot {path} is busy: a timed line or another guarded job holds it")
    except OSError as error:
        raise Refused(f"cannot lock slot {path}: {error}")


def acquire(slots):
    """Lock every slot in order without blocking. Returns the open descriptors."""
    fds = []
    try:
        for path in slots:
            fds.append(open_slot(path))
            lock(fds[-1], path)
            if not same_file(fds[-1], path):
                raise Refused(f"slot {path} was replaced while it was being locked")
        return fds
    except BaseException:
        for fd in fds:
            os.close(fd)
        raise


def inherited(slots, env):
    """Descriptors passed down by an enclosing guard, after checking they hold every slot."""
    spec = env.get(FDS_ENV)
    if spec is None:
        return None
    try:
        fds = [int(x) for x in spec.split(",")]
    except ValueError:
        raise Refused(f"malformed {FDS_ENV}")
    if len(fds) != len(slots):
        raise Refused(f"{FDS_ENV} does not name one descriptor per slot")
    for fd, path in zip(fds, slots):
        try:
            os.fstat(fd)
        except OSError:
            raise Refused(f"inherited guard descriptor {fd} is not open")
        if not same_file(fd, path):
            raise Refused(f"inherited guard descriptor {fd} is not slot {path}")
        lock(fd, path)
    return fds


def poll(env=None):
    """For harnesses with their own loop. Raise Refused unless this process runs under
    devguard.py, still holds both slots and every log is quiet. Takes no slot itself."""
    env = os.environ if env is None else env
    slots = default_slots(env)
    logs = default_logs()
    if skip_reason(slots, logs, env):
        return
    quiet(logs)
    if inherited(slots, env) is None:
        raise Refused("run this harness under research/native59/devguard/devguard.py")


def background():
    if sys.platform != "darwin":
        return
    status = ctypes.CDLL(None).pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0)
    if status:
        raise Refused(f"cannot set background QoS (status {status})")


def skip_reason(slots, logs, env, platform=None):
    platform = sys.platform if platform is None else platform
    ci = env.get("GITHUB_ACTIONS") == "true"
    if logs or not (ci or platform != "darwin"):
        return None
    if any(os.path.lexists(path) for path in slots):
        return None
    return "no quiet-window log or slot on this " + ("GitHub Actions runner" if ci else platform + " host")


def group_alive(pgid):
    try:
        os.killpg(pgid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


def signal_group(pgid, number):
    try:
        os.killpg(pgid, number)
    except ProcessLookupError:
        pass


def stop(child, grace=GRACE):
    """SIGTERM the child's group, SIGKILL after `grace` seconds. Never waits without limit."""
    signal_group(child.pid, signal.SIGTERM)
    deadline = time.monotonic() + grace
    while time.monotonic() < deadline:
        if child.poll() is not None and not group_alive(child.pid):
            return True
        time.sleep(0.05)
    signal_group(child.pid, signal.SIGKILL)
    try:
        child.wait(timeout=REAP)
    except subprocess.TimeoutExpired:
        print(f"devguard: process {child.pid} survived SIGKILL for {REAP} s", file=sys.stderr)
        return False
    return True


def sweep(pgid, grace=GRACE):
    """After the command exits, stop anything left in its process group."""
    if group_alive(pgid):
        signal_group(pgid, signal.SIGTERM)
        deadline = time.monotonic() + grace
        while group_alive(pgid) and time.monotonic() < deadline:
            time.sleep(0.05)
        signal_group(pgid, signal.SIGKILL)


class Interrupted(BaseException):
    pass


def _interrupt(number, _frame):
    raise Interrupted(number)


def run(argv, slots=None, logs=None, env=None, poll=POLL, grace=GRACE, platform=None):
    """Admit, run and hold. Returns the exit status for this process."""
    env = dict(os.environ if env is None else env)
    find_logs = (lambda: list(logs)) if logs is not None else default_logs
    try:
        slots = default_slots(env) if slots is None else [Path(p) for p in slots]
        reason = skip_reason(slots, find_logs(), env, platform)
        if reason:
            print(f"devguard: skipped, {reason}", file=sys.stderr, flush=True)
            if not argv:
                return 0
            status = subprocess.call(argv, env=env)
            return status if status >= 0 else 128 - status
        quiet(find_logs())
        fds = inherited(slots, env)
        owned = fds is None
        if owned:
            fds = acquire(slots)
    except Refused as error:
        print(f"devguard: refused: {error}", file=sys.stderr, flush=True)
        return REFUSED
    try:
        last = quiet(find_logs())
        background()
        if not argv:
            print("devguard: admissible", flush=True)
            return 0
        child_env = dict(env, PYTHONDONTWRITEBYTECODE="1", **{FDS_ENV: ",".join(map(str, fds)), LAST_ENV: last})
        try:
            child = subprocess.Popen(argv, env=child_env, pass_fds=fds, start_new_session=True)
        except OSError as error:
            print(f"devguard: cannot start {argv[0]}: {error}", file=sys.stderr)
            return 127
        handled = (signal.SIGINT, signal.SIGTERM, signal.SIGHUP)
        previous = {n: signal.signal(n, _interrupt) for n in handled}
        try:
            while True:
                try:
                    status = child.wait(timeout=poll)
                    break
                except subprocess.TimeoutExpired:
                    pass
                for fd, path in zip(fds, slots):
                    if not same_file(fd, path):
                        raise Refused(f"slot {path} was removed or replaced while held")
                quiet(find_logs())
        except (Refused, Interrupted) as caught:
            for number in handled:
                signal.signal(number, signal.SIG_IGN)
            why = (f"signal {caught.args[0]}" if isinstance(caught, Interrupted) else str(caught))
            print(f"devguard: stopping process group {child.pid}: {why}", file=sys.stderr, flush=True)
            stop(child, grace)
            return 128 + caught.args[0] if isinstance(caught, Interrupted) else REFUSED
        finally:
            for number in handled:
                signal.signal(number, signal.SIG_IGN)
            if child.poll() is None:
                stop(child, grace)
            sweep(child.pid, grace)
            for number, handler in previous.items():
                signal.signal(number, handler)
        return status if status >= 0 else 128 - status
    except Refused as error:
        print(f"devguard: refused: {error}", file=sys.stderr, flush=True)
        return REFUSED
    finally:
        if owned:
            for fd in fds:
                os.close(fd)


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if argv[:1] == ["--"]:
        argv = argv[1:]
    elif argv == ["--check"]:
        argv = []
    elif not argv or argv[0].startswith("-"):
        print(__doc__.split("\n\n")[0], file=sys.stderr)
        return 2
    return run(argv)


if __name__ == "__main__":
    sys.exit(main())
