#!/usr/bin/env python3
"""Count Blink heap objects with and without sharing of computed styles.

  python3 scripts/measure-engine-styles.py build-ci/Release/vimbrowser --page widegrid --rows 1000

Two browsers run the same binary, one with sharing switched off. The numbers
come from Chromium's own memory dump, taken after a forced GC, so the browser has
no counters for this. "saved" is the run without sharing minus the run with it.

Release builds do not name most object types, but layout objects have their own
heap space. Computed styles are in normal-64 with other objects of 64 to 127 bytes.
With the shader off, the saved object count there is the number of styles avoided.
With it on, that count also has the style groups that the shader did not copy, less
one unshaded style kept for each shared one. For exact counts by type, use a build
with the GN argument cppgc_enable_object_names=true.

Compare layout.average_bytes between two builds to measure LayoutObject changes.
Pages: widegrid, inbox and textflow from test-engine-core-dom.html, or a URL.
Documents with ::first-line rules, such as textflow, do not share styles.
"""
import argparse
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
import json
from pathlib import Path
import re
import sys
import time
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tests"))
from engine_harness import launch, until  # noqa: E402

FIXTURE = Path(__file__).resolve().with_name("test-engine-core-dom.html")
PAGES = {"widegrid": "wideGrid", "inbox": "inbox", "textflow": "textFlow"}
SPACES = {
    "NormalPageSpace0": "normal-0", "NormalPageSpace1": "normal-32",
    "NormalPageSpace2": "normal-64", "NormalPageSpace3": "normal-128",
    "CustomSpace0": "vectors", "CustomSpace1": "hash-tables", "CustomSpace2": "nodes",
    "CustomSpace3": "css-values", "CustomSpace4": "layout",
}
TYPE = re.compile(r"blink_gc/main/heap/(\w+)/pages/page_\d+/types/(.+?)(?: \(0x[0-9a-f]+\))?$")


def memory_dump(browser, url):
    import websocket

    def target():
        with urllib.request.urlopen(f"http://127.0.0.1:{browser.port}/json/list",
                                    timeout=5) as response:
            return next((t["webSocketDebuggerUrl"] for t in json.load(response)
                         if t["type"] == "page" and t["url"] == url), None)

    address = until(target, "the page's debugging target")
    with closing(websocket.create_connection(address, timeout=60,
                                             suppress_origin=True)) as sock:
        events, serial = [], 0

        def receive():
            message = json.loads(sock.recv())
            if message.get("method") == "Tracing.dataCollected":
                events.extend(message["params"]["value"])
            return message

        def call(method, **params):
            nonlocal serial
            serial += 1
            sock.send(json.dumps({"id": serial, "method": method, "params": params}))
            while True:
                message = receive()
                if message.get("id") == serial:
                    if "error" in message:
                        raise RuntimeError(message)
                    return message["result"]

        call("Tracing.start", transferMode="ReportEvents", traceConfig={
            "recordMode": "recordAsMuchAsPossible",
            "includedCategories": ["disabled-by-default-memory-infra"],
            "memoryDumpConfig": {"triggers": []}})
        result = call("Tracing.requestMemoryDump", deterministic=True, levelOfDetail="detailed")
        assert result["success"], result
        call("Tracing.end")
        while receive().get("method") != "Tracing.tracingComplete":
            pass

    heaps = [summarize(event["args"]["dumps"].get("allocators", {}))
             for event in events if "dumps" in event.get("args", {})]
    # The other renderers hold no page, or a small one.
    return max(heaps, key=lambda heap: heap["spaces"].get("layout", [0])[0])


def summarize(allocators):
    spaces, types = (defaultdict(lambda: [0, 0]) for _ in range(2))
    for name, entry in allocators.items():
        match = TYPE.match(name)
        if not match:
            continue
        space, kind = match.groups()
        attributes = entry["attrs"]
        for total in (spaces[SPACES.get(space, space)], types[kind]):
            total[0] += int(attributes["object_count"]["value"], 16)
            total[1] += int(attributes["allocated_objects_size"]["value"], 16)
    # Not on the Blink heap: strings, among them the text of nodes and lines.
    buffer = allocators.get("partition_alloc/partitions/buffer", {}).get("attrs", {})
    return {"total": [sum(column) for column in zip(*spaces.values())] or [0, 0],
            "buffer": [int(buffer[f"allocated_objects_{name}"]["value"], 16) if buffer else 0
                       for name in ("count", "size")],
            "spaces": dict(spaces), "types": dict(types)}


def measure(args, sharing):
    switches = [f"--vimbrowser-shader={args.shader}"]
    if not sharing:
        switches.append("--disable-features=VimbrowserStyleSharing")
    builder = PAGES.get(args.page)
    url = FIXTURE.as_uri() if builder else args.page
    samples = {}
    with launch(args.binary, url=url, switches=switches) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.readyState === 'complete'"), "the page", 30)
        if builder:
            browser.js(tab, f"{builder}({args.rows})")
        else:
            time.sleep(args.settle)
        url = browser.js(tab, "location.href")
        samples["built"] = memory_dump(browser, url)
        if args.page == "widegrid":
            browser.js(tab, "gridChanges().length")
            samples["resized"] = memory_dump(browser, url)
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--page", default="widegrid")
    parser.add_argument("--rows", type=int, default=1000)
    parser.add_argument("--shader", choices=("on", "off"), default="on")
    parser.add_argument("--settle", type=float, default=5, help="seconds to wait after a URL loads")
    parser.add_argument("--types", type=int, default=12, help="how many object types to list")
    args = parser.parse_args()
    # Live bytes after a forced GC do not depend on speed, so both can run at once.
    with ThreadPoolExecutor(2) as pool:
        shared, separate = pool.map(lambda sharing: measure(args, sharing), (True, False))
    report = {}
    for stage, heap in shared.items():
        other = separate[stage]

        def saved(group):
            keys = heap[group].keys() | other[group].keys()
            return {key: [b - a for a, b in zip(heap[group].get(key, [0, 0]),
                                                other[group].get(key, [0, 0]))]
                    for key in sorted(keys)}

        count, size = heap["spaces"].get("layout", [0, 0])
        largest = sorted(heap["types"].items(), key=lambda item: -item[1][1])[:args.types]
        report[stage] = {
            "columns": ["objects", "bytes"],
            "total": heap["total"],
            "buffer_partition": heap["buffer"],
            "saved": [b - a for a, b in zip(heap["total"], other["total"])],
            "saved_by_space": {k: v for k, v in saved("spaces").items() if any(v)},
            "layout": {"objects": count, "bytes": size,
                       "average_bytes": round(size / count, 2) if count else None},
            "largest_types": dict(largest),
            "computed_styles": {"sharing": heap["types"].get("blink::ComputedStyle"),
                                "separate": other["types"].get("blink::ComputedStyle")},
        }
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
