#!/usr/bin/env python3
"""Check that packaged pages, strings and images are still all there.

Loads every chrome:// page the engine ships, the network and certificate error
pages, a directory listing and the DevTools console. Pages that aren't shipped
must stay closed. Everything is local; permission prompts have their own tests.

    python3 tests/engine_resources_test.py build-ci/Release/vimbrowser

Run it against the previous build first: a failure there isn't a lost resource.
"""
import argparse
from contextlib import contextmanager
import http.server
import json
from pathlib import Path
import ssl
import subprocess
import tempfile
import threading
import time
import urllib.request

from engine_harness import MAC, launch, unused_port, until

# Each page is ready once its script has filled in something from the browser,
# so a missing script, string table or binding can't pass.
PAGES = {
    "blob-internals": "document.title === 'Blob Storage Internals'",
    "version": """document.querySelector('#logo img').naturalWidth > 0 &&
        document.querySelector('#executable_path').textContent &&
        [...document.querySelectorAll('td.label')].every(e => e.textContent.trim())""",
    "credits": "!document.querySelector('#print-link').hidden",
    "license": "document.querySelector('pre').textContent.includes('Redistribution')",
    "net-export": "!document.querySelector('#state-initial').hidden",
    "net-internals": """document.querySelector('#tab-list').children.length > 4 &&
        document.querySelector('#dns-view-clear-cache')""",
    "gpu": """document.querySelector('info-view').shadowRoot
        .querySelector('#content').textContent.includes('Graphics Feature Status')""",
    "histograms": "document.querySelector('#histograms').children.length > 0",
    "indexeddb-internals": """document.querySelector('#indexeddb-list')
        .textContent.includes(FIXTURE)""",
    "media-internals": """document.querySelector('#players-tab-button') &&
        document.querySelector('#player-list')""",
    "process-internals": """Number(document.querySelector(
        '#process-count-total').textContent) > 0""",
    "serviceworker-internals": "document.querySelector('#serviceworker-options cr-checkbox')?.shadowRoot",
    "webrtc-internals": "document.querySelector('#dump-click-target')",
}
if not MAC:
    PAGES["sandbox"] = "document.querySelector('#evaluation').textContent.trim()"

# chrome://chrome-urls links these once its switch is on. The address bar opens
# them either way: the engine doesn't register the handler that would refuse.
INTERNAL = {
    "network-errors": "document.querySelectorAll('#pages li a').length > 100",
    "tracing": "window.profilingView && document.body.contains(profilingView)",
}

# In the engine's list of allowed hosts, with no page behind them.
EMPTY = ["accessibility", "system", "terms"]

# Registered pages that aren't on that list, then pages that aren't shipped.
CLOSED = ["quota-internals", "traces-internals", "view-cert"]
REMOVED = """app-service-internals browser-switch color-pipeline-internals components
    content-annotator-internals crashes device-log flags infobar-internals
    internal-debug-pages-disabled local-state memory-internals predictors
    profile-internals profile-picker regional-capabilities-internals safe-browsing
    settings signin-internals tab-strip-internals updater user-actions
    web-app-internals webuijserror""".split()

FIXTURE_PAGE = b"""<!doctype html><title>loading</title><input required>
<script>
console.log("smoke message", 42);
console.warn("smoke warning");
fetch("/missing");
setTimeout(() => { throw new RangeError("smoke exception"); });
const open = indexedDB.open("smoke", 1);
open.onupgradeneeded = () => open.result.createObjectStore("store").put(1, "key");
open.onsuccess = () => document.title = "ready";
</script>"""

# Text of the page and of every shadow tree in it.
DEEP_TEXT = """(function text(node) {
    if (node.nodeType === Node.TEXT_NODE) return node.data;
    if (node.nodeName === "STYLE" || node.nodeName === "SCRIPT") return "";
    return [...(node.shadowRoot ? [node.shadowRoot] : []), ...node.childNodes]
        .map(text).join(" ");
})(document)"""


class Fixture(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        found = self.path.split("?")[0] == "/"
        data = FIXTURE_PAGE if found else b"missing"
        self.send_response(200 if found else 404)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, *_):
        pass  # The browser hangs up on the untrusted certificate.


