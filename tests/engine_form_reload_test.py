#!/usr/bin/env python3
"""Reloading the result of a submitted form, on a private Xvfb.

The reload asks first. Cancel sends nothing and leaves the page as it was,
accepting sends the same form exactly once more, and pages that did not come
from a form still reload without a question.

Run on a Linux builder: python3 tests/engine_form_reload_test.py RELEASE/vimbrowser
Builds before the fix fail at the first question: nothing answered Chromium's
request for the dialog, so the reload silently never happened.
"""

import argparse
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import threading
import time

from engine_dialog import Input, active_page
from engine_harness import launch, until
from engine_popup_test import native_windows


@contextmanager
def server():
    """Yields its port and the requests seen, as (method, path, body)."""
    seen = []

    class Handler(BaseHTTPRequestHandler):
        def reply(self, body):
            seen.append((self.command, self.path, body))
            page = f"""<!doctype html><title>t</title><p id=n>{len(seen)}</p>
                <form method=post action=/sent><input name=item value=book></form>"""
            data = page.encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            if self.path == "/favicon.ico":
                self.send_error(404)
            else:
                self.reply("")

        def do_POST(self):
            self.reply(self.rfile.read(int(self.headers["Content-Length"])).decode())

        def log_message(self, *_):
            pass

    httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    try:
        yield httpd.server_port, seen
    finally:
        httpd.shutdown()
        httpd.server_close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    binary = parser.parse_args().binary
    sent = ("POST", "/sent", "item=book")
    with server() as (port, seen), \
            launch(binary, url=f"http://127.0.0.1:{port}/form") as b, \
            native_windows(b) as windows, Input(b) as native:
        tab, _ = active_page(b, "/form")
        window, = until(windows, "native window")

        def number():
            try:
                return b.js(tab, "document.getElementById('n').textContent")
            except RuntimeError as error:
                if "frame disconnected" in str(error):  # Asked while the page changed.
                    return None
                raise

        # Not from a form: reloads at once.
        b.ipc("reload", tab)
        until(lambda: len(seen) == 2, "plain reload")
        until(lambda: number() == "2", "plain page shown again")
        active_page(b, "/form")

        assert b.js(tab, "document.forms[0].submit(); true")
        until(lambda: seen[2:] == [sent], "form sent")
        active_page(b, "/sent")
        native.focus(window)
        plain = native.shot()

        def question(command):
            """Reload, wait for the dialog and return the window that has it."""
            b.ipc(command, tab)
            until(lambda: native.shot() != plain, f"a question after {command}")
            time.sleep(1)  # Dialogs ignore input in their first half second.
            opened = windows() - {window}
            assert len(opened) <= 1, opened
            return next(iter(opened), window)

        for command in ("reload", "reload-ignore-cache"):
            native.press(question(command), "Escape")
            until(lambda: native.shot() == plain, "cancelled question closed")
            time.sleep(1)
            assert seen[2:] == [sent], (command, seen)
            assert number() == "3", (command, number())
            print(f"PASS {command}: asks, and cancel sends nothing", flush=True)

        native.press(question("reload"), "Return")
        until(lambda: len(seen) == 4, "form sent again")
        until(lambda: number() == "4", "new result shown")
        time.sleep(1)
        assert seen[2:] == [sent, sent], seen
        print("PASS accepting sends the same form once more", flush=True)


if __name__ == "__main__":
    main()
