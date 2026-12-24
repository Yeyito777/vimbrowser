#!/usr/bin/env python3
"""Run with python3 scripts/test-engine-host.py [build-source].

Linux requires Xvfb. The browser, IPC endpoint, HTTP origin and profiles
are private to the test. Pass a build directory containing Release/.
Use --devtools-contexts with websocket-client installed to check temporary
off-the-record contexts through a loopback debugging endpoint.

For a non-destructive comparison across builds, use --contexts 8 instead
of the recovery suite. Each run opens two background tabs per named profile
and reports JSON for fresh and reopened profiles. Times are wall-clock,
including IPC. Linux memory is for the browser process alone. PSS growth
measures the change from a loaded control tab to the full context wave.
"""
import argparse
import base64
from http.cookies import SimpleCookie
import http.server
import json
import os
from pathlib import Path
import signal
import socket
import sqlite3
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request


class Page(http.server.BaseHTTPRequestHandler):
    prefetched = threading.Event()

    def do_GET(self):
        if self.path == "/destination" and "prefetch" in self.headers.get("Sec-Purpose", ""):
            self.prefetched.set()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        if self.path == "/clear":
            self.send_header("Clear-Site-Data", '"cookies", "storage"')
        self.end_headers()
        if self.path == "/account-setting":
            self.wfile.write(b"<title>account-blocked</title>"
                             b"<script>document.title = 'account-allowed'</script>")
        elif self.path == "/links":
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
        elif self.path == "/clear":
            self.wfile.write(b"<title>host-cleared</title>")
        elif self.path.startswith("/contexts/"):
            # Echo only the token assigned by this test. The browser must send
            # it with the first network request, before any JavaScript runs.
            cookies = SimpleCookie(self.headers.get("Cookie", ""))
            token = cookies["wave"].value if "wave" in cookies else "-"
            self.wfile.write(f"<title>host-wave-{token}</title>".encode())
        elif self.path == "/destination":
            self.wfile.write(b"<title>destination</title>")
        else:
            self.wfile.write(b"<title>host-storage-test</title>")

    def log_message(self, *args):
        pass


def browser_pss(pid):
    if not sys.platform.startswith("linux"):
        return {}
    rollup = Path(f"/proc/{pid}/smaps_rollup")
    if not rollup.is_file():
        return {}
    result = {}
    for line in rollup.read_text().splitlines():
        if line.startswith(("Pss:", "Pss_Anon:")):
            field, amount, _ = line.split()
            result[field[:-1]] = int(amount)
    return result


def context_wave(ipc, until, url, count, restart, pid):
    """Queue two loads per identity without waiting for the profile between them."""
    primary = str(json.loads(ipc("open-focus-tab", url + "control"))["active_tabid"])
    until(lambda: "host-storage-test" in ipc("js", primary, "document.title"))
    phase = "reopen" if restart else "fresh"
    pairs = {}
    baseline = browser_pss(pid)
    started = time.monotonic()
    for i in range(count):
        name = f"wave-{i}"
        pair = []
        for side in ("writer", "reader"):
            address = f"{url}contexts/{phase}/{name}/{side}"
            tab = json.loads(ipc("open-background-context-tab-brief", name, address))["tab"]
            if tab["context"] != name:
                raise AssertionError(f"incorrect context for {address}: {tab}")
            pair.append(tab["id"])
        pairs[name] = pair
    ids = {item for pair in pairs.values() for item in pair}
    if len(ids) != 2 * count:
        raise AssertionError(f"duplicate tab ids: {pairs}")

    def loaded():
        tabs = {tab["id"]: tab for tab in json.loads(ipc("tabs"))["tabs"]}
        for name, pair in pairs.items():
            expected = "host-wave-" + (name if restart else "-")
            for tab in pair:
                title = tabs[tab]["title"]
                if not title.startswith("host-wave-"):
                    return False
                if title != expected:
                    raise AssertionError(f"{name}: expected {expected}, received {title}")
        return True

    until(loaded, interval=0.02)
    elapsed_ms = round(1000 * (time.monotonic() - started))
    measurements = dict(phase=phase, contexts=count, tabs=len(ids),
                        background_load_ms=elapsed_ms)
    if sys.platform.startswith("linux"):
        for field, value in browser_pss(pid).items():
            measurements[f"browser_{field}_KiB"] = value
            measurements[f"growth_{field}_KiB"] = value - baseline[field]
        for line in Path(f"/proc/{pid}/status").read_text().splitlines():
            if line.startswith(("VmRSS:", "RssAnon:")):
                field, amount, _ = line.split()
                measurements["browser_" + field[:-1] + "_KiB"] = int(amount)

    def state(tab):
        source = "[(localStorage.getItem('wave') || '-'), document.cookie].join('/')"
        return json.loads(ipc("js", str(tab), source))["result"]

    # Do all writes before inspecting peers. A shared profile would overwrite
    # another context's record even when both initially appeared empty.
    for name, (writer, _) in pairs.items():
        old = state(writer)
        expected = f"{name}/wave={name}" if restart else "-/"
        if old != expected:
            raise AssertionError(f"{name}: expected {expected}, got {old}")
        ipc("js", str(writer), f"localStorage.setItem('wave', '{name}');"
            f"document.cookie='wave={name}; Max-Age=3600; Path=/'")
    for name, (_, reader) in pairs.items():
        until(lambda: state(reader) == f"{name}/wave={name}")
    if state(primary) != "-/":
        raise AssertionError("named data escaped to the primary context")
    return measurements


