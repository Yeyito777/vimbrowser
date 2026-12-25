#!/usr/bin/env python3
"""Suggestions of <input list> fields, with real keys and mouse on private Xvfbs.

The list opens on typing, a click, the arrow in the field and Up or Down. It
never takes the focus, its keys reach neither the page nor the shell, and the
page learns nothing until an entry is taken. Then it sees the events Chrome
sends. The entries and the selection are read from the accessibility tree.

Builds until December 2026 fail "a click opens the list": nothing ever came up.

Linux only: python3 tests/engine_datalist_test.py RELEASE/vimbrowser [--shots DIR] [CHECK...]
"""

import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import http.server
import json
from pathlib import Path
import threading
import time
import traceback
import urllib.parse
import urllib.request

import websocket
from Xlib import X, XK
from Xlib.ext import xtest

from engine_dialog import Input, active_page
from engine_harness import launch, until
from engine_menu_test import Menus
from engine_popup_test import native_windows

FRUIT = ("apple", "apricot", "banana", "cherry", "grape")
FIELDS = """<!doctype html><meta charset=utf-8><title>fields</title>
<style>body { font: 16px sans-serif; margin: 20px } input { width: 200px; margin: 0 }
  form { margin: 0 0 8px }</style>
<form onsubmit="log.push('submit'); return false"><input id=text list=fruit></form>
<datalist id=fruit><option>apple<option>apricot<option>banana<option>cherry<option>grape
  <option disabled>avocado<option value="">nothing</datalist>
<p><input id=label list=codes><input id=plain>
<datalist id=codes><option value=de>Germany<option value=fr label=France><option value=pa>Panama
  <option value="<b>&quot;x</b></script>">Markup</datalist>
<p><input id=email type=email multiple list=mail>
<datalist id=mail><option>ann@a.test<option>bob@b.test</datalist>
<p><input id=number type=number list=numbers step=5>
<datalist id=numbers><option>10<option>20<option>30</datalist>
<p><input id=many list=lots><datalist id=lots></datalist>
<p><input id=live list=fresh><datalist id=fresh></datalist>
<p><input id=rtl dir=rtl list=codes>
<p id=below style="height:3000px">below
<script>
  const $ = id => document.getElementById(id), log = [];
  $('lots').innerHTML = Array.from({length: 300}, (_, i) => `<option>entry ${i}</option>`).join('');
  for (const type of ['keydown', 'keypress', 'keyup', 'input', 'change', 'focus', 'blur'])
    addEventListener(type, e => {
      if (e.target.matches?.('input'))
        log.push([type, e.key, e.constructor.name, e.isTrusted, e.target.value].join(' '));
    }, true);
</script>"""


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        port = self.server.server_port
        body = FIELDS
        if path == "/frames":
            body = f"""<!doctype html><title>frames</title><style>body {{ margin: 0 }}
              iframe {{ display: block; border: 0; width: 500px; height: 300px }}</style>
              <iframe name=same src=/inner></iframe>
              <iframe name=cross src=http://localhost:{port}/inner></iframe>
              <p style="height:3000px">below"""
        elif path == "/other":
            body = "<!doctype html><title>other</title>other"
        body = body.encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=UTF-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


@contextmanager
def site():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            yield f"http://127.0.0.1:{server.server_port}"
        finally:
            server.shutdown()


