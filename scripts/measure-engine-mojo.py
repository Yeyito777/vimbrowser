#!/usr/bin/env python3
"""Compare the Mojo bindings of two engine builds with vimbrowser_mojo_bench.

Build the benchmark once in each version, with the same GN arguments:

    CEF_TARGET=vimbrowser_mojo_bench \\
    GN_ARGUMENTS=--root-pattern=//:vimbrowser_mojo_bench \\
        scripts/build-chromium-cef.sh

A version from before the benchmark needs only the commit which added it. Then:

    scripts/measure-engine-mojo.py OLD/vimbrowser_mojo_bench NEW/vimbrowser_mojo_bench

The two run in turns, and a change is the median of the changes in each pair of
runs. Give the same binary twice to see the noise of a machine. The exit status
is 1 if the results can't be compared, not if something is slower.
"""

import argparse
import json
import os
import shutil
import statistics
import subprocess
import sys

CONTROL = "control/"


def measure(binary, arguments, cpu):
    command = [binary, "--json", *arguments]
    if cpu is not None:
        command = ["taskset", "-c", str(cpu), *command]
    result = subprocess.run(command, stdout=subprocess.PIPE, text=True, timeout=600)
    if result.returncode:
        sys.exit(f"{binary} failed with status {result.returncode}")
    return {case["name"]: case for case in json.loads(result.stdout)["cases"]}


def work(cases):
    return {name: (case["bytes"], case["data"]) for name, case in cases.items()}


def compare(old_runs, new_runs):
    rows = []
    for name in old_runs[0]:
        old = [run[name]["median_ns"] for run in old_runs]
        new = [run[name]["median_ns"] for run in new_runs]
        changes = sorted(100 * (b / a - 1) for a, b in zip(old, new))
        rows.append(
            {
                "name": name,
                "bytes": old_runs[0][name]["bytes"],
                "old_ns": statistics.median(old),
                "new_ns": statistics.median(new),
                "change_percent": statistics.median(changes),
                "lowest_percent": changes[0],
                "highest_percent": changes[-1],
            }
        )
    return rows


def main():
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument("old")
    parser.add_argument("new")
    parser.add_argument("--pairs", type=int, default=6, help="runs of each binary")
    parser.add_argument("--repeats", type=int, default=15, help="samples in each run")
    parser.add_argument("--sample-ms", type=int, default=4)
    parser.add_argument("--filter", default="", help="only cases with this text")
    parser.add_argument("--cpu", type=int, help="keep to this CPU")
    parser.add_argument("--json", help="also write all results to this file")
    options = parser.parse_args()
    if min(options.pairs, options.repeats, options.sample_ms) < 1:
        parser.error("--pairs, --repeats and --sample-ms must be positive")
    if options.cpu is not None and not shutil.which("taskset"):
        parser.error("--cpu needs taskset")

    arguments = [f"--repeats={options.repeats}", f"--sample-ms={options.sample_ms}"]
    if options.filter:
        arguments.append(f"--filter={options.filter}")
    binaries = [os.path.abspath(options.old), os.path.abspath(options.new)]
    runs = [[], []]
    for pair in range(options.pairs):
        # Old first, then new first, so that neither gains from its place.
        for side in (0, 1) if pair % 2 == 0 else (1, 0):
            runs[side].append(measure(binaries[side], arguments, options.cpu))
            if work(runs[side][-1]) != work((runs[0] or runs[1])[0]):
                sys.exit("The builds have different cases or data, so times can't be compared")

    rows = compare(*runs)
    print(f"{'case':26} {'bytes':>7} {'old ns':>10} {'new ns':>10} {'change':>8}  range of pairs")
    for row in rows:
        print(
            f"{row['name']:26} {row['bytes']:7} {row['old_ns']:10.1f} {row['new_ns']:10.1f} "
            f"{row['change_percent']:+7.1f}%  "
            f"{row['lowest_percent']:+.1f}% to {row['highest_percent']:+.1f}%"
        )
    noise = max(
        (abs(row["change_percent"]) for row in rows if row["name"].startswith(CONTROL)),
        default=None,
    )
    if noise is None:
        print("No control ran, so the noise is unknown")
    else:
        print(
            f"Controls moved by up to {noise:.1f}%. A change within that, or with "
            "a range across zero, is noise."
        )
    if options.json:
        with open(options.json, "w") as output:
            results = {"options": vars(options), "changes": rows, "old": runs[0], "new": runs[1]}
            json.dump(results, output, indent=1)


if __name__ == "__main__":
    main()
