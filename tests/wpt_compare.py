#!/usr/bin/env python3
"""Compare two builds on the web-platform-tests of their Chromium version.

  python3 tests/wpt_compare.py fetch WPT
  python3 tests/wpt_compare.py run WPT OUT --old BINARY --new BINARY [--shards 150]
  python3 tests/wpt_compare.py report OUT [--symbols new=libcef.so.debug]

`fetch` downloads the tests outside this repository. `run` gives every batch of
tests to one worker, which runs it on both builds in fresh profiles. A test
whose result differs is run three more times on each build, alone and with more
time. Every crash is reported with its stack. Run the same command again to
continue an interrupted run.

--quick leaves out the tests in wpt/slow.txt, which took more than five seconds
or were unstable. That is 97 % of the tests in 40 % of the time. --saved DIR
keeps the first results of the old build there, so that the next run with the
same old build only has to run the new one. Several runs can share a machine.

Either binary may be stock Chrome of that version, a file named "chrome" from
Chrome for Testing. Its crashes have no stack.

Needs Linux, Xvfb and Pillow. The servers listen on 127.0.x.x only, and only the
test browsers resolve the *.test hosts to them and accept their certificate.
Manual, print and WebDriver-protocol tests are not run.
"""

import argparse
import base64
from collections import Counter, defaultdict, deque
import concurrent.futures as futures
from contextlib import contextmanager
import fcntl
import fnmatch
import gzip
import hashlib
import io
import json
import multiprocessing
import multiprocessing.connection
import os
from pathlib import Path
import re
import signal
import socket
import struct
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import traceback
import urllib.request

import engine_harness
from engine_harness import BrowserExited, isolated_display, until

HERE = Path(__file__).resolve().parent
CHROME_TOP = 87  # Height of the tab strip and the toolbar.
CHROMIUM = "147.0.7727.118"
WEBGL = "8fc2a0dff53abfc0cf2c140d8420759b2036cc54"  # DEPS of that version.
SOURCE = "https://chromium.googlesource.com"
TAG = f"{SOURCE}/chromium/src/+archive/refs/tags/{CHROMIUM}/third_party"
FILES = f"{SOURCE}/chromium/src/+/refs/tags/{CHROMIUM}/third_party"

# In running order, so --minutes drops the end of the list first.
DIRECTORIES = """
custom-elements shadow-dom dom selection editing fullscreen pointerevents
web-animations resize-observer intersection-observer service-workers workers
IndexedDB fetch streams wasm webrtc webrtc-encoded-transform webrtc-extensions
webrtc-stats mediacapture-streams mediacapture-record mediacapture-fromelement
mediacapture-image mediacapture-insertable-streams webaudio media-source
encrypted-media media webcodecs webgl webgl-cts html css contenteditable focus
input-events uievents inert domparsing domxpath xml xhr websockets webmessaging
webstorage web-locks storage cookies cookiestore FileAPI fs file-system-access
clipboard-apis url urlpattern encoding mimesniff compression WebCryptoAPI webidl
ecmascript import-maps svg mathml webvtt quirks compat png gif apng avif images
imagebitmap-renderingcontext video-rvfc picture-in-picture
document-picture-in-picture media-capabilities mediasession
scroll-animations scroll-to-text-fragment navigation-api navigation-timing
performance-timeline resource-timing user-timing paint-timing event-timing
element-timing largest-contentful-paint layout-instability longtask-timing
hr-time requestidlecallback scheduler page-lifecycle page-visibility
visual-viewport touch-events pointerlock gamepad geolocation notifications
permissions permissions-policy feature-policy content-security-policy cors
mixed-content referrer-policy trusted-types sanitizer-api
subresource-integrity x-frame-options secure-contexts eventsource beacon
background-sync preload loading speculation-rules reporting accname wai-aria
html-aam forced-colors-mode
accelerometer accessibility acid ai ambient-light animation-worklet
attribution-reporting audio-output autoplay-policy-detection background-fetch badging
battery-status bluetooth browsing-topics captured-mouse-events clear-site-data
client-hints close-watcher compute-pressure connection-allowlist console contacts
container-timing content-dpr content-index cpu-performance credential-management
delegated-ink density-size-correction deprecation-reporting
device-bound-session-credentials device-memory device-posture digital-credentials
direct-sockets document-policy dpub-aam encoding-detection entries-api eyedropper fedcm
fenced-frame fledge font-access generic-sensor geolocation-sensor gpc graphics-aria
gyroscope hsts html-media-capture html-ruby-extensions https-upgrades idle-detection
infrastructure input-device-capabilities installedapp intervention-reporting
is-input-pending jpegxl js-self-profiling keyboard-lock keyboard-map
long-animation-frame magnetometer managed measure-memory media-playback-quality
mediacapture-extensions mediacapture-handle mediacapture-region merchant-validation
mst-content-hint nav-tracking-mitigations netinfo network-error-logging
orientation-event orientation-sensor parakeet payment-method-basic-card
payment-method-id payment-request periodic-background-sync permissions-request
permissions-revoke presentation-api print private-aggregation private-click-measurement
push-api remote-playback savedata screen-capture screen-details screen-orientation
screen-wake-lock secure-payment-confirmation serial server-timing shape-detection
shared-storage shared-storage-selecturl-limit signed-exchange soft-navigation-heuristics
speech-api storage-access-api subapps svg-aam timing-entrytypes-registry
top-level-storage-access-api trust-tokens ua-client-hints upgrade-insecure-requests
vibration viewport viewport-segments virtual-keyboard web-based-payment-handler
web-bundle web-nfc web-otp web-share webauthn webdriver webhid webmidi webrtc-ice
webrtc-identity webrtc-priority webrtc-svc webtransport webusb window-management
worklets
""".split()

PORTS = {
    "http": [8000, 8001], "http-local": [8002], "http-public": [8003],
    "https": [8443, 8444], "https-local": [8445], "https-public": [8446],
    "ws": [8888], "wss": [8889], "h2": [9000], "webtransport-h3": [], "dns": [],
}
# Public keys of WPT's own test certificates, as in its Chrome runner.
CERTIFICATES = ("hr2sH6YEWGLwonP+gl+ssh9+Q9nDeohA4q36rf4Yhqw=,"
                "0Rt4mT6SJXojEMHTnKnlJ/hBKMBcI4kteBlhR1eTTdk=")
HARNESS = {0: "OK", 1: "ERROR", 2: "TIMEOUT", 3: "PRECONDITION_FAILED"}
SUBTEST = {0: "PASS", 1: "FAIL", 2: "TIMEOUT", 3: "NOTRUN", 4: "PRECONDITION_FAILED"}
GOOD = {"PASS", "OK"}
BUILDS = ("old", "new")
RETRIES = 3
RETRY_MULTIPLIER = 2
RENDERING_RETRIES = 300  # Same verdict but different pixels: a sample is enough.


# --- Fetching -----------------------------------------------------------------

def fetch(root):
    root.mkdir(parents=True, exist_ok=True)
    if (root / "revision").exists():
        sys.exit(f"{root} already holds {(root / 'revision').read_text().strip()}")

    def download(url):
        with urllib.request.urlopen(url, timeout=300) as response:
            return response.read()

    def unpack(url, target, members=None):
        with tarfile.open(fileobj=io.BytesIO(download(url)), mode="r:gz") as tar:
            chosen = [m for m in tar.getmembers() if not members or m.name.startswith(members)]
            tar.extractall(target, members=chosen, filter="data")

    def manifest():
        text = base64.b64decode(download(
            f"{FILES}/blink/web_tests/external/WPT_BASE_MANIFEST_8.json?format=TEXT"))
        json.loads(text)
        (root / "manifest.json").write_bytes(text)

    wpt = root / "wpt"
    with futures.ThreadPoolExecutor(4) as pool:
        jobs = [
            pool.submit(unpack, f"{TAG}/blink/web_tests/external/wpt.tar.gz", wpt),
            pool.submit(unpack, f"{TAG}/wpt_tools.tar.gz", root / "tools", "wpt/"),
            pool.submit(unpack, f"{SOURCE}/external/khronosgroup/webgl.git/+archive/"
                                f"{WEBGL}/sdk/tests.tar.gz", wpt / "webgl-cts"),
            pool.submit(manifest),
        ]
        for job in jobs:
            job.result()
    # Chromium keeps the server and the shared testdriver scripts elsewhere.
    tools = root / "tools" / "wpt"
    (tools / "tools").rename(wpt / "tools")
    for script in (tools / "resources").glob("testdriver*.js"):
        if script.name != "testdriver-vendor.js":
            script.replace(wpt / "resources" / script.name)
    (root / "revision").write_text(f"{CHROMIUM} webgl {WEBGL}\n")


# --- Test list ----------------------------------------------------------------

