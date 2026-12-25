"""Isolated shell for engine checks. Every launch has its own profile and socket.

Linux starts a private Xvfb unless the caller specifies an X server.
On macOS the window is never shown or activated.
"""

import base64
from contextlib import contextmanager, nullcontext
import json
import os
import re
from pathlib import Path
import random
import resource
import select
import signal
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request

MAC = sys.platform == "darwin"


def release_binary(release):
    name = "vimbrowser.app/Contents/MacOS/vimbrowser" if MAC else "vimbrowser"
    return Path(release) / name


def check_test_binary(binary):
    path = Path(binary).resolve(strict=True)
    if MAC:
        # Only a staged executable. Resolve symlinks and case-insensitive aliases
        # before launching anything, including an earlier build for migration.
        installed = (Path("/Applications"), Path("/System/Applications"),
                     Path.home() / "Applications")
        if any(root.exists() and any(p.samefile(root) for p in path.parents)
               for root in installed):
            raise ValueError(f"Refusing to test an installed app: {path}")
        if path.parts[-4:] != ("vimbrowser.app", "Contents", "MacOS", "vimbrowser"):
            raise ValueError(f"Expected the executable in a staged vimbrowser.app: {path}")
    return path


def until(probe, why, timeout=12):
    deadline = time.monotonic() + timeout
    while True:
        result = probe()
        if result:
            return result
        if time.monotonic() >= deadline:
            raise AssertionError(f"timed out waiting for {why}: {result!r}")
        time.sleep(0.04)


@contextmanager
def isolated_display(screen="1280x800x24"):
    if MAC:
        yield None
        return
    with tempfile.TemporaryFile() as log:
        # Xvfb allocates a free display and signals when it's accepting clients.
        read, write = os.pipe()
        with os.fdopen(read, "rb") as number, os.fdopen(write, "wb") as writer:
            server = subprocess.Popen(
                ["Xvfb", "-displayfd", str(write), "-nolisten", "tcp",
                 "-screen", "0", screen], pass_fds=(write,), stderr=log)
            try:
                writer.close()
                if not select.select([number], [], [], 10)[0]:
                    raise RuntimeError("Xvfb did not start")
                display = number.readline().strip()
                if not display.isdigit():
                    log.seek(0)
                    raise RuntimeError(log.read().decode(errors="replace"))
                yield ":" + display.decode()
            finally:
                server.terminate()
                server.wait(timeout=5)


def unused_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


@contextmanager
def reserved_port():
    """A port that no other test browser gets while this one runs. With a port
    from unused_port(), two browsers that start together can get the same one,
    and the second test then drives the first one's browser.

    A bound UDP socket is the lock. The system gives outgoing connections
    ports from 32768 (Linux) or 49152 (macOS), so they can't take ours."""
    while True:
        port = random.randrange(10000, 32000)
        with socket.socket(type=socket.SOCK_DGRAM) as lock:
            try:
                lock.bind(("127.0.0.1", port))
                with socket.socket() as probe:
                    probe.bind(("127.0.0.1", port))
            except OSError:
                continue
            yield port
            return


def crash_report(log, lines=30):
    """The browser's own fatal message and stack, which a plain tail cuts off."""
    found = log.splitlines()
    for i, line in enumerate(found):
        if re.search(r"FATAL|Check failed|NOTREACHED hit|Received signal|"
                     r"unregistered pref", line):
            return "\n".join(l[:400] for l in found[i:i + lines])
    return ""


class BrowserExited(RuntimeError):
    def __init__(self, code, command):
        super().__init__(f"browser exited ({code}) during {command}")
        self.code = code


