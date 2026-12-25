#!/usr/bin/env python3
"""Keys typed before a page has its first frame wait for it, unless another page chose that page.

python3 tests/engine_early_keys_test.py build-source/Release/vimbrowser

Every page here has a style sheet that the server holds back. That keeps the
page from drawing, as a slow start does, until the keys have been typed.
"""
import argparse
import concurrent.futures
import http.server
import json
import threading
from contextlib import contextmanager
from urllib.parse import urlsplit

from engine_harness import launch, until

PAGE = """<!doctype html><title>%s</title>
<script>
  window.keys = []; window.clicks = 0; window.frames_shown = 0;
  addEventListener("keydown", event => keys.push(event.key), true);
</script>
<link rel=stylesheet href=%s>
<body><button onclick="clicks++">button</button>
<input><img src=%s></body>"""


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *_):
        pass

    def do_GET(self):
        server, url = self.server, urlsplit(self.path)
        kind, data = "text/html", b""
        for name in ("style", "image"):
            if url.path == f"/{name}":
                kind = {"style": "text/css", "image": "image/svg+xml"}[name]
                getattr(server, name).wait(30)
        other = f"http://localhost:{server.server_port}"
        if url.path == "/redirect":
            self.send_response(302)
            self.send_header("Location", other + "/slow?redirected")
        else:
            self.send_response(200)
        if url.path == "/opener":
            # Its title says when it takes keys: a script from here would keep its tabs in the background.
            data = (f'''<!doctype html><title>opener</title><p>text
                <a id=away href="{other}/slow?away" target=_blank rel=noopener>away</a><script>
                addEventListener("keydown", () => away.click());
                new PerformanceObserver(() => document.title = "drawn").observe({{type: "paint", buffered: true}});
                </script>''').encode()
        if url.path in ("/quick", "/slow", "/loading"):
            sheet = "/style" if url.path == "/slow" else "data:text/css,"
            image = "/image" if url.path == "/loading" else "data:,"
            data = (PAGE % (url.path[1:] + url.query, sheet, image)).encode()
        self.send_header("Content-Type", kind)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


@contextmanager
def browser(binary, path):
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        server.daemon_threads = True
        server.style, server.image = threading.Event(), threading.Event()
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            with launch(binary, url=f"http://127.0.0.1:{server.server_port}{path}") as b:
                yield Page(b, server)
        finally:
            server.style.set()
            server.image.set()
            server.shutdown()


class Page:
    def __init__(self, b, server):
        self.b, self.server = b, server
        self.near = f"http://127.0.0.1:{server.server_port}"
        self.far = f"http://localhost:{server.server_port}"

    @property
    def tab(self):
        return self.b.json("status")["active_tabid"]

    def value(self, script):
        return json.loads(self.b.js(self.tab, f"JSON.stringify({script})"))

    def arrive(self, title):
        """The new page has replaced the old one and runs, but draws nothing yet."""
        until(lambda: self.b.json("status")["title"] == title, title)

    def drawn(self):
        def shown():
            return self.value("performance.getEntriesByType('paint').length")
        until(shown, "first paint")

    def draw(self):
        assert not self.value("performance.getEntriesByType('paint').length"), "the page draws too early"
        self.server.style.set()
        self.drawn()

    def key(self, *names):
        for name in names:
            mode = self.b.json("key", name)["mode"]
        return mode

    def last_key(self):
        """All keys sent before this one have arrived or never will."""
        if self.b.json("status")["mode"] != "INSERT":
            self.key("i")
        until(lambda: self.key("z") and "z" in self.value("keys"), "a key after the first frame")
        keys = self.value("keys")
        return "".join(keys[:keys.index("z")])


def expect(got, wanted, what):
    assert got == wanted, f"{what}: {got!r}, expected {wanted!r}"


def start(page):
    page.arrive("slow")
    page.key("i", *"hello")
    page.draw()
    expect(page.last_key(), "hello", "keys the page got")


def escape(page):
    page.arrive("slow")
    page.key("i", *"ab")
    expect(page.key("escape", "escape"), "WEBSITE", "mode")
    page.draw()
    expect(page.last_key(), "ab", "keys the page got")


def hints(page):
    page.arrive("slow")
    expect(page.key("f"), "HINT", "mode")
    page.key("s")
    page.draw()
    until(lambda: page.value("clicks") == 1, "the hint's click")
    until(lambda: page.b.json("status")["mode"] == "WEBSITE", "the end of the hints")


def typed_address(page):
    page.arrive("quick")
    page.b.json("open", str(page.tab), page.far + "/slow")
    page.arrive("slow")
    page.key("i", *"hello")
    page.draw()
    expect(page.last_key(), "hello", "keys the page got")


def same_origin(page):
    page.arrive("quick")
    page.b.js(page.tab, "location.href = '/slow'; 1")
    page.arrive("slow")
    page.key("i", *"hello")
    page.draw()
    expect(page.last_key(), "hello", "keys the page got")


def other_address(page):
    """What was typed for one page is not for the next."""
    page.arrive("slow")
    page.key("i", *"hello")
    page.b.json("open", str(page.tab), page.near + "/slow?2")
    page.arrive("slow2")
    page.key(*"new")
    page.draw()
    expect(page.last_key(), "new", "keys the page got")


def refused(page, title):
    page.arrive(title)
    page.key("i", *"hello")
    page.key("escape", "escape")
    expect(page.key("f"), "WEBSITE", "mode without hints")
    page.draw()
    expect(page.last_key(), "", "keys the page got")


def page_chooses(page):
    page.arrive("quick")
    page.b.js(page.tab, f"location.href = '{page.far}/slow'; 1")
    refused(page, "slow")


def page_opens_tab(page):
    page.arrive("drawn")
    first = page.tab
    page.key("i", "x")
    until(lambda: page.tab != first, "the tab the page opened")
    refused(page, "slowaway")


def redirect(page):
    page.arrive("quick")
    page.b.json("open", str(page.tab), page.near + "/redirect")
    refused(page, "slowredirected")


def load_end(page):
    """Hints started while a page loads are still there when it has loaded."""
    page.arrive("loading")
    page.drawn()
    expect(page.key("f"), "HINT", "mode")
    page.server.image.set()
    until(lambda: page.value("document.readyState") == "complete", "load")
    until(lambda: not any(tab["loading"] for tab in page.b.json("tabs")["tabs"]), "load")
    expect(page.b.json("status")["mode"], "HINT", "mode after the load")
    page.key("s")
    until(lambda: page.value("clicks") == 1, "the hint's click")


CASES = {"/slow": (start, escape, hints, other_address),
         "/quick": (typed_address, same_origin, page_chooses, redirect),
         "/opener": (page_opens_tab,),
         "/loading": (load_end,)}


def check(binary, path, case):
    try:
        with browser(binary, path) as page:
            case(page)
            page.b.close_window()
    except (AssertionError, RuntimeError) as error:
        return f"{case.__name__}: {error}"


def run(binary, only=None, jobs=3):
    cases = [(path, case) for path, group in CASES.items() for case in group
             if only in (None, case.__name__)]
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        failed = [f for f in pool.map(lambda c: check(binary, *c), cases) if f]
    assert not failed, "\n".join(failed)
    print(f"PASS {len(cases)} kinds of early keys")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--only")
    parser.add_argument("--jobs", type=int, default=3)
    arguments = parser.parse_args()
    run(arguments.binary, arguments.only, arguments.jobs)