@contextmanager
def serve(certificate=None):
    with Server(("127.0.0.1", 0), Fixture) as server:
        if certificate:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(certificate)
            # Handshake in the request's thread, not the accepting one.
            server.socket = context.wrap_socket(
                server.socket, server_side=True, do_handshake_on_connect=False)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            yield f"127.0.0.1:{server.server_port}"
        finally:
            server.shutdown()


def self_signed(directory):
    path = Path(directory) / "certificate.pem"
    subprocess.run(
        ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
         "-subj", "/CN=127.0.0.1", "-keyout", path, "-out", f"{path}.crt"],
        check=True, capture_output=True, timeout=30)
    with path.open("a") as out:
        out.write(Path(f"{path}.crt").read_text())
    return path


class Page:
    """One tab, observed over DevTools through all of its navigations."""

    def __init__(self, browser, tab, url):
        import websocket
        self.browser, self.tab = browser, tab

        def find():
            with urllib.request.urlopen(
                    f"http://127.0.0.1:{browser.port}/json/list", timeout=5) as r:
                return [t for t in json.load(r)
                        if t["type"] == "page" and t["url"].startswith(url)]
        self.id = until(find, f"DevTools target for {url}")[0]["id"]
        self.sock = websocket.create_connection(
            f"ws://127.0.0.1:{browser.port}/devtools/page/{self.id}",
            timeout=20, suppress_origin=True)
        self.last = 0
        self.events = []
        for domain in ("Page", "Runtime", "Log", "Network"):
            self.call(f"{domain}.enable")

    def close(self):
        self.sock.close()

    def call(self, method, **params):
        self.last += 1
        self.sock.send(json.dumps({"id": self.last, "method": method, "params": params}))
        while True:
            message = json.loads(self.sock.recv())
            if message.get("id") == self.last:
                if "error" in message:
                    raise RuntimeError(f"{method}: {message['error']['message']}")
                return message["result"]
            if "method" in message:
                self.events.append(message)

    def eval(self, code):
        result = self.call("Runtime.evaluate", expression=code, returnByValue=True,
                           awaitPromise=True, userGesture=True)
        if "exceptionDetails" in result:
            raise RuntimeError(result["exceptionDetails"].get("exception", {})
                               .get("description", "exception"))
        return result["result"].get("value")

    def wait(self, code, why):
        last = None

        def probe():
            nonlocal last
            try:
                return self.eval(f"!!({code})")  # An element can't be returned.
            except RuntimeError as error:  # Not there yet, or between documents.
                last = error
                return None
        try:
            return until(probe, why, 20)
        except AssertionError as error:
            try:
                where = self.eval("location.href + ' ' + document.title")
            except RuntimeError:
                where = "no document"
            raise AssertionError(f"{error}; at {where}; last error: {last}") from None

    def open(self, url):
        """Through the shell, as a user would."""
        self.events.clear()
        self.browser.ipc("open", self.tab, url)

    def refused(self, url):
        """The error of a navigation that must not produce a page."""
        # Answered once the navigation has committed or failed, so there's no
        # delay to guess before concluding that nothing opened.
        return self.call("Page.navigate", url=url).get("errorText")

    def seen(self, method):
        return [e["params"] for e in self.events if e["method"] == method]

    def problems(self):
        """Script errors and requests that got no response since open()."""
        time.sleep(0.2)  # Late modules and images.
        self.eval("1")  # Collect the events so far.
        urls = {e["requestId"]: e["request"]["url"]
                for e in self.seen("Network.requestWillBeSent")}
        found = [f"{urls.get(e['requestId'])}: {e['errorText']}"
                 for e in self.seen("Network.loadingFailed") if not e.get("canceled")]
        found += [e["exceptionDetails"].get("exception", {}).get("description")
                  or e["exceptionDetails"]["text"]
                  for e in self.seen("Runtime.exceptionThrown")]
        found += [f"{e['entry'].get('url', '')}: {e['entry']['text']}"
                  for e in self.seen("Log.entryAdded") if e["entry"]["level"] == "error"]
        # A page whose strings weren't filled in shows their names.
        if "$i18n" in self.eval(DEEP_TEXT):
            found.append("unreplaced string")
        return found


