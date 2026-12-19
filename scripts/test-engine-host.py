#!/usr/bin/env python3
"""Run with python3 scripts/test-engine-host.py [build-source].

Linux requires Xvfb. The browser, IPC endpoint, HTTP origin and profiles
are private to the test. Pass a build directory containing Release/.
"""
import http.server
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import threading
import time


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.end_headers()
        self.wfile.write(b"<title>host-storage-test</title>")

    def log_message(self, *args):
        pass


def exercise(release, root, env, url, restart):
    log = root / "browser.log"
    args = ["./vimbrowser", "--disable-gpu", f"--profile-dir={root}", url]
    with log.open("w") as stdout:
        process = subprocess.Popen(args, env=env, cwd=release, stdout=stdout,
                                   stderr=subprocess.STDOUT, start_new_session=True)

    def ipc(*command):
        return subprocess.check_output(
            ["./vimbrowser-ipc", *command], cwd=release, env=env,
            timeout=8, text=True, stderr=subprocess.PIPE)

    def until(condition):
        deadline = time.monotonic() + 35
        while process.poll() is None and time.monotonic() < deadline:
            try:
                if condition():
                    return
            except subprocess.CalledProcessError:
                pass
            time.sleep(0.1)
        raise AssertionError(f"browser unavailable or timed out ({process.poll()})")

    def check_context(name, value):
        if name:
            response = ipc("open-focus-context-tab", name, url)
        else:
            response = ipc("open-focus-tab", url)
        tab = str(json.loads(response)["active_tabid"])
        until(lambda: "host-storage-test" in ipc("js", tab, "document.title"))
        read = ("'state=' + (localStorage.getItem('host') || '-') + '/' + "
                "(document.cookie || '-') + '!'")
        expected = f"state={value}/host={value}!"
        before = expected if restart else "state=-/-!"
        observed = ipc("js", tab, read)
        if before not in observed:
            raise AssertionError(f"{name or 'primary'} expected {before}, got {observed}")
        ipc("js", tab, f"localStorage.setItem('host','{value}');"
            f"document.cookie='host={value}; Max-Age=3600; Path=/'")
        until(lambda: expected in ipc("js", tab, read))

    try:
        until(lambda: Path(env["VIMBROWSER_IPC"]).is_socket() and ipc("status"))
        check_context(None, "primary")
        check_context("host-test", "isolated")
        # The shell must forward a second launch to the existing owner.
        subprocess.run(args[:-1] + [url + "relaunch"], cwd=release, env=env,
                       timeout=12, check=True, stdout=subprocess.DEVNULL)
        until(lambda: url + "relaunch" in ipc("tabs"))
        for key in ("escape", ":", "q", "enter"):
            ipc("key", key)
        if process.wait(timeout=25):
            raise AssertionError("unclean browser exit")
    except BaseException:
        print(log.read_text(errors="replace")[-3000:], file=sys.stderr)
        raise
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()


def main():
    release = Path(sys.argv[1] if len(sys.argv) > 1 else "build-source").resolve() / "Release"
    with tempfile.TemporaryDirectory(prefix="vbhost-", dir="/tmp") as tmp, \
            http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        root = Path(tmp)
        env = dict(os.environ, VIMBROWSER_PROFILE_DIR=tmp,
                   VIMBROWSER_IPC=str(root / "ipc.sock"))
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/"
        xvfb = None
        try:
            if sys.platform.startswith("linux"):
                xvfb = subprocess.Popen(
                    ["Xvfb", "-displayfd", "1", "-screen", "0", "1280x900x24",
                     "-nolisten", "tcp"], stdout=subprocess.PIPE, text=True)
                env["DISPLAY"] = f":{int(xvfb.stdout.readline())}"
            exercise(release, root, env, url, restart=False)
            # Chrome's remembered window profiles must never influence the
            # primary request context or create extra profiles on restart.
            state = root / "cef" / "Local State"
            data = json.loads(state.read_text())
            data["profile"].update(last_used="Decoy", last_active_profiles=["Decoy"])
            state.write_text(json.dumps(data))
            exercise(release, root, env, url, restart=True)
            if (root / "cef" / "Decoy").exists():
                raise AssertionError("Chrome auto-loaded a stale window profile")
        finally:
            server.shutdown()
            if xvfb:
                xvfb.terminate()
                xvfb.wait()
    print("PASS primary and named context isolation, persistence, relaunch, shutdown")


if __name__ == "__main__":
    main()
