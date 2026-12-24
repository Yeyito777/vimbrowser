#!/usr/bin/env python3
"""Lists Mojo interfaces and methods that nobody sends to or nobody answers.

  check-mojo-endpoints.py [--root backend/chromium] [--symbols FILE] [--json FILE]
  check-mojo-endpoints.py --known scripts/mojo-endpoints-known.txt
  check-mojo-endpoints.py --self-test

Reads the .mojom files and the C++, Objective-C++ and WebUI sources, once, and
prints four lists:
  broken    something asks for the interface and nothing answers it
  dead      nothing asks for it (it can go, with its receiver)
  methods   nothing calls the method by name (it can go, with its overrides)
  stubbed   the function that takes the receiver does nothing with it

Linux and Mac are judged apart by file name (_linux, _mac, .mm, ...); code
inside #if blocks counts for both. A name used anywhere counts as a use, so
"dead" is careful and "broken" is not complete: read the source before acting.

--symbols takes the shipped library's symbols (nm -C --defined-only). The
linker drops FooProxy when no Remote<Foo> is linked and FooStubDispatch when no
receiver is, so they show which ends really ship on Linux.

--known turns it into a check: it fails when an interface is broken or stubbed
that the file does not list. Look at a new one before adding it there: somebody
may still need the answer (a removed HID service once took Nintendo controllers
with it).
"""
import argparse
import collections
import json
import os
import re
import subprocess
import sys

OTHER_OS = re.compile(
    r'(_|/)(win|android|chromeos|ash|fuchsia|ios|lacros|tvos)(_\w+)?(/|\.|_)')
MAC = re.compile(r'(_|/)(mac|cocoa|apple)(_\w+)?(/|\.)|\.mm$')
LINUX = re.compile(r'(_|/)(linux|x11|wayland|ozone|udev|posix_linux)(_\w+)?(/|\.)')
TEST = re.compile(r'test|fuzz|/mock_|/fake_|_perf', re.I)
SENDER = (r'(?:Heap|Shared|ThreadSafe|Pending|Associated|Mojo)*Remote(?:Set|Wrapper)?')
RECEIVER = (r'(?:Heap|Shared|Pending|Associated|Mojo|Unique|SelfOwned|Make|'
            r'WebContentsFrame|RenderFrameHost)*(?:Receiver|ReceiverSet|'
            r'SelfOwnedReceiver|SelfOwnedAssociatedReceiver)')
# Pending ends are only being passed along; these are the ones that are used.
PASSED = re.compile(r'Pending')

INTERFACE = re.compile(r'\binterface\s+(\w+)\s*(?:=\s*[^{;]*)?\{')
METHOD = re.compile(r'(?:^|[;{}\]])\s*(\w+)\s*(?:@\d+\s*)?\(', re.S)


def strip_comments(text):
    return re.sub(r'/\*.*?\*/|//[^\n]*', '', text, flags=re.S)


def parse_mojom(text):
    """Yields (interface, [methods])."""
    text = strip_comments(text)
    for m in INTERFACE.finditer(text):
        depth, i = 1, m.end()
        while depth and i < len(text):
            depth += {'{': 1, '}': -1}.get(text[i], 0)
            i += 1
        body = text[m.end():i - 1]
        body = re.sub(r'\benum\s+\w+\s*\{[^}]*\}', '', body)
        body = re.sub(r'"[^"]*"', '""', body)
        # Drop argument lists, so that only method names stay before a "(".
        flat, d = [], 0
        for c in body:
            if c == '(':
                if d == 0:
                    flat.append('(')
                d += 1
            elif c == ')':
                d -= 1
                if d == 0:
                    flat.append(')')
            elif d == 0:
                flat.append(c)
        flat = re.sub(r'\[[^\]]*\]', ' ', ''.join(flat))
        flat = re.sub(r'=>\s*(\(\)|result<[^;]*>)', '', flat)
        yield m.group(1), [x for x in METHOD.findall(flat)]


