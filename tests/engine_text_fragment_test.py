#!/usr/bin/env python3
"""Links to a piece of text, and a right click on selected text.

- `#:~:text=` scrolls to the words, paints ::target-text and sets :target, on a
  new page, in a page that is already open and inside a closed <details>. The
  page's script never sees the directive in its address.
- The words are still found, and a selector can still be made for a range, with
  document.fragmentDirective's experimental API on.
- A right click on selected text reaches the page and, on Linux, opens the menu.

Linux: python3 tests/engine_text_fragment_test.py build-ci/Release/vimbrowser
macOS: python3 tests/engine_text_fragment_test.py Release/vimbrowser.app/Contents/MacOS/vimbrowser
"""

import argparse
import base64
from contextlib import contextmanager
import http.server
import io
import json
import threading

from PIL import Image

from engine_harness import MAC, launch, until
from engine_popup_race_test import Pages

ACCENT = (29, 155, 240)  # theme::kAccent, the menu's border.
PAGE = """<!doctype html><meta charset=utf-8><title>text</title>
<style>body { background: white; margin: 20px } p { font: 20px sans-serif }
div { height: 3000px } ::target-text { background: rgb(255,0,0); color: black }</style>
<p id=top>Select these words at the top</p><div></div>
<p id=first>Here is the unique phrase to find</p><div></div>
<p id=second>Then comes another passage of text</p><div></div>
<details id=closed><summary>More</summary><p id=hidden>Words kept in a closed drawer</p></details>
<div></div>
<script>addEventListener('contextmenu', e => { window.menu = e.isTrusted; })</script>"""


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=UTF-8")
        self.end_headers()
        self.wfile.write(PAGE.encode())


@contextmanager
def site():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}"
        finally:
            server.shutdown()
            thread.join()


@contextmanager
def opened(binary, path, switches=()):
    with site() as origin, launch(binary, url=origin + path, switches=switches) as b:
        tab = b.json("tabs")["active_tabid"]

        def loaded():
            try:
                return b.js(tab, "document.title + document.readyState") == "textcomplete"
            except RuntimeError as error:  # Between two documents.
                assert "ERR " in str(error), error
        until(loaded, path)
        yield b, tab, origin


def marked(b, tab):
    data = base64.b64decode(b.json("screenshot", tab)["data"], validate=True)
    image = Image.open(io.BytesIO(data)).convert("RGB")
    # Red, in the colours of the display: macOS gives (234, 51, 35) on a P3 one.
    return sum(n for n, (r, g, b) in image.getcolors(1 << 24) if r > 200 and g < 80 and b < 80)


def shown(b, tab, element):
    """The element is the target, on the screen and painted as found text."""
    def there():
        return b.js(tab, f"""(() => {{
            const e = document.getElementById('{element}'), r = e.getBoundingClientRect();
            return e.matches(':target') && scrollY > 1000 && r.height > 0 &&
                   r.top >= 0 && r.bottom <= innerHeight; }})()""")
    until(there, f"{element} in view")
    until(lambda: marked(b, tab) > 500, f"{element} marked")
    assert not b.js(tab, "location.href.includes(':~:')")


def links(binary):
    with opened(binary, "/#:~:text=unique%20phrase") as (b, tab, _):
        shown(b, tab, "first")
        assert b.js(tab, "document.fragmentDirective instanceof FragmentDirective")
        assert b.js(tab, "location.hash = ':~:text=another%20passage'; true")
        shown(b, tab, "second")
        assert not b.js(tab, "document.getElementById('closed').open")
        assert b.js(tab, "location.hash = ':~:text=closed%20drawer'; true")
        shown(b, tab, "hidden")
        assert b.js(tab, "document.getElementById('closed').open")
    with opened(binary, "/#:~:text=no%20such%20words") as (b, tab, _):
        until(lambda: b.js(tab, "performance.now() > 1500"), "time to search")
        assert b.js(tab, "scrollY") == 0 and marked(b, tab) == 0


def api(binary):
    switches = ("--enable-blink-features=TextFragmentAPI",)
    with opened(binary, "/#:~:text=unique%20phrase", switches) as (b, tab, _):
        shown(b, tab, "first")
        assert b.js(tab, "document.fragmentDirective.items[0].textStart") == "unique phrase"
        # Both ends are inside the text. A range that ends on an element, as from
        # selectNodeContents(), is refused, and was before this round too.
        assert b.js(tab, """(() => {
            const range = document.createRange();
            const text = document.getElementById('second').firstChild;
            range.setStart(text, 0);
            range.setEnd(text, text.length);
            document.fragmentDirective.createSelectorDirective(range).then(
                made => { window.made = made.textStart; },
                error => { window.made = 'error ' + error; });
            return true; })()""")
        made = until(lambda: b.js(tab, "window.made"), "selector for a range")
        assert made == "Then comes another passage of text", made


def menu(binary):
    with opened(binary, "/") as (b, tab, origin), Pages(b) as cdp:
        session = cdp.attach(origin + "/")

        def right_click():
            x, y = json.loads(b.js(tab, """(() => {
                const p = document.getElementById('top'), s = getSelection();
                window.menu = undefined;
                s.selectAllChildren(p);
                const r = s.getRangeAt(0).getBoundingClientRect();
                return JSON.stringify([r.left + r.width / 2, r.top + r.height / 2]); })()"""))
            for kind in ("mousePressed", "mouseReleased"):
                # The menu holds back the answer to the click.
                cdp.send("Input.dispatchMouseEvent", session, type=kind, x=x, y=y,
                         button="right", clickCount=1)
            until(lambda: b.js(tab, "window.menu"), "right click in the page")
            assert b.js(tab, "getSelection().toString()") == "Select these words at the top"

        if MAC:
            right_click()
            return
        from engine_dialog import Input
        from engine_popup_test import native_windows
        with Input(b) as keys, native_windows(b) as windows:
            window, = until(windows, "native window")
            keys.focus(window)

            def accents():
                colours = keys.shot().getcolors(1 << 24)
                return sum(n for n, colour in colours if colour == ACCENT)
            before = accents()
            for _ in range(2):
                right_click()
                until(lambda: accents() > before + 200, "menu on the screen")
                keys.press(window, "Escape")
                until(lambda: accents() <= before, "menu gone")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    binary = parser.parse_args().binary
    for check in (links, api, menu):
        check(binary)
        print(f"PASS {check.__name__}", flush=True)
    print("PASS links to text", flush=True)


if __name__ == "__main__":
    main()
