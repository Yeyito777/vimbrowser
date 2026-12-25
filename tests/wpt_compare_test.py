#!/usr/bin/env python3
"""Logic of wpt_compare.py, without a browser."""

import json
from pathlib import Path
import tempfile

import wpt_compare as wpt


def result(status="OK", **subtests):
    return {"status": status, "subtests": {k: [v, ""] for k, v in subtests.items()}}


def check_classify():
    ok, bad = result(a="PASS"), result(a="FAIL")
    changed = wpt.classify([[ok, bad]] * 4)
    assert list(changed["changed"]) == ["a"] and wpt.worse(changed["changed"]["a"])
    once = wpt.classify([[ok, bad]] + [[ok, ok]] * 3)
    assert list(once["flaky"]) == ["a"] and not once["changed"]
    twice = wpt.classify([[ok, bad], [ok, bad], [ok, ok], [ok, ok]])
    assert list(twice["intermittent"]) == ["a"]
    both = wpt.classify([[bad, ok], [ok, bad], [ok, bad], [ok, bad]])
    assert list(both["flaky"]) == ["a"]
    gone = wpt.classify([[ok, result("CRASH")]] * 4)
    assert set(gone["changed"]) == {"", "a"}
    assert gone["changed"]["a"]["new"] == ["absent"] * 4


def check_removals():
    removals = wpt.Removals(wpt.HERE / "wpt/expected_removals.txt")
    lost = {"old": ["PASS"], "new": ["FAIL"]}
    assert removals.reason("/webusb/usb.https.html", "x", lost) == "WebUSB"
    assert removals.reason("/dom/idlharness.window.html", "USBDevice interface", lost)
    for test, name, change in (
            ("/dom/idlharness.window.html", "Node interface", lost),
            ("/dom/nodes/Node-cloneNode.html", "USB", lost),
            ("/webusb/usb.https.html", "x", {"old": ["FAIL"], "new": ["TIMEOUT"]}),
            ("/webusb/usb.https.html", "", {"old": ["OK"], "new": ["CRASH"]})):
        assert removals.reason(test, name, change) is None, (test, name)
    unstable = wpt.Removals(wpt.HERE / "wpt/unstable.txt")
    for test, _, _ in unstable.rules:
        assert test.startswith("/") and not removals.reason(test, "", lost), test


def check_crashes():
    frames = "".join(f"#{i} 0x7fd783b67f{i:02} (/x/Release/libcef.so+0x{i}a)\n" for i in range(9))
    log = (f"noise\n[11:12:1224/071049.2:FATAL:a/b.cc:110] NOTREACHED hit. \n{frames}"
           f"Received signal 6\n{frames}[end of stack trace]\nnoise\n"
           f"Received signal 11 SEGV_MAPERR 000000000010\n{frames}[end of stack trace]\n"
           f"Received signal 15\n")
    fatal, fault = wpt.crash_reports(log)
    assert fatal.startswith("[11:12") and fault.startswith("Received signal 11")
    signature = wpt.crash_signature(fatal)
    assert signature.startswith("[FATAL:a/b.cc:110] NOTREACHED hit.")
    assert signature == wpt.crash_signature(fatal.replace("11:12", "7:9").replace("0x7fd", "0x7aa"))
    assert wpt.crash_signature(fault) != signature
    return fatal


def check_saved():
    """The old build runs a test once, unless it lost the browser."""
    ran, tests = [], [{"id": f"/dom/{name}.html", "kind": "testharness"} for name in "abc"]

    def run_batch(binary, batch, ip):
        ran.append([test["id"][5] for test in batch])
        return {test["id"]: {**result(a="PASS"), "images": [b"png"]} if test["id"][5] != "c" else
                result("BROWSER-HUNG") for test in batch}

    real, wpt.run_batch = wpt.run_batch, run_batch
    try:
        with tempfile.TemporaryDirectory() as tmp:
            wpt.WORKER.update(binaries={"old": "x"}, ip="", saved=Path(tmp))
            first = wpt.run_old(tests[1:])
            again = wpt.run_old(tests)
            assert ran == [["b", "c"], ["a", "c"]], ran
            assert not wpt.differing(first["/dom/b.html"], again["/dom/b.html"])
            wpt.WORKER["saved"] = None
            assert wpt.run_old(tests).keys() == again.keys() and ran[-1] == ["a", "b", "c"]
    finally:
        wpt.run_batch = real
    first, second = wpt.reserve_network(), None
    try:
        address = wpt.server_ip(0)
        second = wpt.reserve_network()
        assert wpt.server_ip(0) != address
    finally:
        for lock in (first, second):
            if lock:
                lock.close()