class Fields:
    def __init__(self, b, native, window, address, path="/fields"):
        self.b, self.native, self.window, self.address = b, native, window, address
        self.menus, self.corner = Menus(native, window), None
        self.tab, _ = active_page(b, path)
        self.sock = self.connect(path)
        self.call("Accessibility.enable")
        list(self.nodes())  # A popup joins only a tree that is there already.

    def connect(self, path):
        with urllib.request.urlopen(f"http://127.0.0.1:{self.b.port}/json/list",
                                    timeout=5) as r:
            page = next(t for t in json.load(r) if t["url"].endswith(path))
        return websocket.create_connection(page["webSocketDebuggerUrl"], timeout=20,
                                           suppress_origin=True)

    def call(self, method, **params):
        self.sock.send(json.dumps({"id": 1, "method": method, "params": params}))
        while (data := json.loads(self.sock.recv())).get("id") != 1:
            pass
        assert "result" in data, data
        return data["result"]

    def js(self, code):
        return self.b.js(self.tab, code)

    def value(self, field):
        return self.js(f"$('{field}').value")

    def log(self):
        """What the page saw since the last call."""
        return self.js("log.splice(0)")

    def nodes(self):
        for node in self.call("Accessibility.getFullAXTree")["nodes"]:
            if not node["ignored"]:
                yield (node["role"]["value"], node.get("name", {}).get("value", ""),
                       {p["name"]: p["value"].get("value") for p in node.get("properties", ())})

    def entries(self):
        """Text of each entry, the selected one marked with a star."""
        return [("*" if props.get("selected") else "") + name
                for role, name, props in self.nodes() if role == "option"]

    def boxes(self):
        return self.menus.shown()

    def is_open(self, why="an open list"):
        until(lambda: len(self.boxes()) == 1, why)
        return self.boxes()[0]

    def shows(self, *entries, why=""):
        self.is_open(why or f"a list with {entries}")
        until(lambda: self.entries() == list(entries), why or f"{entries}", 5)

    def closed(self, why):
        until(lambda: not self.boxes(), why)
        time.sleep(0.25)
        assert not self.boxes(), f"{why}: it came back"

    def stays_closed(self, why):
        time.sleep(0.5)
        assert not self.boxes(), why

    def rect(self, field):
        """The field on the screen."""
        left, top, right, bottom = json.loads(self.js(f"""(() => {{
            const r = $('{field}').getBoundingClientRect(), z = devicePixelRatio;
            return JSON.stringify([r.left * z, r.top * z, r.right * z, r.bottom * z]); }})()"""))
        x, y = self.origin()
        return x + left, y + top, x + right, y + bottom

    def origin(self):
        """The page's own corner on the screen, below the shell's bars."""
        if self.corner is None:
            left, top, right, bottom = self.native.bounds(self.window)
            x, y = (left + right) // 2, (top + bottom) // 2
            self.js("""window.seen = null; onmousemove = e => {
                window.seen = [e.clientX, e.clientY].map(v => v * devicePixelRatio).join(); }; 1""")
            self.menus.move(x, y - 7)
            time.sleep(0.1)
            self.menus.move(x, y)
            time.sleep(0.3)
            seen = until(lambda: self.js("window.seen"), "a pointer move in the page")
            client_x, client_y = map(float, seen.split(","))
            self.corner = round(x - client_x), round(y - client_y)
        return self.corner

    def click(self, field, button=1):
        left, top, right, bottom = self.rect(field)
        self.menus.click(round(left + 30), round((top + bottom) / 2), button, hold=0.03)

    def leave_field(self):
        """Blur by script, so that no other field is involved."""
        self.js("document.activeElement.blur(); 1")
        self.closed("a blur closes the list")

    def insert(self, field):
        """Focus a field by script and type in insert mode, without a list."""
        self.js(f"document.activeElement.blur(); $('{field}').focus(); 1")
        self.native.focus(self.window)
        if self.mode() != "INSERT":
            self.native.press(self.window, "i")
            until(lambda: self.mode() == "INSERT", "insert mode")
        self.stays_closed("a focus alone does not open the list")
        self.log()

    def mode(self):
        return self.b.json("status")["mode"]

    def keys(self, *names):
        for name in names:
            self.native.press(self.window, name)
            time.sleep(0.05)


@contextmanager
def fields(binary, path="/fields", switches=(), screen="1000x800x24"):
    with site() as address, \
            launch(binary, url=address + path, switches=switches, screen=screen) as b, \
            Input(b) as native, native_windows(b) as windows:
        window, = until(lambda: windows() or None, "browser window")
        native.focus(window)
        yield Fields(b, native, window, address, path)


def filled(old, new):
    """The page's view of an entry being taken, the same as in Chrome."""
    return [f"keydown  Event true {old}", f"input  Event true {new}",
            f"change  Event true {new}", f"keyup  Event true {new}"]