def platforms(path):
    if OTHER_OS.search(path) and not MAC.search(path) and not LINUX.search(path):
        return ()
    if MAC.search(path):
        return ('mac',)
    if LINUX.search(path):
        return ('linux',)
    return ('linux', 'mac')


def rg(root, pattern, globs, multiline=False):
    cmd = ['nice', '-n19', 'rg', '-j4', '-oN', '--no-heading', '--with-filename',
           '--null', '--no-ignore', '-r', '$1 $2']
    if multiline:
        cmd.append('-U')
    for g in globs:
        cmd += ['-g', g]
    dirs = [d for d in SOURCE_DIRS if os.path.isdir(os.path.join(root, d))]
    out = subprocess.run(cmd + [pattern] + dirs, cwd=root, capture_output=True,
                         text=True, errors='replace', stdin=subprocess.DEVNULL)
    if out.returncode > 1:
        sys.exit('rg failed: ' + out.stderr[:500])
    path = ''
    for line in out.stdout.splitlines():
        if '\0' in line:
            path, line = line.split('\0', 1)
        if not TEST.search(path):
            yield path, line


SOURCE_DIRS = [
    'android_webview', 'ash', 'base', 'cc', 'cef/libcef', 'chrome',
    'components', 'content', 'device', 'extensions', 'gin', 'google_apis',
    'gpu', 'ipc', 'media', 'mojo', 'net', 'pdf', 'printing', 'sandbox',
    'services', 'skia', 'sql', 'storage', 'third_party/blink', 'ui', 'url'
]
CPP = ['*.cc', '*.h', '*.mm']
WEB = ['*.ts', '*.js', '*.html', '!third_party/blink/web_tests/**']


