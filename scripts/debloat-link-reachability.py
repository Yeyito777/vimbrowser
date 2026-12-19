#!/usr/bin/env python3
"""Object-level link reachability inside a GN subtree (read-only analysis).

  scripts/debloat-link-reachability.py out/Release_GN_x64 out/Verify_GN_x64 //chrome:dependencies
        (or several comma-separated targets, analysed as one subtree)
        [--replace path_substring=/path/new.o ...]  # use new.o's references for that object
        [--dump-dead FILE]           # write link-dead object paths
        [--cut path_substring ...]   # simulate gutting hub objects (ignore their refs); must be last

Roots: objects in the subtree that define a symbol referenced from outside it
(e.g. by //cef:libcef_static, per debloat-stub-surface.py's index), plus every
object with a static initializer (_GLOBAL__sub_I_*), which the linker keeps.
Walks undefined -> defining-object edges inside the subtree. Objects never
reached are link-dead: removing them (or whole targets made only of them)
from the build cannot cause undefined symbols. Prints dead objects per target.
Symbols are hashed to 64-bit ints to keep memory small.
"""
import collections, glob, os, pickle, subprocess, sys, zlib
REPLACE = []
DUMP = None

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(REPO, 'backend', 'chromium')
NM = os.path.join(SRC, 'third_party/llvm-build/Release+Asserts/bin/llvm-nm')


def h(s):
    return zlib.crc32(s.encode()) << 32 | zlib.adler32(s.encode())


def main():
    out = os.path.join(SRC, sys.argv[1])
    verify, root_target = sys.argv[2], sys.argv[3]
    cuts = sys.argv[sys.argv.index('--cut') + 1:] if '--cut' in sys.argv else []
    global REPLACE, DUMP
    REPLACE = [a.split('=', 1) for i, a in enumerate(sys.argv)
               if i > 0 and sys.argv[i - 1] == '--replace']
    DUMP = sys.argv[sys.argv.index('--dump-dead') + 1] if '--dump-dead' in sys.argv else None
    cache = os.path.join(out, '.reach_cache_%08x.pkl' % zlib.crc32(root_target.encode()))
    if os.path.exists(cache):
        objs, defs, undefs, roots0 = pickle.load(open(cache, 'rb'))
        return analyze(objs, defs, undefs, set(roots0), cuts)
    sub_args = [a for t in root_target.split(',') for a in ('--subtree', t)]
    members = subprocess.run([sys.executable, os.path.join(REPO, 'scripts/debloat-dominators.py'),
                              verify, *sub_args], capture_output=True, text=True).stdout.split()
    members = list(dict.fromkeys(members))
    members = [m for m in members if m.startswith('//') and '(' not in m]
    objs = []
    for m in members:
        d, name = m[2:].split(':')
        for o in glob.glob(os.path.join(out, 'obj', d, name, '*.o')):
            objs.append((m, o))
    print(f'{root_target}: {len(members)} targets, {len(objs)} objects', flush=True)
    defs = {}                      # symbol hash -> object index
    undefs = [None] * len(objs)
    roots = set()
    for i in range(0, len(objs), 300):
        batch = objs[i:i + 300]
        idx = {o: i + k for k, (_, o) in enumerate(batch)}
        r = subprocess.run([NM, '-P', '--no-sort', *[o for _, o in batch]],
                           capture_output=True, text=True, errors='replace').stdout
        cur = None
        u = collections.defaultdict(list)
        for line in r.splitlines():
            if line.endswith(':') and ' ' not in line:
                cur = idx.get(line[:-1]); continue
            f = line.split(' ')
            if cur is None or len(f) < 2:
                continue
            sym, typ = f[0], f[1]
            if typ == 'U':
                u[cur].append(h(sym))
            elif typ in 'TDBRVW':
                defs.setdefault(h(sym), cur)
            if sym.startswith('_GLOBAL__sub_I'):
                roots.add(cur)
        for k, v in u.items():
            undefs[k] = v
    # external references into the subtree
    index = pickle.load(open(os.path.join(out, '.stub_surface_index.pkl'), 'rb'))
    mset = set(members)
    ext = 0
    for tgt, syms in index.items():
        if tgt in mset:
            continue
        for s in syms:
            o = defs.get(h(s))
            if o is not None:
                roots.add(o); ext += 1
    print(f'roots: {len(roots)} (incl. {ext} external symbol refs)', flush=True)
    pickle.dump((objs, defs, undefs, sorted(roots)), open(cache, 'wb'))
    return analyze(objs, defs, undefs, roots, cuts)


def analyze(objs, defs, undefs, roots, cuts):
    cut = {i for i, (_, o) in enumerate(objs) if any(c in o for c in cuts)}
    undefs = list(undefs)
    for sub, newobj in REPLACE:
        r = subprocess.run([NM, '-P', '--no-sort', '--undefined-only', newobj],
                           capture_output=True, text=True, errors='replace').stdout
        new_u = [h(l.split(' ')[0]) for l in r.splitlines() if ' U' in l]
        hit = [i for i, (_, o) in enumerate(objs) if sub in o]
        for i in hit:
            undefs[i] = new_u
        print(f'replaced refs of {len(hit)} object(s) matching {sub} with {len(new_u)} from {newobj}')
    seen = set(roots)
    todo = list(roots)
    while todo:
        o = todo.pop()
        if o in cut:
            continue
        for s in undefs[o] or ():
            d = defs.get(s)
            if d is not None and d not in seen:
                seen.add(d); todo.append(d)
    dead_by_t = collections.Counter()
    tot_by_t = collections.Counter()
    for i, (m, _) in enumerate(objs):
        tot_by_t[m] += 1
        if i not in seen:
            dead_by_t[m] += 1
    dead = sum(dead_by_t.values())
    if DUMP:
        open(DUMP, 'w').write(''.join(o + '\n' for i, (_, o) in enumerate(objs) if i not in seen))
    print(f'link-reachable objects: {len(seen)}; link-dead: {dead} ({100*dead/len(objs):.1f}%)')
    full = [(n, t) for t, n in dead_by_t.items() if n == tot_by_t[t]]
    print(f'targets entirely link-dead: {len(full)} ({sum(n for n, _ in full)} objects)')
    for n, t in sorted(full, reverse=True)[:60]:
        print(f'  {n:5d}  {t}  [all dead]')
    part = [(n, t) for t, n in dead_by_t.items() if n < tot_by_t[t]]
    print('largest partially dead targets:')
    for n, t in sorted(part, reverse=True)[:40]:
        print(f'  {n:5d}/{tot_by_t[t]:<5d} {t}')


if __name__ == '__main__':
    main()
