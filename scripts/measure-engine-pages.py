#!/usr/bin/env python3
"""Measure what a page costs its renderer: loading, many frames, and input.

  python3 scripts/measure-engine-pages.py old/Release/vimbrowser new/Release/vimbrowser

Every page comes from a loopback server, and each run has its own profile.
  load     an article page, loaded again and again in one tab
  frames   a page with 100 small same-origin frames, loaded again and again
  input    300 trusted clicks and keys on a page that updates 40 nodes for each

"instructions" are the renderer's user-space instructions for each load or input.
Compare builds with them: for `load` they barely change with the load on the
machine, for `frames` and `input` two copies of one build can differ by 3% on a busy
one. They need perf and kernel.perf_event_paranoid <= 2. "heap" is the page's JavaScript and
DOM memory with the last page open.

"cpu_ms" and "load_ms" mean nothing when others use the machine. They are only
reported if it was idle before and after every run of the scenario. "busy" is the
largest share of its CPU time that was in use at those moments.

With several builds the runs alternate, and the ratios are to the first build.
--record DIR also writes a perf.data for each scenario, to see where time goes.
"""
import argparse
from contextlib import closing, contextmanager
import functools
import http.server
import json
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tests"))
from engine_harness import launch, until  # noqa: E402

# Few different text colours and line heights, as on real pages: with hundreds,
# comparing inherited styles took a quarter of a load instead of 0.1%.
STYLE = "".join(
    f".c{i}{{color:rgb({i % 6 * 40},40,80);margin:{i % 7}px;padding:1px 2px}}"
    f".row:hover .c{i}>span{{text-decoration:underline}}"
    f"article[data-kind='{i}'] p.c{i}:nth-child(2n){{border:1px solid #ccc}}"
    for i in range(400))
SCRIPT = """
const list = document.querySelector('#list');
for (let i = 0; i < 300; i++) {
  const row = document.createElement('div');
  row.className = 'row c' + i;
  row.innerHTML = '<span class="a">' + i + '</span><a href="/other?' + i +
      '">Item ' + i + '</a><button type=button>Open</button>';
  row.addEventListener('click', event => event.currentTarget.classList.add('seen'));
  list.append(row);
}
document.querySelectorAll('.row').forEach(row => row.getBoundingClientRect());
"""
# Loads itself again until it has run `n` times, then waits.
AGAIN = """
addEventListener('load', () => setTimeout(() => {
  const at = new URL(location.href), left = +at.searchParams.get('n');
  const timing = performance.getEntriesByType('navigation')[0];
  const times = JSON.parse(sessionStorage.times || '[]');
  times.push(timing.loadEventEnd - timing.startTime);
  sessionStorage.times = JSON.stringify(times);
  if (left > 1) {
    at.searchParams.set('n', left - 1);
    location.replace(at);
  } else {
    document.title = 'done';
  }
}, 60));
"""
PICTURE = ("<svg xmlns='http://www.w3.org/2000/svg' width='40' height='30'>"
           "<rect width='40' height='30' fill='teal'/></svg>")


def article():
    parts = [f"<article data-kind={i}><h2 id=h{i}>Heading {i}</h2>"
             f"<img src=/picture.svg?{i} width=40 height=30 alt=''>" +
             "".join(f"<p class='c{i} t{j}' style='line-height:1.{j % 2}'>Some <b>words</b> to lay "
                     f"out, <a href=/page?{i}.{j}>a link</a> and <span>a few more</span>.</p>"
                     for j in range(8)) + "</article>" for i in range(60)]
    return ("<!doctype html><html lang=en><meta charset=utf-8><title>Article</title>"
            "<link rel=stylesheet href=/style.css><script src=/early.js defer></script>"
            f"{''.join(parts)}<form><input name=q><select><option>1<option>2</select></form>"
            f"<div id=list></div><script src=/script.js></script><script>{AGAIN}</script>")


def frames():
    return ("<!doctype html><title>Frames</title><style>iframe{width:90px;height:40px}</style>" +
            "".join(f"<iframe src=/frame?{i}></iframe>" for i in range(100)) +
            f"<script>{AGAIN}</script>")


