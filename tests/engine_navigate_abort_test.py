#!/usr/bin/env python3
"""Check navigations that end while the page is still told about them.

python3 tests/engine_navigate_abort_test.py build-source/Release/vimbrowser

A navigate event may remove its own frame or start another navigation, even from
the abort signal of the first one. The first navigation is then over and must
not go on, also when it is one that the page can't cancel. Nor may its end answer
for the next one. Most cases here once stopped the renderer.
"""
import argparse
import json
import threading
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from engine_harness import launch, until

FRAME = """const f = document.createElement('iframe'); f.src = '/frame'; document.body.append(f); await new Promise(done => f.onload = done);
const w = f.contentWindow, key = w.navigation.currentEntry.key; w.history.pushState({}, '', '#1'); await new Promise(done => setTimeout(done)); const seen = [];"""
OTHER = FRAME + "w.location.href = '/other'; await new Promise(done => f.onload = done); await new Promise(done => setTimeout(done, 50));"
FOCUS = "const seen = [], field = document.body.appendChild(document.createElement('input')); field.focus();"
WAIT = "await new Promise(done => setTimeout(done, 300));"
HOLD = "const seen = []; const hold = count => navigation.addEventListener('navigate', e => { seen.push(e.navigationType); if (count-- > 0) e.intercept({precommitHandler: () => new Promise(() => {})}); });"
CASES = {
    # A traversal in a frame can't be canceled by the page.
    "frame removed in a traversal": (FRAME + "w.navigation.onnavigate = e => { e.intercept(); seen.push(e); f.remove(); }; w.navigation.traverseTo(key).finished.catch(() => {});"
                                     + WAIT + "return [seen.length, seen[0].cancelable, seen[0].defaultPrevented, seen[0].signal.aborted];", [1, False, True, True]),
    "frame removed, nothing intercepted": (FRAME + "w.navigation.onnavigate = e => { seen.push(e); f.remove(); }; w.history.back();"
                                           + WAIT + "return [seen.length, seen[0].defaultPrevented, seen[0].signal.aborted];", [1, True, True]),
    "frame removed in a traversal to another page": (OTHER + "w.navigation.onnavigate = e => { seen.push(e); f.remove(); }; w.history.back();" + WAIT + "return [seen[0].cancelable, seen[0].defaultPrevented, seen[0].signal.aborted];", [False, True, True]),
    "another navigation in a traversal to another page": (OTHER + "w.navigation.onnavigate = e => { seen.push(e); if (seen.length == 1) w.history.pushState({}, '', '#3'); }; w.history.back();"
                                                          + WAIT + "return [seen[0].defaultPrevented, seen[1].defaultPrevented];", [True, False]),
    "frame removed by the abort signal": (FRAME + "w.navigation.onnavigate = e => { seen.push(e); e.intercept({handler: () => new Promise(() => {})}); e.signal.onabort = () => f.remove(); };"
                                          "w.history.pushState({}, '', '#2'); w.history.pushState({}, '', '#3');" + WAIT + "return [seen[0].signal.aborted, f.isConnected];", [True, False]),
    "another navigation in a traversal": (FRAME + "w.navigation.onnavigate = e => { seen.push(e); e.intercept(); if (seen.length == 1) w.history.pushState({}, '', '#3'); }; w.history.back();"
                                          + WAIT + "return [seen.length, seen[0].defaultPrevented, seen[1].defaultPrevented, w.location.hash];", [2, True, False, "#3"]),
    "another navigation from the abort signal": ("""const seen = []; navigation.onnavigate = e => { seen.push(e); e.intercept({handler: () => new Promise(() => {})});
        if (seen.length == 1) e.signal.onabort = () => history.pushState(null, '', '#b'); };
        history.pushState(null, '', '#a'); history.pushState(null, '', '#c');""" + WAIT
                                                 + "return [seen.length, seen.map(e => e.signal.aborted), location.hash];", [3, [True, True, False], "#c"]),
    "another navigation from the abort signal of a failed one": ("""const seen = [], errors = []; navigation.onnavigateerror = e => errors.push(e.message); navigation.onnavigate = e => { seen.push(e);
        if (seen.length > 1) return e.intercept(); e.intercept({handler: () => Promise.reject(new Error('no'))}); e.signal.onabort = () => history.pushState(null, '', '#b'); };
        const first = navigation.navigate('#a'); await first.committed; const failed = await first.finished.then(() => 'fine', String);""" + WAIT
                                                                  + "return [seen.map(e => e.signal.aborted), errors.length, failed.slice(0, 10), location.hash, navigation.transition];", [[True, False], 1, "AbortError", "#b", None]),
    "failed handler": ("""const errors = []; navigation.onnavigateerror = e => errors.push(e.message); navigation.onnavigate = e => e.intercept({handler: () => Promise.reject(new Error('no'))});
        const failed = await navigation.navigate('#a').finished.then(() => 'fine', String); return [errors, failed, location.hash, navigation.transition];""", [["Uncaught Error: no"], "Error: no", "#a", None]),
    "failed precommit handler": ("""const errors = []; navigation.onnavigateerror = e => errors.push(e.message); navigation.onnavigate = e => e.intercept({precommitHandler: () => Promise.reject(new Error('no'))});
        const failed = await navigation.navigate('#a').finished.then(() => 'fine', String); return [errors, failed, location.hash, navigation.transition];""", [["Uncaught Error: no"], "Error: no", "", None]),
    "frame removed by a handler": (FRAME + "w.navigation.onnavigate = e => { for (const i of [1, 2]) e.intercept({handler: async () => { seen.push(i); f.remove(); }}); }; w.history.pushState({}, '', '#2');"
                                   + WAIT + "return [seen[0], f.isConnected];", [1, False]),
    "frame removed by a precommit handler": (FRAME + "w.navigation.onnavigate = e => { for (const i of [1, 2]) e.intercept({precommitHandler: async () => { seen.push(i); f.remove(); }}); }; w.history.pushState({}, '', '#2');"
                                             + WAIT + "return [seen[0], f.isConnected];", [1, False]),
    "frame removed by popstate": (FRAME + "w.navigation.onnavigate = e => e.intercept({handler: async () => seen.push(1)}); w.onpopstate = () => f.remove(); w.history.back();"
                                  + WAIT + "return f.isConnected;", False),
    "frame removed by navigateerror": (FRAME + "w.navigation.onnavigate = e => e.intercept({handler: () => new Promise(() => {})}); w.navigation.onnavigateerror = () => { seen.push(1); f.remove(); }; w.history.pushState({}, '', '#2');"
                                       "w.history.pushState({}, '', '#3');" + WAIT + "return [seen, f.isConnected];", [[1], False]),
    "another navigation from the focus reset": (FOCUS + """navigation.onnavigate = e => { seen.push(e); e.intercept({handler: async () => {}}); }; field.onblur = () => { field.onblur = null; history.pushState(null, '', '#b'); };
        const failed = await navigation.navigate('#a').finished.then(() => 'fine', String);""" + WAIT + "return [seen.map(e => e.signal.aborted), failed.slice(0, 10), location.hash, navigation.transition];", [[True, False], "AbortError", "#b", None]),
    "another navigation from the focus reset of a failed one": (FOCUS + """navigation.onnavigate = e => { seen.push(e); e.intercept({handler: async () => { if (seen.length == 1) throw 'no'; }}); }; field.onblur = () => navigation.navigate('#b');
        const failed = await navigation.navigate('#a').finished.then(() => 'fine', String);""" + WAIT + "return [seen.map(e => e.signal.aborted), failed.slice(0, 10), location.hash, navigation.transition];", [[True, False], "AbortError", "#b", None]),
    "frame removed by the focus reset": (FRAME + "const field = w.document.body.appendChild(w.document.createElement('input')); field.focus(); field.onblur = () => { seen.push(1); f.remove(); };"
                                         "w.navigation.onnavigate = e => e.intercept({handler: async () => {}}); w.history.pushState({}, '', '#2');" + WAIT + "return [seen, f.isConnected];", [[1], False]),
    "focus reset": (FOCUS + """let blurred = 0; field.onblur = () => blurred++; navigation.onnavigatesuccess = () => seen.push('success'); navigation.onnavigate = e => e.intercept({handler: async () => {}});
        await navigation.navigate('#a').finished; return [blurred, seen, document.activeElement == document.body, location.hash, navigation.transition];""", [1, ["success"], True, "#a", None]),
    "reload while a navigation starts": (FRAME + """w.navigation.onnavigate = e => { seen.push(e); e.signal.onabort = () => { if (seen.length < 50) w.history.pushState(null, '', '#1'); }; if (seen.length < 50) w.history.go(0); };
        w.history.pushState(null, '', '#2');""" + WAIT + "return seen.length > 1;", True),
    # A frame that is removed from its own unload listener. The outer remove() then finds it gone.
    "frame removed during unload": (FRAME + "w.navigation.onnavigate = () => { seen.push(1); f.remove(); }; w.onunload = () => w.history.replaceState(1, ''); try { f.remove(); } catch {}" + WAIT + "return [seen, f.isConnected];", [[1], False]),
    "frame removed during unload, canceled": (FRAME + "w.navigation.onnavigate = e => { seen.push(1); e.preventDefault(); f.remove(); }; w.onpagehide = () => w.history.replaceState(1, ''); try { f.remove(); } catch {}" + WAIT + "return [seen, f.isConnected];", [[1], False]),
    "frame removed during unload, intercepted": (FRAME + "w.navigation.onnavigate = e => { seen.push(1); e.intercept({handler: () => seen.push(2)}); f.remove(); }; w.onpagehide = () => w.history.pushState(1, ''); try { f.remove(); } catch {}" + WAIT + "return [seen, f.isConnected];", [[1], False]),
    "frame removed during unload by the abort signal": (FRAME + "w.navigation.onnavigate = e => { seen.push(1); e.intercept({handler: () => new Promise(() => {})}); e.signal.onabort = () => { seen.push(2); f.remove(); }; };"
                                                        "w.onunload = () => { w.history.replaceState(1, ''); w.history.replaceState(2, ''); }; try { f.remove(); } catch {}" + WAIT + "return [seen, f.isConnected];", [[1, 2], False]),
    # The browser's commit arrives while the page still holds back another one.
    "traversal while a navigation waits": (HOLD + "history.pushState(null, '', '#a'); hold(1); const failed = navigation.navigate('#b').committed.then(() => 'fine', String); history.back();" + WAIT
                                           + "return [(await failed).slice(0, 10), seen, location.hash, navigation.currentEntry.index, navigation.transition];", ["AbortError", ["push", "traverse"], "", 0, None]),
    "traversal while a navigation to another page waits": (HOLD + "history.pushState(null, '', '#a'); hold(1); const failed = navigation.navigate('/other').committed.then(() => 'fine', String); history.back();" + WAIT
                                                           + "return [(await failed).slice(0, 10), seen, location.pathname + location.hash, navigation.currentEntry.index];", ["AbortError", ["push", "traverse"], "/", 0]),
    "traversal while a traversal waits": (HOLD + "history.pushState(null, '', '#a'); history.pushState(null, '', '#b'); hold(1); history.back(); await new Promise(done => setTimeout(done, 200)); const waiting = location.hash; navigation.traverseTo(navigation.entries()[0].key).finished.catch(() => {});" + WAIT
                                          + "return [waiting, seen, location.hash, navigation.currentEntry.index, navigation.transition];", ["#b", ["traverse", "traverse"], "", 0, None]),
    "push while a traversal waits": (HOLD + "history.pushState(null, '', '#a'); hold(1); history.back(); await new Promise(done => setTimeout(done, 200)); history.pushState(null, '', '#c'); history.back();" + WAIT
                                     + "return [seen, location.hash, navigation.currentEntry.index, navigation.transition];", [["traverse", "push", "traverse"], "#a", 1, None]),
    "traversal while a traversal waits, both held": (HOLD + "history.pushState(null, '', '#a'); history.pushState(null, '', '#b'); hold(2); history.back(); await new Promise(done => setTimeout(done, 200)); navigation.traverseTo(navigation.entries()[0].key).finished.catch(() => {});" + WAIT
                                                     + "const waiting = location.hash; navigation.traverseTo(navigation.entries()[1].key);" + WAIT + "return [waiting, seen, location.hash, navigation.currentEntry.index];", ["#b", ["traverse", "traverse", "traverse"], "#a", 1]),
}