def check_search_provider(cache, url, seed=False):
    # Linux accepts preexisting local providers in Preferences. macOS protects
    # the selection with the platform's preference integrity mechanism.
    if not sys.platform.startswith("linux"):
        return
    for index, name in enumerate(("Default", "contexts-host-test"), 1):
        path = cache / name / "Preferences"
        data = json.loads(path.read_text())
        guid = f"bbaa4444-3b28-46cc-a9a8-1880f89bfe0{index}"
        provider = {"keyword": f"host{index}", "short_name": name,
                    "synced_guid": guid, "safe_for_autoreplace": False,
                    "url": url + f"search{index}?q={{searchTerms}}",
                    "suggestions_url": url + "suggest?q={searchTerms}"}
        legacy = {"cachedresults": name, "cachedresults_with_url": {url: name}}
        if seed:
            data.setdefault("default_search_provider_data", {}).update(
                template_url_data=provider, mirrored_template_url_data=provider)
            data.setdefault("default_search_provider", {})["guid"] = guid
            data["zerosuggest"] = legacy
            path.write_text(json.dumps(data))
            continue
        current = data.get("default_search_provider_data", {}).get("template_url_data", {})
        if (data.get("default_search_provider", {}).get("guid") != guid or
                any(current.get(k) != v for k, v in provider.items())):
            raise AssertionError(f"changed local search provider in {name}")
        # Only the named context cleared the matching suggestion origin.
        cached = data.get("zerosuggest", {})
        expected = legacy if name == "Default" else {}
        if any(cached.get(k) != expected.get(k) for k in legacy):
            raise AssertionError(f"wrong suggestion cache after clearing in {name}: {cached}")


def check_legacy_preferences(cache, url, seed=False):
    # Existing account values can be read even before the old sync engine
    # started. Preserve both layers and never copy either to another profile.
    for profile in ("Default", "contexts-host-test"):
        pref = cache / profile / "Preferences"
        data = json.loads(pref.read_text())
        local = profile == "Default"
        expected_account = not local
        key = "enable_do_not_track"
        selected = ["preferences", "legacy-unknown", 12]
        if not local:
            selected.append("typedUrls")
        origin = url.replace("127.0.0.1", "localhost").rstrip("/")
        script_rule = {origin + ",*": {"setting": 2}}
        legacy = {"transport_data_per_account": {"untouched": profile},
                  "migrate_reading_list_from_local_to_account": True}
        if seed:
            data.setdefault("sync", {}).update(legacy)
            data[key] = local
            account = data.setdefault("account_values", {})
            account[key] = expected_account
            account["host_sentinel"] = profile
            data.setdefault("dual_layer_user_pref_store", {})["user_selected_sync_types"] = selected
            content = account.setdefault("profile", {}).setdefault("content_settings", {})
            content.setdefault("exceptions", {})["javascript"] = script_rule
            pref.write_text(json.dumps(data))
        elif (data.get("dual_layer_user_pref_store", {}).get("user_selected_sync_types") != selected or
              data.get("account_values", {}).get("profile", {}).get("content_settings", {})
                  .get("exceptions", {}).get("javascript") != script_rule or
              any(data.get("sync", {}).get(k) != v for k, v in legacy.items()) or
              data.get(key) is not local or
              data.get("account_values", {}).get(key) is not expected_account or
              data.get("account_values", {}).get("host_sentinel") != profile):
            raise AssertionError(f"changed local or account preferences in {profile}")


