#!/usr/bin/env python3
"""Isolated end-to-end coverage for the FedCM account chooser.

Serves a throwaway identity provider and sign-in page on loopback, and starts
its own profile and browser process. It refuses to run unless the caller marks
the display as a nested X11 environment. It never touches the host display, a
normal profile, a real identity provider or a real account.

The chooser is drawn inside the browser window, over the page, so its presence
is checked in screenshots of the nested display. Clicks and keys are real X11
input: driving FedCM through DevTools would skip the dialog under test. Needs
xdotool and Pillow with X11 (xcb) support.

  dwm start vimbrowser-fedcm-test
  dwm -e vimbrowser-fedcm-test exec -- env VIMBROWSER_E2E_NESTED_X11=1 \
    python3 tests/fedcm_chooser_e2e.py --binary PATH/vimbrowser --cli PATH/vimbrowser-cli
  dwm stop vimbrowser-fedcm-test

Not covered here, check by hand: macOS (where the active chooser is a window of
its own), minimizing the browser window, and signing in to the provider from the
chooser, which the shell opens as an ordinary tab.
"""

from __future__ import annotations

import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import tempfile
import threading
import time
import unittest

from PIL import Image, ImageChops, ImageGrab, features


BINARY: Path
CLI: Path

CLIENT_ID = "vimbrowser-test"

# Returning users, so that choosing an account signs in without a second step.
ACCOUNTS = [
    {"id": str(n), "name": f"Test Person {n}", "given_name": f"Person {n}",
     "email": f"person{n}@example.test", "approved_clients": [CLIENT_ID]}
    for n in (1, 2)
]

PAGE = """<!doctype html><meta charset=utf-8><title>sign-in page</title>
<body style="margin:0;height:100vh;background:#fff">
<button id=start style="width:200px;height:40px" onclick="signIn('active')">Sign in</button>
<script>
window.result = null;
window.pageClicks = 0;
addEventListener('click', () => window.pageClicks++);
function signIn(mode) {
  window.result = null;
  navigator.credentials.get({
    mediation: 'required',
    identity: {mode, providers: [{configURL: 'IDP/config.json', clientId: 'CLIENT', nonce: 'n',
                                  params: {nonce: 'n'}}]},
  }).then(c => window.result = {token: c.token}, e => window.result = {error: e.name});
}
</script>
"""


class Handler(BaseHTTPRequestHandler):
    """Both sites; the Host header tells them apart."""

    accounts_delay = 0.0
    token_requests: list[str] = []
    account_requests = 0

    def log_message(self, format: str, *args) -> None:
        pass

    def reply(self, body: str, kind: str, cors: bool = False) -> None:
        data = body.encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        if cors:
            self.send_header("Access-Control-Allow-Origin", self.headers.get("Origin", "null"))
            self.send_header("Access-Control-Allow-Credentials", "true")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self) -> None:
        port = self.server.server_address[1]
        idp = f"http://idp.localhost:{port}"
        path = self.path.split("?")[0]
        if not self.headers.get("Host", "").startswith("idp."):
            self.reply(PAGE.replace("IDP", idp).replace("CLIENT", CLIENT_ID), "text/html")
        elif path == "/.well-known/web-identity":
            self.reply(json.dumps({"provider_urls": [f"{idp}/config.json"]}), "application/json")
        elif path == "/config.json":
            self.reply(json.dumps({"accounts_endpoint": "/accounts", "id_assertion_endpoint": "/token",
                                   "login_url": "/login"}), "application/json")
        elif path == "/accounts" and self.headers.get("Sec-Fetch-Dest") == "webidentity":
            time.sleep(Handler.accounts_delay)
            Handler.account_requests += 1
            self.reply(json.dumps({"accounts": ACCOUNTS}), "application/json")
        else:
            self.send_error(404)

    def do_POST(self) -> None:
        body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode("utf-8")
        if self.path == "/token" and self.headers.get("Sec-Fetch-Dest") == "webidentity":
            Handler.token_requests.append(body)
            self.reply(json.dumps({"token": "test-token"}), "application/json", cors=True)
        else:
            self.send_error(404)