def keyboard(binary, shots):
    with fields(binary) as f:
        f.insert("text")
        f.keys("a")
        f.shows("apple", "apricot", "banana", "grape", why="typing opens and filters the list")
        f.keys("p")
        f.shows("apple", "apricot", "grape")
        f.log()

        # Keys that move in the list, with both ends joined.
        for key, entries in (("Down", ("*apple", "apricot", "grape")),
                             ("Down", ("apple", "*apricot", "grape")),
                             ("Next", ("apple", "apricot", "*grape")),
                             ("Down", ("*apple", "apricot", "grape")),
                             ("Up", ("apple", "apricot", "*grape")),
                             ("Prior", ("*apple", "apricot", "grape"))):
            f.keys(key)
            f.shows(*entries, why=f"{key} selects {entries}")
        # Nothing the page could tell this from.
        assert f.log() == [], "the page saw keys of the list"
        assert f.js("document.activeElement.id + document.hasFocus()") == "texttrue"
        assert f.value("text") == "ap", "a selection does not change the field"

        f.keys("Down", "Return")
        f.closed("Return takes the entry")
        assert f.value("text") == "apricot"
        assert (seen := f.log()) == filled("ap", "apricot"), seen
        assert f.js("[$('text').selectionStart, $('text').selectionEnd].join()") == "7,7"

        # Return without a selection belongs to the page.
        f.keys("BackSpace")
        f.shows("apricot")
        f.log()
        f.keys("Return")
        until(lambda: "submit" in f.log(), "Return submits the form")
        f.leave_field()

        # Escape closes the list first and only then leaves insert mode.
        f.insert("text")
        f.js("$('text').value = ''; 1")
        f.keys("b")
        f.shows("banana")
        f.log()
        f.keys("Escape")
        f.closed("Escape closes the list")
        assert f.mode() == "INSERT", f.mode()
        assert f.log() == [], "the page saw Escape"
        assert f.value("text") == "b"
        f.keys("Down")
        f.shows("banana", why="Down opens it again")
        f.keys("Escape", "Escape")
        until(lambda: f.mode() != "INSERT", "the second Escape leaves insert mode")
        assert f.value("text") == "b"

        # No text, no list; Down shows all of it, Up too.
        f.insert("text")
        f.js("$('text').value = 'b'; $('text').setSelectionRange(1, 1); 1")
        f.keys("BackSpace")
        f.stays_closed("an empty field does not open the list by itself")
        f.keys("Up")
        f.shows(*FRUIT, why="Up opens the list of an empty field")
        f.keys("x")
        f.closed("nothing matches")
        f.keys("BackSpace")
        f.stays_closed("emptied")
        f.keys("Down", "Up")
        f.shows(*FRUIT[:-1], "*grape")

        # Tab takes the entry and still moves on.
        f.log()
        f.keys("Tab")
        f.closed("Tab closes the list")
        assert f.value("text") == "grape"
        assert (seen := f.log())[:4] == filled("", "grape"), seen
        assert seen[4].startswith("keydown Tab KeyboardEvent true"), seen
        assert f.js("document.activeElement.id") == "label"

        # Shift, Control and Alt.
        f.insert("text")
        f.js("$('text').value = 'ap'; $('text').setSelectionRange(2, 2); 1")
        f.keys("Down", "Down")
        f.shows("*apple", "apricot", "grape")
        f.keys("Shift+Tab")
        f.closed("Shift+Tab closes the list")
        assert f.value("text") == "apple"

        # The caret has to be at the end, or it is not a new word.
        f.insert("text")
        f.js("$('text').value = 'pple'; $('text').setSelectionRange(0, 0); 1")
        f.keys("a")
        assert f.value("text") == "apple"
        f.stays_closed("text put in the middle does not open the list")


