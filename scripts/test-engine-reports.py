#!/usr/bin/env python3
"""Check what a page and DevTools are told about the features a page uses.

  python3 scripts/test-engine-reports.py path/to/Release/vimbrowser

Covers deprecation reports of a page and of the service worker that controls it,
DevTools issues, a warning shown once per page, and soft navigations: in a
Performance recording, and as performance entries when the feature is on.
"""
from contextlib import closing, contextmanager
import http.server
import json
from pathlib import Path
import sys
import threading
import time
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tests"))
from engine_harness import launch, until  # noqa: E402

PAGE = """<!doctype html><title>Reports</title>
<button id=b style="position:fixed;left:0;top:0;width:200px;height:100px">Go</button>
<main style="margin-top:120px"></main><script>
const reports = [], entries = [];
new ReportingObserver(list => reports.push(...list.map(r => r.body.id)),
                      {types: ['deprecation'], buffered: true}).observe();
if (PerformanceObserver.supportedEntryTypes.includes('soft-navigation')) {
  new PerformanceObserver(list => entries.push(...list.getEntries().map(e => e.name)))
      .observe({type: 'soft-navigation', buffered: true});
}
let turn = 0;
b.addEventListener('click', () => {
  history.pushState({}, '', '/soft' + ++turn);
  document.querySelector('main').innerHTML =
      '<h1 style="font-size:60px">Turn ' + turn + ' with enough text to count</h1>';
});
</script>"""
# What the DevTools Performance panel records by default: TimelineController.ts,
# startRecording(), with JavaScript samples and screenshots on.
RECORDING = ["-*", "blink.console", "loading", "blink.user_timing", "devtools.timeline",
             "disabled-by-default-devtools.target-rundown",
             "disabled-by-default-devtools.timeline.frame",
             "disabled-by-default-devtools.timeline.stack",
             "disabled-by-default-devtools.timeline",
             "disabled-by-default-devtools.v8-source-rundown-sources",
             "disabled-by-default-devtools.v8-source-rundown",
             "disabled-by-default-layout_shift.debug", "disabled-by-default-v8.inspector",
             "disabled-by-default-v8.cpu_profiler.hires", "disabled-by-default-lighthouse",
             "v8.execute", "v8", "cppgc", "navigation,rail",
             "disabled-by-default-v8.cpu_profiler", "disabled-by-default-devtools.screenshot"]
WORKER = """
addEventListener('install', () => skipWaiting());
addEventListener('activate', event => event.waitUntil(clients.claim()));
addEventListener('message', event => event.waitUntil((async () => {
  const canvas = new OffscreenCanvas(2, 2);
  canvas.getContext('2d');
  const image = await createImageBitmap(await canvas.convertToBlob(),
                                        {imageOrientation: 'none'});
  event.source.postMessage(image.width);
})()));
"""


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        worker = self.path.startswith("/worker.js")
        body = (WORKER if worker else PAGE).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/javascript" if worker else "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


@contextmanager
def server():
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    httpd.daemon_threads = True
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    try:
        yield f"http://127.0.0.1:{httpd.server_address[1]}"
    finally:
        httpd.shutdown()


class Session:
    """The page's DevTools connection. Keeps the events it receives."""

    def __init__(self, browser):
        import websocket

        def target():
            with urllib.request.urlopen(f"http://127.0.0.1:{browser.port}/json/list",
                                        timeout=5) as response:
                return next((t["webSocketDebuggerUrl"] for t in json.load(response)
                             if t["type"] == "page" and t["title"] == "Reports"), None)
        self.sock = websocket.create_connection(until(target, "the page's debugging target"),
                                                timeout=30, suppress_origin=True)
        self.events, self.id = [], 0

    def close(self):
        self.sock.close()

    def call(self, method, **params):
        self.id += 1
        self.sock.send(json.dumps({"id": self.id, "method": method, "params": params}))
        while True:
            message = json.loads(self.sock.recv())
            if message.get("id") == self.id:
                assert "error" not in message, message
                return message["result"]
            self.events.append(message)

    def js(self, code):
        result = self.call("Runtime.evaluate", expression=code, awaitPromise=True,
                           returnByValue=True, userGesture=True)
        assert "exceptionDetails" not in result, result
        return result["result"].get("value")

    def click(self):
        for kind in ("mousePressed", "mouseReleased"):
            self.call("Input.dispatchMouseEvent", type=kind, x=50, y=50, button="left",
                      clickCount=1)

    def seen(self, method):
        self.js("new Promise(done => setTimeout(done, 100))")
        return [e["params"] for e in self.events if e["method"] == method]