def wait_for(check, timeout: float = 10.0):
    deadline = time.monotonic() + timeout
    while True:
        value = check()
        if value or time.monotonic() > deadline:
            return value
        time.sleep(0.1)


class FedCmChooserEndToEndTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        if os.environ.get("VIMBROWSER_E2E_NESTED_X11") != "1":
            raise unittest.SkipTest("refusing GUI launch outside a marked nested X11 environment")
        if not os.environ.get("DISPLAY"):
            raise unittest.SkipTest("nested X11 DISPLAY is not set")
        if not features.check("xcb"):
            raise unittest.SkipTest("Pillow cannot take X11 screenshots")
        cls.tempdir = tempfile.TemporaryDirectory(prefix="vimbrowser-fedcm-e2e-")
        cls.addClassCleanup(cls.tempdir.cleanup)
        root = Path(cls.tempdir.name)
        cls.socket_path = root / "profile" / "ipc.sock"
        cls.httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        cls.httpd.daemon_threads = True
        cls.port = cls.httpd.server_address[1]
        threading.Thread(target=cls.httpd.serve_forever, daemon=True).start()
        cls.addClassCleanup(cls.httpd.server_close)
        cls.addClassCleanup(cls.httpd.shutdown)
        log = (root / "browser-stderr.log").open("wb")
        cls.addClassCleanup(log.close)
        env = {k: v for k, v in os.environ.items() if not k.startswith("VIMBROWSER_")}
        cls.browser = subprocess.Popen(
            [str(BINARY), "--disable-gpu", f"--profile-dir={root / 'profile'}", cls.site("front")],
            cwd=BINARY.parent, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=log, start_new_session=True)
        cls.addClassCleanup(cls.stop_browser)
        cls.front = wait_for(lambda: cls.socket_path.exists() and
                             cls.cli_json("status").get("active_tabid"), 20)
        if not cls.front:
            raise RuntimeError("isolated vimbrowser IPC socket did not become ready")

    @classmethod
    def stop_browser(cls) -> None:
        if cls.browser.poll() is None:
            os.killpg(cls.browser.pid, signal.SIGTERM)
            try:
                cls.browser.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(cls.browser.pid, signal.SIGKILL)
                cls.browser.wait(timeout=5)

    @classmethod
    def site(cls, name: str) -> str:
        return f"http://{name}.localhost:{cls.port}/"

    @classmethod
    def cli(cls, *args: str, stdin: str | None = None) -> str:
        return subprocess.run([str(CLI), args[0], "--socket", str(cls.socket_path), *args[1:]],
                              input=stdin, capture_output=True, text=True, timeout=30, check=False).stdout

    @classmethod
    def cli_json(cls, *args: str, stdin: str | None = None) -> dict:
        try:
            return json.loads(cls.cli(*args, stdin=stdin))
        except json.JSONDecodeError:
            return {}

    def setUp(self) -> None:
        self.assertIsNone(self.browser.poll(), "the browser is not running")
        Handler.accounts_delay = 0.0
        Handler.token_requests = []
        Handler.account_requests = 0
        # Dismissing a chooser silences FedCM on that site for a while, so every
        # test uses a site of its own.
        name = re.sub(r"[^a-z]", "-", self.id().rsplit(".", 1)[-1].removeprefix("test_"))
        url = self.site(name)
        self.cli("open", url)
        self.tab = wait_for(lambda: next(
            (t["id"] for t in self.cli_json("tabs", "--json").get("tabs", []) if t["url"] == url), None))
        self.assertTrue(self.tab, "the test tab did not open")
        self.addCleanup(self.close_test_tab)
        self.cli("focus", str(self.tab))
        self.assertTrue(wait_for(lambda: self.js("typeof signIn === 'function'")), "page did not load")
        time.sleep(0.5)
        # Keep the pointer off the page, where it could light up the button.
        self.xdotool("mousemove", "0", "0")
        self.page = tuple(int(n) for n in self.js(
            "[screenX + outerWidth - innerWidth, screenY + outerHeight - innerHeight, innerWidth, innerHeight]"))
        self.before = None
        self.assertTrue(wait_for(self.page_settled), f"the page is not on screen at {self.page}")

    def close_test_tab(self) -> None:
        self.cli("focus", str(self.front))
        self.cli("close-tab", str(self.tab))

    def js(self, expression: str):
        frame = self.cli_json("frame-tree", str(self.tab)).get("main_frame_id")
        if not frame:
            return None
        reply = self.cli_json("frame-js", str(self.tab), frame, stdin=f"JSON.stringify({expression})")
        return json.loads(reply["result"]) if reply.get("ok") and reply.get("result") else None

    def xdotool(self, *args: str) -> str:
        return subprocess.run(["xdotool", *args], capture_output=True, text=True, timeout=10, check=False).stdout

    def screenshot(self) -> Image.Image:
        """The page as it is on screen, without the shell's status line at the bottom."""
        x, y, width, height = self.page
        return ImageGrab.grab(bbox=(x, y, x + width, y + height - 20),
                              xdisplay=os.environ["DISPLAY"]).convert("RGB")

    def page_settled(self) -> bool:
        """Keeps the picture of the bare page, once its button is drawn and nothing moves."""
        previous, self.before = self.before, self.screenshot()
        button = self.before.crop((10, 5, 190, 35)).convert("L").getextrema()
        below = self.before.crop((10, 60, 190, 90)).convert("L").getextrema()
        return button != below and previous is not None and \
            ImageChops.difference(previous, self.before).getbbox() is None

    def drawn_over_page(self) -> tuple[int, int, int, int] | None:
        """Box around everything that covers the bare page, on screen, as x, y, width, height."""
        changed = ImageChops.difference(self.screenshot(), self.before).convert("L")
        changed.paste(0, (0, 0, 210, 50))  # The button changes when it takes focus.
        box = changed.point(lambda level: 255 if level > 3 else 0).getbbox()
        return (self.page[0] + box[0], self.page[1] + box[1], box[2] - box[0], box[3] - box[1]) if box else None

    def chooser(self) -> tuple[int, int, int, int] | None:
        box = self.drawn_over_page()
        return box if box and box[2] >= 200 and box[3] >= 80 else None

    def assert_no_chooser_for(self, seconds: float, message: str) -> None:
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            self.assertIsNone(self.chooser(), message)
            time.sleep(0.1)

    def click_down_the_middle(self, box: tuple[int, int, int, int]) -> dict | None:
        """Clicks down the centre line of `box` until an account is chosen.

        Row positions depend on fonts. The gap keeps clear of the dialog's
        protection against rapid clicks, and the centre keeps clear of Close.
        """
        x, y, width, height = box
        for offset in range(60, height - 10, 28):
            self.xdotool("mousemove", str(x + width // 2), str(y + offset), "click", "1")
            result = wait_for(lambda: self.js("window.result"), 1.2)
            if result:
                return result
        return None

    def test_choosing_an_account_signs_in(self) -> None:
        self.js("(signIn('passive'), 1)")
        box = wait_for(self.chooser)
        self.assertTrue(box, "the chooser did not appear")
        time.sleep(1.5)
        self.assertEqual(Handler.token_requests, [], "signed in before the user chose an account")
        self.assertIsNone(self.js("window.result"))
        self.assertEqual(self.click_down_the_middle(box), {"token": "test-token"})
        self.assertEqual(len(Handler.token_requests), 1)
        self.assertIn(f"client_id={CLIENT_ID}", Handler.token_requests[0])
        self.assertTrue(wait_for(lambda: self.chooser() is None), "the chooser stayed after signing in")

    def test_escape_dismisses_without_signing_in(self) -> None:
        self.js("(signIn('passive'), 1)")
        self.assertTrue(wait_for(self.chooser), "the chooser did not appear")
        time.sleep(1)
        self.xdotool("key", "Escape")
        self.assertTrue(wait_for(lambda: self.js("window.result")), "the page never got an answer")
        self.assertIn("error", self.js("window.result"))
        self.assertIsNone(self.chooser())
        self.assertEqual(Handler.token_requests, [])

    def test_navigation_closes_it(self) -> None:
        self.js("(signIn('passive'), 1)")
        self.assertTrue(wait_for(self.chooser), "the chooser did not appear")
        self.cli("load", str(self.tab), self.site("elsewhere"))
        self.assertTrue(wait_for(lambda: self.chooser() is None), "the chooser outlived its page")
        self.assertEqual(Handler.token_requests, [])

    def test_switching_tabs_hides_it(self) -> None:
        self.js("(signIn('passive'), 1)")
        self.assertTrue(wait_for(self.chooser), "the chooser did not appear")
        self.cli("focus", str(self.front))
        self.assertTrue(wait_for(lambda: self.chooser() is None), "the chooser covers another tab")
        # A leased background tab is drawn underneath the active one.
        self.cli("activity", str(self.tab), "5000")
        self.assert_no_chooser_for(2, "a leased background tab showed its chooser over another tab")
        self.cli("focus", str(self.tab))
        self.assertTrue(wait_for(self.chooser), "the chooser did not come back with its tab")
        self.cli("focus", str(self.front))
        self.assertTrue(wait_for(lambda: self.chooser() is None),
                        "the chooser of a leased tab stayed over another tab")
        self.assertEqual(Handler.token_requests, [])

    def test_background_request_waits_for_its_tab(self) -> None:
        Handler.accounts_delay = 1.5
        self.js("(signIn('passive'), 1)")
        self.cli("focus", str(self.front))
        self.assertTrue(wait_for(lambda: Handler.account_requests), "accounts were never requested")
        self.assert_no_chooser_for(2, "a background tab showed its chooser over another tab")
        self.cli("focus", str(self.tab))
        self.assertTrue(wait_for(self.chooser), "the chooser did not appear with its tab")

    def test_active_mode_blocks_the_page_until_chosen(self) -> None:
        centre = self.js("[start.getBoundingClientRect().left + 100, start.getBoundingClientRect().top + 20]")
        at = f"{centre[0]},{centre[1]}"
        frame = self.cli_json("frame-tree", str(self.tab))["main_frame_id"]
        handle = self.cli_json("input-region", str(self.tab), "--frame", frame, "--at", at)
        self.assertTrue(handle.get("ok"), handle)
        self.cli("pointer", str(self.tab), handle["handle"], "click", "--at", at)
        self.assertTrue(wait_for(lambda: Handler.account_requests), "accounts were never requested")
        time.sleep(2)
        self.assertEqual(Handler.token_requests, [], "signed in before the user chose an account")
        clicks = self.js("window.pageClicks")
        x, y, width, height = self.page
        self.xdotool("mousemove", str(x + 20), str(y + height - 20), "click", "1")
        time.sleep(1)
        self.assertEqual(self.js("window.pageClicks"), clicks, "the page took a click behind the chooser")
        # Centred on the page.
        self.assertEqual(self.click_down_the_middle(self.page), {"token": "test-token"})
        self.assertEqual(self.js("window.pageClicks"), clicks, "the page took a click meant for the chooser")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--cli", type=Path, required=True)
    args, unittest_args = parser.parse_known_args()
    global BINARY, CLI
    BINARY = args.binary.resolve(strict=True)
    CLI = args.cli.resolve(strict=True)
    unittest.main(argv=["fedcm_chooser_e2e.py", *unittest_args], verbosity=2)


if __name__ == "__main__":
    main()