def mouse(binary, shots):
    with fields(binary) as f:
        f.click("text")
        box = f.is_open("a click opens the list")
        f.shows(*FRUIT)
        field = f.rect("text")
        assert abs(box[0] - field[0]) <= 1 and abs(box[1] - field[3]) <= 1, (box, field)
        assert abs((box[2] - box[0]) - (field[2] - field[0])) <= 2, (box, field)
        f.click("text")
        f.shows(*FRUIT, why="another click in the field keeps the list")
        f.log()

        row = (box[3] - box[1] - 2) / len(FRUIT)
        middle = lambda i: (box[0] + 60, round(box[1] + 1 + row * (i + 0.5)))
        for i in (1, 2):
            f.menus.move(*middle(i))
            time.sleep(0.05)
        f.shows("apple", "apricot", "*banana", "cherry", "grape", why="the pointer selects")
        assert f.log() == [], "the page saw the pointer"
        assert not f.js("$('text').matches(':hover')")
        # Out of the list again: no selection.
        f.menus.move(round(field[0] + 50), round(field[1] + 5))
        f.shows(*FRUIT, why="leaving the list clears the selection")
        f.menus.click(*middle(3), hold=0.03)
        f.closed("a click takes the entry")
        assert f.value("text") == "cherry"
        assert (seen := f.log()) == filled("", "cherry"), seen
        assert f.js("document.activeElement.id") == "text", "the field keeps the focus"

        # The arrow at the end of the field.
        f.js("$('text').value = ''; document.activeElement.blur(); 1")
        left, top, right, bottom = f.rect("text")
        f.menus.click(round(right - 12), round((top + bottom) / 2), hold=0.03)
        f.shows(*FRUIT, why="the arrow opens the list")

        # Ways to close it.
        f.menus.click(round(left + 300), round(bottom + 5))
        f.closed("a click elsewhere closes it")
        f.click("text")
        f.is_open()
        f.click("rtl")  # Below the open list.
        f.shows("de Germany", "fr France", "pa Panama", '<b>"x</b></script> Markup',
                why="the next field's own list")
        f.click("plain")
        f.closed("a field without a list")
        # The shell draws its menu inside the window.
        f.click("text", button=3)
        f.stays_closed("the right button opens only the page's menu")
        f.keys("Escape")
        f.click("text")
        f.is_open()
        f.click("text", button=3)
        f.closed("the right button closes the list")
        f.keys("Escape")

        f.click("text")
        f.is_open()
        x, y = f.origin()
        f.menus.move(round(x + 400), round(y + 400))
        for _ in range(2):
            xtest.fake_input(f.native.x, X.ButtonPress, 5)
            xtest.fake_input(f.native.x, X.ButtonRelease, 5)
        f.native.x.sync()
        f.closed("the wheel closes it")
        f.js("scrollTo(0, 0); 1")
        time.sleep(0.4)
        f.click("text")
        f.is_open()
        f.js("scrollTo(0, 40); 1")
        f.closed("scrolling closes it")
        f.js("scrollTo(0, 0); 1")

        # The wheel over the list moves the list.
        f.click("many")
        box = f.is_open()
        assert f.b.js(f.tab, "innerHeight") > 0 and box[3] - box[1] < 600, box
        before = f.native.shot().crop(box)
        f.menus.move(box[0] + 40, box[1] + 60)
        for _ in range(3):
            xtest.fake_input(f.native.x, X.ButtonPress, 5)
            xtest.fake_input(f.native.x, X.ButtonRelease, 5)
        f.native.x.sync()
        until(lambda: f.native.shot().crop(box) != before, "the list scrolls")
        assert f.js("scrollY") == 0
        f.is_open("a list that stays")


def shell(binary, shots):
    """In the shell's normal mode, the keys of an open list are the list's."""
    with fields(binary) as f:
        assert f.mode() != "INSERT", f.mode()
        f.click("text")
        f.shows(*FRUIT)
        mode = f.mode()
        assert mode != "INSERT", mode
        f.log()
        f.keys("Return")
        time.sleep(0.2)
        assert f.log() == [], "Return is not the page's in normal mode"
        f.shows(*FRUIT)
        f.keys("Down", "Down")
        f.shows("apple", "*apricot", *FRUIT[2:])
        assert f.js("scrollY") == 0
        f.keys("Return")
        f.closed("Return takes the entry in normal mode")
        assert f.value("text") == "apricot"
        assert (seen := f.log()) == filled("", "apricot"), seen
        assert f.mode() == mode

        f.js("$('text').value = ''; 1")
        f.click("text")
        f.is_open()
        f.keys("Escape")
        f.closed("Escape closes the list in normal mode")
        assert f.mode() == mode and f.js("document.activeElement.id") == "text"
        f.click("text")
        f.is_open()
        f.keys("i")
        until(lambda: f.mode() == "INSERT", "insert mode with an open list")
        f.keys("b")
        f.shows("banana")
        assert f.value("text") == "b"