def open_page(binary, switches=()):
    @contextmanager
    def opened():
        with server() as origin, launch(binary, url=origin + "/", switches=switches) as browser, \
                closing(Session(browser)) as page:
            page.call("Page.enable")
            until(lambda: page.js("document.readyState") == "complete", "the page")
            yield page
    return opened()


def check_page_reports(binary):
    with open_page(binary) as page:
        page.call("Audits.enable")
        page.call("Log.enable")
        page.js("for (let i = 0; i < 2; i++) { const request = new XMLHttpRequest();"
                "request.open('GET', '/', false); request.send(); }")
        name = "XMLHttpRequestSynchronousInNonWorkerOutsideBeforeUnload"
        until(lambda: page.js("reports.length"), "the page's deprecation report")
        assert page.js("reports") == [name], page.js("reports")

        page.js("for (let i = 0; i < 3; i++) {"
                "document.createElement('iframe').setAttribute('gesture', 'media'); }"
                "new WebAssembly.Memory({initial: 1, maximum: 1, shared: true}).buffer; 0")

        def issues():
            return {i["issue"]["code"]: i["issue"]["details"]
                    for i in page.seen("Audits.issueAdded")}
        until(lambda: {"DeprecationIssue", "SharedArrayBufferIssue"} <= set(issues()),
              "the DevTools issues")
        warnings = [e for e in page.seen("Log.entryAdded")
                    if 'gesture="media"' in e["entry"]["text"]]
        console = [e for e in page.seen("Runtime.consoleAPICalled") if "gesture" in str(e)]
        assert len(warnings) + len(console) == 1, warnings + console


def check_worker_reports(binary):
    with open_page(binary) as page:
        width = page.js("""(async () => {
          await navigator.serviceWorker.register('/worker.js');
          await navigator.serviceWorker.ready;
          if (!navigator.serviceWorker.controller) {
            await new Promise(done => navigator.serviceWorker.oncontrollerchange = done);
          }
          const answer = new Promise(done => navigator.serviceWorker.onmessage = done);
          navigator.serviceWorker.controller.postMessage(0);
          return (await answer).data;
        })()""")
        assert width == 2, width
        until(lambda: page.js("reports.length"), "the service worker's deprecation in the page")
        name = "ObsoleteCreateImageBitmapImageOrientationNone"
        assert page.js("reports") == [name], page.js("reports")


def check_soft_navigation_recording(binary):
    with open_page(binary) as page:
        page.click()
        until(lambda: page.js("turn") == 1, "the first click")
        # Its event is written when its text is painted: let that pass first.
        page.js("new Promise(done => setTimeout(done, 500))")
        page.call("Tracing.start", transferMode="ReportEvents", categories=",".join(RECORDING))
        for turn in (2, 3):
            page.click()
            until(lambda: page.js("turn") == turn, "a click while recording")
            page.js("new Promise(done => setTimeout(done, 500))")
        page.call("Tracing.end")
        until(lambda: page.seen("Tracing.tracingComplete"), "the end of the recording")
        events = [e for part in page.seen("Tracing.dataCollected") for e in part["value"]]
        found = sorted((e for e in events if e["name"] == "SoftNavigationStart"),
                       key=lambda e: e["ts"])
        # The click before the recording is not in it; each later one is, once.
        contexts = [e["args"]["context"] for e in found]
        assert [c["URL"].rsplit("/", 1)[1] for c in contexts] == ["soft2", "soft3"], found
        # DevTools shows the event for the frame it belongs to and reads these fields.
        frame = page.call("Page.getFrameTree")["frameTree"]["frame"]["id"]
        for event, context in zip(found, contexts):
            assert event["ph"] == "n" and event["args"]["frame"] == frame, event
            assert context["performanceTimelineNavigationId"] > 0, event
            assert context["domModifications"] > 0 and context["paintedArea"] > 0, event
            assert context["firstContentfulPaint"] > 0, event
        assert page.js("entries") == [], "soft navigation entries without the feature"


def check_soft_navigation_entries(binary):
    switches = ["--enable-features=SoftNavigationHeuristics"]
    with open_page(binary, switches) as page:
        for turn in (1, 2):
            page.click()
            until(lambda: page.js("entries.length") == turn, "the soft navigation entry")
        assert [n.rsplit("/", 1)[1] for n in page.js("entries")] == ["soft1", "soft2"]


def main():
    binary = sys.argv[1]
    failed = 0
    for check in (check_page_reports, check_worker_reports, check_soft_navigation_recording,
                  check_soft_navigation_entries):
        start = time.monotonic()
        try:
            check(binary)
            result = "ok"
        except (AssertionError, RuntimeError) as error:
            result, failed = f"FAIL {error}", failed + 1
        print(f"{check.__name__[6:]}: {result} ({time.monotonic() - start:.1f} s)", flush=True)
    return failed > 0


if __name__ == "__main__":
    sys.exit(main())
