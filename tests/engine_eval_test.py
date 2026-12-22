#!/usr/bin/env python3
"""Check the main-world, document-scoped evaluation channel on disposable pages.

Linux: python3 tests/engine_eval_test.py build-ci/Release/vimbrowser
Use --baseline for the previous CEF renderer bridge and --limit to test oversized replies.
"""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
import json
import statistics
import time

from engine_harness import launch, until
from engine_lifecycle_test import pages


def run(args):
    with pages() as server, launch(
            args.binary, url=f"http://127.0.0.1:{server.server_port}/work") as b:
        tab = b.json("tabs")["active_tabid"]
        until(lambda: "/work" in server.states and "/child" in server.states,
              "both documents")
        tree = b.json("frame-tree", tab)
        main = tree["main_frame_id"]
        child = next(f["id"] for f in tree["frames"] if
                     f["out_of_process"] and f["url"].endswith("/child"))

        def evaluate(source, frame=None):
            encoded = base64.b64encode(source.encode()).decode()
            if frame is not None:
                return b.json("frame-js-base64", tab, frame, encoded)
            return b.json("js-base64", tab, encoded)

        def value(source, frame=None):
            result = evaluate(source, frame)
            assert result["ok"], result
            return result["result"]

        assert value("field.value='parent'", main) == "parent"
        assert value("field.value='child'", child) == "child"
        assert value("field.value") == "parent"
        assert value("top===self", child) is False
        assert value("document.querySelector('iframe').contentDocument") is None
        assert value("field.value", child) == "child"
        if not args.baseline:
            # The source is the rest of the line, including whitespace inside
            # quoted strings. Exercise both the main and cross-site frames.
            message = "answer  with   spaces\tand 日本語"
            script = f"constWord = '{message}'; constWord"
            assert b.json("js", tab, script)["result"] == message
            assert b.json("FRAME-JS", tab, child, script)["result"] == message
            path = b.profile / "input  script.js"
            path.write_text(script, encoding="utf-8")
            assert b.json("js-file", tab, path)["result"] == message
            assert b.json("js", tab, "/* " + "x " * 450000 + "*/ 3")["result"] == 3
        for source, kind, expected in (
                ("true", "boolean", True), ("false", "boolean", False),
                ("undefined", "undefined", None), ("null", "null", None),
                ("1/0", "number", None), ("NaN", "number", None),
                ("-5", "number", -5), ("2**31", "number", 2147483648),
                ("'a\\0b\\r\\n'", "string", "a\0b\r\n"),
                ("Promise.resolve(77)", "promise", "[promise]")):
            result = evaluate(source)
            assert result["ok"] and result["type"] == kind, result
            assert result["result"] == expected, result
            if kind == "promise":
                assert "not awaited" in result["promise"]
        error = evaluate("(() => {\nthrow new Error('test error')\n})()")
        assert not error["ok"] and "test error" in error["error"], error
        assert error["line"] == 2 and error["source"] == "throw new Error('test error')"
        assert not evaluate("if (")["ok"]
        assert value("queueMicrotask(()=>saved.value=99); 7") == 7
        assert value("saved.value") == 99

        # Exercise the large-message path in both directions, including a
        # non-ASCII result and an embedded NUL character.
        chunk = 'É\t日👋"\\\n\0'
        assert value("/*" + "x"*132000 + "*/" + json.dumps(chunk) +
                     ".repeat(53000)") == chunk * 53000
        if not args.baseline:
            latin = "".join(map(chr, range(256)))
            assert value(json.dumps(latin)) == latin
            for offset in (1022, 1023, 1024, 2047):
                boundary = "x" * offset + "🍎<\u2028\u2029" + latin
                assert value(json.dumps(boundary)) == boundary
            assert value(r"'\ud800X\udc00'") == "�X�"
            escaped = b.ipc("js", tab, r"'<\u2028\u2029\0\u001e'")
            assert r"\u003C\u2028\u2029\u0000\u001E" in escaped, escaped
        probe = evaluate("({n:1.123456789123,values:[1,true,null]})")
        if not args.baseline:
            assert probe["result"] == {"n": 1.123456789123, "values": [1, True, None]}, probe
            assert value("(function example(){})") == "[function example]"
            assert value("[1,,3]") == [1, None, 3]
            assert value("Array.from({length:140},(_,i)=>i)") == list(range(100))
            assert value("(()=>{let a=[];a.push(a);return a})()") == [[["[array]"]]]
            assert value("(()=>{let a={};a.a=a;return a})()") == {"a":{"a":{"a":"[object]"}}}
            assert value("({a:1,get bad(){throw 'ignored'}, b:2})") == {"a":1,"b":2}
            assert value("new Proxy({}, {ownKeys(){throw Error('no keys')}})") == "[object]"
            assert value("Object.defineProperty([3,7],0,{get(){throw 2}})") == [None,7]
            # No page-provided serializer or toJSON method should run.
            try:
                assert value("window.old=JSON.stringify; JSON.stringify=()=>42;"
                             "({x:'ok',toJSON(){throw Error('no')}})") == {
                                 "x": "ok", "toJSON": "[function toJSON]"}
            finally:
                value("JSON.stringify=window.old; delete window.old")
            if args.limit:
                huge = evaluate("'x'.repeat(64*1024*1024)")
                assert not huge["ok"] and "64 MiB" in huge["error"], huge.get("ok")
                # The source fits. Its escaped JSON representation does not.
                expanded = evaluate(r"'\0'.repeat(11200000)")
                assert not expanded["ok"] and "64 MiB" in expanded["error"]
                assert value("'x'.repeat(12*1024*1024)") == "x" * (12*1024*1024)
                assert value("field.value") == "parent"

        # Multiple callers and two renderer processes must receive their own
        # responses. Each successful request should run exactly once.
        def request(i):
            return value(f"++saved.value; field.value + '-{i}'", child if i % 2 else main)
        with ThreadPoolExecutor(max_workers=8) as pool:
            values = list(pool.map(request, range(64)))
        assert values == [("child" if i % 2 else "parent") + f"-{i}" for i in range(64)]
        assert value("saved.value") == 131 and value("saved.value", child) == 32
        durations = []
        for _ in range(75):
            start = time.perf_counter()
            assert value("field.value") == "parent"
            durations.append((time.perf_counter() - start) * 1000)

        def removed(frame):
            return all(f["id"] != frame for f in b.json("frame-tree", tab)["frames"])

        def stale(frame):
            try:
                value("window.staleCommand=true", frame)
            except RuntimeError as exc:
                assert "frame" in str(exc).lower(), exc
                return
            raise AssertionError("detached frame accepted a command")

        assert value("document.querySelector('iframe').remove();true")
        until(lambda: removed(child), "removed subframe")
        stale(child)
        b.ipc("open", tab, f"http://localhost:{server.server_port}/next")
        until(lambda: "/next" in server.states and removed(main), "main document replacement")
        stale(main)
        assert value("location.pathname") == "/next"
        assert value("window.staleCommand===undefined")
        print(json.dumps(dict(median_ms=round(statistics.median(durations), 3),
                              p95_ms=round(sorted(durations)[71], 3),
                              structured_result=probe["result"], requests=64)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--baseline", action="store_true")
    parser.add_argument("--limit", action="store_true")
    run(parser.parse_args())
