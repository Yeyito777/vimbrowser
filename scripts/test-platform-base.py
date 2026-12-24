#!/usr/bin/env python3
"""Run Linux base regression probes from out/Release_GN_x64 after a CEF build.

python3 ../../../../scripts/test-platform-base.py

Reuse the generated flags, modules, libraries and sysroot of an existing small
executable linked against //base. Replace its main only in the temporary link
command, leaving the build outputs and production graph untouched.
"""

import argparse
from pathlib import Path
import shlex
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--histograms-only', action='store_true',
                        help='Also works on a baseline without the new child feature API')
    args = parser.parse_args()
    objects = []
    target = 'transport_security_state_generator'
    spec = Path(f'obj/net/tools/{target}/{target}.ninja')
    flags = {}
    for line in spec.read_text().splitlines():
        if line.startswith(f'build ./{target}: link '):
            objects = line.split(' |', 1)[0].split()[3:]
            if not objects or not objects.pop(0).endswith(f'/{target}.o'):
                raise RuntimeError(f'Unexpected link inputs in {spec}')
        elif ' = ' in line:
            key, value = line.strip().split(' = ', 1)
            flags[key] = shlex.split(value)
    if not objects:
        raise RuntimeError(f'Missing link inputs in {spec}')
    modes = ['histograms', 'memory']
    if args.histograms_only:
        flags['defines'].append('-DPLATFORM_HISTOGRAMS_ONLY')
    else:
        modes.extend(['plain', 'default', 'trials'])
    compiler = '../../third_party/llvm-build/Release+Asserts/bin/clang++'
    programs = {'test-platform-base.cc': [(mode, [f'--mode={mode}']) for mode in modes]}
    if not args.histograms_only:
        programs['test-platform-deque.cc'] = [('circular_deque', [])]
        programs['test-platform-sort.cc'] = [('sort', [])]
    for source, runs in programs.items():
        check(compiler, flags, objects, Path(__file__).with_name(source), runs)


def check(compiler, flags, objects, source, runs):
    with tempfile.TemporaryDirectory() as tmp:
        obj = Path(tmp) / 'test.o'
        binary = Path(tmp) / 'test'
        subprocess.run([compiler, *flags['defines'], *flags['include_dirs'],
                        *flags['cflags'], *flags['cflags_cc'], *flags['module_deps_no_self'],
                        '-c', source, '-o', obj], check=True)
        subprocess.run([compiler, *flags['ldflags'], '-o', binary, obj,
                        '-Wl,--start-group', *objects, '-Wl,--end-group', *flags['libs'],
                        '-Wl,--start-group', *flags['rlibs'], '-Wl,--end-group'], check=True)
        for name, options in runs:
            subprocess.run([binary, *options], check=True, timeout=20)
            print('PASS base', name)


if __name__ == '__main__':
    main()