def check_devtools_contexts(port, url, until):
    import websocket

    endpoint = None

    def ready():
        nonlocal endpoint
        try:
            with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/version",
                                        timeout=2) as response:
                endpoint = json.load(response)["webSocketDebuggerUrl"]
            return True
        except OSError:
            return False

    until(ready)
    ws = websocket.create_connection(endpoint, suppress_origin=True, timeout=8)
    sequence = 0

    def call(method, **params):
        nonlocal sequence
        sequence += 1
        ws.send(json.dumps(dict(id=sequence, method=method, params=params)))
        while True:
            response = json.loads(ws.recv())
            if response.get("id") == sequence:
                if "error" in response:
                    raise AssertionError(f"{method}: {response['error']}")
                return response["result"]

    def values(**params):
        return [c["value"] for c in call("Storage.getCookies", **params)["cookies"]
                if c["name"] == "temporary"]

    try:
        ids = [call("Target.createBrowserContext", disposeOnDetach=True)["browserContextId"]
               for _ in range(2)]
        if ids[0] == ids[1]:
            raise AssertionError("DevTools reused an off-the-record context")
        for index, identity in enumerate(ids):
            call("Storage.setCookies", browserContextId=identity,
                 cookies=[dict(name="temporary", value=str(index), url=url)])
        for index, identity in enumerate(ids):
            if values(browserContextId=identity) != [str(index)] or values():
                raise AssertionError("off-the-record cookie isolation failed")
            call("Target.disposeBrowserContext", browserContextId=identity)
        if set(ids).intersection(call("Target.getBrowserContexts")["browserContextIds"]):
            raise AssertionError("disposed DevTools contexts remained registered")
        fresh = call("Target.createBrowserContext", disposeOnDetach=True)["browserContextId"]
        if values(browserContextId=fresh):
            raise AssertionError("new DevTools context inherited old cookies")
        call("Target.disposeBrowserContext", browserContextId=fresh)
    finally:
        ws.close()