def check_report(crash):
    test = {"id": "/dom/a.html", "kind": "testharness"}
    key = wpt.digest(test["id"])
    pairs = [[result(a="PASS", b="PASS"), result(a="FAIL", b="PASS")]] * 4
    records = [{"test": "/dom/a.html", "build": "new", "phase": "first",
                "status": "CRASH", "report": crash}]
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        for name in ("chunks", "retries"):
            (out / name).mkdir()
        builds = {b: {"libcef.so": b * 20} for b in wpt.BUILDS}
        wpt.save(out / "meta.json", {"identity": {"revision": "r", "builds": builds},
                                     "binaries": dict.fromkeys(wpt.BUILDS, "/b"),
                                     "stale": 0, "tests": 30, "chunks": ["one", "two"]})
        wpt.save(out / "chunks/one.json", {
            "tests": 25, "crashes": records, "checks": {"old": {}, "new": {"a.cc:1] Check failed: x": "/t"}}, "counts": {b: {"OK": 25} for b in wpt.BUILDS},
            "differ": [{"test": test, "pair": pairs[0], "verdict": True}]})
        removals = wpt.Removals(wpt.HERE / "wpt/expected_removals.txt")
        assert wpt.report(out, removals, {}) == 1
        assert "Batches not run: 1. Differences not retried yet: 1." in (out / "report.md").read_text()
        wpt.save(out / "retries" / f"{key}.json", {
            "test": test["id"], "key": key, "crashes": [],
            "found": {**wpt.classify(pairs), "pixels": False}})
        assert wpt.report(out, removals, {}) == 1
        text = (out / "report.md").read_text()
        assert "25 of 30 tests run" in text and "retried yet: 0." in text
        assert "Crashes in the new build: 1 kinds" in text and "0 of them also crash" in text
        assert "- a.cc:1] Check failed: x  /t" in text
        assert "Worse in every run: 1 tests, 1 results" in text
        assert [json.loads(x)["subtest"] for x in (out / "differences.jsonl").open()] == ["a"]
        assert (out / "crashes/000-new.txt").read_text().startswith("/dom/a.html (new) 1x")
        # A crash that the old build has too does not count.
        for builds, code in ((("new",), 1), (("old", "new"), 0)):
            wpt.save(out / "chunks/one.json", {
                "tests": 25, "crashes": [{**records[0], "build": b} for b in builds],
                "checks": {"old": {}, "new": {}}, "differ": [],
                "counts": {b: {"OK": 25} for b in wpt.BUILDS}})
            assert wpt.report(out, removals, {}) == code


def check_addresses():
    assert wpt.address("/a/b.html?c") == "http://web-platform.test:8000/a/b.html?c"
    assert wpt.address("about:blank") == "about:blank"
    assert wpt.address("/a/b.https.any.html").startswith("https://web-platform.test:8443/")
    assert wpt.address("/a/b.any.serviceworker.html").startswith("https://")
    assert wpt.address("/a/b.www.sub.window.html").startswith("http://www.web-platform.test")
    assert wpt.address("/a/b.h2.any.html").startswith("https://web-platform.test:9000/")


if __name__ == "__main__":
    check_classify()
    check_removals()
    check_saved()
    check_report(check_crashes())
    check_addresses()
    print("PASS retries, removals, saved results, crash grouping, report and addresses")
