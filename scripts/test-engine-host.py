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
import sqlite3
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
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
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
        until(lambda: url + "destination" in ipc("tabs"))
        until(lambda: "destination" in ipc("js", tab, "document.title"))

    def check_databases(tab, value):
        # This async probe deliberately uses the same origin, database and
        # cache keys in both profiles. Check the old values before overwriting.
        script = """(() => {
          window.hostStorage = "pending";
          const request = indexedDB.open("host", 1);
          request.onupgradeneeded = () => request.result.createObjectStore("records");
          request.onerror = () => window.hostStorage = String(request.error);
          request.onsuccess = async () => {
            const db = request.result;
            try {
              const cache = await caches.open("host");
              const response = await cache.match("/saved");
              const cached = response ? await response.text() : "-";
              const previous = await new Promise((resolve, reject) => {
                const tx = db.transaction("records", "readwrite");
                const records = tx.objectStore("records");
                const prior = records.get("key");
                records.put(VALUE, "key");
                tx.oncomplete = () => resolve(prior.result || "-");
                tx.onabort = () => reject(tx.error);
              });
              await cache.put("/saved", new Response(VALUE));
              window.hostStorage = previous + "/" + cached;
            } catch (e) {
              window.hostStorage = String(e);
            } finally {
              db.close();
            }
          };
          return "started";
        })()""".replace("VALUE", json.dumps(value))
        ipc("js", tab, script)
        before = value if restart else "-"

        def complete():
            result = json.loads(ipc("js", tab, "window.hostStorage"))["result"]
            if result == "pending":
                return False
            if result != f"{before}/{before}":
                raise AssertionError(f"IndexedDB or cache crossed contexts: {value} got {result}")
            return True

        until(complete)

    def check_context(name, value):
        if name:
            response = ipc("open-focus-context-tab", name, url + value)
        else:
            response = ipc("open-focus-tab", url + value)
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
        check_databases(tab, value)

    try:
        until(lambda: Path(env["VIMBROWSER_IPC"]).is_socket() and ipc("status"))
        check_context(None, "primary")
        check_context("host-test", "isolated")
        if not restart:
            check_links()
        else:
            for name in ("linked", "dormant", "invalid", "file"):
                attempt = subprocess.run(
                    ["./vimbrowser-ipc", "open-focus-context-tab", name, url + name],
                    cwd=release, env=env, capture_output=True, text=True, timeout=8)
                response = attempt.stdout + attempt.stderr
                if "ERR" not in response or "context" not in response:
                    raise AssertionError(f"{name} was not explicitly rejected: {response}")
                if url + name in ipc("tabs"):
                    raise AssertionError(f"opened invalid context {name}")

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


def check_history(cache, url):
    for profile, wanted, other in (("Default", "primary", "isolated"),
                                   ("contexts-host-test", "isolated", "primary")):
        if (cache / profile / "Top Sites").exists():
            raise AssertionError(f"unexpected Chrome ranking cache in {profile}")
        history = (cache / profile / "History").resolve(strict=True)
        with sqlite3.connect(history.as_uri() + "?mode=ro", uri=True) as db:
            visits = {row[0] for row in db.execute("SELECT url FROM urls")}
        if url + wanted not in visits or url + other in visits:
            raise AssertionError(f"unexpected visits in {profile}: {visits}")


def check_refusal(release, root, env, url):
    process = subprocess.Popen(
        ["./vimbrowser", "--disable-gpu", f"--profile-dir={root}", url],
        cwd=release, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        text=True, start_new_session=True)
    try:
        output, _ = process.communicate(timeout=15)
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
    if process.returncode <= 0 or "CefInitialize failed" not in output:
        raise AssertionError(f"expected clean refusal, got {process.returncode}: {output[-2500:]}")


