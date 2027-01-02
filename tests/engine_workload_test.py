#!/usr/bin/env python3
"""Exercise a large restored session and real, loaded documents on Linux or macOS.

Uses a throwaway profile, a local HTTP fixture, and the browser's own IPC.
Memory is read from the entire process tree, with no page debugger attached.
The browser and all children must be running on the same machine as the test.
"""
import argparse
import collections
import contextlib
import http.server
import json
from pathlib import Path
import statistics
import threading
import time
import urllib.parse

import psutil

from engine_harness import MAC, launch

if MAC:
    import ctypes
    import os

    # sys/resource.h, RUSAGE_INFO_V0. Use the footprint charged by macOS.
    # Summing RSS across processes also counts shared framework pages repeatedly.
    class Usage(ctypes.Structure):
        _fields_ = [("uuid", ctypes.c_uint8 * 16)] + [
            (name, ctypes.c_uint64) for name in (
                "user_time", "system_time", "pkg_idle_wkups", "interrupt_wkups",
                "pageins", "wired_size", "resident_size", "phys_footprint",
                "proc_start_abstime", "proc_exit_abstime")]

    pid_usage = ctypes.CDLL("/usr/lib/libproc.dylib", use_errno=True).proc_pid_rusage
    pid_usage.argtypes = (ctypes.c_int, ctypes.c_int, ctypes.POINTER(Usage))
    pid_usage.restype = ctypes.c_int

DOCUMENT = r"""<!doctype html><meta charset=utf-8><title>Folder __TAB__</title>
<style>
body { margin:auto; background:white; font:15px/1.4 sans-serif; color:#152133 }
header { position:sticky; top:0; background:white; padding:12px; z-index:1 }
main { margin:6px; display:grid; grid-template-columns:1fr }
article { display:grid; grid-template-columns:minmax(6em,1fr) 3fr auto;
          gap:14px; padding:7px 10px; border-top:1px solid #d1dce7 }
article.new { color:#194b77; background:linear-gradient(to right,#ecf4ff,transparent) }
article:nth-child(2n) time { font-variant-numeric:tabular-nums }
small { display:block; overflow:hidden; text-overflow:ellipsis; white-space:nowrap }
</style>
<header>Folder __TAB__ <input id="draft" aria-label="Draft"></header>
<main></main>
<script>
const folder=__TAB__, count=__ROWS__;
const list=document.querySelector('main');
function populate() {
  const names=['Riley','Jules','李','Aria','Dara','Inès','مريم','Ari'];
  const rows=[];
  for(let n=0;n<count;n++){
    rows.push('<article data-index="'+n+'" class="'+(n%5?'seen':'new')+
              '"><strong>'+names[n%names.length]+'</strong><section>Item '+folder+
              '.'+n+'<small>Project &amp; update '+(n+1)+' of '+count+
              '</small></section><time>'+String(n%24).padStart(2,'0')+
              ':'+String(n%60).padStart(2,'0')+'</time></article>');
  }
  list.innerHTML=rows.join('');
  draft.value='Draft '+folder;
  draft.setSelectionRange(1,3);
  return list.offsetHeight;
}
const height=populate();
function report(key) {
  navigator.sendBeacon('/report/'+folder+'/'+key, String(height));
}
document.addEventListener('visibilitychange',()=>report(document.visibilityState));
requestAnimationFrame(()=>requestAnimationFrame(()=>report('painted')));
function edit() {
  for(let i=0;i<count;i+=7) list.children[i].classList.toggle('new');
  list.firstElementChild.querySelector('small').textContent='Changed '+folder;
  scrollTo(0, 120+folder);
  return draft.value+'|'+draft.selectionStart+'|'+draft.selectionEnd+'|'+
         list.childElementCount+'|'+list.offsetHeight+'|'+scrollY;
}
</script>"""


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_POST(self):
        _, route, tab, key = self.path.split("/")
        assert route == "report"
        height = int(self.rfile.read(int(self.headers['Content-Length'])))
        with self.server.cv:
            self.server.events[int(tab), key].append(height)
            self.server.cv.notify_all()
        self.send_response(204)
        self.end_headers()

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        if not path.startswith("/doc/"):
            self.send_response(204)
            self.end_headers()
            return
        tab = int(path.split("/")[-1])
        text = DOCUMENT.replace("__TAB__", str(tab)).replace("__ROWS__", str(self.server.rows))
        data = text.encode()
        with self.server.cv:
            self.server.loads[tab] += 1
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


@contextlib.contextmanager
def site(rows):
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as s:
        s.rows = rows
        s.events = collections.defaultdict(list)
        s.loads = collections.Counter()
        s.cv = threading.Condition()
        thread = threading.Thread(target=s.serve_forever, args=(0.025,), daemon=True)
        thread.start()
        try:
            yield s
        finally:
            s.shutdown()
            thread.join()


def wait(server, tab, event):
    with server.cv:
        log = server.events[tab, event]
        assert server.cv.wait_for(lambda: log, timeout=15), (tab, event, server.loads)
        return log[-1]