def check_console(browser, page, root):
    page.open(root + "/")
    page.wait("document.title === 'ready'", "fixture page")

    def arrived():
        page.eval("1")
        return (page.seen("Runtime.exceptionThrown") and
                any("404" in e["entry"]["text"] for e in page.seen("Log.entryAdded")))
    until(arrived, "exception and failed request in the console")
    logged = [[a.get("value") for a in e["args"]]
              for e in page.seen("Runtime.consoleAPICalled")]
    assert ["smoke message", 42] in logged and ["smoke warning"] in logged, logged
    thrown = page.seen("Runtime.exceptionThrown")[0]["exceptionDetails"]
    assert "RangeError: smoke exception" in thrown["exception"]["description"], thrown
    message = page.eval("document.querySelector('input').validationMessage")
    assert message == "Please fill out this field.", message

    # The same messages in the packaged DevTools, which the debugging port serves.
    base = f"http://127.0.0.1:{browser.port}/devtools/devtools_app.html"
    tab = browser.json("open-focus-tab", f"{base}?panel=console&ws=127.0.0.1:"
                       f"{browser.port}/devtools/page/{page.id}")["active_tabid"]
    tools = Page(browser, tab, base)
    try:
        for text in ("Elements", "Console", "smoke message", "smoke warning",
                     "smoke exception"):
            tools.wait(f"{DEEP_TEXT}.includes({json.dumps(text)})", f"{text!r} in DevTools")
    finally:
        tools.close()
        browser.ipc("tab-close", tab)
    browser.ipc("tab-focus", page.tab)
    print("PASS console messages, exceptions, form strings and packaged DevTools")


def check_pages(page, root, pages):
    failures = []
    for host, ready in pages.items():
        page.open(f"chrome://{host}")
        ready = ready.replace("FIXTURE", json.dumps(root.split("//")[1]))
        try:
            page.wait(f"location.host === '{host}' && document.readyState === 'complete'"
                      f" && ({ready})", f"chrome://{host}")
            failures += [f"chrome://{host}: {p}" for p in page.problems()]
        except AssertionError as error:
            failures.append(str(error))
    # Report every page at once; one lost bundle often breaks several.
    assert not failures, "\n".join(failures)
    print("PASS", *pages)


def check_closed(page, root):
    # A web page may not navigate itself or a frame to one, shipped or not.
    page.open(root + "/?closed")
    page.wait("location.search && document.title === 'ready' && (window.kept = true)",
              "fixture page")
    page.eval("location.href = 'chrome://version/'; true")
    page.eval("""new Promise(done => {
        const frame = document.createElement("iframe");
        frame.src = "chrome://version/";
        document.body.append(frame);
        setTimeout(done, 500);
    })""")
    assert page.eval("window.kept === true"), "a page navigated itself to chrome://"
    frames = [f["frame"]["url"] for f in
              page.call("Page.getFrameTree")["frameTree"].get("childFrames", [])]
    assert not any(url.startswith("chrome:") for url in frames), frames
    # Blocked ones keep the current page; the empty ones show an error instead.
    opened = []
    for host in [*CLOSED, *REMOVED, *EMPTY]:
        refused = page.refused(f"chrome://{host}/")
        if not refused or page.eval("location.protocol") == "chrome:":
            opened.append(host)
    assert not opened, f"opened: {opened}"
    print("PASS pages that aren't shipped stay closed")


def check_urls(page):
    """The list of pages, and its switch for the debugging ones."""
    page.open("chrome://chrome-urls")
    app = "document.querySelector('chrome-urls-app').shadowRoot"
    page.wait(f"{app}.querySelectorAll('li').length > 10 && {app}.querySelector('cr-button')",
              "list of pages")
    problems = page.problems()
    assert not problems, problems
    # Command URLs, last, are listed as plain text too.
    listed = set(page.eval(f"[...{app}.querySelectorAll('li')].map("
                           "e => e.textContent.trim().replace('chrome://', ''))"))
    missing = {*PAGES, *INTERNAL} - listed
    assert not missing, f"not listed: {missing}"
    # The engine lists this one without checking that it exists.
    extra = {*REMOVED} - {"profile-internals"} & listed
    assert not extra, f"listed but not shipped: {extra}"
    links = f"[...{app}.querySelectorAll('li a')].some(e => e.href.includes('network-errors'))"
    assert not page.eval(links), "debugging pages start enabled"
    page.eval(f"{app}.querySelector('cr-button').click()")
    page.wait(links, "debugging pages enabled")
    print("PASS list of pages and the debugging switch")