def manifest_tests(root):
    """Every automated test: id, kind, long, refs, fuzzy."""
    items = json.loads((root / "manifest.json").read_text())["items"]

    def walk(tree, path):
        for name, value in tree.items():
            if isinstance(value, dict):
                yield from walk(value, f"{path}/{name}")
            else:
                for entry in value[1:]:
                    yield f"{path}/{name}", entry

    for kind in ("testharness", "reftest", "crashtest"):
        for path, entry in walk(items[kind], ""):
            extra = entry[-1]
            name = "/" + (entry[0] or path).lstrip("/")
            # A proxy script, or an interface that Chromium does not ship.
            if "pac" in extra or ".shadowrealm-in-" in name:
                continue
            test = {"id": name, "kind": kind,
                    "file": path, "long": extra.get("timeout") == "long"}
            if kind == "reftest":
                test["refs"] = entry[1]
                test["fuzzy"] = extra.get("fuzzy", [])
            yield test


def webgl_tests(root):
    """WebGL 1 on conformance/, WebGL 2 on conformance2/. The dEQP port is far
    larger than the rest together and is not run."""
    suite = root / "wpt" / "webgl-cts"

    def version(text):
        return tuple(map(int, text.split(".")))

    def walk(listing, low, high):
        for line in (suite / listing).read_text().splitlines():
            words = line.split("//")[0].split()
            if not words:
                continue
            name, least, most = words[-1], low, high
            for flag, value in zip(words, words[1:]):
                if flag == "--min-version":
                    least = version(value)
                elif flag == "--max-version":
                    most = version(value)
            path = str(Path(listing).parent / name)
            if name.endswith(".txt"):
                if not path.startswith("deqp"):
                    yield from walk(path, least, most)
                continue
            api = 2 if path.startswith("conformance2") else 1
            running = (2, 0, 1) if api == 2 else (1, 0, 4)
            if least <= running <= most:
                yield {"id": f"/webgl-cts/{path}?webglVersion={api}", "kind": "webgl",
                       "file": f"/webgl-cts/{path}", "long": True}

    if suite.exists():
        yield from walk("00_test_list.txt", (0,), (9,))


def select(root, directories, only):
    order = {name: i for i, name in enumerate(directories)}
    chosen, stale = [], 0
    for test in [*manifest_tests(root), *webgl_tests(root)]:
        top = test["id"].split("/")[1]
        if only:
            if not any(fnmatch.fnmatchcase(test["id"], pattern) for pattern in only):
                continue
        elif top not in order:
            continue
        # Chromium's checked-in manifest can trail its tests by a few days.
        if not (root / "wpt" / test["file"].lstrip("/")).exists():
            stale += 1
            continue
        chosen.append(test)
    chosen.sort(key=lambda t: (order.get(t["id"].split("/")[1], len(order)), t["kind"],
                               t["file"], t["id"]))
    return chosen, stale


def chunks(tests):
    """Batches of one kind and directory, the same for the same selection. A long
    test counts for three: in some directories every one of them times out."""
    size = {"testharness": 25, "reftest": 50, "crashtest": 50, "webgl": 15}
    batch, key, filled = [], None, 0
    for test in tests:
        now = (test["kind"], test["id"].split("/")[1])
        if batch and (now != key or filled >= size[now[0]]):
            yield batch
            batch, filled = [], 0
        key = now
        batch.append(test)
        filled += 3 if test["long"] else 1
    if batch:
        yield batch


def address(test_id):
    if test_id.lstrip("/").startswith("about:"):  # Some references are about:blank.
        return test_id.lstrip("/")
    name = test_id.split("?")[0].split("#")[0].rsplit("/", 1)[1]
    flags = set(name.split(".")[1:-1])
    if "h2" in flags:
        scheme, port = "https", PORTS["h2"][0]
    elif flags & {"https", "serviceworker", "serviceworker-module"}:
        scheme, port = "https", PORTS["https"][0]
    else:
        scheme, port = "http", PORTS["http"][0]
    host = "www.web-platform.test" if "www" in flags else "web-platform.test"
    return f"{scheme}://{host}:{port}{test_id}"


# --- Servers ------------------------------------------------------------------

SERVE = """
import os, signal, sys, threading, time
def follow(parent):
    while os.getppid() == parent:
        time.sleep(1)
    os.killpg(0, signal.SIGKILL)
sys.path.insert(0, sys.argv[1] + "/tools")
import localpaths
from serve import serve
if __name__ == "__main__":
    threading.Thread(target=follow, args=(int(sys.argv[3]),), daemon=True).start()
    serve.run(config_path=sys.argv[2])
"""


NETWORK = 0  # Of this run: 127.0.NETWORK.x.


def reserve_network():
    """Another run on this machine uses the same ports on other addresses."""
    global NETWORK
    for NETWORK in range(100):
        lock = open(f"/tmp/wpt-network-{NETWORK}.lock", "a")
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            with socket.socket() as probe:  # An older copy of this file does not lock.
                probe.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
                probe.bind((server_ip(0), PORTS["http"][0]))
            return lock
        except OSError:
            lock.close()
    raise SystemExit("100 runs on this machine")


def server_ip(index):
    return f"127.0.{NETWORK}.{10 + index}"