def exercise(release, root, env, url, restart, contexts=0, clear_history=False,
             devtools_contexts=False, probe=None, extra_args=()):
    log = root / "browser.log"
    args = ["./vimbrowser", "--disable-gpu", f"--profile-dir={root}", *extra_args, url]
    if devtools_contexts:
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            port = listener.getsockname()[1]
        args.insert(-1, f"--remote-debugging-port={port}")
    started = time.monotonic()
    with log.open("w") as stdout:
        process = subprocess.Popen(args, env=env, cwd=release, stdout=stdout,
                                   stderr=subprocess.STDOUT, start_new_session=True)

    def ipc(*command):
        # Pre-upgrade clients send raw JS verbatim. A newline can end the
        # request before the legacy server has received the whole script.
        if command[0] == "js" and "\n" in command[2]:
            command = ("js-base64", command[1], base64.b64encode(command[2].encode()).decode())
        return subprocess.check_output(
            ["./vimbrowser-ipc", *command], cwd=release, env=env,
            timeout=8, text=True, stderr=subprocess.PIPE)

    def until(condition, interval=0.1):
        deadline = time.monotonic() + 35
        while process.poll() is None and time.monotonic() < deadline:
            try:
                if condition():
                    return
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
                pass
            time.sleep(interval)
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
        if restart:
            result = json.loads(ipc("js", tab, "navigator.doNotTrack || '-'"))["result"]
            if result != ("1" if name else "-"):
                raise AssertionError(f"{value} did not honor its own account prefs: {result}")

            # Only the named context opted into history-sensitive settings.
            # Use a different host so the control page retains JavaScript.
            address = url.replace("127.0.0.1", "localhost") + "account-setting"
            cmd = ("open-focus-context-tab", name) if name else ("open-focus-tab",)
            probe = json.loads(ipc(*cmd, address))["active_tabid"]

            def settled():
                for item in json.loads(ipc("tabs"))["tabs"]:
                    if item["id"] == probe and not item["loading"] and item["title"].startswith("account-"):
                        expected = "account-blocked" if name else "account-allowed"
                        if item["title"] != expected:
                            raise AssertionError(f"{value} history opt-in failed: {item}")
                        return True
                return False

            until(settled)
        return tab

    def check_clear_site_data(primary):
        # Navigate in the named context with real HTTP clearing semantics.
        # Both profiles have account_values overrides for the same preference.
        opened = ipc("open-focus-context-tab", "host-test", url + "clear")
        named = str(json.loads(opened)["active_tabid"])
        until(lambda: "host-cleared" in ipc("js", named, "document.title"))
        for tab, expected in ((named, "-/-/false/false/1"),
                              (primary, "primary/host=primary/true/true/-")):
            ipc("js", tab, """(() => {
              window.hostCleared = 'pending';
              Promise.all([indexedDB.databases(), caches.keys()]).then(([dbs, keys]) => {
                window.hostCleared = [localStorage.getItem('host') || '-',
                  document.cookie || '-', dbs.some(db => db.name === 'host'),
                  keys.includes('host'), navigator.doNotTrack || '-'].join('/');
              }).catch(error => window.hostCleared = String(error));
              return 'started';
            })()""")
            until(lambda: 'pending' not in ipc("js", tab, "window.hostCleared"))
            result = json.loads(ipc("js", tab, "window.hostCleared"))["result"]
            if result != expected:
                raise AssertionError(f"Clear-Site-Data expected {expected}, got {result}")

    try:
        until(lambda: Path(env["VIMBROWSER_IPC"]).is_socket() and ipc("status"),
              interval=0.01 if contexts else 0.1)
        if contexts:
            ready_ms = round(1000 * (time.monotonic() - started))
            measurements = context_wave(ipc, until, url, contexts, restart, process.pid)
            measurements["ipc_ready_ms"] = ready_ms
        elif probe:
            probe(ipc, until, url)
        elif clear_history:
            for cmd in (("open-focus-tab",), ("open-focus-context-tab", "host-test")):
                tab = str(json.loads(ipc(*cmd, url + "policy"))["active_tabid"])
                until(lambda: "host-storage-test" in ipc("js", tab, "document.title"))
        else:
            primary = check_context(None, "primary")
            check_context("host-test", "isolated")
            if not restart:
                if devtools_contexts:
                    check_devtools_contexts(port, url, until)
                check_links()
            else:
                check_clear_site_data(primary)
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
        stopping = time.monotonic()
        for key in ("escape", ":", "q", "enter"):
            ipc("key", key)
        if process.wait(timeout=25):
            raise AssertionError("unclean browser exit")
        if contexts:
            measurements["shutdown_ms"] = round(1000 * (time.monotonic() - stopping))
            print(json.dumps(measurements, sort_keys=True), flush=True)
    except BaseException as error:
        if isinstance(error, subprocess.CalledProcessError):
            print(f"IPC failure in {release}: {error.stderr or error.stdout}", file=sys.stderr)
        print(log.read_text(errors="replace")[-3000:], file=sys.stderr)
        raise
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()


def retired_profile_files(cache):
    # Older builds created both files. A fresh profile should have neither,
    # and opening an older profile must leave the existing files alone.
    return {path: path.read_bytes()
            for name in ("Default", "contexts-host-test")
            for path in (cache / name / "Top Sites", cache / name / "README")
            if path.is_file()}


def check_history(cache, url, retired):
    if retired_profile_files(cache) != retired:
        raise AssertionError("startup changed an obsolete profile file")
    for profile, wanted, other in (("Default", "primary", "isolated"),
                                   ("contexts-host-test", "isolated", "primary")):
        history = (cache / profile / "History").resolve(strict=True)
        with sqlite3.connect(history.as_uri() + "?mode=ro", uri=True) as db:
            visits = {row[0] for row in db.execute("SELECT url FROM urls")}
        if url + wanted not in visits or url + other in visits:
            raise AssertionError(f"unexpected visits in {profile}: {visits}")


