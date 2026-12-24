"""Real pointer and key input for dialogs on a test's own private Xvfb.

Nothing here can reach another display: it is given the harness browser and
only uses that browser's display. Every click first checks that the pointer is
over the expected window.
"""

import time

from PIL import Image, ImageChops, ImageFilter
from Xlib import X, XK, display
from Xlib.ext import xtest

from engine_harness import until


def active_page(b, path):
    """The active tab once it shows `path` and has painted, ready for a click.

    A page drops clicks that arrive before its first paint. After a restart the
    restored tab can be active first, so use a path that differs from its own.
    """
    # New for each call, so an earlier paint of the same page does not count.
    asked = time.monotonic_ns()

    def ready():
        tabs = b.json("tabs")
        tab = tabs["active_tabid"]
        if not any(t["id"] == tab and t["url"].endswith(path) for t in tabs["tabs"]):
            return None
        tree = b.json("frame-tree", tab)
        if not any(f["main"] and f["url"].endswith(path) for f in tree.get("frames", [])):
            return None
        shown = b.js(tab, f"""(() => {{
            if (document.readyState !== 'complete' ||
                document.visibilityState !== 'visible') return false;
            if (window.paintAsked !== '{asked}') {{
              window.paintAsked = '{asked}';
              requestAnimationFrame(() => requestAnimationFrame(
                  () => {{ window.painted = '{asked}'; }}));
            }}
            return window.painted === '{asked}'; }})()""")
        return (tab, tree) if shown else None
    return until(ready, f"active, painted {path}")


def box(mask):
    """Bounding box of a mask and how much of it is set, ignoring stray pixels."""
    found = mask.filter(ImageFilter.MinFilter(3)).getbbox()
    if not found:
        return None, 0
    width, height = found[2] - found[0], found[3] - found[1]
    return found, mask.crop(found).histogram()[255] / (width * height)


def prompt_buttons(before, after):
    """Buttons of a prompt drawn inside the browser window, left to right.

    The prompt is the largest single-colour area that is new since `before`;
    its buttons are the solid button-sized areas inside it.
    """
    channels = ImageChops.difference(before, after).split()
    changed = ImageChops.lighter(ImageChops.lighter(*channels[:2]), channels[2])
    changed = changed.point(lambda v: 255 if v else 0)

    def area(colour):
        solid = Image.new("RGB", after.size, colour)
        r, g, bl = ImageChops.difference(after, solid).split()
        same = ImageChops.lighter(ImageChops.lighter(r, g), bl).point(
            lambda v: 0 if v else 255)
        return ImageChops.multiply(same, changed)

    new = Image.composite(after.convert("RGBA"), Image.new("RGBA", after.size), changed)
    colours = sorted(((n, c[:3]) for n, c in new.getcolors(1 << 24) if c[3]), reverse=True)
    if not colours:
        return []
    card, filled = box(area(colours[0][1]))
    if not card or not (300 <= card[2] - card[0] <= 800 and 100 <= card[3] - card[1] <= 500
                        and filled > 0.5):
        return []
    buttons = []
    for count, colour in colours[1:]:
        if count < 1000:
            break
        inside, filled = box(area(colour).crop(card))
        if inside and filled > 0.6 and 50 <= inside[2] - inside[0] <= 250 \
                and 20 <= inside[3] - inside[1] <= 60:
            buttons.append((card[0] + inside[0], card[1] + inside[1],
                            card[0] + inside[2], card[1] + inside[3]))
    return sorted(buttons)


def focused_button(image, buttons):
    """Index of the one button with a focus ring, else None.

    The ring crosses the few rows just above its button, which are otherwise
    the prompt's own colour.
    """
    ringed = []
    for i, (left, top, right, _) in enumerate(buttons):
        middle = (left + right) // 2
        if len(image.crop((middle - 20, top - 7, middle + 20, top - 2)).getcolors()) > 1:
            ringed.append(i)
    return ringed[0] if len(ringed) == 1 else None


class Input:
    def __init__(self, browser):
        assert browser.display, "needs the harness's private display"
        self.x = display.Display(browser.display)
        self.root = self.x.screen().root

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.x.close()

    def shot(self):
        size = self.root.get_geometry()
        data = self.root.get_image(0, 0, size.width, size.height, X.ZPixmap, 0xffffffff).data
        return Image.frombytes("RGB", (size.width, size.height), data, "raw", "BGRX")

    def bounds(self, window):
        """Left, top, right and bottom on the screen."""
        w = self.x.create_resource_object("window", window)
        size, at = w.get_geometry(), self.root.translate_coords(w, 0, 0)
        return at.x, at.y, at.x + size.width, at.y + size.height

    def focus(self, window):
        self.x.create_resource_object("window", window).set_input_focus(
            X.RevertToParent, X.CurrentTime)
        self.x.sync()

        def focused():
            now = self.x.get_input_focus().focus
            while getattr(now, "id", 0) not in (0, self.root.id):
                if now.id == window:
                    return True
                now = now.query_tree().parent
            return False
        until(focused, "keyboard focus")

    def press(self, window, keys):
        """One key with its modifiers, such as "Tab" or "Shift+Tab"."""
        self.focus(window)
        names = {"Shift": "Shift_L", "Control": "Control_L"}
        codes = [self.x.keysym_to_keycode(XK.string_to_keysym(names.get(k, k)))
                 for k in keys.split("+")]
        assert all(codes), keys
        for code in codes:
            xtest.fake_input(self.x, X.KeyPress, code)
        for code in reversed(codes):
            xtest.fake_input(self.x, X.KeyRelease, code)
        self.x.sync()

    def click(self, window, x, y):
        self.focus(window)
        xtest.fake_input(self.x, X.MotionNotify, x=x, y=y)
        self.x.sync()

        def over():
            at = self.root.query_pointer()
            return (at.root_x, at.root_y) == (x, y) and getattr(at.child, "id", 0) == window
        until(over, "pointer over the dialog")
        time.sleep(0.3)  # Let the toolkit see the pointer arrive.
        assert over(), "another window came up under the pointer"
        for kind in (X.ButtonPress, X.ButtonRelease):
            xtest.fake_input(self.x, kind, 1)
            self.x.sync()

    def prompt(self, before):
        """Buttons of a new in-window prompt, once shown and unchanged for a while."""
        return self.steady_buttons(lambda image: prompt_buttons(before, image))

    def steady_buttons(self, find):
        """The two buttons `find` sees on the screen, once unchanged for a second.

        Prompts ignore clicks in the first half second after they appear.
        """
        seen = [None, 0]

        def steady():
            now = find(self.shot())
            if now != seen[0]:
                seen[:] = now, time.monotonic()
            return now if len(now) == 2 and time.monotonic() - seen[1] > 1 else None
        return until(steady, "prompt with two buttons")

    def prompt_gone(self, before):
        until(lambda: not prompt_buttons(before, self.shot()), "prompt closed")