CLICKS = """<!doctype html><title>Input</title><style>.on{color:red}</style>
<button id=b style="position:fixed;left:0;top:0;width:200px;height:100px">Go</button>
<input id=i style="position:fixed;left:0;top:120px">
<div id=list style="margin-top:160px"></div><script>
let turn = 0;
function update() {
  turn++;
  Promise.resolve().then(() => {
    const rows = [];
    for (let i = 0; i < 40; i++) {
      const row = document.createElement('div');
      row.textContent = 'Turn ' + turn + ' row ' + i;
      row.className = i % 2 ? 'on' : '';
      rows.push(row);
    }
    document.querySelector('#list').replaceChildren(...rows);
  });
}
b.addEventListener('click', update);
i.addEventListener('input', update);
</script>"""

FILES = {
    "/article": ("text/html", article()),
    "/frames": ("text/html", frames()),
    "/input": ("text/html", CLICKS),
    "/frame": ("text/html", "<!doctype html><title>f</title><p>Frame <b>text</b>"
                            "<script>document.body.dataset.x = 1</script>"),
    "/style.css": ("text/css", STYLE),
    "/script.js": ("text/javascript", SCRIPT),
    "/early.js": ("text/javascript", "document.documentElement.dataset.early = 1;"),
    "/picture.svg": ("image/svg+xml", PICTURE),
}


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self):
        kind, text = FILES.get(urllib.parse.urlsplit(self.path).path, ("text/plain", ""))
        body = text.encode()
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "max-age=600" if kind != "text/html" else "no-store")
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


def renderer(browser):
    """The page's process: the renderer that has used the most CPU time."""
    info = browser.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]
    return max((p for p in info if p["type"] == "renderer"), key=lambda p: p["cpuTime"])["id"]


def cpu_ns(pid):
    return sum(int(path.read_text().split()[0])
               for path in Path(f"/proc/{pid}/task").glob("*/schedstat"))


# With most of a machine in use, load_ms of two copies of one build differed by 11%.
IDLE = 0.1
TIMES = ("load_ms", "cpu_ms")


def cpu_times():
    """Clock ticks since boot, over all CPUs: in use, and in total."""
    ticks = [int(n) for n in Path("/proc/stat").read_text().split("\n", 1)[0].split()[1:9]]
    return sum(ticks) - ticks[3] - ticks[4], sum(ticks)  # Not idle or iowait.


def busy(seconds=1):
    """The share of the machine's CPU time that is in use, with no browser of ours."""
    used, total = cpu_times()
    time.sleep(seconds)
    used_after, total_after = cpu_times()
    return (used_after - used) / max(total_after - total, 1)


def summary(samples, shares):
    """The report of one scenario: without times if the machine was not idle."""
    if max(shares) > IDLE:
        samples = [[{k: v for k, v in run.items() if k not in TIMES} for run in runs]
                   for runs in samples]
    medians = [{key: statistics.median(run[key] for run in runs) for key in runs[0]}
               for runs in samples]
    return {"busy": round(max(shares), 3), "builds": medians, "samples": samples} | (
        {"ratio": [{key: round(m[key] / medians[0][key], 4) for key in m if medians[0].get(key)}
                   for m in medians[1:]]} if len(medians) > 1 else {})


