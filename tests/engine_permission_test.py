#!/usr/bin/env python3
"""Site permission requests on a private Xvfb and a throwaway profile.

- Camera and microphone reach the shell's own prompt. Allow, deny and dismiss
  give the page the matching answer; only allow and deny are remembered.
- Requests the shell has no prompt for are never granted and open no window.
- A file handle saved by a page asks again after a restart, with a dialog that
  can be refused, asked again and accepted, and never leaves the page waiting.

Run on a Linux builder: python3 tests/engine_permission_test.py RELEASE/vimbrowser
Add --baseline OLD/vimbrowser to require the same answers from an earlier build
for everything but the saved file handle, which used to wait forever there. A
request that crashes the earlier build is reported and not compared; one that
crashes the new build always fails. Every check runs, whatever failed before it.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import tempfile
import time
import traceback

from Xlib import X, XK, display
from Xlib.ext import xtest

from engine_frames_test import click_button, encode, site, wait_page
from engine_harness import BrowserExited, launch, until
from engine_popup_test import native_windows

FAKE_DEVICES = "--use-fake-device-for-media-stream"  # Not the fake prompt.
AUDIO, VIDEO = 1, 2

# Asked with a real click. The shell shows no prompt for any of these.
UNPROMPTED = {
    "geolocation": """new Promise((ok, no) => navigator.geolocation.getCurrentPosition(
                        () => ok('granted'), e => no({name: 'code ' + e.code})))""",
    "notifications": "Notification.requestPermission()",
    "midi": "navigator.requestMIDIAccess({sysex: true}).then(() => 'granted')",
    "local-fonts": "queryLocalFonts().then(() => 'granted')",
    "window-management": "getScreenDetails().then(() => 'granted')",
    "idle-detection": "IdleDetector.requestPermission()",
}


def ask(b, tab, tree, expression):
    """Evaluate a request under a trusted click; its answer lands in window.out."""
    assert b.js(tab, f"""window.out = null;
        document.getElementById('popup').onclick = e => {{
          if (!e.isTrusted) return;
          window.out = {{asked: true}};
          Promise.resolve().then(() => {expression}).then(
              v => window.out = {{value: v}}, e => window.out = {{error: e.name}});
        }}; true""")
    click_button(b, tab, tree)
    until(lambda: b.js(tab, "!!window.out"), "trusted click")


def answer(b, tab):
    out = json.loads(b.js(tab, "JSON.stringify(window.out)"))
    return None if out == {"asked": True} else out


def settled(b, tab, why):
    return until(lambda: answer(b, tab), why)


def still_waiting(b, tab, why, seconds=1.0):
    time.sleep(seconds)
    assert answer(b, tab) is None, (why, answer(b, tab))


def decisions(b):
    lines = (b.profile / "state").read_text().splitlines()
    return {line.split("\t")[0]: line.split("\t")[1] for line in lines
            if line.startswith("media_permission_")}


def media(binary, port):
    origin = f"http://127.0.0.1:{port}"
    capture = """navigator.mediaDevices.getUserMedia(%s).then(s => {
        const kinds = s.getTracks().map(t => t.kind).sort().join();
        s.getTracks().forEach(t => t.stop()); return kinds; })"""
    with launch(binary, url=origin + "/media", switches=[FAKE_DEVICES]) as b, \
            native_windows(b) as windows:
        tab = b.json("tabs")["active_tabid"]
        tree = wait_page(b, tab, "/media")
        initial = until(windows, "native window")

        # Dismissed: refused once, not remembered, so the next request asks again.
        ask(b, tab, tree, capture % "{audio: true}")
        still_waiting(b, tab, "the microphone must wait for an answer")
        b.json("key", "escape")
        assert settled(b, tab, "dismissed") == {"error": "NotAllowedError"}
        assert not decisions(b), decisions(b)

        ask(b, tab, tree, capture % "{audio: true}")
        still_waiting(b, tab, "a dismissed request must be asked again")
        b.json("key", "y")
        assert settled(b, tab, "allowed microphone") == {"value": "audio"}
        ask(b, tab, tree, capture % "{audio: true}")
        assert settled(b, tab, "remembered microphone") == {"value": "audio"}

        # An allowed microphone says nothing about the camera.
        ask(b, tab, tree, capture % "{video: true}")
        still_waiting(b, tab, "the camera must be asked for separately")
        b.json("key", "n")
        assert settled(b, tab, "denied camera") == {"error": "NotAllowedError"}
        ask(b, tab, tree, capture % "{video: true}")
        assert settled(b, tab, "remembered denial") == {"error": "NotAllowedError"}

        saved = until(lambda: len(decisions(b)) == 2 and decisions(b), "saved decisions")
        assert set(saved) == {f"media_permission_grant={AUDIO}",
                              f"media_permission_deny={VIDEO}"}, saved
        assert all(site.startswith(origin) for site in saved.values()), saved

        # Another origin starts with nothing, and closing its tab withdraws the prompt.
        other = b.json("open-background-context-tab-brief", "isolated",
                       f"http://localhost:{port}/other")["tab"]["id"]
        other_tree = wait_page(b, other, "/other")
        b.ipc("tab-focus", other)
        until(lambda: b.js(other, "document.visibilityState === 'visible'"), "other tab")
        ask(b, other, other_tree, capture % "{audio: true}")
        still_waiting(b, other, "another site must be asked for itself")
        b.ipc("tab-close", other)
        until(lambda: len(b.json("tabs")["tabs"]) == 1, "tab closed while asking")
        b.ipc("tab-focus", tab)
        ask(b, tab, tree, capture % "{audio: true}")
        assert settled(b, tab, "prompt queue after a closed tab") == {"value": "audio"}
        assert windows() == initial, "the media prompt is part of the browser window"
    print("PASS camera and microphone: dismiss, allow, deny, remember, per site", flush=True)


def unprompted_one(binary, name):
    """One request in its own browser, so a crash or a wait affects no other."""
    with site() as port, launch(binary, url=f"http://127.0.0.1:{port}/{name}") as b, \
            native_windows(b) as windows:
        tab = b.json("tabs")["active_tabid"]
        tree = wait_page(b, tab, f"/{name}")
        initial = until(windows, "native window")
        ask(b, tab, tree, UNPROMPTED[name])
        time.sleep(1.5)
        got = answer(b, tab)
        assert (got or {}).get("value") != "granted", (name, got)
        assert windows() == initial, f"{name} opened a window"
        assert b.js(tab, "1 + 1") == 2, f"{name} blocked the page"
        return got


def unprompted(binary):
    """Answers by request, and the failures by request."""
    answers, failed = {}, {}

    def run(name):
        try:
            answers[name] = unprompted_one(binary, name)
        except Exception as exc:
            failed[name] = exc
    with ThreadPoolExecutor(3) as pool:
        list(pool.map(run, UNPROMPTED))
    for name in UNPROMPTED:
        if name in failed:
            print(f"FAIL {name}: {type(failed[name]).__name__}: {failed[name]}", flush=True)
        else:
            print(f"PASS {name}: no silent grant, no window:", json.dumps(answers[name]),
                  flush=True)
    return answers, failed


STORE = """new Promise((ok, no) => {
    const open = indexedDB.open('handles', 1);
    open.onupgradeneeded = () => open.result.createObjectStore('h');
    open.onerror = () => no(open.error);
    open.onsuccess = () => {
      const t = open.result.transaction('h', '%s');
      const r = %s;
      t.oncomplete = () => { open.result.close(); ok(r.result); };
      t.onerror = () => no(t.error);
    };
  })"""
SAVE = STORE % ("readwrite", "t.objectStore('h').put(window.handle, 'file')")
LOAD = STORE % ("readonly", "t.objectStore('h').get('file')")


class Keys:
    """Native keys for the dialog, which no browser command can reach."""

    def __init__(self, browser, windows, initial):
        self.x = display.Display(browser.display)
        self.windows, self.initial = windows, initial

    def dialog(self):
        """The dialog's own window, or the browser window if it is drawn inside."""
        extra = self.windows() - self.initial
        return next(iter(extra or self.initial))

    def press(self, *names):
        self.x.create_resource_object("window", self.dialog()).set_input_focus(
            X.RevertToParent, X.CurrentTime)
        self.x.sync()
        time.sleep(0.3)
        for name in names:
            code = self.x.keysym_to_keycode(XK.string_to_keysym(name))
            xtest.fake_input(self.x, X.KeyPress, code)
            xtest.fake_input(self.x, X.KeyRelease, code)
            self.x.sync()
            time.sleep(0.2)


