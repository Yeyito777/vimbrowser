#!/usr/bin/env python3
"""Whole-build object reachability over every link step (read-only analysis).

  scripts/debloat-whole-link-reachability.py OUT_DIR TARGET[,TARGET...] --dump-dead FILE
        [--replace obj_path=/new.o ...]   # use new.o's symbols for that object

For every link command needed to build TARGET (libcef.so, chrome_sandbox and
every build-time tool such as mksnapshot, torque or protoc, plus separately
shipped shared libraries), the objects on its command line (thin-archive
members expanded) are walked from that link's real roots:

  * the definers of the symbols the output exports (llvm-nm -D on the built
    file; for executables this includes main),
  * every object with an .init_array/.ctors section (static initializers are
    always kept by the linker),
  * every Rust rlib (treated as one opaque, always-live unit).

Undefined symbol -> defining object edges are followed (strong definitions
are preferred over weak/COMDAT ones). An object is link-dead when it is
unreachable in *every* link it appears in, so removing its source cannot
leave an undefined symbol in any binary the build produces. Output: the dead
objects with the source each one is compiled from.
"""
import array, collections, os, re, shlex, subprocess, sys, zlib

LLVM = '../../third_party/llvm-build/Release+Asserts/bin/'
NM, AR, READELF = LLVM + 'llvm-nm', LLVM + 'llvm-ar', LLVM + 'llvm-readelf'
NINJA = '../../../depot_tools/ninja'
REAL_NINJA = '../../third_party/ninja/ninja'


def h(s):
    return zlib.crc32(s) << 32 | zlib.adler32(s)


def batched(seq, n=300):
    for i in range(0, len(seq), n):
        yield seq[i:i + n]


def query_inputs(output):
    """Explicit inputs of the edge producing OUTPUT (real ninja binary)."""
    r = subprocess.run([REAL_NINJA, '-C', '.', '-t', 'query', output],
                       capture_output=True, text=True, errors='replace')
    res, on = [], False
    for l in r.stdout.splitlines():
        s = l.strip()
        if l.startswith('  input:'):
            on = True
        elif l.startswith('  outputs:'):
            on = False
        elif on and not s.startswith('||'):
            # Explicit inputs, plus implicit ones that are link inputs too:
            # Rust rlibs reach the linker as implicit inputs of the edge.
            s = s.lstrip('| ')
            if not l.strip().startswith('|') or s.endswith(('.rlib', '.a', '.o')):
                res.append(s)
    return res