def check_errors(page, secure, directory):
    page.open(f"http://127.0.0.1:{unused_port()}/")
    page.wait("location.protocol === 'chrome-error:' &&"
              " document.body?.innerText.includes('ERR_CONNECTION_REFUSED')", "refused page")
    text = page.eval("document.body.innerText")
    assert "This site can’t be reached" in text and "refused to connect" in text, text
    assert "$i18n" not in text, text

    # Not a DNS error: the page replaces that code with its own diagnosis.
    page.open("chrome://network-error/-109")
    page.wait("document.body?.innerText.includes('ERR_ADDRESS_UNREACHABLE')", "listed error")
    text = page.eval("document.body.innerText")
    assert "is unreachable" in text, text

    page.open(f"https://{secure}/")
    page.wait("location.protocol === 'chrome-error:' && document.querySelector("
              "'#details-button') && document.querySelector('#error-code').textContent",
              "certificate warning")
    text = page.eval("document.title + document.body.textContent")
    for expected in ("Privacy error", "Your connection is not private", "Back to safety",
                     "ERR_CERT_AUTHORITY_INVALID"):
        assert expected in text, (expected, text)
    assert "$i18n" not in text, text
    # There are no settings behind Chrome's offer of enhanced protection.
    assert page.eval("document.querySelector('#enhanced-protection-link') === null")
    assert page.eval("document.querySelector('#details').offsetHeight") == 0
    page.eval("document.querySelector('#details-button').click()")
    page.wait("document.querySelector('#details').offsetHeight > 0", "warning details")

    # The viewer behind the warning's error code. DevTools opens the same one.
    page.eval("certificateErrorPageController.showCertificateViewer()")
    viewer = Page(page.browser, None, "chrome://view-cert/")
    try:
        viewer.wait("document.querySelector('#issued-cn').textContent === '127.0.0.1' &&"
                    " document.querySelector('cr-tab-box').shadowRoot", "certificate viewer")
        viewer.eval("document.querySelector('#details-tab').click()")
        viewer.wait("document.querySelector('#details').innerText.includes('Export')",
                    "certificate details")
        problems = viewer.problems()
        assert not problems, problems
    finally:
        viewer.close()

    page.open(Path(directory).as_uri() + "/")
    page.wait("document.body?.innerText.includes('smoke entry.txt')", "directory listing")
    heading = page.eval("document.querySelector('h1').innerText")
    assert heading.startswith("Index of "), heading
    print("PASS network errors, certificate warning and viewer, directory listing")


def run(binary):
    failures = []
    with tempfile.TemporaryDirectory(prefix="vb-resources-") as certs, \
            tempfile.TemporaryDirectory(prefix="vb-listing-") as listing, \
            serve() as plain, serve(self_signed(certs)) as secure:
        root = f"http://{plain}"
        (Path(listing) / "smoke entry.txt").write_text("entry")
        # Lets the packaged DevTools, a page itself, use the debugging port.
        with launch(binary, url=root + "/", switches=["--remote-allow-origins=*"]) as b:
            page = Page(b, b.json("status")["active_tabid"], root)
            try:
                # Each opens its own pages, so one failure needn't hide the rest.
                for check, *arguments in (
                        (check_console, b, page, root),
                        (check_closed, page, root),
                        (check_pages, page, root, {**PAGES, **INTERNAL}),
                        (check_urls, page),
                        (check_errors, page, secure, listing)):
                    try:
                        check(*arguments)
                    except (AssertionError, RuntimeError) as error:
                        failures.append(f"{check.__name__}: {error}")
                        print("FAIL", failures[-1])
            finally:
                page.close()
            b.close_window()
    if failures:
        raise SystemExit(f"{len(failures)} checks failed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