@contextmanager
def servers(root, count):
    """Several copies of WPT's Python server. Each has its own loopback address
    and the same ports, so URLs do not depend on the server."""
    processes = []
    with tempfile.TemporaryDirectory(prefix="wpt-serve-") as tmp:
        script = Path(tmp) / "serve_wpt.py"
        script.write_text(SERVE)
        try:
            for i in range(count):
                with socket.socket() as probe:
                    probe.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
                    probe.bind((server_ip(i), PORTS["http"][0]))
                config = Path(tmp) / f"{i}.json"
                config.write_text(json.dumps({
                    "server_host": server_ip(i), "check_subdomains": False, "ports": PORTS,
                    "logging": {"level": "error", "suppress_handler_traceback": True},
                    "aliases": [{"url-path": f"/resources/{name}", "local-dir": str(HERE / "wpt")}
                                for name in ("testharnessreport.js", "testdriver-vendor.js")]}))
                with (Path(tmp) / f"{i}.log").open("wb") as log:
                    processes.append(subprocess.Popen(
                        [sys.executable, str(script), str(root / "wpt"), str(config),
                         str(os.getpid())],
                        cwd=root / "wpt", stdout=log, stderr=log, start_new_session=True,
                        env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"}))

            def answers(i):
                if processes[i].poll() is not None:
                    raise RuntimeError((Path(tmp) / f"{i}.log").read_text()[-2000:])
                try:
                    for scheme in ("http", "https", "ws", "wss", "h2"):
                        socket.create_connection((server_ip(i), PORTS[scheme][0]), 5).close()
                    return True
                except OSError:
                    return False
            for i in range(count):
                until(lambda: answers(i), f"test server {i}", 60)
            yield
        finally:
            for process in processes:
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                process.wait()


# --- DevTools connection ------------------------------------------------------

class CommandError(RuntimeError):
    pass


class PageCrashed(RuntimeError):
    pass


class BrowserGone(RuntimeError):
    pass


class DevTools:
    """One flat DevTools connection to a test browser on 127.0.0.1."""

    def __init__(self, port):
        with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/version", timeout=10) as r:
            path = json.load(r)["webSocketDebuggerUrl"].split("/", 3)[3]
        self.sock = socket.create_connection(("127.0.0.1", port), 10)
        key = base64.b64encode(os.urandom(16)).decode()
        self.sock.sendall((f"GET /{path} HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\n"
                           "Upgrade: websocket\r\nConnection: Upgrade\r\n"
                           f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
        self.buffer = bytearray()
        while b"\r\n\r\n" not in self.buffer:
            self._receive(10)
        head, _, rest = bytes(self.buffer).partition(b"\r\n\r\n")
        if b" 101 " not in head.split(b"\r\n")[0]:
            raise RuntimeError(head.decode(errors="replace"))
        self.buffer = bytearray(rest)
        self.partial = b""
        self.events = deque()
        self.last_id = 0

    def close(self):
        self.sock.close()

    def _receive(self, timeout):
        self.sock.settimeout(max(timeout, 0.001))
        try:
            data = self.sock.recv(1 << 20)
        except TimeoutError:
            return False
        except OSError as error:
            raise BrowserGone(str(error)) from error
        if not data:
            raise BrowserGone("DevTools connection closed")
        self.buffer += data
        return True

    def _frame(self):
        buffer = self.buffer
        if len(buffer) < 2:
            return None
        size, start = buffer[1] & 127, 2
        if size >= 126:
            start = 4 if size == 126 else 10
            if len(buffer) < start:
                return None
            size = int.from_bytes(buffer[2:start], "big")
        if len(buffer) < start + size:
            return None
        frame = buffer[0], bytes(buffer[start:start + size])
        del buffer[:start + size]
        return frame

    def message(self, deadline):
        while True:
            frame = self._frame()
            if frame is None:
                left = deadline - time.monotonic()
                if left <= 0 or (not self._receive(left) and time.monotonic() >= deadline):
                    return None
                continue
            head, data = frame
            if head & 15 == 8:
                raise BrowserGone("DevTools closed the connection")
            if head & 15 in (0, 1, 2):
                self.partial += data
                if head & 128:
                    data, self.partial = self.partial, b""
                    return json.loads(data)

    def post(self, method, session=None, **params):
        self.last_id += 1
        message = {"id": self.last_id, "method": method, "params": params}
        if session:
            message["sessionId"] = session
        data = json.dumps(message).encode()
        if len(data) < 126:
            head = struct.pack("!BB", 0x81, 0x80 | len(data))
        elif len(data) < 1 << 16:
            head = struct.pack("!BBH", 0x81, 0xFE, len(data))
        else:
            head = struct.pack("!BBQ", 0x81, 0xFF, len(data))
        self.sock.settimeout(30)
        try:
            self.sock.sendall(head + bytes(4) + data)  # A zero mask leaves data as is.
        except OSError as error:
            raise BrowserGone(str(error)) from error
        return self.last_id

    def call(self, method, session=None, timeout=20, **params):
        sent = self.post(method, session, **params)
        deadline = time.monotonic() + timeout
        while True:
            message = self.message(deadline)
            if message is None:
                raise TimeoutError(method)
            if message.get("id") == sent:
                if "error" in message:
                    raise CommandError(f"{method}: {message['error'].get('message')}")
                return message["result"]
            if "method" not in message:
                continue
            if message["method"] == "Page.javascriptDialogOpening":
                self.accept_dialog(message)  # It can block the very reply awaited here.
                continue
            self.events.append(message)
            if (message["method"] == "Inspector.targetCrashed" and
                    session and message.get("sessionId") == session):
                raise PageCrashed(method)

    def accept_dialog(self, message):
        self.post("Page.handleJavaScriptDialog", message.get("sessionId"), accept=True)

    def event(self, deadline):
        if self.events:
            return self.events.popleft()
        while True:
            message = self.message(deadline)
            if message is None or "method" in message:
                return message


# --- testdriver commands ------------------------------------------------------

KEYS = {  # WebDriver code points: key, code, Windows key code, text.
    "\ue003": ("Backspace", "Backspace", 8), "\ue004": ("Tab", "Tab", 9),
    "\ue006": ("Enter", "Enter", 13, "\r"), "\ue007": ("Enter", "Enter", 13, "\r"),
    "\ue008": ("Shift", "ShiftLeft", 16), "\ue009": ("Control", "ControlLeft", 17),
    "\ue00a": ("Alt", "AltLeft", 18), "\ue00c": ("Escape", "Escape", 27),
    "\ue00d": (" ", "Space", 32, " "), "\ue00e": ("PageUp", "PageUp", 33),
    "\ue00f": ("PageDown", "PageDown", 34), "\ue010": ("End", "End", 35),
    "\ue011": ("Home", "Home", 36), "\ue012": ("ArrowLeft", "ArrowLeft", 37),
    "\ue013": ("ArrowUp", "ArrowUp", 38), "\ue014": ("ArrowRight", "ArrowRight", 39),
    "\ue015": ("ArrowDown", "ArrowDown", 40), "\ue016": ("Insert", "Insert", 45),
    "\ue017": ("Delete", "Delete", 46), "\ue03d": ("Meta", "MetaLeft", 91),
    "\ue050": ("Shift", "ShiftRight", 16), "\ue051": ("Control", "ControlRight", 17),
    "\ue052": ("Alt", "AltRight", 18), "\ue053": ("Meta", "MetaRight", 92),
    "\n": ("Enter", "Enter", 13, "\r"), "\t": ("Tab", "Tab", 9), " ": (" ", "Space", 32, " "),
    **{chr(0xe031 + i): (f"F{i + 1}", f"F{i + 1}", 112 + i) for i in range(12)},
}
PUNCTUATION = {plain: (code, number) for pair, code, number in (
    ("-_", "Minus", 189), ("=+", "Equal", 187), ("[{", "BracketLeft", 219),
    ("]}", "BracketRight", 221), ("\\|", "Backslash", 220), (";:", "Semicolon", 186),
    ("'\"", "Quote", 222), (",<", "Comma", 188), (".>", "Period", 190),
    ("/?", "Slash", 191), ("`~", "Backquote", 192)) for plain in pair}
MODIFIERS = {"Alt": 1, "Control": 2, "Meta": 4, "Shift": 8}
BUTTONS = ("left", "middle", "right", "back", "forward")
BUTTON_BITS = {"left": 1, "right": 2, "middle": 4, "back": 8, "forward": 16}


def key_description(char):
    if char in KEYS:
        return (*KEYS[char], "")[:4]
    if char.isascii() and char.isalpha():
        return char, f"Key{char.upper()}", ord(char.upper()), char
    if char.isascii() and char.isdigit():
        return char, f"Digit{char}", ord(char), char
    if char in ")!@#$%^&*(":
        digit = ")!@#$%^&*(".index(char)
        return char, f"Digit{digit}", 48 + digit, char
    code, number = PUNCTUATION.get(char, ("", 0))
    return char, code, number, char


class Input:
    """Input state of one page, driven like a WebDriver session."""

    def __init__(self, tools, session):
        self.tools, self.session = tools, session
        self.modifiers = self.buttons = self.clicks = 0
        self.position = (0, 0)
        self.last_click = None
        self.touches = {}

    def key(self, char, down):
        key, code, number, text = key_description(char)
        bit = MODIFIERS.get(key, 0)
        self.modifiers = self.modifiers | bit if down else self.modifiers & ~bit
        if self.modifiers & ~MODIFIERS["Shift"]:
            text = ""
        params = {"key": key, "code": code, "windowsVirtualKeyCode": number,
                  "modifiers": self.modifiers}
        if down and text:
            params["text"] = params["unmodifiedText"] = text
        kind = "keyUp" if not down else "keyDown" if text else "rawKeyDown"
        self.tools.call("Input.dispatchKeyEvent", self.session, type=kind, **params)

    def mouse(self, kind, button="none", pointer="mouse", **extra):
        x, y = self.position
        self.tools.call("Input.dispatchMouseEvent", self.session, type=kind, x=x, y=y,
                        button=button, buttons=self.buttons, modifiers=self.modifiers,
                        pointerType=pointer, **extra)

    def press(self, button, pointer="mouse", **details):
        click = (self.position, button)
        recent = self.last_click and self.last_click[0] == click and \
            time.monotonic() - self.last_click[1] < 0.5
        self.clicks = self.clicks + 1 if recent else 1
        self.last_click = (click, time.monotonic())
        self.buttons |= BUTTON_BITS[button]
        self.mouse("mousePressed", button, pointer, clickCount=self.clicks, **details)

    def release(self, button, pointer="mouse"):
        self.buttons &= ~BUTTON_BITS[button]
        self.mouse("mouseReleased", button, pointer, clickCount=self.clicks)

    def touch(self, kind, point):
        """Only the finger that changed: DevTools keeps the others."""
        self.tools.call("Input.dispatchTouchEvent", self.session, type=kind,
                        modifiers=self.modifiers, touchPoints=[] if kind == "touchCancel" else [point])

    def pointer(self, source, action):
        kind = source.get("parameters", {}).get("pointerType", "mouse")
        name = source["id"]
        details = {k: action[k] for k in ("tangentialPressure", "tiltX", "tiltY", "twist")
                   if k in action}
        if "pressure" in action:
            details["force"] = action["pressure"]
        if action["type"] == "pointerMove":
            old = source.get("at", (0, 0))
            new = (action["x"], action["y"])
            if action.get("origin") == "pointer":
                new = (old[0] + new[0], old[1] + new[1])
            source["at"] = new
            held = name in self.touches if kind == "touch" else self.buttons
            steps = 5 if held and action.get("duration") else 1
            for step in range(1, steps + 1):
                at = tuple(a + (b - a) * step / steps for a, b in zip(old, new))
                if kind != "touch":
                    self.position = at
                    self.mouse("mouseMoved", pointer=kind, **details)
                elif held:
                    self.touches[name].update(x=at[0], y=at[1], **self.radii(action), **details)
                    self.touch("touchMove", self.touches[name])
                if steps > 1:
                    time.sleep(min(action["duration"], 1000) / 1000 / steps)
        elif kind == "touch":
            if action["type"] == "pointerDown":
                x, y = source.get("at", (0, 0))
                used = {point["id"] for point in self.touches.values()}
                self.touches[name] = {"x": x, "y": y, "id": min(set(range(10)) - used),
                                      **self.radii(action), **details}
                self.touch("touchStart", self.touches[name])
            elif action["type"] == "pointerCancel":
                self.touches.clear()  # DevTools cancels all fingers together.
                self.touch("touchCancel", None)
            elif name in self.touches:
                self.touch("touchEnd", self.touches.pop(name))
        elif action["type"] in ("pointerDown", "pointerUp"):
            self.position = source.get("at", self.position)
            button = BUTTONS[action.get("button", 0)]
            if action["type"] == "pointerDown":
                self.press(button, kind, **details)
            else:
                self.release(button, kind)

    @staticmethod
    def radii(action):
        return {radius: action[size] / 2 for radius, size in
                (("radiusX", "width"), ("radiusY", "height")) if size in action}

    def perform(self, sources):
        for tick in range(max((len(s["actions"]) for s in sources), default=0)):
            started, longest = time.monotonic(), 0
            for source in sources:
                if tick >= len(source["actions"]):
                    continue
                action = source["actions"][tick]
                longest = max(longest, action.get("duration") or 0)
                if action["type"] in ("keyDown", "keyUp"):
                    self.key(action["value"], action["type"] == "keyDown")
                elif action["type"] == "scroll":
                    self.position = (action["x"], action["y"])
                    self.mouse("mouseWheel", deltaX=action["deltaX"], deltaY=action["deltaY"])
                elif action["type"] != "pause":
                    self.pointer(source, action)
            left = min(longest, 3000) / 1000 - (time.monotonic() - started)
            if left > 0:
                time.sleep(left)


# --- One browser --------------------------------------------------------------

WAIT_RENDERED = """
new Promise(done => {
  let observer = null;
  const paints = () => requestAnimationFrame(() => requestAnimationFrame(ready));
  const ready = () => {
    // Not any earlier: right after the navigation there is no element yet.
    const root = document.documentElement;
    if (root && root.classList.contains("CLASS")) {
      if (!observer) {
        observer = new MutationObserver(paints);
        observer.observe(root, {attributes: true});
        root.dispatchEvent(new Event("TestRendered", {bubbles: true}));
      }
      return;
    }
    observer?.disconnect();
    done();
  };
  const loaded = () => document.fonts ? document.fonts.ready.then(paints) : paints();
  document.readyState === "complete" ? loaded() :
      addEventListener("load", loaded, {once: true});
})
"""
WEBGL_REPORT = """
if (window.parent === window) {
  const failures = [];
  window.webglTestHarness = {
    reportResults(url, success, message, skipped) {
      if (!success && !skipped && failures.length < 100) failures.push(String(message).slice(0, 300));
    },
    notifyFinished() {
      window.__vbTest(JSON.stringify({type: "done", status: 0, message: "",
          tests: [["all checks", failures.length ? 1 : 0, failures[0] ?? ""],
                  ...failures.map(message => [message, 1, ""])]}));
    },
  };
}
"""


def image_difference(first, second):
    """Largest channel difference and number of differing pixels."""
    from PIL import Image, ImageChops
    images = [Image.open(io.BytesIO(png)).convert("RGB") for png in (first, second)]
    if images[0].size != images[1].size:
        return 255, images[0].width * images[0].height
    difference = ImageChops.difference(*images)
    red, green, blue = difference.split()
    histogram = ImageChops.lighter(ImageChops.lighter(red, green), blue).histogram()
    largest = max((i for i, n in enumerate(histogram) if n), default=0)
    return largest, sum(histogram[1:])


def matches(test, reference, relation, images):
    if images[0] == images[1]:
        return relation == "=="
    largest, pixels = image_difference(*images)
    allowed = ((0, 0), (0, 0))
    for key, limits in test["fuzzy"]:
        if key is None or (isinstance(key, list) and reference in key) or key == reference:
            allowed = limits
            if key is not None:
                break
    (least, most), (fewest, highest) = allowed
    equal = (pixels == 0 and (fewest == 0 or least == 0)) or \
        (least <= largest <= most and fewest <= pixels <= highest)
    return equal == (relation == "==")


class Page:
    """The tab under test. Popups and frames report on the same connection."""

    def __init__(self, tools, metrics, multiplier, script=None):
        self.tools = tools
        self.inputs = {}
        self.other_crashes = 0
        self.opened = lambda: None
        self.target = tools.call("Target.createTarget", url="about:blank")["targetId"]
        self.session = self.attach(self.target)
        call = lambda method, **params: tools.call(method, self.session, **params)
        call("Emulation.setFocusEmulationEnabled", enabled=True)
        until(lambda: call("Runtime.evaluate", expression="innerWidth > 0")["result"].get("value"),
              "a new tab with a size", 10)
        # The shell's dark page background would hide what reference tests check.
        call("Emulation.setEmulatedMedia",
             features=[{"name": "prefers-color-scheme", "value": "light"}])
        if metrics:
            call("Emulation.setDefaultBackgroundColorOverride",
                 color={"r": 255, "g": 255, "b": 255, "a": 1})
            call("Emulation.setDeviceMetricsOverride", width=800, height=600,
                 deviceScaleFactor=1, mobile=False)
        if multiplier != 1:
            call("Page.addScriptToEvaluateOnNewDocument",
                 source=f"window.__vbTimeoutMultiplier = {multiplier};")
        if script:
            call("Page.addScriptToEvaluateOnNewDocument", source=script)

    def navigate(self, url, timeout):
        reply = self.tools.call("Page.navigate", self.session, timeout=timeout, url=url)
        if reply.get("errorText"):
            raise CommandError(f"navigation: {reply['errorText']}")

    def rendered(self, class_name, timeout):
        deadline = time.monotonic() + timeout
        while True:
            try:
                reply = self.tools.call("Runtime.evaluate", self.session,
                                        timeout=deadline - time.monotonic(),
                                        expression=WAIT_RENDERED.replace("CLASS", class_name),
                                        awaitPromise=True)
                break
            except CommandError as error:
                # Some tests go on in another document. Wait for that one instead.
                if "navigated" not in str(error) or time.monotonic() > deadline:
                    raise
        if "exceptionDetails" in reply:
            raise CommandError(str(reply["exceptionDetails"].get("text")))

    def screenshot(self):
        reply = self.tools.call("Page.captureScreenshot", self.session, format="png",
                                optimizeForSpeed=True)
        return base64.b64decode(reply["data"])

    def attach(self, target):
        reply = self.tools.call("Target.attachToTarget", targetId=target, flatten=True)
        self.prepare(reply["sessionId"])
        return reply["sessionId"]

    def prepare(self, session):
        self.tools.post("Runtime.enable", session)  # Without it, no binding in new documents.
        self.tools.post("Runtime.addBinding", session, name="__vbTest")
        self.tools.post("Page.enable", session)
        self.tools.post("Target.setAutoAttach", session, autoAttach=True, flatten=True,
                        waitForDebuggerOnStart=False,
                        filter=[{"type": "iframe"}, {"exclude": True}])

    def handle(self, event):
        """Returns the result message once the test has finished."""
        method, params = event["method"], event["params"]
        session = event.get("sessionId")
        if method == "Target.targetCreated":
            info = params["targetInfo"]
            # Attaching popups with Target.setAutoAttach would stall their loading.
            if info["type"] == "page" and info.get("openerId"):
                self.opened()
                try:
                    self.attach(info["targetId"])
                except CommandError:
                    pass  # Closed already.
        elif method == "Target.attachedToTarget" and params["targetInfo"]["type"] == "iframe":
            self.prepare(params["sessionId"])
        elif method == "Page.javascriptDialogOpening":
            self.tools.accept_dialog(event)
        elif method == "Inspector.targetCrashed":
            if session == self.session:
                raise PageCrashed()
            self.other_crashes += 1
        elif method == "Runtime.bindingCalled" and params["name"] == "__vbTest":
            message = json.loads(params["payload"])
            if message["type"] == "action":
                self.act(session, params["executionContextId"], message)
            elif session == self.session:
                return message
        return None

    def act(self, session, context, message):
        try:
            ok, value = True, self.perform(session, context, message)
        except (CommandError, TimeoutError, KeyError, IndexError, TypeError) as error:
            ok, value = False, str(error)
        self.tools.post("Runtime.evaluate", session, contextId=context,
                        expression=f"window.__vbPending?.[{message['id']}]"
                                   f"?.({json.dumps(ok)}, {json.dumps(value)})")

    def perform(self, session, context, message):
        name, params = message["name"], message["params"]
        call = lambda method, **more: self.tools.call(method, session, **more)
        input_ = self.inputs.setdefault(session, Input(self.tools, session))
        if name == "click":
            input_.position = (params["x"], params["y"])
            input_.mouse("mouseMoved")
            input_.press("left")
            input_.release("left")
        elif name == "send_keys":
            held = []
            for char in params["keys"]:
                input_.key(char, True)
                if key_description(char)[0] in MODIFIERS:
                    held.append(char)  # Held until the end, as in WebDriver.
                else:
                    input_.key(char, False)
            for char in held:
                input_.key(char, False)
        elif name == "action_sequence":
            input_.perform(params["sources"])
        elif name == "accessible":
            found = call("Runtime.evaluate", contextId=context,
                         expression=f"window.__vbPending.element{message['id']}")
            nodes = call("Accessibility.getPartialAXTree", fetchRelatives=False,
                         objectId=found["result"]["objectId"])["nodes"]
            return nodes[0].get(params["property"], {}).get("value", "")
        elif name == "set_permission":
            origin = params.get("origin") or message["origin"]
            self.tools.call("Browser.setPermission", permission=params["descriptor"],
                            setting=params["state"], origin=origin)
        elif name == "delete_all_cookies":
            call("Network.clearBrowserCookies")
        elif name in ("get_all_cookies", "get_named_cookie"):
            cookies = [{"name": c["name"], "value": c["value"], "path": c["path"],
                        "domain": c["domain"], "secure": c["secure"],
                        "httpOnly": c["httpOnly"], "sameSite": c.get("sameSite", "Lax"),
                        **({} if c["session"] else {"expiry": int(c["expires"])})}
                       for c in call("Network.getCookies")["cookies"]]
            if name == "get_all_cookies":
                return cookies
            return next((c for c in cookies if c["name"] == params["name"]), None)
        elif name == "generate_test_report":
            call("Page.generateTestReport", message=params["message"])
        return None

    def wait_result(self, timeout):
        deadline = time.monotonic() + timeout
        while True:
            event = self.tools.event(deadline)
            if event is None:
                return None
            message = self.handle(event)
            if message:
                return message


def run_reftest(page, test, seconds, references, result, settle=0):
    def shoot(url):
        page.navigate(address(url), seconds)
        page.rendered("reftest-wait", seconds)
        time.sleep(settle)
        return page.screenshot()

    image = shoot(test["id"])
    images, equal, all_different = [image], [], True
    for url, relation in test["refs"]:
        if settle or url not in references:
            references[url] = shoot(url)
        images.append(references[url])
        good = matches(test, url, relation, (image, references[url]))
        if relation == "==":
            equal.append(good)
        else:
            all_different &= good
    result.update(status="PASS" if all_different and (not equal or any(equal)) else "FAIL",
                  images=images, pixels=hashlib.sha256(image).hexdigest()[:16])


def raise_popup(browser):
    """The shell opens a popup that no click asked for behind the current tab.
    Such a page never prefetches, for example. Chrome shows it at once."""
    tabs = browser.json("tabs").get("tabs")
    if tabs:
        browser.ipc("tab-focus", max(tab["id"] for tab in tabs))


def run_page(browser, tools, test, multiplier, references):
    """Result of one test: {"status", "subtests": {name: [status, message]}}."""
    kind = test["kind"]
    seconds = (60 if test["long"] else 10) * multiplier
    page = Page(tools, kind in ("reftest", "crashtest"), multiplier,
                WEBGL_REPORT if kind == "webgl" else None)
    # The shell suspends a tab behind another one, here behind a test's popup.
    browser.ipc("tab-activity", browser.json("tabs")["active_tabid"], 300000)
    if any(map(is_chrome, WORKER.get("binaries", {}).values())):
        page.opened = lambda: raise_popup(browser)
    result = {"status": "ERROR", "subtests": {}}
    try:
        if kind in ("testharness", "webgl"):
            page.navigate(address(test["id"]), seconds)
            message = page.wait_result(seconds + 6)
            if message is None:
                result["status"] = "TIMEOUT"
                result["message"] = "no result"
            else:
                result.update(status=HARNESS.get(message["status"], "ERROR"),
                              message=message["message"])
                for name, status, text in message["tests"]:
                    result["subtests"][name] = [SUBTEST.get(status, str(status)), text]
        elif kind == "crash":
            tools.call("Page.crash", page.session, timeout=10)
            page.wait_result(10)
        elif kind == "crashtest":
            page.navigate(address(test["id"]), seconds)
            page.rendered("test-wait", seconds)
            result["status"] = "PASS"
        else:
            run_reftest(page, test, seconds, references, result)
            if result["status"] == "FAIL":
                # Rarely a screenshot shows an unfinished frame. Look again.
                run_reftest(page, test, seconds, references, result, settle=0.3)
    except PageCrashed:
        result["status"] = "CRASH"
    except TimeoutError as error:
        result.update(status="TIMEOUT", message=str(error))
    except CommandError as error:
        result.update(status="ERROR", message=str(error))
    if page.other_crashes:
        result["frame_crashes"] = page.other_crashes
    return result


def crash_reports(text):
    """Every fatal message or signal with its stack, from a stretch of browser.log."""
    found, report = [], None
    for line in text.splitlines():
        start = re.search(r":FATAL:|Received signal (?!15\b)\d+", line)
        if start and report is not None and len(report) > 1 and "Received signal" in line:
            start = None  # The signal that a fatal message ends in.
        if start:
            report = []
            found.append(report)
        if report is not None:
            report.append(line[:400])
            if "[end of stack trace]" in line or len(report) >= 160:
                report = None
    return ["\n".join(lines) for lines in found]


def switches(ip, kind):
    spaces = ",".join(f"{ip}:{PORTS[f'{scheme}-{space}'][0]}={space}"
                      for scheme in ("http", "https") for space in ("local", "public"))
    graphics = ("--use-gl=angle", "--use-angle=swiftshader",
                "--disable-accelerated-video-decode") if kind == "webgl" else ()
    return (f"--host-resolver-rules=MAP nonexistent.*.test ^NOTFOUND, MAP *.test {ip}, "
            f"MAP *.test. {ip}",
            f"--ignore-certificate-errors-spki-list={CERTIFICATES}",
            f"--ip-address-space-overrides={spaces}",
            "--autoplay-policy=no-user-gesture-required", "--disable-popup-blocking",
            "--use-fake-device-for-media-stream", "--use-fake-ui-for-media-stream",
            # Otherwise input before the first paint is dropped.
            "--allow-pre-commit-input", "--short-reporting-delay",
            "--disable-audio-output", "--js-flags=--expose-gc",
            *graphics)


# The shell's fonts, from src/browser_font_settings.h.
SERIF = ",DejaVu Serif,Nimbus Roman,Liberation Serif,Times New Roman"
CHROME_PREFERENCES = {
    "webkit": {"webprefs": {"fonts": {
        "standard": {"Zyyy": SERIF}, "serif": {"Zyyy": SERIF},
        "sansserif": {"Zyyy": ",DejaVu Sans,Nimbus Sans,Liberation Sans,Arial"},
        "fixed": {"Zyyy": ",DejaVu Sans Mono,Nimbus Mono PS,Liberation Mono,Courier New"}}}}}


def is_chrome(binary):
    return Path(binary).name == "chrome"


class Chrome:
    """Stock Chrome, with what this file uses of engine_harness.Browser."""

    def __init__(self, profile, port, process):
        self.profile, self.port, self.process = profile, port, process

    def ipc(self, *_):
        pass  # It does not suspend a tab with focus emulation.

    def json(self, _):
        return {"active_tabid": 0}


@contextmanager
def launch(binary, *, url, x11_display, switches):
    if not is_chrome(binary):
        with engine_harness.launch(binary, url=url, x11_display=x11_display,
                                   switches=switches) as browser:
            yield browser
        return
    with tempfile.TemporaryDirectory(prefix="chrome-", ignore_cleanup_errors=True) as tmp, \
            engine_harness.reserved_port() as port:
        profile = Path(tmp)
        (profile / "data/Default").mkdir(parents=True)
        (profile / "data/Default/Preferences").write_text(json.dumps(CHROME_PREFERENCES))
        # Below the tabs and the toolbar, the page is as large as in Vimbrowser.
        arguments = [binary, f"--user-data-dir={tmp}/data", f"--remote-debugging-port={port}",
                     "--window-position=0,0", f"--window-size=1025,{784 + CHROME_TOP}",
                     "--no-first-run", "--no-default-browser-check", "--disable-infobars",
                     "--disable-search-engine-choice-screen", "--disable-component-update",
                     "--disable-background-networking", "--disable-sync", "--disable-gpu",
                     "--password-store=basic", "--enable-logging=stderr", *switches, url]
        with (profile / "browser.log").open("wb") as log:
            process = subprocess.Popen(arguments, env={**os.environ, "DISPLAY": x11_display},
                                       start_new_session=True, stdout=log, stderr=log)
        try:
            def answers():
                if process.poll() is not None:
                    raise BrowserExited(process.returncode, "startup")
                try:
                    socket.create_connection(("127.0.0.1", port), 5).close()
                    return True
                except ConnectionRefusedError:
                    return False
            until(answers, "Chrome", 25)
            yield Chrome(profile, port, process)
        finally:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            process.wait()


def quiet_environment(tmp):
    """Keep tests off the desktop session, its sound and its real home."""
    stub = Path(tmp) / "bin"
    stub.mkdir()
    for name in ("xdg-open", "gio", "notify-send"):
        (stub / name).write_text("#!/bin/sh\nexit 0\n")
        (stub / name).chmod(0o755)
    os.environ.update(HOME=tmp, PATH=f"{stub}:{ORIGINAL_PATH}", PULSE_SERVER="none",
                      DBUS_SESSION_BUS_ADDRESS="unix:path=/nonexistent", XDG_DOWNLOAD_DIR=f"{tmp}/downloads",
                      XDG_DATA_HOME=f"{tmp}/data", XDG_CACHE_HOME=f"{tmp}/cache")
    for name in ("WAYLAND_DISPLAY", "XDG_RUNTIME_DIR"):
        os.environ.pop(name, None)


ORIGINAL_PATH = os.environ.get("PATH", "")


def run_batch(binary, tests, ip, multiplier=1):
    """Results by test id. The browser is replaced only if it is lost."""
    results, waiting, references = {}, deque(tests), {}
    failures = 0
    with tempfile.TemporaryDirectory(prefix="wpt-home-", ignore_cleanup_errors=True) as tmp, \
            isolated_display() as display:
        quiet_environment(tmp)
        while waiting:
            try:
                browser_context = launch(binary, url="about:blank", x11_display=display,
                                         switches=switches(ip, tests[0]["kind"]))
                with browser_context as browser:
                    run_in_browser(browser, waiting, results, references, multiplier)
                failures = 0
            except (AssertionError, BrowserExited, OSError, BrowserGone, CommandError,
                    TimeoutError, subprocess.TimeoutExpired) as error:
                failures += 1  # It never became usable.
                if failures == 3:
                    for test in waiting:
                        results[test["id"]] = {"status": "NO-BROWSER", "subtests": {},
                                               "message": str(error)[:300]}
                    break
    return results


def close_tabs(tools, keep):
    """Closes everything the test opened. A tab that closes later would take
    the focus from the next test's tab."""
    asked, deadline = {}, time.monotonic() + 15
    while True:
        left = {t["targetId"] for t in tools.call("Target.getTargets")["targetInfos"]
                if t["type"] == "page"} - keep
        if not left:
            return
        now = time.monotonic()
        if now > deadline:
            raise TimeoutError(f"{len(left)} tabs did not close")
        for target in left:
            # A navigation that commits just then loses the request, also in Chrome.
            if now - asked.get(target, 0) > 2:
                tools.post("Target.closeTarget", targetId=target)
                asked[target] = now
        time.sleep(0.005)


def run_in_browser(browser, waiting, results, references, multiplier):
    log = browser.profile / "browser.log"
    tools = DevTools(browser.port)
    try:
        home = {t["targetId"] for t in tools.call("Target.getTargets")["targetInfos"]}
        tools.call("Browser.setDownloadBehavior", behavior="deny")
        tools.call("Target.setDiscoverTargets", discover=True, filter=[{"type": "page"}])
        tools.events.clear()
        read = log.stat().st_size
        while waiting:
            test = waiting.popleft()
            started, lost = time.monotonic(), False
            try:
                result = run_page(browser, tools, test, multiplier, references)
                if result["status"] == "CRASH":
                    time.sleep(0.3)  # The dying process is still writing its stack.
                close_tabs(tools, home)
            except (AssertionError, BrowserExited, BrowserGone, OSError, TimeoutError,
                    CommandError, PageCrashed) as error:
                lost = True
                result = {"status": "BROWSER-HUNG", "subtests": {}, "message": str(error)}
                try:
                    code = browser.process.wait(timeout=5)
                    result.update(status="BROWSER-EXIT", message=f"exit code {code}")
                except subprocess.TimeoutExpired:
                    pass
            result["seconds"] = round(time.monotonic() - started, 2)
            with log.open("rb") as file:
                file.seek(read)
                text = file.read()
            read += len(text)
            text = text.decode(errors="replace")
            stacks = crash_reports(text)
            if not stacks and (result["status"] in ("CRASH", "BROWSER-EXIT") or
                               "frame_crashes" in result):
                stacks = [f"{result['status']} without a stack\n{text[-1500:]}"]
            if stacks:
                result["crashes"] = stacks
            checks = set(re.findall(r":ERROR:(\S+\] (?:Check failed|NOTREACHED hit).{0,160})", text))
            if checks:
                result["checks"] = sorted(checks)
            results[test["id"]] = result
            if lost:
                return
    finally:
        tools.close()


# --- Comparing ----------------------------------------------------------------

def outcomes(result):
    return {"": result["status"], **{k: v[0] for k, v in result["subtests"].items()}}


def differing(old, new):
    old, new = outcomes(old), outcomes(new)
    return [name for name in {**old, **new} if old.get(name) != new.get(name)]


def classify(pairs):
    """Sort the names that differed in any pair.

    changed: no result was ever shared by the two builds.
    intermittent: the old build always passed, the new one failed at least twice.
    flaky: everything else.
    """
    names = dict.fromkeys(name for old, new in pairs for name in differing(old, new))
    tables = [[outcomes(result) for result in side] for side in zip(*pairs)]
    found = {"changed": {}, "intermittent": {}, "flaky": {}}
    for name in names:
        old, new = ([table.get(name, "absent") for table in side] for side in tables)
        if not set(old) & set(new):
            kind = "changed"
        elif set(old) <= GOOD and sum(status not in GOOD for status in new) >= 2:
            kind = "intermittent"
        else:
            kind = "flaky"
        detail = next((message for _, result in pairs for message in
                       [result.get("message") if not name else
                        result["subtests"].get(name, ["", ""])[1]] if message), "")
        found[kind][name] = {"old": old, "new": new, "message": detail}
    return found


def worse(change):
    return set(change["old"]) <= GOOD


class Removals:
    def __init__(self, path):
        self.rules = []
        for number, line in enumerate(path.read_text().splitlines(), 1):
            if not line.strip() or line.startswith("#"):
                continue
            parts = [part.strip() for part in line.split(" | ")]
            if len(parts) != 3:
                raise ValueError(f"{path}:{number}: expected TEST | SUBTEST | REASON")
            pattern = None if parts[1] == "*" else re.compile(parts[1])
            self.rules.append((parts[0], pattern, parts[2]))

    def reason(self, test, name, change):
        if not worse(change) or {"CRASH", "BROWSER-EXIT", "BROWSER-HUNG"} & set(change["new"]):
            return None
        for test_glob, pattern, reason in self.rules:
            if fnmatch.fnmatchcase(test, test_glob) and \
                    (pattern is None or pattern.search(name)):
                return reason
        return None


# --- Workers ------------------------------------------------------------------

WORKER = {}


def leave(*_):
    """Unwinds, so that browsers, displays, servers and profiles are cleaned up."""
    sys.exit(143)


def follow_parent(parent):
    while os.getppid() == parent:
        time.sleep(1)
    os.kill(os.getpid(), signal.SIGTERM)


def work(connection, ip, binaries, out, saved):
    signal.signal(signal.SIGINT, signal.SIG_IGN)  # The parent decides.
    signal.signal(signal.SIGTERM, leave)
    threading.Thread(target=follow_parent, args=(os.getppid(),), daemon=True).start()
    # The harness prints each broken browser's log. Crashes are recorded here.
    os.dup2(os.open(os.devnull, os.O_WRONLY), 2)
    WORKER.update(ip=ip, binaries=binaries, out=Path(out), saved=saved)
    while True:
        function, *arguments = connection.recv()
        try:
            function(*arguments)
            connection.send(None)
        except Exception:
            connection.send(traceback.format_exc())


class Workers:
    """One pipe per process. A shared queue would not survive a worker that is
    stopped while it holds the queue's lock."""

    def __init__(self, count, server_count, binaries, out, saved):
        context = multiprocessing.get_context("spawn")
        self.processes = {}
        for i in range(count):
            ours, theirs = context.Pipe()
            process = context.Process(target=work, args=(
                theirs, server_ip(i % server_count), binaries, str(out), saved))
            process.start()
            theirs.close()
            self.processes[ours] = process

    def run(self, jobs, what, stop=None):
        started, shown, done = time.monotonic(), 0, 0
        waiting, idle, busy = deque(jobs), list(self.processes), set()
        while waiting or busy:
            if waiting and stop and time.monotonic() > stop:
                print(f"time limit: {len(waiting)} {what} left out", flush=True)
                waiting.clear()
            while waiting and idle:
                connection = idle.pop()
                connection.send(waiting.popleft())
                busy.add(connection)
            for connection in multiprocessing.connection.wait(busy, 5) if busy else ():
                busy.remove(connection)
                done += 1
                try:
                    problem = connection.recv()
                    idle.append(connection)
                except EOFError:
                    process = self.processes.pop(connection)
                    problem = f"worker died: exit code {process.exitcode}"
                    if not self.processes:
                        raise RuntimeError(problem) from None
                if problem:  # It stays unfinished, for the next time this is run.
                    print(f"one of the {what} failed:\n{problem}", flush=True)
            if time.monotonic() - shown > 15 or not (waiting or busy):
                shown = time.monotonic()
                print(f"{shown - started:5.0f} s  {done}/{len(jobs)} {what}", flush=True)

    def close(self):
        for process in self.processes.values():
            process.terminate()
        deadline = time.monotonic() + 20
        for process in self.processes.values():
            process.join(max(0, deadline - time.monotonic()))
            if process.is_alive():
                process.kill()


def save(path, value):
    partial = path.with_suffix(".tmp")
    partial.write_text(json.dumps(value))
    partial.replace(path)


def crash_records(results, build, phase):
    return [{"test": test, "build": build, "phase": phase, "status": result["status"],
             "report": report}
            for test, result in results.items() for report in result.get("crashes", ())]


def failed_checks(results):
    """Checks that only log, with the first test that failed each."""
    found = {}
    for test, result in results.items():
        for check in result.get("checks", ()):
            found.setdefault(check, test)
    return found


def saved_result(test):
    name = digest(test)
    return WORKER["saved"] / name[:2] / f"{name}.json.gz"


def expected_seconds(batch):
    """The time the old build took, as far as --saved knows it."""
    total = 0
    for test in batch:
        try:
            total += json.loads(gzip.decompress(saved_result(test).read_bytes()))["seconds"]
        except (FileNotFoundError, KeyError, TypeError):  # TypeError: without --saved.
            total += 60 if test["long"] else 1
    return total


def run_old(tests):
    """The first results of the old build, from --saved where it has them."""
    results, missing = {}, tests
    if WORKER["saved"]:
        missing = []
        for test in tests:
            try:
                results[test["id"]] = json.loads(gzip.decompress(saved_result(test).read_bytes()))
            except FileNotFoundError:
                missing.append(test)
    if missing:
        results |= run_batch(WORKER["binaries"]["old"], missing, WORKER["ip"])
    if WORKER["saved"]:
        for test in missing:
            result = results[test["id"]]
            if result["status"] in ("BROWSER-HUNG", "BROWSER-EXIT", "NO-BROWSER"):
                continue  # Perhaps not the fault of this test.
            path = saved_result(test)
            path.parent.mkdir(parents=True, exist_ok=True)
            partial = path.with_suffix(f".{os.getpid()}")
            partial.write_bytes(gzip.compress(json.dumps(
                {k: v for k, v in result.items() if k != "images"}).encode(), 5))
            partial.replace(path)
    return results


def first_pass(key, tests, order):
    results, crashes = {}, []
    for build in order:
        results[build] = (run_old(tests) if build == "old" else
                          run_batch(WORKER["binaries"][build], tests, WORKER["ip"]))
        crashes += crash_records(results[build], build, "first")
    rows, counts = [], {build: Counter() for build in BUILDS}
    slow = sorted(([r["seconds"], r["status"], build, test] for build in BUILDS
                   for test, r in results[build].items() if r.get("seconds", 0) > 5), reverse=True)
    for test in tests:
        pair = [results[build][test["id"]] for build in BUILDS]
        for build, result in zip(BUILDS, pair):
            counts[build][result["status"]] += 1
            counts[build].update("subtest " + s for s, _ in result["subtests"].values())
        names = differing(*pair)
        pixels = pair[0].get("pixels") != pair[1].get("pixels")
        if names or pixels:
            for result in pair:
                result.pop("images", None)
                result.pop("crashes", None)
                # Only what classify() needs. Some tests have 100,000 subtests.
                result["subtests"] = {n: result["subtests"][n] for n in names
                                      if n in result["subtests"]}
            rows.append({"test": test, "pair": pair, "verdict": bool(names)})
    save(WORKER["out"] / "chunks" / f"{key}.json",
         {"tests": len(tests), "differ": rows, "crashes": crashes, "counts": counts,
          "checks": {b: failed_checks(results[b]) for b in BUILDS},
          "slow": slow, "seconds": {b: round(sum(r["seconds"] for r in results[b].values()
                                   if "seconds" in r), 1) for b in BUILDS}})


def retry(key, row):
    """Three more runs on each build, every one in its own browser."""
    test, pairs, crashes = row["test"], [row["pair"]], []
    for attempt in range(RETRIES):
        pair = {}
        for build in BUILDS if attempt % 2 else reversed(BUILDS):
            results = run_batch(WORKER["binaries"][build], [test], WORKER["ip"], RETRY_MULTIPLIER)
            pair[build] = results[test["id"]]
            crashes += crash_records(results, build, f"retry {attempt + 1}")
        pairs.append([pair[build] for build in BUILDS])
    found = classify(pairs)
    images = {build: [result.get("pixels") for result in side]
              for build, side in zip(BUILDS, zip(*pairs))}
    found["pixels"] = bool(images["old"][0]) and not set(images["old"]) & set(images["new"])
    if found["pixels"] or (test["kind"] == "reftest" and found["changed"]):
        for build, result in zip(BUILDS, pairs[-1]):
            for name, png in zip(("test", "reference"), result.get("images", ())):
                (WORKER["out"] / "images" / f"{key}-{build}-{name}.png").write_bytes(png)
    save(WORKER["out"] / "retries" / f"{key}.json",
         {"test": test["id"], "key": key, "found": found, "crashes": crashes})


# --- Running ------------------------------------------------------------------

def digest(*parts):
    return hashlib.sha256(json.dumps(parts, sort_keys=True).encode()).hexdigest()[:20]


def file_hash(path):
    with open(path, "rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def preflight(binaries):
    """Results, HTTPS, trusted input and crash detection work on both builds."""
    checks = [{"id": f"/infrastructure/{name}", "kind": "testharness", "long": False}
              for name in ("server/secure-context.https.any.html", "testdriver/click.html",
                           "testdriver/send_keys.html")]
    crash = {"id": "/crash", "kind": "crash", "long": False}
    for build in BUILDS:
        results = run_batch(binaries[build], [*checks, crash], server_ip(0), 2)
        crashed = results.pop(crash["id"])
        stack = is_chrome(binaries[build]) or "#0 " in crashed.get("crashes", [""])[0]
        if crashed["status"] != "CRASH" or not stack:
            raise SystemExit(f"preflight: a crash of the {build} build was missed: {crashed}")
        for test, result in results.items():
            if set(outcomes(result).values()) - GOOD:
                raise SystemExit(f"preflight: {build} build fails {test}: {result}")


def run(options):
    signal.signal(signal.SIGTERM, leave)
    root, out = options.wpt.resolve(), options.out.resolve()
    binaries = {"old": str(options.old.resolve(strict=True)),
                "new": str(options.new.resolve(strict=True))}
    removals = Removals(options.removals)
    tests, stale = select(root, options.dirs or DIRECTORIES, options.only)
    if options.skip:
        tests = [t for t in tests if not any(fnmatch.fnmatchcase(t["id"], s) for s in options.skip)]
    if options.quick:
        slow = set((HERE / "wpt/slow.txt").read_text().splitlines())
        tests = [t for t in tests if t["id"] not in slow]
    if not tests:
        raise SystemExit("no tests selected")
    for name in ("chunks", "retries", "images"):
        (out / name).mkdir(parents=True, exist_ok=True)
    identity = {"revision": (root / "revision").read_text().strip(),
                "builds": {b: {name: file_hash(Path(binaries[b]).parent / name) for name in
                               (("chrome",) if is_chrome(binaries[b]) else
                                ("vimbrowser", "libcef.so"))} for b in BUILDS}}
    meta = out / "meta.json"
    if meta.exists() and json.loads(meta.read_text())["identity"] != identity:
        raise SystemExit(f"{out} belongs to other builds or another WPT revision")
    batches = [(digest(batch), batch) for batch in chunks(tests)]
    save(meta, {"identity": identity, "binaries": binaries, "stale": stale,
                "tests": len(tests), "chunks": [key for key, _ in batches]})

    saved = options.saved and options.saved.resolve() / digest(identity["revision"],
                                                               identity["builds"]["old"])
    network = reserve_network()  # Held until the end.
    server_count = max(1, (options.shards + options.per_server - 1) // options.per_server)
    with servers(root, server_count):
        environment = dict(os.environ)
        preflight(binaries)
        os.environ.clear()
        os.environ.update(environment)
        workers = Workers(options.shards, server_count, binaries, out, saved)
        try:
            todo = [(key, batch) for key, batch in batches
                    if not (out / "chunks" / f"{key}.json").exists()]
            # The slowest first, so that the last shards do not work on them alone.
            WORKER["saved"] = saved
            todo.sort(key=lambda entry: -expected_seconds(entry[1]))
            print(f"{len(tests)} tests, {len(todo)} of {len(batches)} batches to run, "
                  f"{options.shards} shards, {server_count} servers", flush=True)
            workers.run([(first_pass, key, batch, BUILDS if i % 2 else BUILDS[::-1])
                         for i, (key, batch) in enumerate(todo)], "batches",
                        time.monotonic() + options.minutes * 60 if options.minutes else None)
            rows, rendering = [], []
            for key, _ in batches:
                path = out / "chunks" / f"{key}.json"
                if path.exists():
                    for row in json.loads(path.read_text())["differ"]:
                        (rows if row["verdict"] else rendering).append(row)
            step = max(1, len(rendering) // RENDERING_RETRIES)
            rows += rendering[::step][:RENDERING_RETRIES]
            rows.sort(key=lambda row: -sum(r.get("seconds", 0) for r in row["pair"]))
            again = [(digest(row["test"]["id"]), row) for row in rows]
            workers.run([(retry, key, row) for key, row in again
                         if not (out / "retries" / f"{key}.json").exists()], "retries")
        finally:
            workers.close()
    network.close()
    return report(out, removals, {})


# --- Reporting ----------------------------------------------------------------

def crash_signature(text):
    """The message and the first frames in our library, without addresses."""
    lines = text.splitlines()
    cause = re.sub(r"^\[[^\]]*?:(FATAL:)", r"[\1", lines[0])
    cause = re.sub(r"\b[0-9a-f]{12,16}\b|0x[0-9a-f]+", "ADDRESS", cause)
    frames = re.findall(r"^#\d+ .*?([^/ (]+\+0x[0-9a-f]+)", text, re.M)
    # Above these are the signal handler or the logging code.
    return cause + " " + " ".join(frames[2:9])


def symbolize(text, symbols, tool):
    offsets = list(dict.fromkeys(re.findall(r"libcef\.so\+(0x[0-9a-f]+)", text)))
    if not offsets:
        return text
    output = subprocess.run([tool, f"--obj={symbols}", "--output-style=LLVM", "--no-inlines",
                             *offsets], capture_output=True, text=True, check=True).stdout
    names = {}
    for offset, block in zip(offsets, output.strip().split("\n\n")):
        names[offset] = " ".join(line.strip() for line in block.splitlines()[:2])
    return re.sub(r"^(#\d+) .*?libcef\.so\+(0x[0-9a-f]+)\)",
                  lambda m: f"{m[1]} {names.get(m[2], '?')} ({m[2]})", text, flags=re.M)


def describe(name, change):
    statuses = [", ".join(f"{s} {n}x" if len(counted) > 1 else s for s, n in counted.items())
                for counted in (Counter(change["old"]), Counter(change["new"]))]
    label = re.sub(r"\s+", " ", name)[:160] or "(whole test)"
    message = re.sub(r"\s+", " ", change["message"])[:200]
    return f"    {label}: {statuses[0]} -> {statuses[1]}" + (f"  [{message}]" if message else "")


def report(out, removals, symbols, tool="llvm-symbolizer"):
    meta = json.loads((out / "meta.json").read_text())
    first = [json.loads((out / "chunks" / f"{key}.json").read_text()) for key in meta["chunks"]
             if (out / "chunks" / f"{key}.json").exists()]
    counts = {b: sum((Counter(c["counts"][b]) for c in first), Counter()) for b in BUILDS}
    crashes = [crash for chunk in first for crash in chunk["crashes"]]
    expected = {digest(row["test"]["id"]) for c in first for row in c["differ"]}
    verdicts = {digest(row["test"]["id"]) for c in first for row in c["differ"] if row["verdict"]}
    retried = [json.loads(p.read_text()) for p in sorted((out / "retries").glob("*.json"))
               if p.stem in expected]
    unconfirmed = len(verdicts - {r["key"] for r in retried})
    unstable = Removals(HERE / "wpt/unstable.txt")
    sections = {"regressed": {}, "intermittent": {}, "unstable": {}, "improved": {}, "other": {}}
    allowed, flaky, pixels = defaultdict(list), 0, []
    with (out / "differences.jsonl").open("w") as details:
        for entry in retried:
            test, found = entry["test"], entry["found"]
            crashes += entry["crashes"]
            flaky += bool(found["flaky"] and not found["changed"] and not found["intermittent"])
            if found["pixels"] and not found["changed"]:
                pixels.append((test, entry["key"]))
            for kind in ("changed", "intermittent"):
                for name, change in found[kind].items():
                    reason = removals.reason(test, name, change)
                    if reason:
                        section = "removed"
                        allowed[reason].append((test, name))
                    elif reason := unstable.reason(test, name, change):
                        section = "unstable"
                    elif kind == "intermittent":
                        section = kind
                    elif worse(change):
                        section = "regressed"
                    else:
                        section = "improved" if set(change["new"]) <= GOOD else "other"
                    if section != "removed":
                        sections[section].setdefault(test, {})[name] = change
                    details.write(json.dumps({"test": test, "subtest": name, "section": section,
                                              "reason": reason, "images": entry["key"],
                                              **change}) + "\n")

    groups = defaultdict(list)
    for crash in crashes:
        groups[crash_signature(crash["report"])].append(crash)
    ours = {s: c for s, c in groups.items() if any(x["build"] == "new" for x in c)}
    # A stack has different offsets in each build, so compare by test instead.
    old_tests = {c["test"] for c in crashes if c["build"] == "old"}

    lines = [f"# WPT {meta['identity']['revision']}", ""]
    for build in BUILDS:
        name, checksum = list(meta["identity"]["builds"][build].items())[-1]
        lines.append(f"{build}: {meta['binaries'][build]} ({name} {checksum[:12]})")
    lines += ["", f"{sum(c['tests'] for c in first)} of {meta['tests']} tests run on both builds. "
              f"{meta['stale']} manifest entries have no file.",
              f"Batches not run: {len(meta['chunks']) - len(first)}. "
              f"Differences not retried yet: {unconfirmed}.", ""]
    for build in BUILDS:
        lines.append(f"{build}: " + ", ".join(f"{k} {n}" for k, n in sorted(counts[build].items())))
    lines += ["", f"## Crashes in the new build: {len(ours)} kinds", ""]
    crash_dir = out / "crashes"
    crash_dir.mkdir(exist_ok=True)
    for old_file in crash_dir.glob("*.txt"):
        old_file.unlink()
    for index, (signature, found) in enumerate(
            sorted(groups.items(), key=lambda item: (item[0] not in ours, -len(item[1])))):
        example = found[0]
        text = example["report"]
        if example["build"] in symbols:
            text = symbolize(text, symbols[example["build"]], tool)
        seen = Counter((c["test"], c["build"]) for c in found)
        file = crash_dir / f"{index:03}-{example['build']}.txt"
        file.write_text("\n".join(f"{t} ({b}) {n}x" for (t, b), n in seen.most_common()) +
                        "\n\n" + text + "\n")
        if signature in ours:
            tests = sorted({c["test"] for c in found if c["build"] == "new"})
            also = sum(t in old_tests for t in tests)
            lines.append(f"- {signature[:150]}\n    {len(tests)} tests, {also} of them also crash "
                         f"in the old build. {tests[0]}  -> crashes/{file.name}")
    lines.append(f"\nOld build only: {len(groups) - len(ours)} kinds, also in crashes/.")

    checks = {b: {} for b in BUILDS}
    for chunk in first:
        for build, found in chunk["checks"].items():
            checks[build] = {**found, **checks[build]}
    lines += ["", f"## Failed checks that do not crash, new build: {len(checks['new'])}", ""]
    lines += [f"- {check}  {test}" + ("  (old build too)" if check in checks["old"] else "")
              for check, test in sorted(checks["new"].items())]

    titles = {"regressed": "Worse in every run", "intermittent": "Fails sometimes, never before",
              "unstable": "Known to depend on chance (wpt/unstable.txt)",
              "other": "Different, neither side passes", "improved": "Better in every run"}
    for section, title in titles.items():
        tests = sections[section]
        lines += ["", f"## {title}: {len(tests)} tests, "
                  f"{sum(map(len, tests.values()))} results", ""]
        for test, changes in sorted(tests.items()):
            lines.append(f"- {test}")
            lines += [describe(name, change) for name, change in list(changes.items())[:6]]
            if len(changes) > 6:
                lines.append(f"    and {len(changes) - 6} more")
    lines += ["", f"## Removed on purpose: {sum(map(len, allowed.values()))} results", ""]
    for reason, results in sorted(allowed.items()):
        lines.append(f"- {reason}: {len(results)} results in {len({t for t, _ in results})} tests")
    lines += ["", f"## Same verdict, different pixels: {len(pixels)} of the reference tests retried",
              "", *(f"- {test}  -> images/{key}-*.png" for test, key in pixels[:100]),
              "", f"Dropped as flaky after {RETRIES} retries: {flaky} tests.", ""]
    (out / "report.md").write_text("\n".join(lines))
    print("\n".join(lines[:14]))
    print(f"\nregressed {len(sections['regressed'])}, intermittent {len(sections['intermittent'])}, "
          f"crash kinds {len(ours)} -> {out / 'report.md'}")
    crashed = any(x["build"] == "new" and x["test"] not in old_tests for x in crashes)
    return 1 if crashed or sections["regressed"] or sections["intermittent"] else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    command = commands.add_parser("fetch")
    command.add_argument("wpt", type=Path)
    command = commands.add_parser("run")
    command.add_argument("wpt", type=Path)
    command.add_argument("out", type=Path)
    command.add_argument("--old", type=Path, required=True)
    command.add_argument("--new", type=Path, required=True)
    command.add_argument("--shards", type=int, default=150)
    command.add_argument("--per-server", type=int, default=6, help="shards per test server")
    command.add_argument("--dirs", nargs="+", help="top-level directories, in this order")
    command.add_argument("--only", nargs="+", help="test id globs, instead of directories")
    command.add_argument("--skip", nargs="+", help="test id globs to leave out")
    command.add_argument("--quick", action="store_true", help="leave out wpt/slow.txt")
    command.add_argument("--saved", type=Path, metavar="DIR",
                         help="keep the old build's results there and use them again")
    command.add_argument("--minutes", type=float, help="start no new batch after this")
    command.add_argument("--removals", type=Path, default=HERE / "wpt/expected_removals.txt")
    command = commands.add_parser("report")
    command.add_argument("out", type=Path)
    command.add_argument("--symbols", nargs="+", default=[], metavar="BUILD=FILE")
    command.add_argument("--symbolizer", default="llvm-symbolizer")
    command.add_argument("--removals", type=Path, default=HERE / "wpt/expected_removals.txt")
    options = parser.parse_args()
    if options.command == "fetch":
        return fetch(options.wpt.resolve())
    if options.command == "run":
        return run(options)
    return report(options.out.resolve(), Removals(options.removals),
                  dict(item.split("=", 1) for item in options.symbols), options.symbolizer)


if __name__ == "__main__":
    sys.exit(main())