class Page(BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        body = b"<!doctype html><title>page</title><body>"
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except BrokenPipeError:
            pass  # the case ended this navigation

    def log_message(self, *args) -> None:
        pass


def check(binary: str, base: str, name: str) -> str | None:
    code, expected = CASES[name]
    try:
        with launch(binary, url=base) as browser:
            tab = browser.json("tabs")["active_tabid"]
            until(lambda: browser.js(tab, "document.readyState") == "complete", "the page")
            browser.js(tab, "window.result = ''; (async () => {" + code + "})().then(r => result = JSON.stringify({r}), e => result = JSON.stringify({r: String(e)})); 1")
            found = json.loads(until(lambda: browser.js(tab, "window.result"), "the result"))["r"]
    except (RuntimeError, AssertionError) as error:
        return f"{name}: {str(error)[:200]}"
    return None if found == expected else f"{name}: {found}, expected {expected}"


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    binary = parser.parse_args().binary
    with ThreadingHTTPServer(("127.0.0.1", 0), Page) as httpd:
        threading.Thread(target=httpd.serve_forever, daemon=True).start()
        with ThreadPoolExecutor(3) as pool:
            failed = [problem for problem in pool.map(lambda name: check(binary, f"http://127.0.0.1:{httpd.server_port}/", name), CASES) if problem]
        httpd.shutdown()
    assert not failed, "\n".join(failed)
    print(f"navigate events: {len(CASES)} navigations ended by the page itself")


if __name__ == "__main__":
    main()