class Browser:
    start_ms = None

    def __init__(self, profile, port, process, display):
        self.display = display
        self.profile = profile
        self.port = port
        self.process = process

    def ipc(self, *parts):
        if self.process.poll() is not None:
            raise BrowserExited(self.process.returncode, parts[0])
        try:
            with socket.socket(socket.AF_UNIX) as client:
                client.settimeout(35)
                client.connect(str(self.profile / "ipc.sock"))
                client.sendall((" ".join(map(str, parts)) + "\n").encode())
                with client.makefile("rb") as response:
                    data = response.read().decode()
        except ConnectionError:
            if self.start_ms is not None:  # Refused is normal while starting.
                self.raise_if_exiting(parts[0])
            raise
        if data.startswith("ERR "):
            raise RuntimeError(f"{parts[0]}: {data.strip()}")
        return data.strip()

    def raise_if_exiting(self, command):
        """A crash closes the connection a moment before the process is gone."""
        try:
            code = self.process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            return
        raise BrowserExited(code, command)

    def json(self, *parts):
        reply = self.ipc(*parts)
        if not reply:
            self.raise_if_exiting(parts[0])
        return json.loads(reply)

    def js(self, tab_id, code):
        result = self.json("js-base64", tab_id, base64.b64encode(code.encode()).decode())
        if not result.get("ok"):
            raise RuntimeError(f"JS failure {result}")
        return result.get("result")

    def browser_cdp(self, method, **params):
        # Connect to the browser only. Attaching the measurement tool to every
        # page would change exactly what the activity test measures.
        import websocket
        with urllib.request.urlopen(
                f"http://127.0.0.1:{self.port}/json/version", timeout=5) as r:
            address = json.load(r)["webSocketDebuggerUrl"]
        sock = websocket.create_connection(address, timeout=5, suppress_origin=True)
        try:
            sock.send(json.dumps({"id": 1, "method": method, "params": params}))
            while True:
                data = json.loads(sock.recv())
                if data.get("id") == 1:
                    if "error" in data:
                        raise RuntimeError(data)
                    return data["result"]
        finally:
            sock.close()

    def close_window(self):
        """Allow the shell to save its state and CEF to flush all contexts."""
        if MAC:
            self.process.terminate()
            assert self.process.wait(timeout=18) == 0, self.process.returncode
            return
        from Xlib import X, display, protocol
        x = display.Display(self.display)
        try:
            delete = x.intern_atom("WM_DELETE_WINDOW")
            def own_window():
                windows = [w for w in x.screen().root.query_tree().children
                           if w.get_attributes().map_state == X.IsViewable and
                           delete in (w.get_wm_protocols() or [])]
                if len(windows) == 1:
                    return windows[0]
            w = until(own_window, "single browser window on isolated Xvfb")
            event = protocol.event.ClientMessage(
                window=w, client_type=x.intern_atom("WM_PROTOCOLS"),
                data=(32, [delete, X.CurrentTime, 0, 0, 0]))
            w.send_event(event, event_mask=0)
            x.sync()
            assert self.process.wait(timeout=18) == 0, self.process.returncode
        finally:
            x.close()

    def memory(self):
        """Proportional resident memory, without double-counting shared pages.

        macOS only offers plain resident memory, reported as rss instead.
        """
        import psutil
        # Linux zygote children can inherit the parent command line, so
        # classify by Chromium's own PIDs and restrict PSS to this test tree.
        info = self.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]
        renderer_pids = {p["id"] for p in info if p["type"] == "renderer"}
        root = psutil.Process(self.process.pid)
        pss = renderers = processes = renderer_pss = 0
        for proc in [root, *root.children(recursive=True)]:
            try:
                is_renderer = proc.pid in renderer_pids
                amount = proc.memory_info().rss if MAC else proc.memory_full_info().pss
            except (psutil.NoSuchProcess, ProcessLookupError):
                continue
            pss += amount
            processes += 1
            if is_renderer:
                renderers += 1
                renderer_pss += amount
        assert renderers and renderer_pss, info
        kind = "rss" if MAC else "pss"
        return {f"{kind}_kib": pss // 1024, "processes": processes, "renderers": renderers,
                f"renderer_{kind}_kib": renderer_pss // 1024}


@contextmanager
def launch(binary, *, state="", url=None, fixture=None, switches=(),
           screen="1280x800x24", debugging=True, after_spawn=None, gpu=False,
           x11_display=None):
    binary = check_test_binary(binary)
    resource.setrlimit(resource.RLIMIT_CORE, (0, resource.getrlimit(resource.RLIMIT_CORE)[1]))
    directory = (nullcontext(fixture) if fixture is not None else
                 tempfile.TemporaryDirectory(prefix="vb-engine-", dir="/tmp" if MAC else None,
                                             ignore_cleanup_errors=MAC))
    # Some graphics checks need a specific X server selected by the caller.
    # On Mac, keep the staged window hidden in either mode.
    display_context = (nullcontext(x11_display) if x11_display and not MAC
                       else isolated_display(screen))
    port_context = reserved_port() if debugging else nullcontext()
    with directory as tmp, display_context as display, port_context as port:
        profile = Path(tmp)
        if state:
            (profile / "state").write_text(state)
        shown = {"VIMBROWSER_TEST_NO_ACTIVATE": "1"} if MAC else {"DISPLAY": display}
        env = dict(os.environ, **shown, VIMBROWSER_PROFILE_DIR=tmp,
                   VIMBROWSER_IPC=f"{tmp}/ipc.sock", VIMBROWSER_STATE_PATH=f"{tmp}/state",
                   VIMBROWSER_DWM_SAVE_ARGV="off", XDG_CONFIG_HOME=f"{tmp}/xdg")
        args = [str(binary), f"--profile-dir={tmp}", "--vimbrowser-shader=off"]
        if not gpu:
            args.append("--disable-gpu")
        if port is not None:
            args.append(f"--remote-debugging-port={port}")
        args.extend(switches)
        if url:
            args.append(url)
        with (profile / "browser.log").open("wb") as log:
            start = time.monotonic()
            proc = subprocess.Popen(args, cwd=binary.parent, env=env, start_new_session=True,
                                    stdout=log, stderr=log)
            browser = Browser(profile, port, proc, display)
            try:
                if after_spawn:
                    # The policy handoff probe must observe the initial file
                    # read before waiting for IPC, which comes up much later.
                    after_spawn()

                def ready():
                    try:
                        return browser.json("tabs")["active_tabid"]
                    except (ConnectionRefusedError, FileNotFoundError):
                        return None
                until(ready, "browser IPC", 25)
                browser.start_ms = round((time.monotonic() - start) * 1000, 2)
                yield browser
            except Exception:
                text = (profile / "browser.log").read_text(errors="replace")
                report = crash_report(text)
                if report:
                    print("--- browser crash\n" + report, file=sys.stderr)
                print("--- end of browser.log\n" + text[-2000:], file=sys.stderr)
                raise
            finally:
                # Only this fixture's private session. Never signal by name.
                try:
                    if proc.poll() is None:
                        os.killpg(proc.pid, signal.SIGTERM)
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    os.killpg(proc.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                proc.wait(timeout=5)