def check_recovery(release, root, env, url):
    cache = (root / "cef").resolve(strict=True)
    state = cache / "Local State"
    primary = cache / "Default"
    target = root.parent / "link-target"
    link = cache / "contexts-linked"
    sentinels = []
    for directory in (root, cache, primary, cache / "contexts-host-test",
                      cache / "contexts-dormant", cache / "contexts-invalid",
                      cache / "unused", cache / "Snapshots.CHROME_DELETE",
                      cache.parent / (cache.name + ".CHROME_DELETE"), target):
        directory.mkdir(exist_ok=True)
        sentinel = directory / "must-survive"
        sentinel.write_text(directory.name)
        sentinels.append(sentinel)
    link.symlink_to(target, target_is_directory=True)
    # Startup must leave existing files alone, including a dangling README.
    (cache / "contexts-host-test" / "README").symlink_to(target / "README")
    media = primary / "Media History"
    media.write_bytes(b"preserve old records")
    invalid_file = cache / "contexts-file"
    invalid_file.write_bytes(b"not a directory")

    def intact():
        for sentinel in sentinels:
            if sentinel.read_text() != sentinel.parent.name:
                raise AssertionError(f"profile data was changed: {sentinel}")
        if not link.is_symlink() or set(target.iterdir()) != {target / "must-survive"}:
            raise AssertionError("a linked context was opened or deleted")
        if (media.read_bytes() != b"preserve old records" or
                invalid_file.read_bytes() != b"not a directory"):
            raise AssertionError("startup changed existing data")
        if (cache / "Decoy").exists():
            raise AssertionError("Chrome auto-loaded a stale window profile")

    # None of Chrome's saved profile selections or deletion queues are
    # authoritative for a CEF context, including the pre-migration format.
    data = json.loads(state.read_text())
    data["profile"].update(last_used="Decoy", last_active_profiles=["Decoy"])
    data["profile"]["info_cache"].update({
        "contexts-dormant": {"is_ephemeral": True},
        "contexts-invalid": {"is_ephemeral": "unknown"},
        "../link-target": {"is_ephemeral": True},
    })
    data["profiles"] = {
        "profiles_deleted": [str(primary), str(cache / "contexts-host-test")],
        "profile_basenames_deleted": [
            "Default", "contexts-host-test", "contexts-dormant", "contexts-linked",
            "unused", ".", "../link-target", str(root), str(cache), None, 12],
    }
    state.write_text(json.dumps(data))
    exercise(release, root, env, url, restart=True)
    intact()
    check_history(cache, url)

    # Even an explicitly ephemeral or malformed primary must survive.
    valid_state = state.read_text()
    for ephemeral in (True, "unknown"):
        data = json.loads(valid_state)
        data["profile"]["info_cache"]["Default"]["is_ephemeral"] = ephemeral
        state.write_text(json.dumps(data))
        check_refusal(release, root, env, url)
        intact()
    state.write_text(valid_state)

    saved = cache / "saved-primary"
    primary.rename(saved)
    primary.symlink_to(target, target_is_directory=True)
    try:
        check_refusal(release, root, env, url)
        if not primary.is_symlink():
            raise AssertionError("primary symlink was altered")
    finally:
        primary.unlink()
        saved.rename(primary)
    intact()
    check_history(cache, url)


def main():
    release = Path(sys.argv[1] if len(sys.argv) > 1 else "build-source").resolve() / "Release"
    with tempfile.TemporaryDirectory(prefix="vbhost-", dir="/tmp") as tmp, \
            http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        root = Path(tmp) / "profile"
        root.mkdir()
        relocated = Path(tmp) / "relocated"
        relocated.mkdir()
        (root / "cef").symlink_to(relocated, target_is_directory=True)
        env = dict(os.environ, VIMBROWSER_PROFILE_DIR=str(root),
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
            check_history(relocated, url)
            check_recovery(release, root, env, url)
        finally:
            server.shutdown()
            if xvfb:
                xvfb.terminate()
                xvfb.wait()
    print("PASS cookies, localStorage, IndexedDB, CacheStorage, history, link hover/click,"
          " relaunch, shutdown, stale deletion lists, invalid profiles and symlinks")


if __name__ == "__main__":
    main()
