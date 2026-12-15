"""Pin-exact library builds and separate trace overlays. No timing instrumentation."""
import hashlib
import os
from pathlib import Path
import platform
import shutil
import subprocess as sp
import sys

HERE = Path(__file__).resolve().parent
PINS = {
    'M': '8e2d15029a09eebb9060f473a774c944774304c8',
    'R': 'ab747ee3a732ebac64b02edee31eacd9cd9f2f2a',
    'R0': 'a2e430fed2fbc6dc357a78651cadf0e1fed611f2',
}
FLAGS = ['-O3', '-mcpu=native'] if platform.system() == 'Darwin' else ['-O3', '-march=native', '-fno-plt']
FLAGS += ['-ffp-contract=off']
CC = 'cc'
ENV = {k:v for k,v in os.environ.items() if not k.startswith(('KOLMO_', 'MAKE')) and
       k not in ('CFLAGS', 'LDFLAGS', 'CPPFLAGS', 'NO_ASM', 'GPU', 'ARCH')}


def command(*args, cwd=None, data=None):
    return sp.check_output(args, cwd=cwd, input=data, env=ENV)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def library(out, arm):
    p = out / arm
    p.mkdir(parents=True)
    pin = PINS[arm]
    data = command('git', 'archive', pin, 'src', 'Makefile', 'experimental.mk')
    command('tar', '-xf', '-', data=data, cwd=p)
    (p / '.commit').write_text(pin + '\n')
    args = ['make', '-j1', 'CC=' + CC, 'build/libkolmo.a']
    commands = command(*args, cwd=p)
    if not all(flag.encode() in commands for flag in FLAGS):
        raise RuntimeError('unexpected build flags')
    (p / 'commands.txt').write_bytes(commands)


def trace(out, arm):
    p = out / arm
    overlay = p / 'trace'
    shutil.copytree(p / 'src', overlay / 'src')
    src = overlay / 'src/codecs/codec.c'
    target = 'return c && c->compress ? c->compress(x, level, in, n, out, cap) : 0;'
    original = src.read_text()
    if original.count(target) != 1:
        raise ValueError('unknown dispatch')
    src.write_text(original.replace(target, '''size_t p4_z = c && c->compress ? c->compress(x, level, in, n, out, cap) : 0;
    extern void p4_trace(int, int, int, size_t, size_t, size_t, const unsigned char *, const unsigned char *);
    p4_trace(codec, level, x ? x->threads : 0, n, cap, p4_z, in, out);
    return p4_z;'''))
    cmd = [CC, *FLAGS, '-ffp-contract=off', '-Isrc', '-c', 'src/kolmo.c', '-o', 'trace.o']
    command(*cmd, cwd=overlay)
    (p / 'trace.txt').write_text(' '.join(cmd) + '\n')


def link(out, arm):
    p = out / arm
    shutil.copyfile(HERE / 'driver.c', p / 'driver.c')
    lines = []
    for name, extra in [('clean', []), ('diagnostic', ['trace/trace.o'])]:
        opts = ['-Wl,-dead_strip'] if platform.system() == 'Darwin' else ['-Wl,--gc-sections']
        cmd = [CC, *FLAGS, '-Wall', '-Wextra', '-Werror', '-Isrc', 'driver.c', *extra,
               'build/libkolmo.a', '-o', name, *opts, '-lpthread', '-lm']
        command(*cmd, cwd=p)
        lines.append(' '.join(cmd))
    (p / 'link.txt').write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    out = Path(sys.argv[1])
    if not out.is_absolute():
        raise ValueError('absolute path required')
    jobs = {'library': library, 'trace': trace, 'link': link}
    if len(sys.argv) == 4:
        jobs[sys.argv[2]](out, sys.argv[3])
    elif len(sys.argv) == 2:
        out.mkdir(exist_ok=True)
        if any(out.iterdir()):
            raise ValueError('empty scratch path required')
        for arm in PINS:
            for job in jobs.values():
                job(out, arm)
    else:
        raise ValueError('build.sh ABS_OUTPUT [library|trace|link M|R|R0]')