def main():
    out, targets = sys.argv[1], sys.argv[2].split(',')
    dump = sys.argv[sys.argv.index('--dump-dead') + 1]
    replace = dict(a.split('=', 1) for i, a in enumerate(sys.argv)
                   if sys.argv[i - 1] == '--replace')
    os.chdir(out)
    cmds = subprocess.run([NINJA, '-C', '.', '-t', 'commands', *targets],
                          capture_output=True, text=True, errors='replace', check=True).stdout.splitlines()
    src_of = {}
    links = []
    for c in cmds:
        m = re.search(r' -c (\S+) -o (\S+\.o)\b', c)
        if m:
            src_of[m.group(2)] = m.group(1)
            continue
        m = re.search(r'gcc_(so)?link_wrapper\.py.* -o "?([^" ]+)"?', c)
        if not m:
            continue
        toks = shlex.split(c[c.index(' -- ') + 4:])
        items = []
        for t in toks:
            if t.startswith('@'):
                # Never read the .rsp itself: ninja deletes it after a
                # successful link and leaves a stale one after a failed link.
                items += query_inputs(t[1:-4] if t.endswith('.rsp') else t[1:])
            elif re.search(r'\.(o|a|rlib)$', t) and not t.startswith('-'):
                items.append(t)
        items = [i for i in items if re.search(r'\.(o|a|rlib)$', i)]
        links.append((m.group(2), bool(m.group(1)), items))
    print(f'{len(links)} link steps, {len(src_of)} compile steps', file=sys.stderr)

    # Expand thin archives into their members.
    members = {}
    for a in {i for _, _, its in links for i in its if i.endswith('.a')}:
        r = subprocess.run([AR, 't', a], capture_output=True, text=True)
        base = os.path.dirname(a)
        members[a] = [m if os.path.isabs(m) or os.path.exists(m) else os.path.join(base, m)
                      for m in r.stdout.split()] if r.returncode == 0 else []
    nodes, idx = [], {}
    link_nodes = []
    for name, shared, its in links:
        ln = []
        for i in its:
            for o in (members.get(i, [i]) if i.endswith('.a') and members.get(i) else [i]):
                o = os.path.normpath(o)
                if o not in idx:
                    idx[o] = len(nodes); nodes.append(o)
                ln.append(idx[o])
        link_nodes.append(sorted(set(ln)))
    print(f'{len(nodes)} distinct objects/archives', file=sys.stderr)

    strong, weak = {}, {}

    def add(m, s, o):
        v = m.get(s)
        if v is None:
            m[s] = o
        elif isinstance(v, tuple):
            m[s] = v + (o,)
        elif v != o:
            m[s] = (v, o)

    def pick(m, s, inlink):
        v = m.get(s)
        if v is None:
            return None
        if isinstance(v, tuple):
            return next((o for o in v if o in inlink), None)
        return v if v in inlink else None
    undefs = [None] * len(nodes)
    init = set()
    paths = [replace.get(n, n) for n in nodes]
    for b in batched(list(range(len(nodes)))):
        # -A prefixes every line with "file: " or "archive[member]: ", so
        # rlib/archive members and single-file batches are attributed right.
        r = subprocess.run([NM, '-A', '-P', '--no-sort', *[paths[i] for i in b]],
                           capture_output=True, errors='replace', text=True)
        by = {paths[i]: i for i in b}
        acc = collections.defaultdict(list)
        for l in r.stdout.splitlines():
            k = l.find(': ')
            if k < 0:
                continue
            key = l[:k]
            if key.endswith(']') and '[' in key:
                key = key[:key.index('[')]
            cur = by.get(key)
            f = l[k + 2:].split(' ')
            if cur is None or len(f) < 2:
                continue
            t = f[1]
            if t == 'U':
                acc[cur].append(h(f[0].encode()))
            elif t in 'TDBRV':
                add(strong, h(f[0].encode()), cur)
            elif t in 'Wuv':
                add(weak, h(f[0].encode()), cur)
        for cur, u in acc.items():
            undefs[cur] = array.array('Q', u)
        objs = [paths[i] for i in b if paths[i].endswith('.o')]
        if objs:
            r = subprocess.run([READELF, '-S', '-W', *objs], capture_output=True, text=True, errors='replace')
            cur = None
            for l in r.stdout.splitlines():
                if l.startswith('File: '):
                    cur = by.get(l[6:].strip())
                elif cur is not None and re.search(r'\] \.(init_array|ctors)\b', l):
                    init.add(cur)
    print(f'{len(init)} objects with static initializers', file=sys.stderr)

    live = set()
    for (name, shared, _), ln in zip(links, link_nodes):
        inlink = set(ln)
        exp = subprocess.run([NM, '-D', '--defined-only', '-P', name],
                             capture_output=True, text=True).stdout.splitlines()
        roots = {i for i in ln if i in init or nodes[i].endswith('.rlib')}
        for l in exp + ['main T']:
            s = h(l.split(' ')[0].encode())
            d = pick(strong, s, inlink)
            if d is None:
                d = pick(weak, s, inlink)
            if d is not None:
                roots.add(d)
        seen, todo = set(roots), list(roots)
        while todo:
            o = todo.pop()
            for s in undefs[o] or ():
                d = pick(strong, s, inlink)
                if d is None:
                    d = pick(weak, s, inlink)
                if d is not None and d not in seen:
                    seen.add(d); todo.append(d)
        print(f'  {name}: {len(seen)}/{len(ln)} live', file=sys.stderr)
        live |= seen
    dead = sorted(nodes[i] for i in set().union(*map(set, link_nodes)) - live
                  if nodes[i].endswith('.o'))
    with open(dump, 'w') as f:
        for o in dead:
            f.write(f'{o}\t{src_of.get(o, "?")}\n')
    c = collections.Counter('/'.join(src_of.get(o, '?/?').replace('../../', '').split('/')[:2]) for o in dead)
    print(f'link-dead objects: {len(dead)}')
    for k, v in c.most_common(40):
        print(f'  {v:5d} {k}')


if __name__ == '__main__':
    main()
