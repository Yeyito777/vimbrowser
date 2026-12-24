#!/usr/bin/env python3
"""Check that the HTML tokenizer gives the same document however input arrives.

python3 tests/engine_tokenizer_test.py build-source/Release/vimbrowser

The tokenizer copies runs of plain characters at once, but only within one piece
of input. Writing a document one character at a time leaves nothing to copy, so
it is the reference for writing it whole, in random pieces, and for DOMParser.
The documents mix quotes, entities, line breaks, NUL and characters whose low
byte looks like one of those, in 8-bit and 16-bit text. Line numbers of scripts
that follow must stay right too.
"""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import threading

from engine_harness import launch, until

SCRIPT = r"""(() => {
let seed = SEED; const next = n => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n; };
const pick = list => list[next(list.length)];
const COMMON = ['"', "'", '&', '&amp;', '&quot', '&#65;', '&#x4e2d;', '&notit;', '&&', '\n', '\r', '\r\n', '\n\r', '\0', '\t', '\f', '\v', ' ', '=', '`', '/', '{', '{{', '}', '!', '--', ']'];
const WIDE = ['\u0122', '\u0126', '\u0127', '\u013c', '\u010a', '\u010d', '\u0100', '中', '文字', '\u{1f600}', '\ud800', '\ufeff', '\u2028'];
const LATIN = ['é', 'ÿ', '\x80', '\xa0'];
const plain = () => 'abcdefghijklmnopqrstuvwxyz0123456789-_.:;,?#%'.repeat(5).slice(next(40)).slice(0, pick([0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 47, 64, 150]));
const text = (wide, ban) => { let out = ''; for (let i = next(9); i >= 0; i--) out += plain() + (next(4) ? pick(next(3) ? COMMON : wide ? WIDE : LATIN) : ''); return ban ? out.replace(ban, '') : out; };
const attributes = wide => { let out = ''; for (let i = next(4); i > 0; i--) out += pick([' ', '\n', '\r\n', '  ']) + 'a' + i + pick(['="' + text(wide, /"/g) + '"', "='" + text(wide, /'/g) + "'", '=' + text(wide, /[\s"'>\0]/g).replace(/^$/, 'x'), '', ' = "' + text(wide, /"/g) + '"']); return out; };
const part = wide => pick([
  () => text(wide, /</g), () => text(wide, /</g), () => `<p${attributes(wide)}>`, () => `<b${attributes(wide)}>${text(wide, /</g)}</b>`, () => `<i${attributes(wide)}/>`,
  () => `<script type="text/plain"${attributes(wide)}>${text(wide)}${pick(['', '<', '</scrip', '<!--', '<!-- <script> </' + 'script> -->', '< /script>'])}${text(wide)}</` + 'script>',
  () => `<style media="not all">${text(wide)}${pick(['', '<', '</styl', '<b>'])}${text(wide)}</style>`, () => `<textarea>${text(wide)}<x>${text(wide, /</g)}</textarea>`,
  () => `<!--${text(wide, />/g)}-->`, () => `< ${text(wide, /</g)}`, () => `<svg${attributes(wide)}><a xlink:href="${text(wide, /"/g)}"><![CDATA[${text(wide, /]/g)}]]></a></svg>`])();
const show = doc => { const out = []; const walk = node => { for (let c = node.firstChild; c; c = c.nextSibling) {
  if (c.nodeType == 1) { out.push('<' + c.localName + [...c.attributes].map(a => ' ' + a.name + '=' + JSON.stringify(a.value)).join('') + '>'); walk(c); out.push('/'); }
  else if (c.nodeType != 10) out.push(c.nodeType + JSON.stringify(c.data)); } }; walk(doc); return out.join('\n'); };
const frame = document.body.appendChild(document.createElement('iframe'));
const write = pieces => { const doc = frame.contentDocument; doc.open(); for (const piece of pieces) doc.write(piece); doc.close(); return show(doc); };
const cut = html => { const out = []; for (let at = 0; at < html.length;) { const n = 1 + next(pick([3, 20, 90])); out.push(html.slice(at, at + n)); at += n; } return out; };
const bad = []; let size = 0;
for (let round = 0; round < ROUNDS; round++) {
  const wide = round % 2; let html = '<!doctype html><title>' + text(wide, /</g) + '</title><body>'; for (let i = 4 + next(12); i > 0; i--) html += part(wide);
  if (!wide) html = html.replace(/[^\0-\xff]/g, ''); size += html.length;
  const want = write(html.split(''));
  for (const [name, got] of [['whole', write([html])], ['pieces', write(cut(html))], ['parser', show(new DOMParser().parseFromString(html, 'text/html'))]])
    if (got != want) { const a = got.split('\n'), b = want.split('\n'), i = b.findIndex((line, k) => line != a[k]); bad.push([round, name, a[i], b[i]]); }
}
return JSON.stringify({bad: bad.slice(0, 5), failures: bad.length, size}); })()"""


def lines_page():
    """A page with every kind of line break before two scripts, and the lines they are on."""
    head = "<!doctype html><title>lines</title><script>window.lines = []; onerror = (m, s, line) => { lines.push(line); return true; }</script>\n"
    filler = 'word ' * 9
    body = (f'<p title="{filler}\n{filler}\r\n{filler}\r{filler}">{filler}\n\n{filler}\r\n\r\n{filler}</p>\r\n'
            f"<p title='{filler}\n\n'>{filler}</p><style>/* {filler}\r\n{filler}\n */</style>\n"
            f"<script type=text/plain>{filler}\r\n{filler}\r{filler}\n</script>\n")
    script = f"<script>/* {filler}\r\n{filler} */ var x = '{filler}';\r\n\r\nthrow 1</script>"
    page, lines = head, []
    for _ in range(2):
        page += body + script
        # The parser has never counted a "\\r" on its own as a line.
        lines.append(page.count("\n") + 1)
    return page, lines


class Pages(BaseHTTPRequestHandler):
    def do_GET(self):
        body = (lines_page()[0] if self.path == "/lines" else "<!doctype html><title>tokens</title><body>").encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--rounds", type=int, default=150)
    args = parser.parse_args()
    server = ThreadingHTTPServer(("127.0.0.1", 0), Pages)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    origin = f"http://127.0.0.1:{server.server_port}"
    with launch(args.binary, url=origin + "/") as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.title") == "tokens", "the page")
        for seed in (1, 2, 3):
            got = json.loads(browser.js(tab, SCRIPT.replace("SEED", str(seed)).replace("ROUNDS", str(args.rounds))))
            assert not got["failures"], got
            assert got["size"] > 1000 * args.rounds, got
        browser.js(tab, f"location.href='{origin}/lines'")
        # Not with JavaScript, which has no frame to run in while the page changes.
        until(lambda: browser.json("status").get("title") == "lines", "the page with line breaks")
        until(lambda: browser.js(tab, "document.readyState") == "complete", "the end of the page")
        got = json.loads(browser.js(tab, "JSON.stringify(lines)"))
        assert got == lines_page()[1], (got, lines_page()[1])
    print("tokenizer: ok")


if __name__ == "__main__":
    main()
