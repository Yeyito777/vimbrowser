#!/usr/bin/env python3
"""Rank GN targets by how many compile actions only they pull into a root.

  gn gen out/X --ide=json            # writes out/X/project.json
  scripts/debloat-dominators.py out/X [--root //cef:libcef] [--top 60]
        [--under //chrome/]          # only report targets under a prefix

For each target T, "exclusive" = number of C/C++/ObjC sources in targets that
become unreachable from the root if T is removed (T's dominator subtree in the
dependency graph, deps + public_deps + data_deps). That is the compile-count
win of cutting T out of the graph (before any stubs you add back).
"""
import argparse, json, os, sys
from collections import defaultdict

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_EXT = ('.c', '.cc', '.cpp', '.cxx', '.mm', '.m', '.S', '.s', '.rs')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out_dir')
    ap.add_argument('--root', default='//cef:libcef')
    ap.add_argument('--top', type=int, default=60)
    ap.add_argument('--under', default='')
    ap.add_argument('--subtree', action='append', default=[],
                    help='print the targets dominated by this target (repeatable) and exit')
    a = ap.parse_args()
    out = a.out_dir if os.path.isabs(a.out_dir) else os.path.join(REPO, 'backend/chromium', a.out_dir)
    proj = json.load(open(os.path.join(out, 'project.json')))
    targets = proj['targets']
    dtc = proj['build_settings'].get('default_toolchain', '')

    def norm(label):
        return label.replace('(' + dtc + ')', '') if dtc else label

    succ = {}
    tus = {}
    for label, t in targets.items():
        l = norm(label)
        succ[l] = [norm(d) for d in t.get('deps', [])]
        tus[l] = sum(1 for s in t.get('sources', []) if s.endswith(SRC_EXT))
    root = a.root
    # reachable set + DFS postorder
    order, seen, stack = [], {root}, [(root, iter(succ.get(root, [])))]
    while stack:
        n, it = stack[-1]
        for m in it:
            if m not in seen and m in succ:
                seen.add(m)
                stack.append((m, iter(succ[m])))
                break
        else:
            order.append(n)
            stack.pop()
    rpo = order[::-1]
    idx = {n: i for i, n in enumerate(rpo)}
    preds = defaultdict(list)
    for n in rpo:
        for m in succ.get(n, []):
            if m in idx:
                preds[m].append(n)
    idom = {root: root}

    def intersect(b1, b2):
        while b1 != b2:
            while idx[b1] > idx[b2]:
                b1 = idom[b1]
            while idx[b2] > idx[b1]:
                b2 = idom[b2]
        return b1

    changed = True
    while changed:
        changed = False
        for n in rpo[1:]:
            ps = [p for p in preds[n] if p in idom]
            if not ps:
                continue
            new = ps[0]
            for p in ps[1:]:
                new = intersect(p, new)
            if idom.get(n) != new:
                idom[n] = new
                changed = True
    children = defaultdict(list)
    for n, d in idom.items():
        if n != d:
            children[d].append(n)
    if a.subtree:
        for st in a.subtree:
            todo = [st]
            while todo:
                n = todo.pop()
                print(n)
                todo.extend(children[n])
        return 0
    excl = {}
    for n in order:  # postorder: children first
        excl[n] = tus.get(n, 0) + sum(excl[c] for c in children[n])
    total = excl[root]
    print(f'root {root}: {len(seen)} targets, {total} compiled sources')
    rows = sorted((v, k) for k, v in excl.items() if k != root and k.startswith(a.under))
    for v, k in rows[::-1][:a.top]:
        print(f'{v:7d}  {k}   (idom {idom[k]})')


if __name__ == '__main__':
    sys.exit(main())
