#!/usr/bin/env python3
"""Whole-build object reachability over every link step.

  scripts/debloat-whole-link-reachability.py OUT_DIR TARGET[,TARGET...] --dump-dead FILE
        [--replace obj_path=/new.o ...]   # use new.o's symbols for that object
        [--write-filter FILE.gni]         # requires an unfiltered vimbrowser build

For every link command needed to build TARGET (libcef.so, chrome_sandbox and
every build-time tool such as mksnapshot, torque or protoc, plus separately
shipped shared libraries), the objects on its command line (thin-archive
members expanded) are walked from that link's real roots:

  * the definers of the symbols the output exports (llvm-nm -D on the built
    file; for executables this includes main),
  * every object with an .init_array/.ctors section (static initializers are
    always kept by the linker),
  * every Rust rlib or non-thin archive (treated as an opaque, live unit).

Undefined symbol -> defining object edges are followed (strong definitions
are preferred over weak/COMDAT ones). An object is link-dead when it is
unreachable in *every* link it appears in. The optional GN list excludes any
source compiled into a live or unanalysed object, even in a separate toolchain.
Rebuild and test the result before shipping it.
"""
import argparse
import array
import collections
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

LLVM = '../../third_party/llvm-build/Release+Asserts/bin/'
NM, AR, READELF = LLVM + 'llvm-nm', LLVM + 'llvm-ar', LLVM + 'llvm-readelf'
NINJA = '../../third_party/ninja/ninja'
LINK_INPUT = ('.rlib', '.a', '.o')
FILTER = Path('../../build/config/vimbrowser_link_dead_sources.gni')


def symbol_table():
    """Use exact names, with dense IDs in the potentially large edge lists."""
    names = {}

    def intern(name):
        return names.setdefault(name, len(names))

    return intern


def batched(seq, n=300):
    for i in range(0, len(seq), n):
        yield seq[i:i + n]


def query_inputs(outputs):
    """Query in one pass. Successful builds remove response files."""
    if not outputs:
        return {}
    r = subprocess.run([NINJA, '-t', 'query', *sorted(outputs)],
                       capture_output=True, text=True, check=True)
    res, on = {}, False
    for l in r.stdout.splitlines():
        s = l.strip()
        if not l.startswith(' ') and s.endswith(':'):
            current = os.path.normpath(s[:-1])
            res[current] = []
            on = False
        elif l.startswith('  input:'):
            on = True
        elif not l.startswith('    '):
            on = False
        elif on and not s.startswith('||'):
            # Rust rlibs can reach the linker as implicit inputs.
            s = s.lstrip('| ')
            if s.endswith(LINK_INPUT):
                res[current].append(s)
    for output in outputs:
        if not res.get(output):
            sys.exit(f'No link inputs for {output}')
    return res


def collect_links(targets):
    # The command listing can exceed a gigabyte. Only retain link commands.
    src_of = {}
    commands = {}
    indirect = set()
    with subprocess.Popen([NINJA, '-t', 'commands', *targets],
                          stdout=subprocess.PIPE, text=True,
                          errors='surrogateescape') as process:
        for c in process.stdout:
            m = re.search(r' -c (\S+) -o (\S+\.o)\b', c)
            if m:
                src_of[os.path.normpath(m[2])] = m[1]
            elif 'link_wrapper.py' in c and ' -- ' in c:
                toks = shlex.split(c.partition(' -- ')[2])
                name = os.path.normpath(toks[toks.index('-o') + 1])
                commands[name] = toks
                if any(t.startswith('@') for t in toks):
                    indirect.add(name)
        if process.wait():
            sys.exit('Ninja could not list the build commands')
    inputs = query_inputs(indirect)
    links = []
    for name, toks in commands.items():
        items = []
        for flag in toks:
            if flag.startswith('@'):
                items.extend(inputs[name])
            elif not flag.startswith('-') and flag.endswith(LINK_INPUT):
                items.append(flag)
        links.append((name, list(dict.fromkeys(items))))
    if not links or not src_of:
        sys.exit('Empty link graph')
    print(f'{len(links)} link steps, {len(src_of)} compile steps', file=sys.stderr)
    return links, src_of