def check_bookmarks(cache, url, seed=False):
    # Seed one legacy local bookmark per profile, never an account record.
    for index, (profile, page) in enumerate((("Default", "primary"),
                                             ("contexts-host-test", "isolated")), 1):
        path = cache / profile / "Bookmarks"
        bookmark = {"id": "4", "type": "url", "name": f"Saved • {page}",
                    "guid": f"941faf37-cae2-4ad6-9629-fd2841e903b{index}",
                    "url": url + page}
        if seed:
            roots = {}
            for node_id, (key, guid) in enumerate((
                    ("bookmark_bar", "0bc5d13f-2cba-5d74-951f-3f233fe6c908"),
                    ("other", "82b081ec-3dd3-529c-8475-ab6c344590dd"),
                    ("synced", "4cf2e351-0e85-532b-bb37-df045d8f8d0f")), 1):
                roots[key] = dict(id=str(node_id), guid=guid, type="folder",
                                  name=key, children=[bookmark] if node_id == 1 else [])
            path.write_text(json.dumps(dict(version=1, roots=roots)))
        else:
            entries = json.loads(path.read_text())["roots"]["bookmark_bar"]["children"]
            if len(entries) != 1 or any(entries[0].get(k) != v for k, v in bookmark.items()):
                raise AssertionError(f"bookmark changed or leaked into {profile}")


def check_history_cleanup(release, root, env, url):
    # Simulate a pair of older profiles with pending visit metadata. Set
    # the effective exit list only for the named one, leaving Default alone.
    cache = (root / "cef").resolve(strict=True)
    profiles = ("Default", "contexts-host-test")
    check_bookmarks(cache, url, seed=True)
    saved = {}
    for name in profiles:
        with sqlite3.connect(cache / name / "History") as db:
            db.execute("CREATE TABLE IF NOT EXISTS history_sync_metadata "
                       "(storage_key INTEGER PRIMARY KEY NOT NULL, value BLOB)")
            visit, = db.execute("SELECT visit_time FROM visits LIMIT 1").fetchone()
            db.execute("INSERT INTO history_sync_metadata VALUES (?, ?)", (visit, b""))
            saved[name] = visit

    pref = cache / profiles[1] / "Preferences"
    data = json.loads(pref.read_text())
    cleanup = data.setdefault("browser", {}).setdefault("clear_data", {})
    cleanup["clear_on_exit"] = ["browsing_history"]
    pref.write_text(json.dumps(data))
    exercise(release, root, env, url, restart=True, clear_history=True)
    check_legacy_preferences(cache, url)
    check_search_provider(cache, url)
    check_bookmarks(cache, url)

    for name in profiles:
        with sqlite3.connect((cache / name / "History").as_uri() + "?mode=ro", uri=True) as db:
            visits = {row[0] for row in db.execute("SELECT visit_time FROM visits")}
            pending = list(db.execute("SELECT storage_key, value FROM history_sync_metadata"))
            if name == "Default":
                if saved[name] not in visits or pending != [(saved[name], b"")]:
                    raise AssertionError("named exit policy changed Default history")
            elif visits or pending:
                raise AssertionError("exit policy left named visits or pending metadata")
            else:
                # DeleteAllHistory keeps bookmarked URL rows, with no visit
                # counters. This proves the backend loaded this profile's model.
                kept = list(db.execute("SELECT url, visit_count, typed_count, last_visit_time "
                                       "FROM urls WHERE url IN (?, ?, ?)",
                                       (url + "primary", url + "isolated", url + "policy")))
                if kept != [(url + "isolated", 0, 0, 0)]:
                    raise AssertionError(f"wrong bookmarked history after clearing: {kept}")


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


