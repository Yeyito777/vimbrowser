#!/usr/bin/env python3
"""HTTPS-First warns before a site that only answers on HTTP, and can go on.

The user must see the warning page, not a blank one, and "Continue" has to
open the site. Checked with the setting for every site and with the balanced
one. Without either setting the site opens directly.

Linux: python3 tests/engine_https_first_test.py build-ci/Release/vimbrowser
macOS: python3 tests/engine_https_first_test.py Release/vimbrowser.app/Contents/MacOS/vimbrowser
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import socket
import tempfile
import traceback
from pathlib import Path

from engine_frames_test import site
from engine_harness import MAC, launch, until

HOST = "http-only.example.com"
CASES = {"every site": {"https_only_mode_enabled": True},
         "balanced": {"https_first_balanced_mode_enabled": True},
         "off": {}}
STATE = """JSON.stringify({
  loaded: document.readyState === 'complete',
  warning: !!document.querySelector('#proceed-button:not(.hidden)'),
  text: document.body ? document.body.innerText.trim().slice(0, 300) : ''})"""


def check(binary, preferences):
    # Bound but not listening: HTTPS is refused, as on a site without it.
    with tempfile.TemporaryDirectory(prefix="vb-https-", dir="/tmp" if MAC else None,
                                     ignore_cleanup_errors=MAC) as tmp, \
            site() as port, socket.socket() as closed:
        closed.bind(("127.0.0.1", 0))
        data = Path(tmp, "cef", "Default")
        data.mkdir(parents=True)
        (data / "Preferences").write_text(json.dumps(preferences))
        rules = (f"MAP {HOST}:80 127.0.0.1:{port},"
                 f"MAP {HOST}:443 127.0.0.1:{closed.getsockname()[1]},"
                 "EXCLUDE 127.0.0.1")
        with launch(binary, fixture=tmp, url=f"http://127.0.0.1:{port}/first",
                    switches=(f"--host-resolver-rules={rules}",)) as b:
            tab = b.json("tabs")["active_tabid"]

            def js(code):
                try:
                    return b.js(tab, code)
                except RuntimeError as error:  # Between two documents.
                    assert "ERR " in str(error), error
                    return None

            def shown():
                main, = [f for f in b.json("frame-tree", tab)["frames"] if f["main"]]
                found = json.loads(js(STATE) or "{}") if HOST in main["url"] else {}
                return found if found.get("loaded") else None

            until(lambda: "/first" in b.ipc("text", tab), "first page")
            js(f"location.href = 'http://{HOST}/plain'; true")
            page = until(shown, "page or warning")
            if preferences:
                assert page["warning"] and HOST in page["text"], f"no warning: {page}"

                def go_on():
                    # The page ignores clicks for its first half second.
                    page = shown()
                    if page and page["warning"]:
                        js("document.querySelector('#proceed-button')?.click()")
                        return None
                    return page
                page = until(go_on, "the site after Continue")
            assert not page["warning"] and "/plain" in page["text"], page


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    binary = parser.parse_args().binary

    def run(item):
        try:
            check(binary, item[1])
        except Exception:
            return item[0], traceback.format_exc()
        return item[0], None
    failed = []
    with ThreadPoolExecutor(len(CASES)) as pool:
        for name, error in pool.map(run, CASES.items()):
            print(f"FAIL {name}\n{error}" if error else f"PASS {name}", flush=True)
            if error:
                failed.append(name)
    if failed:
        raise SystemExit("FAILED: " + ", ".join(failed))


if __name__ == "__main__":
    main()