def saved_file(binary, port):
    page = f"http://127.0.0.1:{port}/files"
    with tempfile.TemporaryDirectory(prefix="vb-permission-") as scratch:
        fixture, chosen = Path(scratch, "profile"), Path(scratch, "notes.txt")
        fixture.mkdir()
        chosen.write_text("chosen by hand")

        with launch(binary, fixture=str(fixture), url=page) as b:
            tab = b.json("tabs")["active_tabid"]
            wait_page(b, tab, "/files")
            assert b.js(tab, """window.out = null;
                document.getElementById('popup').onclick = async () => {
                  try { [window.handle] = await showOpenFilePicker();
                        window.out = (await window.handle.getFile()).name; }
                  catch (e) { window.out = e.name; }
                }; true""")
            reply = b.json("upload-file", tab, encode(json.dumps({
                "version": 1, "target": {"kind": "activate", "value": "#popup"},
                "paths": [str(chosen)]})))
            assert reply["ok"], reply
            assert until(lambda: b.js(tab, "window.out"), "picked file") == "notes.txt"
            assert b.js(tab, f"window.out = null; {SAVE}.then(() => window.out = 'saved', "
                             "e => window.out = e.name); true")
            assert until(lambda: b.js(tab, "window.out"), "stored handle") == "saved"
            b.close_window()

        with launch(binary, fixture=str(fixture), url=page) as b, native_windows(b) as windows:
            tab = b.json("tabs")["active_tabid"]
            tree = wait_page(b, tab, "/files")
            initial = until(windows, "native window")
            keys = Keys(b, windows, initial)
            assert b.js(tab, f"""window.state = null; {LOAD}.then(async h => {{
                  window.handle = h; window.state = await h.queryPermission(); }},
                  e => window.state = e.name); true""")
            assert until(lambda: b.js(tab, "window.state"), "loaded handle") == "prompt"
            assert b.js(tab, "window.read = null; handle.getFile().then("
                             "() => window.read = 'read', e => window.read = e.name); true")
            assert until(lambda: b.js(tab, "window.read"), "unasked read") == "NotAllowedError"

            # Refused, asked again, then accepted. The first answer used to
            # never arrive, which also held back every later request.
            ask(b, tab, tree, "handle.requestPermission()")
            still_waiting(b, tab, "a saved file must be asked for")
            keys.press("Escape")
            refused = settled(b, tab, "refused file")
            assert refused in ({"value": "prompt"}, {"value": "denied"}), refused
            until(lambda: windows() == initial, "refused dialog closed")

            ask(b, tab, tree, "handle.requestPermission()")
            still_waiting(b, tab, "a refused file must be asked for again")
            keys.press("Tab", "space")  # From the initially focused Cancel to Allow.
            assert settled(b, tab, "accepted file") == {"value": "granted"}
            until(lambda: windows() == initial, "accepted dialog closed")
            assert b.js(tab, """window.read = null; handle.getFile().then(f => f.text()).then(
                t => window.read = t, e => window.read = e.name); true""")
            assert until(lambda: b.js(tab, "window.read"), "file text") == "chosen by hand"
    print("PASS saved file handle: asked, refused, asked again, accepted", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--baseline", help="earlier build that must answer alike")
    args = parser.parse_args()
    failures = []

    def check(name, run, *parts):
        try:
            with site() as port:
                run(*parts, port)
        except Exception:
            traceback.print_exc()
            failures.append(name)

    before = {}
    if args.baseline:
        print("baseline", args.baseline, flush=True)
        check("baseline camera and microphone", media, args.baseline)
        before, failed = unprompted(args.baseline)
        # Only a crash is excused, and only here.
        failures += [f"baseline {name}" for name, exc in failed.items()
                     if not isinstance(exc, BrowserExited)]
    print("build", args.binary, flush=True)
    check("camera and microphone", media, args.binary)
    now, failed = unprompted(args.binary)
    failures += failed
    for name in before.keys() & now.keys():
        if before[name] != now[name]:
            print(f"FAIL {name}: baseline {before[name]}, now {now[name]}", flush=True)
            failures.append(f"{name} differs from the baseline")
    check("saved file handle", saved_file, args.binary)
    if failures:
        raise SystemExit("FAILED: " + ", ".join(failures))
    print("PASS all permission checks", flush=True)


if __name__ == "__main__":
    main()
