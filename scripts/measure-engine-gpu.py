#!/usr/bin/env python3
"""Compare how long the GPU process takes to start and what it holds in memory.

  python3 scripts/measure-engine-gpu.py OLD/Release/vimbrowser NEW/Release/vimbrowser

Every run is a fresh browser with a disposable profile on a private Xvfb. The
builds take turns, so a busy machine slows them alike. The numbers are medians:
  init_ms            the GPU process's own initialization time
  pss, private_dirty of the GPU process in KiB, after the page has settled
  vulkan             the Vulkan libraries that are mapped into it
Run it on a machine with a GPU driver, or it measures the software fallback.
"""
import argparse
import json
from pathlib import Path
import statistics
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tests"))
from engine_harness import launch, until  # noqa: E402

PAGE = "data:text/html,<title>GPU</title><body style='background:teal'>"


def gpu_process(browser):
    info = browser.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]
    return next((p["id"] for p in info if p["type"].lower() == "gpu"), None)


def sample(binary, switches, settle):
    with launch(binary, url=PAGE, gpu=True, switches=switches) as browser:
        pid = until(lambda: gpu_process(browser), "the GPU process", 20)

        def attributes():
            found = browser.browser_cdp("SystemInfo.getInfo")["gpu"].get("auxAttributes", {})
            return found if found.get("initializationTime") else None

        found = until(attributes, "the GPU process's own report", 20)
        time.sleep(settle)
        assert gpu_process(browser) == pid, "the GPU process restarted"
        memory = {}
        for line in Path(f"/proc/{pid}/smaps_rollup").read_text().splitlines()[1:]:
            name, amount = line.split(":")
            memory[name] = int(amount.split()[0])
        maps = {line.split()[-1].rsplit("/", 1)[-1]
                for line in Path(f"/proc/{pid}/maps").read_text().splitlines()
                if "vulkan" in line}
        return {"init_ms": found["initializationTime"] * 1000, "pss": memory["Pss"],
                "private_dirty": memory["Private_Dirty"], "vulkan": sorted(maps),
                "renderer": found.get("glRenderer")}


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary", nargs="+")
    parser.add_argument("--rounds", type=int, default=7)
    parser.add_argument("--settle", type=float, default=2, help="seconds before memory is read")
    parser.add_argument("--switch", action="append", default=["--ignore-gpu-blocklist"],
                        metavar="SWITCH", help="extra browser switch, repeatable")
    args = parser.parse_args()
    runs = {binary: [] for binary in args.binary}
    for _ in range(args.rounds):
        for binary in args.binary:
            runs[binary].append(sample(binary, args.switch, args.settle))
    for binary, found in runs.items():
        result = {key: round(statistics.median(run[key] for run in found), 1)
                  for key in ("init_ms", "pss", "private_dirty")}
        result |= {key: found[-1][key] for key in ("vulkan", "renderer")}
        print(json.dumps({"binary": binary, **result}), flush=True)


if __name__ == "__main__":
    main()