def process_memory(pid):
    if MAC:
        usage = Usage()
        if pid_usage(pid, 0, ctypes.byref(usage)):
            err = ctypes.get_errno()
            raise OSError(err, os.strerror(err))
        return {"footprint_kib": usage.phys_footprint // 1024,
                "rss_kib": usage.resident_size // 1024}
    rollup = Path(f"/proc/{pid}/smaps_rollup").read_text()
    fields = {s.split(':')[0]: int(s.split()[1]) for s in rollup.splitlines()
              if s.startswith(("Pss:", "Pss_Anon:", "Private_Clean:", "Private_Dirty:"))}
    return {"pss_kib": fields["Pss"], "anon_kib": fields["Pss_Anon"],
            "uss_kib": fields["Private_Clean"] + fields["Private_Dirty"]}


def footprint(browser):
    processes = browser.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]
    roles = {p["id"]: p["type"].lower() for p in processes}
    main = psutil.Process(browser.process.pid)
    totals = collections.Counter()
    for proc in [main, *main.children(recursive=True)]:
        try:
            memory = process_memory(proc.pid)
        except (FileNotFoundError, ProcessLookupError):
            continue
        group = "browser" if proc == main else (
            "renderer" if roles.get(proc.pid) == "renderer" else "aux")
        for prefix in ("all", group):
            for key, value in memory.items():
                totals[prefix+"_"+key] += value
            totals[prefix+"_processes"] += 1
    assert totals['browser_processes'] == 1 and totals['renderer_processes'], totals
    return dict(totals)


def focus(browser, previous, selected):
    browser.ipc("tab-focus", selected)
    if MAC:
        # Only the selected tab may animate in the never-shown test window.
        browser.ipc("tab-activity", selected, 60000)
        browser.ipc("tab-activity", previous, 0)


def run(exe, args):
    with site(args.rows) as server:
        url = f'http://127.0.0.1:{server.server_port}'
        state = (f"active=0\nnext_tab_id=5000\nshader={args.shader}\n" + "".join(
            f"tab={url}/doc/{i}\ntab_id={100+i}\n" for i in range(args.restore)))
        with launch(exe, state=state, switches=[f"--vimbrowser-shader={args.shader}"]) as browser:
            if MAC:
                browser.ipc("tab-activity", 100, 60000)
            owner_height = wait(server, 0, "painted")
            assert owner_height > args.rows*20
            assert server.loads == {0: 1}, server.loads
            results = {"ipc_ms": browser.start_ms, "restored": footprint(browser)}
            start = time.monotonic()
            heights = [owner_height]
            for i in range(1, args.tabs):
                focus(browser, 100+i-1, 100+i)
                heights.append(wait(server, i, "painted"))
                wait(server, i-1, "hidden")
            results["load_ms"] = round(1000*(time.monotonic()-start), 2)
            assert len(browser.json("tabs")["tabs"]) == args.restore
            assert server.loads == {i: 1 for i in range(args.tabs)}, server.loads
            results["loaded"] = footprint(browser)
            start = time.monotonic()
            for i in reversed(range(args.tabs)):
                if i != args.tabs-1:
                    focus(browser, 100+i+1, 100+i)
                value = browser.js(100+i, "edit()")
                assert value == f"Draft {i}|1|3|{args.rows}|{heights[i]}|{120+i}", value
            results["switch_edit_ms"] = round(1000*(time.monotonic()-start), 2)
            info = browser.json("tabs")
            assert info["active_tabid"] == info["visible_tabid"] == 100
            assert server.loads == {i: 1 for i in range(args.tabs)}
            targets = browser.browser_cdp("Target.getTargets")["targetInfos"]
            live = [t for t in targets if t["url"].startswith(url + "/doc/")]
            assert len(live) == args.tabs
            results['debugger_attached'] = sum(t['attached'] for t in live)
            results["edited"] = footprint(browser)
            color = browser.js(100, "getComputedStyle(document.body).backgroundColor")
            # Pages always read their own colors.
            assert color == "rgb(255, 255, 255)", color
            results["background"] = color
            results["heights"] = heights
            return results


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("binary", type=Path)
    cli.add_argument("--compare", type=Path, help="Run this reference browser as well.")
    cli.add_argument("--shader", choices=("on", "off"), default="on")
    cli.add_argument("--tabs", type=int, default=12)
    cli.add_argument("--restore", type=int, default=340)
    cli.add_argument("--rows", type=int, default=800)
    cli.add_argument("--pairs", type=int, default=1)
    args = cli.parse_args()
    assert 2 <= args.tabs <= args.restore <= 4000 and args.rows >= 64 and args.pairs >= 1
    order = [("candidate", args.binary)]
    if args.compare:
        order.insert(0, ("reference", args.compare))
    samples = {label: [] for label, _ in order}
    expected = None
    for _ in range(args.pairs):
        for label, binary in order:
            result = run(binary.resolve(), args)
            if expected is None:
                expected = result["heights"], result["background"]
            assert expected == (result["heights"], result["background"])
            print(label, json.dumps(result, sort_keys=True), flush=True)
            samples[label].append(result)
        order.reverse()
    for label, runs in samples.items():
        for stage in ("restored", "loaded", "edited"):
            medians = {key: statistics.median(r[stage][key] for r in runs)
                       for key in runs[0][stage]}
            print(label, stage, json.dumps(medians, sort_keys=True))


if __name__ == "__main__":
    main()