def scan(root):
    ends = collections.defaultdict(lambda: collections.defaultdict(set))
    pattern = r'\b(' + SENDER + '|' + RECEIVER + r')<\s*(?:const\s+)?([\w:]+)\s*[,>]'
    for path, hit in rg(root, pattern, CPP, multiline=True):
        parts = hit.split()
        if len(parts) != 2:
            continue
        kind, name = parts
        side = 'send' if 'Remote' in kind else 'receive'
        if PASSED.search(kind):
            side = 'pass_' + side
        for p in platforms(path):
            ends[name.split('::')[-1]][p + ' ' + side].add(path)
    # Class headers: a base that is the interface, or a template around it such
    # as DocumentService<Foo>. "class A : public B<mojom::Foo>, mojom::Bar {"
    header = (r'\b(class\s+(?:\w+\([^()]*\)\s+|\w+\s+)*?[\w:<>, ]+?\s*'
              r'[^:]:[^:;{}][^;{}]*)()\{')
    for path, hit in rg(root, header, CPP, multiline=True):
        for name in re.findall(r'\bmojom::(?:blink::)?(\w+)', hit):
            for p in platforms(path):
                ends[name][p + ' implement'].add(path)
    for path, hit in rg(root, r'\b([A-Z]\w+?)(Remote|CallbackRouter|Receiver|Interface)\b', WEB):
        name, kind = hit.split()
        for p in platforms(path):
            ends[name][p + (' send' if kind == 'Remote' else ' receive')].add(path)
    for path, hit in rg(root, r'\b([A-Z]\w+)(\.getRemote)\(', WEB):
        for p in platforms(path):
            ends[hit.split()[0]][p + ' send'].add(path)

    calls = {'linux': set(), 'mac': set()}
    for globs, pattern in (
        (CPP, r'(?:->|\.)\s*([A-Z]\w+)()\s*\('),
        (CPP, r'&\s*(?:\w+::)+([A-Z]\w+)()\b'),
        (WEB, r'\.\s*([a-z]\w+)()\b')):
        for path, hit in rg(root, pattern, globs, multiline=globs is CPP):
            for p in platforms(path):
                calls[p].add(hit.strip())

    stubbed = []
    pattern = (r'(?s)\n[\w:&*<> ]+?\b((?:\w+::)+\w+)\(\s*(?:mojo::)?Pending(?:Associated)?'
               r'Receiver<\s*([\w:]+)\s*>[^;{}()]*\)\s*\{\s*\}')
    # Comments have to go before the empty body shows, so this one reads files.
    found = subprocess.run(
        ['nice', '-n19', 'rg', '-j4', '-lU', '--no-ignore', '-g', '*.cc', '-g', '*.mm',
         r'Receiver<\s*[\w:]+\s*>\s*\w*\)\s*(?:override\s*)?\{\s*(?://[^\n]*\n\s*)*\}'] +
        [d for d in SOURCE_DIRS if os.path.isdir(os.path.join(root, d))],
        cwd=root, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    for path in found.stdout.splitlines():
        if TEST.search(path) or not platforms(path):
            continue
        with open(os.path.join(root, path), errors='replace') as f:
            text = strip_comments(f.read())
        for m in re.finditer(pattern, '\n' + text):
            stubbed.append((m.group(2).split('::')[-1], m.group(1), path))
    return ends, calls, stubbed


def read_symbols(path):
    ends = collections.defaultdict(set)
    proxy = re.compile(r'(\w+)Proxy::\1Proxy\(mojo::MessageReceiverWithResponder\*\)$')
    stub = re.compile(r'(\w+)StubDispatch::Accept(?:WithResponder)?\(')
    with open(path, errors='replace') as f:
        for line in f:
            if 'Proxy::' in line and (m := proxy.search(line.rstrip())):
                ends[m.group(1)].add('send')
            elif 'StubDispatch::' in line and (m := stub.search(line)):
                ends[m.group(1)].add('receive')
    return ends


def judge(interfaces, ends, calls, stubbed, symbols):
    """interfaces: {name: (mojom, [methods])}. Returns the four lists."""
    result = {'broken': [], 'dead': [], 'methods': [], 'stubbed': []}
    empty = {name: (fn, path) for name, fn, path in stubbed}
    for name, (mojom, methods) in sorted(interfaces.items()):
        sides = ends.get(name, {})
        for p in ('linux', 'mac'):
            sends = sides.get(p + ' send', set())
            asks = sends or sides.get(p + ' pass_send', set())
            answers = sides.get(p + ' receive', set())
            web = [f for f in answers if not f.endswith(('.cc', '.h', '.mm'))]
            shipped = symbols.get(name, set()) if symbols and p == 'linux' else None
            if shipped is not None:
                if 'send' in shipped and 'receive' not in shipped and not web:
                    result['broken'].append((p, name, mojom, sorted(asks)[:3]))
                    continue
            elif sends and not answers and not sides.get(p + ' implement'):
                result['broken'].append((p, name, mojom, sorted(sends)[:3]))
                continue
            if not (asks if shipped is None else 'send' in shipped or
                    any(not f.endswith(('.cc', '.h', '.mm')) for f in asks)):
                result['dead'].append((p, name, mojom, sorted(answers)[:3]))
                continue
            for method in methods:
                lower = method[0].lower() + method[1:]
                if method not in calls[p] and lower not in calls[p]:
                    result['methods'].append((p, name + '.' + method, mojom, []))
        if name in empty and any(' send' in k and v for k, v in sides.items()):
            fn, path = empty[name]
            result['stubbed'].append(('both', name, fn, [path]))
    return result


def new_findings(result, known):
    return [f'{kind} {name} [{p}] {where} {" ".join(files)}'
            for kind in ('broken', 'stubbed')
            for p, name, where, files in result[kind]
            if f'{kind} {name} {p}' not in known]


def self_test():
    parsed = dict(parse_mojom('''
      // interface Commented { No(); };
      [Stable] interface Foo {
        enum E { kA, kB };
        const int32 kMax = 3;
        [Sync] Get(string a, map<string, int32> b) => (bool ok, E e);
        Set@1(pending_remote<Bar> bar);
        Try() => result<int32, string>;
      };
      interface Bar { Ping(); };'''))
    assert parsed == {'Foo': ['Get', 'Set', 'Try'], 'Bar': ['Ping']}, parsed
    assert platforms('a/b_mac.mm') == ('mac',)
    assert platforms('a/b_linux.cc') == ('linux',)
    assert platforms('a/b_win.cc') == ()
    assert platforms('chrome/browser/window.cc') == ('linux', 'mac')
    interfaces = {n: ('x.mojom', ['Go', 'Stop'])
                  for n in ('Fine', 'Lost', 'Unasked', 'Hollow', 'MacLost')}
    both = lambda side, f: {p + ' ' + side: {f} for p in ('linux', 'mac')}
    ends = {
        'Fine': both('send', 'a.cc') | both('receive', 'b.cc'),
        'Lost': both('send', 'a.cc'),
        'Unasked': both('receive', 'b.cc'),
        'Hollow': both('send', 'a.cc') | both('receive', 'b.cc'),
        'MacLost': {'mac send': {'a_mac.mm'}},
    }
    calls = {'linux': {'Go'}, 'mac': {'Go', 'stop'}}
    r = judge(interfaces, ends, calls, [('Hollow', 'S::BindHollow', 's.cc')], None)
    assert [x[:2] for x in r['broken']] == [
        ('linux', 'Lost'), ('mac', 'Lost'), ('mac', 'MacLost')], r['broken']
    assert ('linux', 'Unasked') in [x[:2] for x in r['dead']]
    assert ('mac', 'Unasked') in [x[:2] for x in r['dead']]
    names = [x[:2] for x in r['methods']]
    assert ('linux', 'Fine.Stop') in names and ('mac', 'Fine.Stop') not in names
    assert [x[1] for x in r['stubbed']] == ['Hollow']
    assert not new_findings(r, {'broken Lost linux', 'broken Lost mac',
                                'broken MacLost mac', 'stubbed Hollow both'})
    assert len(new_findings(r, {'broken Lost linux', 'broken MacLost mac'})) == 2
    # The shipped symbols win over the source on Linux.
    r = judge(interfaces, ends, calls, [], {'Fine': {'send'}})
    assert ('linux', 'Fine') in [x[:2] for x in r['broken']]
    print('ok')


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--root', default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), '..', 'backend', 'chromium'))
    parser.add_argument('--symbols')
    parser.add_argument('--json')
    parser.add_argument('--known')
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    if args.self_test:
        return self_test()

    found = subprocess.run(
        ['rg', '--files', '--no-ignore', '-g', '*.mojom'] +
        [d for d in SOURCE_DIRS if os.path.isdir(os.path.join(args.root, d))],
        cwd=args.root, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    interfaces = {}
    for path in sorted(found.stdout.split('\n')):
        if not path or TEST.search(path) or not platforms(path):
            continue
        with open(os.path.join(args.root, path), errors='replace') as f:
            for name, methods in parse_mojom(f.read()):
                interfaces[name] = (path, methods)
    if not interfaces:
        sys.exit('no .mojom files under ' + args.root)
    symbols = read_symbols(args.symbols) if args.symbols else None
    result = judge(interfaces, *scan(args.root), symbols)
    if args.known:
        with open(args.known) as f:
            known = {line.split('#')[0].strip() for line in f} - {''}
        new = new_findings(result, known)
        for line in new:
            print(line)
        sys.exit(1 if new else print('ok, nothing new'))
    print(f'{len(interfaces)} interfaces, '
          f'{sum(len(m) for _, m in interfaces.values())} methods')
    for kind, rows in result.items():
        merged = collections.OrderedDict()
        for p, name, where, files in rows:
            merged.setdefault((name, where), [[], files])[0].append(p)
        print(f'\n== {kind}: {len(merged)}')
        for (name, where), (on, files) in merged.items():
            print(f'  {name} [{"+".join(on)}] {where} {" ".join(files)}')
    if args.json:
        with open(args.json, 'w') as f:
            json.dump(result, f, indent=1)


if __name__ == '__main__':
    main()
