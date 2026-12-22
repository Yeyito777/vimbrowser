#!/usr/bin/env python3
"""Exercise Background Sync migration with two Linux releases and a disposable profile.

Requires python3-websocket and a legacy release with Periodic Background Sync.
xvfb-run -a scripts/test-engine-sync.py ~/joint8-release build-ci/Release
"""

import argparse
from contextlib import contextmanager
import http.server
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import tempfile
import threading
import time
import urllib.request

import websocket


PAGE = b"""<!doctype html><script>
navigator.serviceWorker.register('/sw.js')
  .then(() => navigator.serviceWorker.ready)
  .then(registration => { window.reg = registration; });
</script>"""
WORKER = b"""
self.onsync = event => event.waitUntil((async () => {
  const response = await fetch('/fired/' + event.tag, {cache: "no-store"});
  if ((await response.text()) === "hold") await new Promise(() => {});
})());
"""


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        body, mime = PAGE, "text/html"
        if self.path == "/sw.js":
            body, mime = WORKER, "text/javascript"
        elif self.path.startswith("/fired/"):
            self.server.tags.append(self.path.split("/")[-1])
            self.server.fired.set()
            body, mime = self.server.reply, "text/plain"
        self.send_response(200)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class Page:
    def __init__(self, endpoint):
        self.ws = websocket.create_connection(endpoint, timeout=15, suppress_origin=True)
        self.serial = 0

    def call(self, method, **params):
        self.serial += 1
        self.ws.send(json.dumps(dict(method=method, params=params, id=self.serial)))
        while True:
            msg = json.loads(self.ws.recv())
            if msg.get("id") == self.serial:
                if "error" in msg:
                    raise RuntimeError(msg["error"])
                return msg["result"]

    def evaluate(self, expression):
        response = self.call("Runtime.evaluate", expression=expression,
                             awaitPromise=True, returnByValue=True)
        if "exceptionDetails" in response:
            raise RuntimeError(response["exceptionDetails"])
        return response["result"].get("value")


def connect(process, port, url):
    end = time.monotonic() + 20
    while process.poll() is None and time.monotonic() < end:
        try:
            with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list", timeout=2) as f:
                targets = json.load(f)
            for target in targets:
                if target["type"] != "page" or target["url"] != url:
                    continue
                page = Page(target["webSocketDebuggerUrl"])
                while time.monotonic() < end:
                    if page.evaluate("!!window.reg"):
                        return page
                    time.sleep(.05)
                page.ws.close()
        except OSError:
            pass
        time.sleep(.05)
    raise RuntimeError(f"Service worker startup failed, browser exit {process.poll()}")


@contextmanager
def session(release, profile, server, hold=False):
    server.reply = b"hold" if hold else b"ok"
    server.tags = []
    server.fired = threading.Event()
    url = f"http://127.0.0.1:{server.server_port}/"
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    env = dict(os.environ, VIMBROWSER_PROFILE_DIR=profile, XDG_CONFIG_HOME=profile,
               VIMBROWSER_IPC=profile + "/ipc", VIMBROWSER_STATE_PATH=profile + "/state")
    process = subprocess.Popen(["./vimbrowser", "--disable-gpu", "--profile-dir=" + profile,
                                f"--remote-debugging-port={port}", url],
                               cwd=release, env=env, start_new_session=True)
    try:
        page = connect(process, port, url)
        try:
            yield page, url
        finally:
            page.ws.close()
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGTERM)
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()


def grant_legacy(page, origin):
    # Normal origins cannot register periodic sync without an installed app.
    # Only the old binary gets a temporary permission override for the fixture.
    page.call("Browser.setPermission", permission={"name": "periodic-background-sync"},
              setting="granted", origin=origin)


def check(baseline, candidate, profile, server):
    with session(baseline, profile, server, hold=True) as (page, origin):
        permission = "(await navigator.permissions.query({name:'periodic-background-sync'})).state"
        assert page.evaluate(f"(async () => {permission})()") == "denied"
        grant_legacy(page, origin)
        for tag in ("shared", "obsolete"):
            page.evaluate(f"reg.periodicSync.register('{tag}', {{minInterval:86400000}})")
        page.evaluate("reg.sync.register('shared')")
        assert server.fired.wait(10) and server.tags == ["shared"]
        assert sorted(page.evaluate("reg.periodicSync.getTags()")) == ["obsolete", "shared"]
        assert page.evaluate("reg.sync.getTags()") == ["shared"]
        print("PASS legacy periodic and in-flight one-shot entries share a tag", flush=True)

    with session(candidate, profile, server) as (page, origin):
        assert page.evaluate("!('periodicSync' in reg)")
        page.call("ServiceWorker.enable")
        try:
            page.call("ServiceWorker.dispatchPeriodicSyncEvent", origin=origin,
                      registrationId="0", tag="obsolete")
        except RuntimeError as error:
            if "Periodic background sync is unavailable" not in str(error):
                raise
        else:
            raise AssertionError("Periodic CDP dispatch still accepted")
        assert server.fired.wait(10), "One-shot registration did not survive restart"
        end = time.monotonic() + 10
        while page.evaluate("reg.sync.getTags()"):
            if time.monotonic() > end:
                raise AssertionError("One-shot registration failed to complete")
            time.sleep(.05)
        assert server.tags == ["shared"], server.tags
        print("PASS upgrade dispatched only the interrupted one-shot event", flush=True)
        page.call("Browser.setPermission", permission={"name": "background-sync"},
                  setting="denied", origin=origin)
        denied = page.evaluate("""
            reg.sync.register('blocked').then(() => 'accepted', error => error.name)
        """)
        assert denied == "NotAllowedError" and not page.evaluate("reg.sync.getTags()"), denied
        print("PASS one-shot permission denial", flush=True)

    # Read the same database through the old API. This catches implementations
    # that suppress legacy entries without actually deleting them.
    with session(baseline, profile, server) as (page, origin):
        grant_legacy(page, origin)
        assert page.evaluate("reg.periodicSync.getTags()") == []
        assert page.evaluate("reg.sync.getTags()") == []
        print("PASS previous release sees clean persisted state", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="vb-blink-migration-") as profile, \
            http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            check(args.baseline.resolve(), args.candidate.resolve(), profile, server)
        finally:
            server.shutdown()
