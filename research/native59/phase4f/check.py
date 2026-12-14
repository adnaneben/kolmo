#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check boundary cases with regular and instrumented builds, serially."""
import subprocess
from replay import HERE, background, idle

background()
build = HERE / 'build'
build.mkdir(exist_ok=True)
for label, flags in [('strict', ['-O2']),
                     ('asan-ubsan', ['-O1', '-g', '-fsanitize=address,undefined',
                                     '-fno-sanitize-recover=all', '-fno-omit-frame-pointer'])]:
    idle()
    exe = build / label
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', *flags,
                    HERE / 'route.c', HERE / 'route_test.c', '-o', exe], check=True)
    idle()
    print(label, flush=True)
    subprocess.run([exe], check=True)
