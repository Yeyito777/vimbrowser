#!/usr/bin/env python3
"""Estimate the link fallout ("stub surface") of cutting a GN subtree.

  scripts/debloat-stub-surface.py index  out/Release_GN_x64
  scripts/debloat-stub-surface.py query  out/Release_GN_x64 out/Verify_GN_x64 //chrome/browser/glic:impl [...]

`index` runs llvm-nm over the built objects of the layers that can call into
Chrome features (chrome, components, cef, extensions, content, services) and
caches their undefined-symbol references. `query` takes the dominator subtree
of each target (from out/Verify_GN_x64/project.json, see
debloat-dominators.py), finds the strong symbols those targets define, and
reports which of them objects *outside* the subtree reference: that is what
you must stub, guard or keep when you drop the subtree from the graph.
"""
import collections, glob, os, pickle, subprocess, sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(REPO, 'backend', 'chromium')
NM = os.path.join(SRC, 'third_party/llvm-build/Release+Asserts/bin/llvm-nm')
FILT = os.path.join(SRC, 'third_party/llvm-build/Release+Asserts/bin/llvm-cxxfilt')
LAYERS = ('apps', 'chrome', 'components', 'cef', 'extensions', 'content', 'services', 'ui', 'device', 'media', 'gpu', 'cc', 'net', 'storage', 'mojo', 'pdf', 'third_party/blink')


def outdir(p):
    return p if os.path.isabs(p) else os.path.join(SRC, p)


def target_of(obj_rel):
    # obj/<dir...>/<target>/<file>.o
    parts = obj_rel.split('/')
    return '//' + '/'.join(parts[1:-2]) + ':' + parts[-2]


def nm(paths, flags):
    out = subprocess.run([NM, '-P', '--no-sort', *flags, *paths],
                         capture_output=True, text=True, errors='replace').stdout
    cur = None
    for line in out.splitlines():
        if line.endswith(':') and ' ' not in line:
            cur = line[:-1]
            continue
        f = line.split(' ')
        if len(f) >= 2:
            yield cur, f[0], f[1]


def objects(out, layers):
    res = []
    for layer in layers:
        res += glob.glob(os.path.join(out, 'obj', layer, '**', '*.o'), recursive=True)
    return res


def index(out):
    objs = objects(out, LAYERS)
    undef = collections.defaultdict(set)  # target -> symbols
    for i in range(0, len(objs), 400):
        batch = objs[i:i + 400]
        for path, sym, typ in nm(batch, ['--undefined-only']):
            if path:
                undef[target_of(os.path.relpath(path, out))].add(sym)
    pickle.dump(dict(undef), open(os.path.join(out, '.stub_surface_index.pkl'), 'wb'))
    print(f'indexed {len(objs)} objects, {len(undef)} targets')


def subtree(verify, target):
    r = subprocess.run([sys.executable, os.path.join(REPO, 'scripts/debloat-dominators.py'),
                        verify, '--subtree', target], capture_output=True, text=True)
    return [l.strip() for l in r.stdout.splitlines() if l.startswith('//')]


def query(out, verify, targets):
    undef = pickle.load(open(os.path.join(out, '.stub_surface_index.pkl'), 'rb'))
    for t in targets:
        members = set(subtree(verify, t))
        objs = []
        for m in members:
            if '(' in m:
                continue  # non-default toolchain
            d, name = m[2:].split(':')
            objs += glob.glob(os.path.join(out, 'obj', d, name, '*.o'))
        defs = set()
        for i in range(0, len(objs), 400):
            for _, sym, typ in nm(objs[i:i + 400], ['--defined-only']):
                if typ in ('T', 'D', 'B', 'R', 'W', 'V'):
                    defs.add(sym)
        refs = collections.defaultdict(set)
        for tgt, syms in undef.items():
            if tgt in members:
                continue
            for s in syms & defs:
                refs[s].add(tgt)
        callers = collections.Counter(c for cs in refs.values() for c in cs)
        print(f'== {t}: {len(members)} targets, {len(objs)} objects, '
              f'{len(refs)} symbols referenced from outside by {len(callers)} targets')
        for c, n in callers.most_common(12):
            print(f'   {n:5d} refs from {c}')
        names = sorted(refs)[:400]
        dem = subprocess.run([FILT], input='\n'.join(names), capture_output=True, text=True).stdout.splitlines()
        for d in dem[:25]:
            print('     ', d[:150])


if __name__ == '__main__':
    if sys.argv[1] == 'index':
        index(outdir(sys.argv[2]))
    else:
        query(outdir(sys.argv[2]), sys.argv[3], sys.argv[4:])