def live(binary, shots):
    with fields(binary) as f:
        f.insert("live")
        f.keys("a")
        f.stays_closed("an empty list")
        f.js("$('fresh').innerHTML = '<option>alpha<option>beta<option>xyz'; 1")
        f.shows("alpha", "beta", why="entries that come later open the list")
        f.keys("Down", "Down")
        f.shows("alpha", "*beta")
        f.js("$('fresh').insertAdjacentHTML('afterbegin', '<option>gamma'); 1")
        f.shows("gamma", "alpha", "*beta", why="the selection stays with its entry")
        f.js("$('fresh').lastElementChild.previousElementSibling.remove(); 1")
        f.shows("gamma", "alpha")
        f.js("$('fresh').querySelector('option').value = 'delta a'; 1")
        f.shows("delta a gamma", "alpha")
        f.js("$('fresh').innerHTML = ''; 1")
        f.closed("no entries, no list")
        f.js("$('fresh').innerHTML = '<option>again'; 1")
        f.shows("again")
        f.keys("Escape")
        f.closed("Escape")
        f.js("$('fresh').innerHTML = '<option>against'; 1")
        f.stays_closed("a page cannot bring back a closed list")

        # The page takes something away.
        for why, change, undo in (
                ("list attribute", "$('live').removeAttribute('list')",
                 "$('live').setAttribute('list', 'fresh')"),
                ("disabled", "$('live').disabled = true", "$('live').disabled = false"),
                ("read-only", "$('live').readOnly = true", "$('live').readOnly = false"),
                ("type", "$('live').type = 'checkbox'", "$('live').type = 'text'"),
                ("display", "$('live').style.display = 'none'", "$('live').style.display = ''"),
                ("datalist", "window.old = $('fresh'), old.remove()",
                 "document.body.append(old)"),
                ("field", "window.old = $('live'), old.remove()",
                 "$('text').form.after(old)")):
            f.click("live")
            f.is_open(f"a list before {why}")
            f.js(change + "; 1")
            f.closed(f"a change of {why} closes it")
            f.js(undo + "; 1")

        # Script cannot open it, not even through the events it can send.
        f.js("""$('text').focus(); $('text').value = 'a';
            $('text').dispatchEvent(new KeyboardEvent('keydown', {key: 'ArrowDown', bubbles: true}));
            $('text').dispatchEvent(new MouseEvent('mousedown', {bubbles: true}));
            $('text').click(); 1""")
        f.stays_closed("events sent by script")

        # The field moves: so does the list.
        f.click("text")
        first = f.is_open()
        f.js("$('text').form.style.marginTop = '90px'; 1")
        until(lambda: f.boxes() and f.boxes()[0][1] - first[1] in range(60, 100),
              "the list follows its field")
        f.leave_field()


def kinds(binary, shots):
    with fields(binary) as f:
        for kind in ("search", "url", "tel"):
            f.js(f"$('text').type = '{kind}'; $('text').value = ''; 1")
            f.insert("text")
            f.keys("c", "Down", "Down", "Return")
            f.closed(kind)
            assert f.value("text") == "cherry", (kind, f.value("text"))
        f.js("$('text').type = 'text'; 1")

        f.insert("label")
        f.keys("f", "r", "a")
        f.shows("fr France", why="labels are searched too")
        f.keys("Down", "Return")
        assert f.value("label") == "fr", "the value goes into the field"

        # An address list completes the part after the last comma.
        f.insert("email")
        f.keys("b")
        f.shows("bob@b.test")
        f.keys("Down", "Return")
        f.closed("one address")
        f.keys("comma", "a", "n")
        f.shows("ann@a.test")
        f.keys("Down", "Return")
        f.closed("two addresses")
        assert f.value("email") == "bob@b.test,ann@a.test"

        # Up and Down count in a number field; Alt+Down opens its list.
        f.insert("number")
        f.keys("Down")
        f.stays_closed("Down counts")
        assert f.value("number") == "-5"
        f.js("$('number').value = ''; 1")
        alt = f.native.x.keysym_to_keycode(XK.XK_Alt_L)
        xtest.fake_input(f.native.x, X.KeyPress, alt)
        f.keys("Down")
        xtest.fake_input(f.native.x, X.KeyRelease, alt)
        f.native.x.sync()
        f.shows("10", "20", "30")
        f.keys("Down", "Down", "Return")
        f.closed("number")
        assert f.value("number") == "20"

        # maxlength cuts, as in Chrome.
        f.js("$('text').maxLength = 4; $('text').value = ''; 1")
        f.insert("text")
        f.keys("c", "Down", "Down", "Return")
        f.closed("maxlength")
        assert f.value("text") == "cher"

        # showPicker() needs a real click, and works without focus.
        assert f.js("""(() => { try { $('text').showPicker(); return 'opened'; }
                       catch (e) { return e.name; } })()""") in ("opened", "NotAllowedError")
        f.leave_field()


