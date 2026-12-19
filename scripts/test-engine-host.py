#!/usr/bin/env python3
"""Run with python3 scripts/test-engine-host.py [build-source].

Linux requires Xvfb. The browser, IPC endpoint, HTTP origin and profiles
are private to the test. Pass a build directory containing Release/.
"""
import base64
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
    prefetched = threading.Event()

    def do_GET(self):
        if self.path == "/destination" and "prefetch" in self.headers.get("Sec-Purpose", ""):
            self.prefetched.set()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.end_headers()
        if self.path == "/links":
            self.wfile.write(b"""<!doctype html><title>links</title>
                <script type="speculationrules">
                {"prefetch":[{"source":"document","where":{"href_matches":"/destination"},
                              "eagerness":"moderate"}]}
                </script>
                <a href="/destination"><span id="link"
                 style="display:block;width:160px;height:64px">Go</span></a>
                <script>
                // Exercise insertion, removal, and fragment-only anchors.
                for (let i = 0; i < 1000; i++) {
                  const a = document.createElement("a");
                  a.href = "#" + i;
                  document.body.appendChild(a);
                  a.remove();
                }
                </script>""")
        elif self.path == "/destination":
            self.wfile.write(b"<title>destination</title>")
        else:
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

    def check_links():
        tab = str(json.loads(ipc("open-focus-tab", url + "links"))["active_tabid"])

        def send(command, **payload):
            raw = json.dumps(dict(version=1, **payload)).encode()
            reply = json.loads(ipc(command, tab, base64.b64encode(raw).decode()))
            if not reply.get("ok"):
                raise AssertionError(f"{command} failed: {reply}")
            return reply

        def gesture(*steps):
            point = json.loads(ipc("js", tab, """(() => {
              const r = document.getElementById('link').getBoundingClientRect();
              return Math.round(r.x + r.width/2) + ',' + Math.round(r.y + r.height/2);
            })()"""))["result"]
            x, y = map(int, point.split(","))
            frame = json.loads(ipc("frame-tree", tab))["main_frame_id"]
            handle = send("input-region", frame_id=frame, x=x, y=y)["handle"]
            send("pointer-gesture", handle=handle, bound="element",
                 steps=[dict(type=step, x=x, y=y) for step in steps])

        until(lambda: "links" in ipc("js", tab, "document.title"))
        if Page.prefetched.is_set():
            raise AssertionError("moderate prefetch ran without link interaction")
        gesture("move")
        if not Page.prefetched.wait(8):
            raise AssertionError("trusted link hover did not trigger moderate prefetch")
        gesture("down", "up")
        until(lambda: "destination" in ipc("js", tab, "document.title"))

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
        if not restart:
            check_links()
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
    print("PASS primary and named context isolation, persistence, trusted link hover and click, relaunch, shutdown")


if __name__ == "__main__":
    main()