def check_recovery(release, root, env, url, retired):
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
    readme = cache / "contexts-host-test" / "README"
    if not readme.exists():
        readme.symlink_to(target / "README")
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
        if readme not in retired and not readme.is_symlink():
            raise AssertionError("startup replaced the dangling README")
        if (media.read_bytes() != b"preserve old records" or
                invalid_file.read_bytes() != b"not a directory"):
            raise AssertionError("startup changed existing data")
        if (cache / "Decoy").exists():
            raise AssertionError("Chrome auto-loaded a stale window profile")

    # None of Chrome's saved profile selections or deletion queues are
    # authoritative for a CEF context, including the pre-migration format.
    data = json.loads(state.read_text())
    profile = data.setdefault("profile", {})
    profile.update(last_used="Decoy", last_active_profiles=["Decoy"])
    profile.setdefault("info_cache", {}).update({
        "contexts-dormant": {"is_ephemeral": True},
        "contexts-invalid": {"is_ephemeral": "unknown"},
        "../link-target": {"is_ephemeral": True},
    })
    # Duplicate and non-string metadata must never turn into disk paths.
    profile["profiles_order"] = ["Default", "Default", None, "../link-target"]
    profile["profile_counts_reported"] = "1"
    data["profiles"] = {
        "profiles_deleted": [str(primary), str(cache / "contexts-host-test")],
        "profile_basenames_deleted": [
            "Default", "contexts-host-test", "contexts-dormant", "contexts-linked",
            "unused", ".", "../link-target", str(root), str(cache), None, 12],
    }
    state.write_text(json.dumps(data))
    check_legacy_preferences(cache, url, seed=True)
    check_search_provider(cache, url, seed=True)
    exercise(release, root, env, url, restart=True)
    check_legacy_preferences(cache, url)
    check_search_provider(cache, url)
    intact()
    check_history(cache, url, retired)

    # Even an explicitly ephemeral or malformed primary must survive.
    valid_state = state.read_text()
    attributes = json.loads(valid_state)["profile"]
    # This engine keeps no list of profiles, so Chrome's stays as it was found.
    if attributes["profiles_order"] != profile["profiles_order"]:
        raise AssertionError(f"startup rewrote the profile order: {attributes['profiles_order']}")
    if attributes.get("profile_counts_reported") != "1":
        raise AssertionError("profile census rewrote legacy metadata")
    for ephemeral in (True, "unknown"):
        data = json.loads(valid_state)
        data["profile"]["info_cache"].setdefault("Default", {})["is_ephemeral"] = ephemeral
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
    check_history(cache, url, retired)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", nargs="?", type=Path, default=Path("build-source"))
    parser.add_argument("--contexts", type=int, help="measure 1–32 named profiles instead")
    parser.add_argument("--upgrade-from", type=Path,
                        help="use this older Release directory for the first launch")
    parser.add_argument("--devtools-contexts", action="store_true",
                        help="also check off-the-record CDP cookie isolation")
    args = parser.parse_args()
    if args.contexts and args.devtools_contexts:
        parser.error("--contexts and --devtools-contexts run separate suites")
    if args.contexts is not None and not 1 <= args.contexts <= 32:
        parser.error("--contexts requires a value between 1 and 32")
    release = args.build.resolve() / "Release"
    first = args.upgrade_from.resolve(strict=True) if args.upgrade_from else release
    with tempfile.TemporaryDirectory(prefix="vbhost-", dir="/tmp") as tmp, \
            http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        root = Path(tmp) / "profile"
        root.mkdir()
        relocated = Path(tmp) / "relocated"
        if not args.contexts:
            relocated.mkdir()
            (root / "cef").symlink_to(relocated, target_is_directory=True)
        env = dict(os.environ, VIMBROWSER_PROFILE_DIR=str(root),
                   VIMBROWSER_IPC=str(root / "ipc.sock"),
                   VIMBROWSER_STATE_PATH=str(root / "state"), VIMBROWSER_DWM_SAVE_ARGV="off")
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/"
        xvfb = None
        try:
            if sys.platform.startswith("linux"):
                xvfb = subprocess.Popen(
                    ["Xvfb", "-displayfd", "1", "-screen", "0", "1280x900x24",
                     "-nolisten", "tcp"], stdout=subprocess.PIPE, text=True)
                env["DISPLAY"] = f":{int(xvfb.stdout.readline())}"
            if args.contexts:
                exercise(first, root, env, url, False, args.contexts)
                exercise(release, root, env, url, True, args.contexts)
                return
            exercise(first, root, env, url, restart=False,
                     devtools_contexts=args.devtools_contexts)
            retired = retired_profile_files(relocated) if args.upgrade_from else {}
            check_history(relocated, url, retired)
            check_recovery(release, root, env, url, retired)
            check_history_cleanup(release, root, env, url)
            if retired_profile_files(relocated) != retired:
                raise AssertionError("profile cleanup changed an obsolete profile file")
        finally:
            server.shutdown()
            if xvfb:
                xvfb.terminate()
                xvfb.wait()
    print("PASS cookies, localStorage, IndexedDB, CacheStorage, account prefs, Clear-Site-Data,"
          " history, per-context exit clearing, link hover/click, relaunch, shutdown, stale deletion lists,"
          " bookmarks, profile order, invalid profiles and symlinks" +
          (", DevTools context isolation" if args.devtools_contexts else "") +
          (", local search and suggestion cache" if sys.platform.startswith("linux") else ""))


if __name__ == "__main__":
    main()