def held(binary, shots):
    """A held Down moves on steadily; the page sees none of it."""
    with fields(binary) as f:
        f.insert("many")
        f.js("""window.gaps = [0]; let last = performance.now();
            (function tick() { const now = performance.now();
              gaps.push(now - last); last = now; requestAnimationFrame(tick); })(); 1""")
        f.keys("e")
        f.is_open()
        f.log()
        down = f.native.x.keysym_to_keycode(XK.XK_Down)
        rate, count = 1 / 60, 200
        start = time.monotonic()
        xtest.fake_input(f.native.x, X.KeyPress, down)
        for i in range(1, count):
            time.sleep(max(0, start + i * rate - time.monotonic()))
            # A repeating key, as the X server sends it.
            xtest.fake_input(f.native.x, X.KeyRelease, down)
            xtest.fake_input(f.native.x, X.KeyPress, down)
            f.native.x.sync()
        sent = time.monotonic() - start
        xtest.fake_input(f.native.x, X.KeyRelease, down)
        f.native.x.sync()
        until(lambda: f.entries()[count - 1].startswith("*"), "every repeat counted", 5)
        behind = time.monotonic() - start - sent
        assert behind < 1.5, f"{behind:.2f} s behind the key"
        assert f.log() == [], "the page saw the held key"
        gaps = sorted(f.js("window.gaps"))
        print(f"  held: {count} steps in {sent:.1f} s, selection {behind * 1000:.0f} ms behind "
              f"(with reading it); page frames median {gaps[len(gaps) // 2]:.1f} ms")
        f.keys("Return")
        f.closed("held")
        assert f.value("many") == f"entry {count - 1}"


def busy(binary, shots):
    """Keys that wait while a slow page handles the edit before them."""
    cases = (  # Keys before, keys at once, the text after them, and its list.
        ("a", ("p", "Down"), "ap", ["*apple", "apricot", "grape"]),
        ("a", ("p", "Down", "Return"), "apple", None),
        ("", ("a", "Down"), "a", ["*apple", "apricot", "banana", "grape"]),
        ("", ("a", "Down", "Down", "Return"), "apricot", None),
    )
    with fields(binary) as f:
        f.js("""$('text').oninput = () => {
            for (const end = performance.now() + window.slow; performance.now() < end;); }; 1""")
        for before, keys, text, entries in cases:
            f.js("window.slow = 0; $('text').value = ''; 1")
            f.insert("text")
            if before:
                f.keys(before)
                f.is_open(f"a list before {keys}")
            f.js("window.slow = 400; 1")
            f.log()
            for key in keys:
                f.native.press(f.window, key)
            time.sleep(1)
            until(lambda: f.value("text") == text, f"{text!r} after {keys}", 5)
            if entries:
                f.shows(*entries, why=f"{entries} after {keys}")
            else:
                f.closed(f"no list after {keys}")
            assert "submit" not in (seen := f.log()), (keys, seen)
            f.leave_field()

        # What was selected before the edit is not taken.
        f.js("window.slow = 0; $('text').value = ''; 1")
        f.insert("text")
        f.keys("a", "Down")
        f.shows("*apple", "apricot", "banana", "grape")
        f.js("window.slow = 400; 1")
        f.log()
        for key in ("p", "Return"):
            f.native.press(f.window, key)
        until(lambda: "submit" in f.log(), "Return belongs to the page after an edit")
        assert f.value("text") == "ap", f.value("text")