class Counter:
    """Counts one process from start() to stop()."""

    def __init__(self, pid, record):
        self.pid = pid
        tool = shutil.which("perf")
        self.perf = None
        if not tool:
            return
        command = ([tool, "record", "-q", "-e", "instructions:u", "-F", "4999", "-o", record]
                   if record else [tool, "stat", "-x,", "-e", "instructions:u"])
        self.record = record
        self.perf = subprocess.Popen(command + ["-p", str(pid)], text=True,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        time.sleep(0.5)

    def stop(self):
        if not self.perf:
            return None
        self.perf.send_signal(2)
        text = self.perf.communicate(timeout=20)[1]
        if self.record:
            return None
        value = text.split(",")[0]
        return int(value) if value.isdigit() else None


def page_socket(browser, title):
    import websocket

    def target():
        with urllib.request.urlopen(f"http://127.0.0.1:{browser.port}/json/list",
                                    timeout=5) as response:
            return next((t["webSocketDebuggerUrl"] for t in json.load(response)
                         if t["type"] == "page" and t["title"] == title), None)
    return websocket.create_connection(until(target, "the page's debugging target"),
                                       timeout=60, suppress_origin=True)


def cdp(sock, method, **params):
    sock.send(json.dumps({"id": 1, "method": method, "params": params}))
    while True:
        message = json.loads(sock.recv())
        if message.get("id") == 1:
            if "error" in message:
                raise RuntimeError(message)
            return message["result"]


def heap(sock):
    cdp(sock, "HeapProfiler.collectGarbage")
    usage = cdp(sock, "Runtime.getHeapUsage")
    return {"js_kib": usage["usedSize"] // 1024,
            "dom_kib": usage.get("embedderHeapUsedSize", 0) // 1024}


def measure(binary, scenario, count, switches, record=None):
    with server() as origin, launch(binary, url="about:blank", switches=switches) as browser:
        tab = browser.json("tabs")["active_tabid"]
        js = functools.partial(browser.js, tab)
        path = {"load": "/article", "frames": "/frames", "input": "/input"}[scenario]
        warm = 5 if scenario != "input" else 1

        def title():
            # Not through JavaScript, which has no page to run in between loads.
            return next(t["title"] for t in browser.json("tabs")["tabs"] if t["id"] == tab)

        def go(times):
            js(f"sessionStorage.times = '[]'; document.title = 'going'; "
               f"location.href = '{path}?n={times}&at={time.monotonic()}'")
            until(lambda: title() == "done", scenario, 120)

        js(f"location.href = '{origin}{path}?n={warm}'")
        until(lambda: title() in ("done", "Input"), "the first pages", 60)
        result = {}
        if scenario == "input":
            with closing(page_socket(browser, "Input")) as sock:
                def press(times):
                    js("document.querySelector('#i').focus()")
                    for turn in range(times):
                        if turn % 2:
                            for kind in ("keyDown", "keyUp"):
                                cdp(sock, "Input.dispatchKeyEvent", type=kind, key="a",
                                    code="KeyA", windowsVirtualKeyCode=65,
                                    **({"text": "a"} if kind == "keyDown" else {}))
                        else:
                            for kind in ("mousePressed", "mouseReleased"):
                                cdp(sock, "Input.dispatchMouseEvent", type=kind, x=50, y=50,
                                    button="left", clickCount=1)
                            js("document.querySelector('#i').focus()")
                press(20)
                pid = renderer(browser)
                counter, before = Counter(pid, record), cpu_ns(pid)
                press(count)
                after = cpu_ns(pid)
                instructions = counter.stop()
                assert js("turn") == count + 20, js("turn")
                result["heap"] = heap(sock)
        else:
            pid = renderer(browser)
            counter, before = Counter(pid, record), cpu_ns(pid)
            go(count)
            after = cpu_ns(pid)
            instructions = counter.stop()
            assert renderer(browser) == pid, "the page moved to another process"
            times = json.loads(js("sessionStorage.times"))
            assert len(times) == count, times
            result["load_ms"] = round(statistics.median(times), 2)
            with closing(page_socket(browser, "done")) as sock:
                result["heap"] = heap(sock)
        result["cpu_ms"] = round((after - before) / 1e6 / count, 3)
        if instructions:
            result["instructions"] = instructions // count
        return result


def flat(result):
    values = {key: value for key, value in result.items() if key != "heap"}
    return values | {f"heap_{key}": value for key, value in result["heap"].items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary", nargs="+")
    parser.add_argument("--scenario", action="append", choices=("load", "frames", "input"))
    parser.add_argument("--count", type=int, help="loads or inputs in each run")
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--switch", action="append", default=[])
    parser.add_argument("--record", type=Path, help="write perf.data files here, one run each")
    args = parser.parse_args()
    report = {}
    for scenario in args.scenario or ("load", "frames", "input"):
        count = args.count or {"load": 40, "frames": 15, "input": 300}[scenario]
        samples = [[] for _ in args.binary]
        shares = [busy()]
        for run in range(1 if args.record else args.runs):
            order = list(enumerate(args.binary))
            for index, binary in (order if run % 2 == 0 else order[::-1]):
                record = None
                if args.record:
                    args.record.mkdir(parents=True, exist_ok=True)
                    record = str(args.record / f"{scenario}-{index}.data")
                samples[index].append(
                    flat(measure(binary, scenario, count, args.switch, record)))
                shares.append(busy())
        report[scenario] = summary(samples, shares)
        if max(shares) > IDLE:
            print(f"{scenario}: no times, up to {max(shares):.0%} of the machine was in use",
                  file=sys.stderr)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
