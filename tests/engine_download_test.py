#!/usr/bin/env python3
"""Downloads on a private Xvfb, a throwaway profile and a loopback site.

Covers a plain save and its history row, files opened when done, the save
dialog, blocked and unconfirmed downloads, a private profile and what a restart
makes of an unanswered warning. Linux keeps no origin mark on files. Nothing is
opened for real: a recording xdg-open comes first in PATH, HOME is temporary,
there is no session bus, and the user's folders and applications are never
touched.

Each case runs in its own process and all of them run, whatever failed before.
Builds up to 78795030d4 abort in the "pages" case: they looked for a Chrome
window to show a finished web page in.

Run on a Linux builder: python3 tests/engine_download_test.py RELEASE/vimbrowser
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import http.server
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import uuid

from engine_dialog import Input, active_page
from engine_frames_test import click_button
from engine_harness import launch, until
from engine_popup_test import native_windows

# history::DownloadState, DownloadDangerType and the interrupt reason, as stored.
IN_PROGRESS, COMPLETE, CANCELLED, INTERRUPTED = 0, 1, 2, 4
NOT_DANGEROUS, DANGEROUS_FILE = 0, 1
FILE_BLOCKED = 11
INSECURE = "insecure.test"


class Files(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        self.send_response(200)
        if path.startswith("/get/"):
            body = f"contents of {path}".encode()
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Disposition",
                             f'attachment; filename="{path[5:]}"')
        else:
            body = b"""<!doctype html><title>files</title>
                <style>button{width:150px;height:60px;display:block}</style>
                <button id=popup>Get</button>"""
            self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


@contextmanager
def server():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Files) as s:
        thread = threading.Thread(target=s.serve_forever, daemon=True)
        thread.start()
        try:
            yield s.server_port
        finally:
            s.shutdown()
            thread.join()


@contextmanager
def private_environment(scratch):
    """No real opener, home folder or desktop bus for anything started here."""
    shim, home, runtime = (scratch / n for n in ("bin", "home", "runtime"))
    for d in (shim, home, runtime):
        d.mkdir()
    runtime.chmod(0o700)
    log = scratch / "opened"
    log.touch()
    for name in ("xdg-open", "xdg-email", "gio", "gvfs-open", "exo-open", "kde-open"):
        (shim / name).write_text(f'#!/bin/sh\nprintf "%s\\n" "$*" >> "{log}"\n')
        (shim / name).chmod(0o755)
    before = dict(os.environ)
    os.environ.update(PATH=f"{shim}:{before['PATH']}", HOME=str(home),
                      XDG_RUNTIME_DIR=str(runtime),
                      DBUS_SESSION_BUS_ADDRESS=f"unix:path={runtime}/none")
    try:
        yield log
    finally:
        os.environ.clear()
        os.environ.update(before)


class Profile:
    def __init__(self, scratch, name, **preferences):
        self.root = scratch / name
        self.folder = scratch / f"{name}-downloads"
        self.folder.mkdir()
        self.data = self.root / "cef" / "Default"
        self.data.mkdir(parents=True)
        download = {"default_directory": str(self.folder), "directory_upgrade": True,
                    **preferences.pop("download", {})}
        (self.data / "Preferences").write_text(
            json.dumps({"download": download, **preferences}))

    def names(self):
        return sorted(p.name for p in self.folder.iterdir())

    def database(self):
        return sqlite3.connect(self.data / "History")

    def rows(self):
        """Read after the browser has closed; it holds the file exclusively."""
        db = self.database()
        try:
            return {Path(target).name: dict(state=state, danger=danger, reason=reason,
                                            got=got, total=total, page=page)
                    for target, state, danger, reason, got, total, page in db.execute(
                        "SELECT target_path, state, danger_type, interrupt_reason,"
                        " received_bytes, total_bytes, tab_url FROM downloads")}
        finally:
            db.close()


@contextmanager
def browser(binary, profile, port, path="/page"):
    # The save dialog is taller than the harness's usual screen.
    with launch(binary, fixture=str(profile.root), url=f"http://127.0.0.1:{port}{path}",
                screen="1600x1200x24",
                switches=["--host-resolver-rules=MAP * 127.0.0.1"]) as b:
        tab, tree = active_page(b, path)

        def get(url):
            # A real click, so one page may start several downloads.
            assert b.js(tab, f"""window.clicked = false;
                document.getElementById('popup').onclick = e => {{
                  if (!e.isTrusted) return;
                  window.clicked = true; location.href = {json.dumps(url)};
                }}; true""")
            click_button(b, tab, tree)
            until(lambda: b.js(tab, "window.clicked"), "trusted click")
        yield b, get


def body(name):
    return f"contents of /get/{name}"


def saved(profile, name):
    until(lambda: name in profile.names(), f"{name} saved")
    until(lambda: (profile.folder / name).read_text() == body(name), f"{name} written")


def ordinary(binary, scratch, port, opened):
    """Save, history, opening when done and an insecure site."""
    profile = Profile(scratch, "ordinary",
                      download={"extensions_to_open": "txt"})
    here = f"http://127.0.0.1:{port}"
    with browser(binary, profile, port) as (b, get), native_windows(b) as windows:
        initial = until(windows, "native window")
        get(here + "/get/plain.bin")
        saved(profile, "plain.bin")
        get(here + "/get/notes.txt")
        saved(profile, "notes.txt")
        until(lambda: opened.read_text(), "notes.txt handed to the opener")
        time.sleep(1)
        assert opened.read_text().split("\n") == [str(profile.folder / "notes.txt"), ""], \
            opened.read_text()

        get(f"http://{INSECURE}:{port}/get/setup.bin")
        until(lambda: any(n.endswith(".crdownload") for n in profile.names()),
              "insecure download waiting under a temporary name")
        time.sleep(2)
        assert "setup.bin" not in profile.names(), profile.names()
        assert windows() == initial, "no download may open a window here"
        b.close_window()

    rows = profile.rows()
    for name in ("plain.bin", "notes.txt"):
        recorded(rows, name, here)
    row = rows.get("setup.bin")
    assert row is None or row["state"] in (CANCELLED, INTERRUPTED), row
    print("PASS save, history, open when done, insecure download held back", flush=True)

    # A download still waiting for an answer about its danger is not resumed,
    # completed or opened by the next start. The history is only read once a
    # download starts, so without one the row stays as it was.
    seed_unanswered(profile, "warned.exe")
    opened.write_text("")
    # Another address than the tab the start restores.
    with browser(binary, profile, port, "/page?again") as (b, get):
        get(here + "/get/later.bin")
        saved(profile, "later.bin")
        time.sleep(2)
        b.close_window()
    rows = profile.rows()
    recorded(rows, "plain.bin", here)
    recorded(rows, "later.bin", here, "/page?again")
    for name in ("warned.exe", "setup.bin"):
        # Loading the history may also have dropped the row.
        row = rows.get(name)
        assert row is None or row["state"] in (CANCELLED, INTERRUPTED), (name, row)
    assert not {"setup.bin", "warned.exe"} & set(profile.names()), profile.names()
    assert not opened.read_text(), opened.read_text()
    print("PASS unanswered warnings stay unconfirmed after a restart", flush=True)


def pages(binary, scratch, port, opened):
    """Web pages and PDFs are saved but never handed to another application."""
    profile = Profile(scratch, "pages", download={"extensions_to_open": "html:svg:pdf"})
    here = f"http://127.0.0.1:{port}"
    names = ("page.html", "drawing.svg", "paper.pdf")
    with browser(binary, profile, port) as (b, get), native_windows(b) as windows:
        initial = until(windows, "native window")
        for name in names:
            get(f"{here}/get/{name}")
            saved(profile, name)
            time.sleep(1)
            assert not opened.read_text(), (name, opened.read_text())
            assert windows() == initial, f"{name} opened a window"
        b.close_window()
    rows = profile.rows()
    for name in names:
        recorded(rows, name, here)
    print("PASS web pages and PDFs saved, not opened elsewhere", flush=True)


def recorded(rows, name, here, path="/page"):
    size = len(body(name))
    assert rows.get(name) == dict(state=COMPLETE, danger=NOT_DANGEROUS, reason=0, got=size,
                                  total=size, page=here + path), (name, rows.get(name))


def seed_unanswered(profile, name):
    """Copy the plain row as one that stopped at a dangerous-file warning."""
    (profile.folder / "Unconfirmed 1.crdownload").write_text(body("plain.bin"))
    db = profile.database()
    try:
        with db:
            columns = [c[1] for c in db.execute("PRAGMA table_info(downloads)")]
            row = dict(zip(columns, db.execute(
                "SELECT * FROM downloads WHERE target_path LIKE '%/plain.bin'").fetchone()))
            old = row["id"]
            row.update(id=db.execute("SELECT MAX(id) FROM downloads").fetchone()[0] + 1,
                       guid=str(uuid.uuid4()), state=IN_PROGRESS, danger_type=DANGEROUS_FILE,
                       current_path=str(profile.folder / "Unconfirmed 1.crdownload"),
                       target_path=str(profile.folder / name), end_time=0)
            db.execute(f"INSERT INTO downloads ({','.join(columns)})"
                       f" VALUES ({','.join('?' * len(columns))})",
                       [row[c] for c in columns])
            db.execute("INSERT INTO downloads_url_chains SELECT ?, chain_index, url"
                       " FROM downloads_url_chains WHERE id = ?", (row["id"], old))
    finally:
        db.close()


def blocked(binary, scratch, port, opened):
    profile = Profile(scratch, "blocked", download_restrictions=3,
                      download={"extensions_to_open": "txt"})
    with browser(binary, profile, port) as (b, get):
        get(f"http://127.0.0.1:{port}/get/notes.txt")
        time.sleep(3)
        assert "notes.txt" not in profile.names(), profile.names()
        assert not opened.read_text(), opened.read_text()
        b.close_window()
    row = profile.rows().get("notes.txt")
    assert row is None or (row["state"], row["reason"]) == (INTERRUPTED, FILE_BLOCKED), row
    assert "notes.txt" not in profile.names(), profile.names()
    print("PASS restricted download blocked:", row, flush=True)


def asks_first(b, windows, initial, folder, name, start):
    """The save dialog comes up and nothing is saved before Save is clicked."""
    with Input(b) as native:
        def dialog():
            start()
            window, = until(lambda: windows() - initial, "save dialog")
            time.sleep(1.5)
            assert not (folder / name).exists(), "saved before the dialog was answered"
            return window

        native.press(dialog(), "Escape")
        until(lambda: windows() == initial, "cancelled save dialog closed")
        time.sleep(1.5)
        assert not (folder / name).exists(), "a cancelled download was saved"

        window = dialog()
        # Chromium gives this dialog no default button, so that holding Return
        # as it comes up saves nothing.
        native.press(window, "Return")
        time.sleep(1)
        assert window in windows() and not (folder / name).exists(), "Return saved the file"

        _, _, right, bottom = native.bounds(window)
        screen = native.root.get_geometry()
        assert right <= screen.width and bottom <= screen.height, (
            "the save dialog does not fit the screen", native.bounds(window))
        # Save is the last button, 86 by 34 pixels and 6 from the corner.
        native.click(window, right - 49, bottom - 23)
        until(lambda: windows() == initial, "accepted save dialog closed")
        until((folder / name).exists, "confirmed file saved")
        until(lambda: (folder / name).read_text() == body(name), "confirmed file written")


def prompted(binary, scratch, port, _opened):
    profile = Profile(scratch, "prompted", download={"prompt_for_download": True})
    with browser(binary, profile, port) as (b, get), native_windows(b) as windows:
        initial = until(windows, "native window")
        asks_first(b, windows, initial, profile.folder, "asked.bin",
                   lambda: get(f"http://127.0.0.1:{port}/get/asked.bin"))
        b.close_window()
    rows = profile.rows()
    assert rows["asked.bin"]["state"] == COMPLETE, rows
    print("PASS save dialog: cancelled saves nothing, confirmed saves", flush=True)


def private(binary, scratch, port, _opened):
    """A private profile always asks, and leaves no history."""
    profile = Profile(scratch, "private")
    with browser(binary, profile, port) as (b, _), native_windows(b) as windows:
        page = f"http://127.0.0.1:{port}/page"
        try:
            context = b.browser_cdp("Target.createBrowserContext")["browserContextId"]
            b.browser_cdp("Target.createTarget", url=page, browserContextId=context)
        except RuntimeError as exc:
            print("SKIP private profile, this shell cannot open one:", exc, flush=True)
            return
        main = b.json("tabs")["active_tabid"]
        tab = until(lambda: next((t["id"] for t in b.json("tabs")["tabs"]
                                  if t["id"] != main), None), "private tab")
        b.ipc("tab-focus", tab)
        tab, tree = active_page(b, "/page")
        initial = until(windows, "native window")

        def start():
            assert b.js(tab, """document.getElementById('popup').onclick =
                () => { location.href = '/get/secret.bin'; }; true""")
            click_button(b, tab, tree)
        asks_first(b, windows, initial, profile.folder, "secret.bin", start)
        b.close_window()
    assert "secret.bin" not in profile.rows(), profile.rows()
    print("PASS private download asks and is not recorded", flush=True)


CASES = {f.__name__: f for f in (ordinary, pages, blocked, prompted, private)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--only", choices=CASES)
    args = parser.parse_args()
    binary = str(Path(args.binary).resolve(strict=True))
    if args.only:
        with tempfile.TemporaryDirectory(prefix="vb-download-") as tmp, server() as port:
            scratch = Path(tmp)
            with private_environment(scratch) as opened:
                CASES[args.only](binary, scratch, port, opened)
        return

    def run(name):
        return name, subprocess.run(
            [sys.executable, __file__, binary, "--only", name], stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, errors="replace")
    failures = []
    with ThreadPoolExecutor(3) as pool:
        for name, result in pool.map(run, CASES):
            print(f"--- {name}\n{result.stdout}", end="", flush=True)
            if result.returncode:
                failures.append(name)
    if failures:
        raise SystemExit("FAILED: " + ", ".join(failures))
    print("PASS all download checks", flush=True)


if __name__ == "__main__":
    main()