def composing(binary, shots):
    """Keys that belong to an input method are not the list's."""
    with fields(binary) as f:
        f.insert("text")
        f.keys("a", "Down")
        f.shows("*apple", "apricot", "banana", "grape")
        f.log()
        for name, code in (("ArrowDown", 40), ("Enter", 13), ("PageDown", 34)):
            f.call("Input.dispatchKeyEvent", type="rawKeyDown", key="Process", code=name,
                   windowsVirtualKeyCode=229, nativeVirtualKeyCode=code)
            f.call("Input.dispatchKeyEvent", type="keyUp", key="Process", code=name,
                   windowsVirtualKeyCode=229, nativeVirtualKeyCode=code)
        assert len(seen := [e for e in f.log() if "Process" in e]) == 6, seen
        f.shows("*apple", "apricot", "banana", "grape")
        f.call("Input.imeSetComposition", text="p", selectionStart=1, selectionEnd=1)
        f.shows("apple", "apricot", "grape", why="the text being composed counts")
        f.log()
        f.call("Input.dispatchKeyEvent", type="rawKeyDown", key="ArrowDown", code="ArrowDown",
               windowsVirtualKeyCode=40)
        assert any("keydown ArrowDown" in e for e in f.log()), "a key during a composition"
        f.call("Input.insertText", text="p")
        f.shows("apple", "apricot", "grape")
        f.keys("Down", "Return")
        f.closed("composed")
        assert f.value("text") == "apple", f.value("text")


def frames(binary, shots):
    with fields(binary, "/frames", ("--site-per-process",)) as f:
        x, y = f.origin()

        def in_frame(name, code):
            tree = f.b.json("frame-tree", f.tab)["frames"]
            frame, = [t for t in tree if not t["main"] and
                      ("localhost" in t["url"]) == (name == "cross")]
            reply = f.b.json("frame-js-base64", f.tab, frame["id"],
                             base64.b64encode(code.encode()).decode())
            assert reply["ok"], reply
            return reply["result"]
        # The second frame moves up when the first one is gone.
        for name in ("same", "cross"):
            spot = x + 50, y + 30
            f.menus.click(*spot, hold=0.03)
            box = f.is_open(f"a list in the {name}-site frame")
            assert abs(box[0] - (x + 20)) <= 1 and 0 < box[1] - (y + 20) < 40, box
            f.keys("Down", "Down", "Return")
            f.closed(name)
            assert in_frame(name, "$('text').value") == "apricot"
            assert in_frame(name, "log.filter(e => e.startsWith('change')).length") == 1
            # The page around the frame scrolls: the list cannot stay.
            in_frame(name, "$('text').value = ''; 1")
            f.menus.click(*spot, hold=0.03)
            f.is_open()
            f.js("scrollTo(0, 60); 1")
            f.closed(f"the page around the {name}-site frame scrolls")
            f.js("scrollTo(0, 0); 1")
            time.sleep(0.4)
            f.menus.click(*spot, hold=0.03)
            f.is_open()
            f.menus.click(round(x + 700), round(y + 300), hold=0.03)
            f.closed("a click in the page around the frame")
            f.menus.click(*spot, hold=0.03)
            f.is_open()
            f.js(f"document.getElementsByName('{name}')[0].remove(); 1")
            f.closed("the frame goes away")


def leaving(binary, shots):
    with fields(binary) as f:
        def reopen():
            f.click("text")
            f.is_open()
        reopen()
        left, top, right, bottom = f.native.bounds(f.window)
        w = f.native.x.create_resource_object("window", f.window)
        w.configure(width=right - left - 60, height=bottom - top - 40)
        f.native.x.sync()
        f.closed("a resize closes it")
        f.corner = None
        reopen()
        w.configure(x=left + 25, y=top + 15)
        f.native.x.sync()
        f.closed("a moved window closes it")
        f.corner = None
        reopen()
        other = f.b.json("open-background-tab", f.address + "/other")["tabs"][-1]["id"]
        f.is_open("a tab opened behind keeps the list")
        f.b.ipc("tab-focus", other)
        f.closed("another tab closes it")
        f.b.ipc("tab-focus", f.tab)
        until(lambda: f.js("document.visibilityState") == "visible", "the first tab again")
        f.stays_closed("back in the first tab")
        reopen()
        f.js("document.body.style.zoom = 1.5; 1")
        f.is_open("a zoomed page keeps its list")
        f.leave_field()
        f.js("document.body.style.zoom = ''; 1")
        reopen()
        f.js("location.href = '/other'; 1")
        f.closed("a navigation closes it")