def filter_entries(src_of, dead):
    """GN filters paths across targets, so a second live use must win."""
    used = set()
    candidates = set()
    for obj, src in src_of.items():
        path = os.path.normpath(src)
        if path.startswith('gen/'):
            path = '//out/*/' + path
        elif path.startswith('../../') and not path.startswith('../../../'):
            path = '//' + path[6:]
        else:
            continue
        (candidates if obj in dead else used).add(path)
    return sorted(candidates - used)


def read_filter(text):
    """{cpu: sources} from the shared list and the one of each CPU."""
    shared, *rest = re.split(r'^if \(target_cpu == "(\w+)"\) \{$', text, flags=re.M)
    entries = [set(re.findall(r'^ +"(//[^"]+)",$', part, re.M)) for part in [shared, *rest[1::2]]]
    return {cpu: entries[0] | own for cpu, own in zip(rest[::2], entries[1:])}


def write_filter(prefix, lists):
    def rows(paths, indent):
        return ''.join(f'{indent}"{p}",\n' for p in sorted(paths))
    shared = set.intersection(*lists.values())
    text = f'{prefix}vimbrowser_link_dead_sources = [\n{rows(shared, "  ")}]\n'
    for cpu, paths in sorted(lists.items()):
        text += (f'if (target_cpu == "{cpu}") {{\n  vimbrowser_link_dead_sources += [\n'
                 f'{rows(paths - shared, "    ")}  ]\n}}\n')
    return text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out')
    parser.add_argument('targets')
    parser.add_argument('--dump-dead', type=Path, required=True)
    parser.add_argument('--replace', default=[], action='append')
    parser.add_argument('--write-filter', type=Path)
    args = parser.parse_args()
    replace = dict(a.split('=', 1) for a in args.replace)
    # Output paths are relative to the caller. Build paths in --replace are
    # relative to the Ninja working directory.
    dump = args.dump_dead.resolve()
    dest = args.write_filter.resolve() if args.write_filter else None
    os.chdir(args.out)
    if dest:
        flags = re.sub(r'#.*', '', Path('args.gn').read_text())
        cpus = re.findall(r'^\s*target_cpu\s*=\s*"(\w+)"\s*$', flags, re.M)
        if len(cpus) != 1 or cpus[0] not in ('x64', 'arm64'):
            parser.error('Filter generation needs an explicit Linux target_cpu of x64 or arm64')
        enabled = re.findall(r'\bvimbrowser_drop_link_dead_sources\s*=\s*(\w+)', flags)
        # The check programs link sources that the engine itself never uses.
        if (replace or set(args.targets.split(',')) != {'vimbrowser', 'vimbrowser_checks'} or
                enabled[-1:] != ['false']):
            parser.error('Filter generation needs a full build of vimbrowser,vimbrowser_checks '
                         'with vimbrowser_drop_link_dead_sources=false and no substitutions')
    links, src_of = collect_links(args.targets.split(','))
    h = symbol_table()

    # Expand thin archives into their members.
    members = {}
    for a in {i for _, its in links for i in its if i.endswith('.a')}:
        with open(a, 'rb') as f:
            if f.read(8) != b'!<thin>\n':
                continue
        r = subprocess.run([AR, 't', a], capture_output=True, text=True, check=True)
        base = os.path.dirname(a)
        members[a] = [m if os.path.isabs(m) or os.path.exists(m) else os.path.join(base, m)
                      for m in r.stdout.splitlines()]
    nodes, idx = [], {}
    link_nodes = []
    for name, its in links:
        ln = []
        for i in its:
            for o in members.get(i) or [i]:
                o = os.path.normpath(o)
                if o not in idx:
                    idx[o] = len(nodes)
                    nodes.append(o)
                ln.append(idx[o])
        link_nodes.append(list(dict.fromkeys(ln)))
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
                           capture_output=True, text=True,
                           errors='surrogateescape', check=True)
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
            f = l[k + 2:].split()
            if cur is None:
                sys.exit(f'Unexpected nm input: {key}')
            if len(f) < 2:
                continue
            t = f[1]
            if t in ('U', 'w', 'v'):
                acc[cur].append(h(f[0]))
            elif t in 'TDBRACGSui':
                add(strong, h(f[0]), cur)
            elif t in ('W', 'V'):
                add(weak, h(f[0]), cur)
        for cur, u in acc.items():
            undefs[cur] = array.array('Q', u)
        objs = [paths[i] for i in b if paths[i].endswith('.o')]
        if objs:
            r = subprocess.run([READELF, '-S', '-W', *objs], capture_output=True,
                               text=True, check=True)
            # readelf omits the File header for single-input batches.
            cur = by[objs[0]] if len(objs) == 1 else None
            for l in r.stdout.splitlines():
                if l.startswith('File: '):
                    cur = by[l[6:].strip()]
                elif cur is not None and re.search(r'\] \.(init_array|fini_array|ctors|dtors)\b', l):
                    init.add(cur)
    print(f'{len(init)} objects with static initializers', file=sys.stderr)

    live = set()
    for (name, _), ln in zip(links, link_nodes):
        inlink = set(ln)
        exp = subprocess.run([NM, '-D', '--defined-only', '-P', name],
                             capture_output=True, text=True, check=True).stdout.splitlines()
        roots = {i for i in ln if i in init or nodes[i].endswith(('.rlib', '.a'))}
        found = 0
        for l in exp + ['main T']:
            s = h(l.split(' ')[0].partition('@')[0])
            d = pick(strong, s, inlink)
            if d is None:
                d = pick(weak, s, inlink)
            if d is not None:
                roots.add(d)
                found += 1
        if not found:
            sys.exit(f'No exported definitions or program entry point found for {name}')
        seen, todo = set(roots), list(roots)
        while todo:
            o = todo.pop()
            for s in undefs[o] or ():
                d = pick(strong, s, inlink)
                if d is None:
                    d = pick(weak, s, inlink)
                if d is not None and d not in seen:
                    seen.add(d)
                    todo.append(d)
        print(f'  {name}: {len(seen)}/{len(ln)} live', file=sys.stderr)
        live |= seen
    dead = sorted(nodes[i] for i in set().union(*map(set, link_nodes)) - live
                  if nodes[i].endswith('.o'))
    with dump.open('w') as f:
        for o in dead:
            f.write(f'{o}\t{src_of.get(o, "?")}\n')
    c = collections.Counter('/'.join(src_of.get(o, '?/?').replace('../../', '').split('/')[:2]) for o in dead)
    print(f'link-dead objects: {len(dead)}')
    for k, v in c.most_common(40):
        print(f'  {v:5d} {k}')
    if dest:
        outputs = {name for name, _ in links}
        if not {'libcef.so', 'chrome_sandbox', 'mksnapshot'} <= outputs:
            sys.exit('Incomplete Linux build graph')
        entries = filter_entries(src_of, set(dead))
        if not entries:
            sys.exit('Empty filter')
        text = FILTER.read_text()
        prefix, marker, _ = text.partition('vimbrowser_link_dead_sources = [\n')
        if not marker:
            sys.exit(f'Missing list in {FILTER}')
        lists = read_filter(text)
        if set(lists) != {'x64', 'arm64'}:
            sys.exit(f'Missing CPU lists in {FILTER}')
        lists[cpus[0]] = set(entries)
        dest.write_text(write_filter(prefix, lists))
        print(f'GN filter: {len(entries)} unique sources')


if __name__ == '__main__':
    main()