def looks(binary, shots):
    """Direction, zoom, place on the screen and accessibility; pictures with --shots."""
    # The page's own dark mode, and the shell's shader over a light page.
    for scheme, switches in (("light", ()), ("dark", ()),
                             ("shader", ("--vimbrowser-shader=on",))):
        with fields(binary, switches=switches) as f:
            f.js(f"""$('text').value = ''; document.documentElement.style.cssText =
                '{"color-scheme: dark; background: #202124" if scheme == "dark"
                  else "background: white"}'; 1""")
            combos = lambda: [p for r, n, p in f.nodes() if r == "combobox"]
            assert {p.get("expanded") for p in combos()} == {False}, combos()
            f.click("label")
            box = f.is_open()
            assert [p.get("expanded") for p in combos()].count(True) == 1, combos()
            f.keys("Down", "Down")
            f.shows("de Germany", "*fr France", "pa Panama", '<b>"x</b></script> Markup')
            # Dark and light by how the entries' own background looks.
            pixel = f.native.shot().getpixel((box[0] + 80, box[3] - 5))
            assert (sum(pixel) > 384) == (scheme == "light"), (scheme, pixel)
            if shots:
                f.native.shot().save(shots / f"{scheme}-label.png")
            f.click("rtl")
            box, field = f.is_open(), f.rect("rtl")
            assert abs(box[2] - field[2]) <= 1, (box, field)
            if shots:
                f.native.shot().save(shots / f"{scheme}-rtl.png")
            # At the bottom of the screen it opens upwards.
            f.leave_field()
            f.js("""document.body.append($('text')); $('text').style.cssText =
                'position:fixed;left:10px;bottom:2px'; 1""")
            f.click("text")
            box, field = f.is_open(), f.rect("text")
            assert abs(box[3] - field[1]) <= 1 and box[1] >= 0, (box, field)
            f.leave_field()
            f.click("many")
            box = f.is_open()
            if shots:
                f.keys("Down")
                f.native.shot().save(shots / f"{scheme}-many.png")
            height = f.native.root.get_geometry().height
            assert 0 <= box[1] and box[3] <= height, box
            f.leave_field()
    for zoom in ("1.5", "2"):
        with fields(binary, switches=(f"--force-device-scale-factor={zoom}",),
                    screen="1600x1200x24") as f:
            f.click("text")
            box, field = f.is_open(), f.rect("text")
            scale = f.js("devicePixelRatio")
            assert abs(box[0] - field[0] * 1) <= 2 * scale, (box, field)
            f.shows(*FRUIT)
            if shots:
                f.native.shot().save(shots / f"zoom-{zoom}.png")


CHECKS = (keyboard, mouse, shell, live, kinds, held, busy, composing, frames, leaving, looks)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("checks", nargs="*", metavar="CHECK",
                        help=", ".join(c.__name__ for c in CHECKS))
    parser.add_argument("--shots", type=Path)
    args = parser.parse_args()
    if unknown := set(args.checks) - {c.__name__ for c in CHECKS}:
        parser.error(f"unknown check: {unknown}")
    if args.shots:
        args.shots.mkdir(parents=True, exist_ok=True)

    def attempt(check):
        try:
            check(args.binary, args.shots)
        except Exception:
            return f"FAILED {check.__name__}\n{traceback.format_exc()}"
    chosen = [c for c in CHECKS if not args.checks or c.__name__ in args.checks]
    with ThreadPoolExecutor(5) as pool:
        failures = [r for r in pool.map(attempt, chosen) if r]
    if failures:
        raise SystemExit("\n".join(failures))
    print("ok", *(c.__name__ for c in chosen))


if __name__ == "__main__":
    main()
