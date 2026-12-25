#!/usr/bin/env python3
"""Run scripts/test-engine-pdf.py [build-source] on Linux after packaging.

Requires Xvfb, python3-xlib and Pillow. Uses disposable profiles, a loopback
HTTP server and a private display. Exercises the real browser, viewer frame,
PDFium renderer, form scripts, per-profile permissions and downloads.

On a staged Mac or Linux build, --viewer-only checks PDF hints and scrolling
using the tab's own pixels. No desktop capture or real profile is involved.
"""
import argparse
import base64
import gzip
import http.server
import io
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import threading
import time

VIEWER = "chrome-extension://mhjfbmdgcfjbbpaeojofohoefgiehjai/index.html"
PLAIN = """typeof Mojo === 'undefined' &&
    !['tabs','pdfViewerPrivate','fileSystem','mimeHandlerPrivate','resourcesPrivate']
        .some(k => window.chrome?.[k]) && !window.viewer?.browserApi"""
READY = """window.viewer?.loadProgress_ === 100 &&
    viewer.browserApi.getStreamInfo().allowJavascript &&
    !viewer.browserApi.getStreamInfo().allowLocalFiles &&
    !window.chrome?.tabs && !window.chrome?.pdfViewerPrivate"""

# HTML exposes fixed compatibility aliases. A plugin's own MIME wrappers refer
# back to that alias, while navigator.mimeTypes refers to the first plugin.
PDF_ALIASES = """(() => {
    const types = ['application/pdf', 'text/pdf'];
    const names = ['PDF Viewer', 'Chrome PDF Viewer', 'Chromium PDF Viewer',
                   'Microsoft Edge PDF Viewer', 'WebKit built-in PDF'];
    const m = navigator.mimeTypes, p = navigator.plugins;
    const valid = (mime, type, plugin) => mime?.type === type &&
        mime.suffixes === 'pdf' && mime.description === 'Portable Document Format' &&
        mime.enabledPlugin === plugin;
    return navigator.pdfViewerEnabled && navigator.plugins === p &&
        navigator.mimeTypes === m && p.length === 5 && m.length === 2 &&
        Object.keys(p).join() === '0,1,2,3,4' && Object.keys(m).join() === '0,1' &&
        p.item(5) === null && m.item(2) === null && p.namedItem('unknown') === null &&
        !('application/x-google-chrome-pdf' in m) &&
        m.namedItem('application/x-google-chrome-pdf') === null &&
        names.every((name, i) => {
            const plugin = p.item(i);
            return plugin?.name === name && plugin === p[i] && plugin === p[name] &&
                plugin === p.namedItem(name) && plugin.filename === 'internal-pdf-viewer' &&
                plugin.description === 'Portable Document Format' && plugin.length === 2 &&
                plugin.item(2) === null && plugin.namedItem('unknown') === null &&
                types.every((type, j) => valid(plugin[j], type, plugin) &&
                    valid(plugin.namedItem(type), type, plugin));
        }) && types.every((type, j) => valid(m[j], type, p[0]) &&
            m[j] === m.item(j) && m[j] === m[type] && m[j] === m.namedItem(type));
})()"""


def make_pdf(padding=0):
    # The marker is assembled at runtime. Its presence in a serialized PDF
    # proves that PDFium ran the document script and retained the form edit.
    text = b"BT /F1 26 Tf 72 700 Td (Document isolation) Tj ET"
    objects = [
        b"<</Type/Catalog/Pages 2 0 R/OpenAction 7 0 R/AcroForm"
        b"<</Fields[6 0 R 8 0 R]/DR<</Font<</Helv 5 0 R>>>>/DA(/Helv 12 Tf 0 g)>>>>",
        b"<</Type/Pages/Kids[3 0 R]/Count 1>>",
        b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents 4 0 R"
        b"/Resources<</Font<</F1 5 0 R>>>>/Annots[6 0 R 8 0 R]>>",
        b"<</Length %d>>stream\n" % len(text) + text + b"\nendstream",
        b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>",
        b"<</Type/Annot/Subtype/Widget/FT/Tx/T(name)/F 4/P 3 0 R"
        b"/Rect[72 600 372 630]/DA(/Helv 12 Tf 0 g)>>",
        b"<</S/JavaScript/JS(this.getField('name').value='VB'+(200+76)+'TEST';)>>",
        b"<</Type/Annot/Subtype/Widget/FT/Tx/T(other)/F 4/P 3 0 R"
        b"/Rect[72 510 372 550]/DA(/Helv 12 Tf 0 g)>>",
    ]
    if padding:
        # An unreferenced stream exercises the partial final save block without
        # changing page contents or invalidating the cross-reference offsets.
        objects.append(b"<</Length %d>>stream\n" % padding +
                       b"x" * padding + b"\nendstream")
    return write_pdf(objects)


def write_pdf(objects):
    data = bytearray(b"%PDF-1.7\n")
    offsets = []
    for i, body in enumerate(objects, 1):
        offsets.append(len(data))
        data += b"%d 0 obj\n" % i + body + b"\nendobj\n"
    xref = len(data)
    data += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objects) + 1)
    data += b"".join(b"%010d 00000 n \n" % o for o in offsets)
    data += b"trailer\n<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % (
        len(objects) + 1, xref)
    return bytes(data)


def links_pdf(base):
    """Five pages, each with one link to /linked-N in a different place."""
    count = 5
    # Uneven bars and text, so that misplaced pixels show.
    content = b"BT /F1 9 Tf 300 780 Td 0 -11 TD " + b"".join(
        b"(Line %d %s) Tj T* " % (i, b"x" * (i * 7 % 23)) for i in range(68)) + b"ET\n" + b"".join(
        b".%d .%d .5 rg %d %d 40 %d re f\n" % (i % 9 + 1, i * 4 % 9 + 1, 20 + i * 13 % 200, i * 19, i % 7 + 3)
        for i in range(41))
    objects = [b"<</Type/Catalog/Pages 2 0 R>>",
               b"<</Type/Pages/Count %d/Kids[%s]>>" % (
                   count, b" ".join(b"%d 0 R" % (5 + i) for i in range(count))),
               b"<</Length %d>>stream\n" % len(content) + content + b"\nendstream",
               b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>"]
    for i in range(count):
        left, bottom, right, top = link_rect(i)
        objects.append(
            b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents 3 0 R"
            b"/Resources<</Font<</F1 4 0 R>>>>/Annots[<</Type/Annot"
            b"/Subtype/Link/Border[0 0 0]/Rect[%d %d %d %d]"
            b"/A<</S/URI/URI(%s/linked-%d)>>>>]>>" % (
                left, bottom, right, top, base.encode(), i))
    return write_pdf(objects)


def link_rect(page):
    return 72, 600 - 40 * page, 272, 630 - 40 * page


# Compares the hint targets with the link positions worked out from the page
# geometry. Returns how many links are wholly in view, or a mismatch.
LINK_TARGETS = """(() => {
    const v = viewer, view = v.viewport_, plugin = v.plugin_.getBoundingClientRect();
    const targets = [...v.shadowRoot.querySelectorAll('.vimbrowser-pdf-link-hint-target')]
        .map(e => [e, e.getBoundingClientRect()]);
    const near = 3 * Math.max(1, view.getZoom());
    let seen = 0;
    for (const [i, [left, bottom, right, top]] of %s.entries()) {
        let [a, b, c, d] = [left / 612, 1 - top / 792, right / 612, 1 - bottom / 792];
        for (let turn = view.getClockwiseRotations(); turn > 0; turn--)
            [a, b, c, d] = [1 - d, a, 1 - b, c];
        const page = view.getPageScreenRect(i);
        const want = [plugin.x + page.x + a * page.width, plugin.y + page.y + b * page.height,
                      plugin.x + page.x + c * page.width, plugin.y + page.y + d * page.height];
        if (want[0] < plugin.left || want[1] < plugin.top ||
            want[2] > plugin.right || want[3] > plugin.bottom) continue;
        const hit = v.shadowRoot.elementFromPoint((want[0] + want[2]) / 2, (want[1] + want[3]) / 2);
        const found = targets.find(([e, r]) => e === hit &&
            [r.left, r.top, r.right, r.bottom].every((n, k) => Math.abs(n - want[k]) <= near));
        if (!found) return JSON.stringify({page: i, want, targets: targets.map(t => t[1])});
        seen++;
    }
    return seen;
})()""" % json.dumps([link_rect(i) for i in range(5)])


PDF = make_pdf()
LARGE_PDF = make_pdf(16_000_123)


def chunked(data, end=b"0\r\n\r\n"):
    return b"%x\r\n" % len(data) + data + b"\r\n" + end


# Response headers, bytes sent before the connection closes, and whether the
# PDF opens. scripts/test-pdf-loader.py covers the same rules without a browser.
BODIES = {
    "/no-length.pdf": ({}, PDF, True),
    "/chunked.pdf": ({"Transfer-Encoding": "chunked"}, chunked(PDF), True),
    "/gzip.pdf": ({"Content-Encoding": "gzip",
                   "Content-Length": str(len(gzip.compress(PDF)))}, gzip.compress(PDF), True),
    # A shortfall within the last 64 KiB is padded, as some servers miscount.
    "/slightly-short.pdf": ({"Content-Length": str(len(PDF) + 100)}, PDF, True),
    "/no-last-chunk.pdf": ({"Transfer-Encoding": "chunked"}, chunked(PDF, b""), True),
    "/truncated.pdf": ({"Content-Length": str(len(LARGE_PDF))}, LARGE_PDF[:8_000_000], False),
    "/cut-chunk.pdf": ({"Transfer-Encoding": "chunked"}, chunked(PDF[:256], b""), False),
    "/huge-length.pdf": ({"Content-Length": "2000000000"}, PDF, False),
    "/empty.pdf": ({"Content-Length": "0"}, b"", False),
}
# These requests fail after the whole PDF was sent. The loader used to drop data
# it had not read when a request failed, so whether they opened depended on how
# soon the connection closed. Let it catch up first.
LATE_CLOSE = {"/slightly-short.pdf", "/no-last-chunk.pdf"}


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/cache.pdf":
            self.protocol_version = "HTTP/1.1"
        if self.path == "/cross-redirect":
            self.send_response(302)
            self.send_header("Location", f"http://localhost:{self.server.server_port}/cross-final.pdf")
            self.end_headers()
            return
        if self.path == "/cache.pdf" and self.headers.get("If-None-Match") == '"pdf-v1"':
            self.send_response(304)
            self.send_header("ETag", '"pdf-v1"')
            self.end_headers()
            self.server.revalidated.set()
            return
        if self.path == "/range.pdf":
            partial = self.headers.get("Range") == "bytes=0-7"
            end = 7 if partial else len(PDF) - 1
            self.send_response(206)
            self.send_header("Content-Type", "application/pdf")
            self.send_header("Accept-Ranges", "bytes")
            self.send_header("Content-Range", f"bytes 0-{end}/{len(PDF)}")
            self.send_header("Content-Length", str(end + 1))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(PDF[:end + 1])
            return
        if self.path == "/redirect":
            self.send_response(302)
            self.send_header("Location", "/streamed")
            self.end_headers()
            return
        if self.path in BODIES:
            headers, body, _ = BODIES[self.path]
            self.protocol_version = "HTTP/1.1"
            self.close_connection = True
            self.send_response(200)
            self.send_header("Content-Type", "application/pdf")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Connection", "close")
            for header in headers.items():
                self.send_header(*header)
            self.end_headers()
            self.wfile.write(body)
            if self.path in LATE_CLOSE:
                self.wfile.flush()
                time.sleep(1)
            return
        if self.path in ("/streamed", "/pending"):
            self.send_response(200)
            self.send_header("Content-Type", "application/pdf")
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            try:
                for i in range(0, len(PDF), 256):
                    chunk = PDF[i:i + 256]
                    self.wfile.write(b"%x\r\n" % len(chunk) + chunk + b"\r\n")
                    if not i and self.path == "/pending":
                        self.server.finish_response.wait(timeout=30)
                self.wfile.write(b"0\r\n\r\n")
            except (BrokenPipeError, ConnectionResetError):
                # The cancellation probe intentionally navigates away.
                pass
            return
        mime = "text/html"
        if self.path == "/sw/worker.js":
            mime = "text/javascript"
            body = b"""self.oninstall = () => self.skipWaiting();
                self.onactivate = event => event.waitUntil(self.clients.claim());
                self.onfetch = event => {
                    if (new URL(event.request.url).pathname !== '/sw/document') return;
                    const data = Uint8Array.from(atob('%s'), c => c.charCodeAt(0));
                    event.respondWith(new Response(data, {headers: {'Content-Type': 'application/pdf'}}));
                };""" % base64.b64encode(PDF)
        elif self.path == "/denied.pdf" and self.server.replace_denied.is_set():
            body = b'<!doctype html><body id="replacement"><iframe src="about:blank"></iframe>'
        elif self.path == "/inline" or self.path.endswith(".pdf"):
            body = {"/large.pdf": LARGE_PDF, "/links.pdf": self.server.links_pdf}.get(
                self.path, PDF)
            mime = "application/pdf"
            if self.path == "/binary.pdf":
                mime = "application/octet-stream"
            elif self.path == "/plain.pdf":
                mime = "text/plain"
        elif self.path == "/disabled":
            body = b"""<!doctype html><title>Disabled</title>
                <embed id="inline" src="/embedded.pdf" type="application/pdf"
                   width="550" height="370">"""
        elif self.path == "/":
            body = f"""<!doctype html><title>Untrusted</title>
                <iframe src="/child"></iframe>
                <embed id="internal" src="/direct.pdf" type="application/x-google-chrome-pdf">
                <iframe src="{VIEWER}"></iframe>
                <iframe sandbox src="/sandboxed.pdf"></iframe>
                <iframe id="frame" src="http://localhost:{self.server.server_port}/one.pdf"
                   width="560" height="360"></iframe>
                <embed id="inline" src="/two.pdf" type="application/pdf"
                   width="550" height="370">""".encode()
        else:
            body = b"<!doctype html><title>Ordinary</title>"
        self.send_response(200)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(body)))
        if self.path == "/cache.pdf":
            self.send_header("Cache-Control", "max-age=0, must-revalidate")
            self.send_header("ETag", '"pdf-v1"')
        elif self.path == "/download.pdf":
            self.send_header("Content-Disposition", 'attachment; filename="download.pdf"')
        elif self.path == "/denied.pdf":
            self.send_header("Cache-Control", "no-store")
            if mime == "application/pdf":
                self.send_header("Content-Security-Policy", "frame-ancestors 'none'")
        elif self.path == "/plain.pdf":
            self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def wait(label, fn, timeout=15):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            value = fn()
            if value:
                print("PASS", label, flush=True)
                return value
        except (subprocess.SubprocessError, ValueError, KeyError) as exc:
            value = str(exc)
        time.sleep(0.15)
    raise AssertionError(f"{label}: last result {value!r}")


def frame_js(ipc, tab, code, frame=None):
    command = ("frame-js-base64", tab, frame) if frame else ("js-base64", tab)
    encoded = base64.b64encode(code.encode()).decode()
    reply = json.loads(ipc(*command, encoded))
    if "result" not in reply:
        raise ValueError(f"JavaScript failed: {json.dumps(reply)}\n{code}")
    return reply["result"]


def check_scrolled_pixels(js, fid, scale, grab):
    """Scrolled pixels must match a full repaint at the same place."""
    from PIL import ImageChops

    def differing(a, b):
        diff = ImageChops.difference(a, b).convert("L").point(lambda v: 255 * (v > 40))
        return diff.histogram()[255]

    def settled():
        first = grab()
        time.sleep(0.5)
        return first if not differing(first, grab()) else None

    place = "JSON.stringify(viewer.viewport_.position)"

    def repaint(zoom, position):
        # Zooming in and back keeps the position and repaints everything.
        js(f"""viewer.viewport_.setZoom({zoom + 0.2}); viewer.viewport_.setZoom({zoom});
            viewer.viewport_.setPosition({position}); 0""", fid)
        assert js(place, fid) == position

    # Start from pixels painted at the top left, then take that edge of
    # the page out of view and back. Its rounding must not change on the
    # way, so each zoom puts the edge at a fraction of a pixel. The pages
    # are wider than the view at the second one.
    for zoom, label, x, y in ((0.7, "down", 0, 7), (0.7, "up", 0, -8),
                              (2.35, "right", 7, 0), (2.35, "left", -8, 0)):
        if label in ("down", "right"):
            js("viewer.viewport_.setPosition({x: 0, y: 0}); 0", fid)
            repaint(zoom, '{"x":0,"y":0}')
        # The plugin frees its paint buffer after two idle seconds.
        time.sleep(2.5)
        before = wait("page settled", settled)
        js(f"""window.steps = 0;
            window.tick = () => {{
                viewer.viewport_.scrollBy({{x: {x}, y: {y}}});
                if (++window.steps < 30) requestAnimationFrame(tick);
            }};
            tick(); 0""", fid)
        wait("scroll steps", lambda: js("window.steps === 30", fid))
        scrolled = wait(f"page settled after scrolling {label}", settled)
        assert differing(before, scrolled) > 1000, "scrolling changed nothing"
        position = js(place, fid)
        assert (position == '{"x":0,"y":0}') == (label in ("up", "left")), position
        repaint(zoom, position)
        wait(f"scrolling {label} matches a full repaint at scale {scale}",
             lambda: differing(scrolled, grab()) < 50)


def check_links(ipc, tab, base, scale, grab):
    def js(code, frame=None):
        return frame_js(ipc, tab, code, frame)

    def frames():
        return json.loads(ipc("frame-tree", tab))["frames"]

    name = f"at scale {scale}"
    ipc("open", tab, base + "/links.pdf")
    fid = wait(f"links PDF {name}", lambda: next((
        f["id"] for f in frames() if f["url"] == VIEWER and
        js("window.viewer?.loadProgress_ === 100 && viewer.viewport_.pageDimensions_"
           ".length === 5", f["id"])), None))
    assert abs(js("devicePixelRatio", fid) - scale) < 0.01

    def placed(label, change, applied="true"):
        js(change + "; 0", fid)

        def matches():
            if not js(applied, fid):
                return False
            seen = js(LINK_TARGETS, fid)
            if not isinstance(seen, (int, float)) or seen < 1:
                raise ValueError(seen)
            return True
        wait(f"link targets {label} {name}", matches)

    placed("on load", "viewer.viewport_.setZoom(0.7)",
           "Math.abs(viewer.viewport_.getZoom() - 0.7) < 0.01")
    # Scrolling within the same pages moves the targets it already has.
    def settled():  # On a busy machine zooming may still have to rebuild them.
        js("""window.target = viewer.shadowRoot.querySelector(
                '.vimbrowser-pdf-link-hint-target'); 0""", fid)
        time.sleep(0.5)
        return js("window.target?.isConnected === true", fid)
    wait(f"link targets stay {name}", settled)
    placed("after scrolling", "viewer.viewport_.scrollBy({x: 0, y: 10})",
           "viewer.viewport_.position.y >= 9")
    kept = js("window.target.isConnected", fid)
    check_scrolled_pixels(js, fid, scale, grab)
    placed("after zooming", "viewer.viewport_.setZoom(0.6)",
           "Math.abs(viewer.viewport_.getZoom() - 0.6) < 0.01")
    placed("on a later page", "viewer.viewport_.goToPage(3)",
           "viewer.viewport_.getMostVisiblePage() === 3")
    # Small enough that whole pages fit in the view, whichever way up.
    placed("in two-page view", "viewer.viewport_.setZoom(0.3);"
           "viewer.pluginController_.setTwoUpView(true)",
           "viewer.viewport_.twoUpViewEnabled()")
    for turns in (1, 2, 3):
        placed(f"after {turns} turns", "viewer.pluginController_.rotateClockwise()",
               f"viewer.viewport_.getClockwiseRotations() === {turns}")
    assert kept, "scrolling rebuilt the link targets"
    print("PASS scrolling keeps the link targets")
    js("viewer.viewport_.goToPage(0); 0", fid)
    placed("before following a link", "0",
           "viewer.viewport_.getMostVisiblePage() < 2")
    js("""viewer.shadowRoot.querySelector(
            '.vimbrowser-pdf-link-hint-target').click(); 0""", fid)
    wait("link target opens its link", lambda: js("location.pathname === '/linked-0'"))


def exercise_viewer(release, base):
    from PIL import Image
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tests"))
    from engine_harness import MAC, launch, release_binary

    # Use the real backing scale on macOS. Linux exercises both pixel ratios.
    for requested in ((None,) if MAC else (1, 2)):
        switches = () if MAC else (f"--force-device-scale-factor={requested}",)
        with launch(release_binary(release), url="about:blank", debugging=False,
                    gpu=MAC, screen="1600x1000x24", switches=switches) as browser:
            tab = browser.json("tabs")["active_tabid"]
            # The Mac window stays hidden while the plugin draws.
            browser.ipc("tab-activity", tab, 300000)
            scale = wait("backing scale", lambda: browser.js(tab, "devicePixelRatio"))
            if requested is not None:
                assert abs(scale - requested) < 0.01, (scale, requested)

            def grab():
                data = base64.b64decode(browser.json("screenshot", tab)["data"], validate=True)
                with Image.open(io.BytesIO(data)) as image:
                    return image.convert("RGB")

            check_links(browser.ipc, tab, base, scale, grab)


def exercise(release, profile, base, server, disabled=False, scale=1):
    downloads = profile / "downloads"
    downloads.mkdir(parents=True)
    if disabled:
        pref = profile / "cef" / "Default" / "Preferences"
        pref.parent.mkdir(parents=True)
        pref.write_text(json.dumps({"plugins": {"always_open_pdf_externally": True}}))
    (profile / "user-dirs.dirs").write_text(f'XDG_DOWNLOAD_DIR="{downloads}"\n')
    env = dict(os.environ, VIMBROWSER_PROFILE_DIR=str(profile),
               VIMBROWSER_IPC=str(profile / "ipc.sock"), XDG_CONFIG_HOME=str(profile))
    read, write = os.pipe()
    xvfb = subprocess.Popen(["Xvfb", "-displayfd", str(write), "-screen", "0",
                             "1600x1000x24", "-nolisten", "tcp"], pass_fds=[write])
    os.close(write)
    browser = tab = None
    try:
        with os.fdopen(read) as ready:
            env["DISPLAY"] = ":" + str(int(ready.readline()))
        browser = subprocess.Popen(["./vimbrowser", "--disable-gpu",
                                    f"--force-device-scale-factor={scale}",
                                    f"--profile-dir={profile}",
                                    base + ("/disabled" if disabled else "/")],
                                   cwd=release, env=env, start_new_session=True)

        def ipc(*args):
            if browser.poll() is not None:
                raise RuntimeError("browser exited")
            return subprocess.check_output(
                ["./vimbrowser-ipc", *map(str, args)], cwd=release, env=env,
                stderr=subprocess.DEVNULL, timeout=5, text=True)

        def frames():
            return json.loads(ipc("frame-tree", tab))["frames"]

        def js(code, frame=None):
            return frame_js(ipc, tab, code, frame)

        def viewers(count):
            tree = frames()
            found = []
            for f in tree:
                if f["url"] != VIEWER:
                    continue
                assert f["out_of_process"], f
                info = js(f"({READY}) && viewer.browserApi.getStreamInfo().originalUrl",
                          f["id"])
                # CEF omits the inner PDF plugin frame from frame-tree.
                # A fully loaded viewer document requires a PDFium reply.
                if info:
                    found.append((f["id"], info))
            return found if len(found) == count else None

        def grab():
            from PIL import ImageGrab
            return ImageGrab.grab(xdisplay=env["DISPLAY"]).convert("RGB")

        tab = wait("startup", lambda: json.loads(ipc("tabs"))["tabs"][0]["id"])
        if scale != 1:
            check_links(ipc, tab, base, scale, grab)
            return
        if disabled:
            wait("disabled PDF embed page", lambda: js(
                "location.pathname === '/disabled' && document.readyState === 'complete'"))
            assert js("""!navigator.pdfViewerEnabled &&
                !navigator.plugins.length && !navigator.mimeTypes.length &&
                navigator.plugins.item(0) === null && navigator.mimeTypes.item(0) === null &&
                !('PDF Viewer' in navigator.plugins) && !('application/pdf' in navigator.mimeTypes) &&
                navigator.plugins.namedItem('Chrome PDF Viewer') === null &&
                navigator.mimeTypes.namedItem('text/pdf') === null &&
                typeof document.getElementById('inline').postMessage === 'undefined'""")
            assert not any(f["url"] == VIEWER for f in frames())
            # Click the actual download control in the placeholder. Its internal
            # HTML does not belong to the embedding page's DOM.
            from Xlib import display, X
            from Xlib.ext import xtest
            from PIL import ImageGrab
            d = display.Display(env["DISPLAY"])
            box, width, height = json.loads(js("""JSON.stringify([
                document.getElementById('inline').getBoundingClientRect(), innerWidth, innerHeight])"""))
            window = d.get_input_focus().focus.get_geometry()
            x = int(window.x + window.width - width + box["x"])
            y = int(window.y + window.height - height + box["y"])
            rect = (x, y, x + int(box["width"]), y + int(box["height"]))

            def button():
                img = ImageGrab.grab(bbox=rect, xdisplay=env["DISPLAY"])
                points = [(i % img.width, i // img.width)
                          for i, (r, _, b) in enumerate(img.getdata()) if b - r > 60]
                if len(points) > 500:
                    return (x + sum(p[0] for p in points) // len(points),
                            y + sum(p[1] for p in points) // len(points))

            bx, by = wait("painted download button", button)
            xtest.fake_input(d, X.MotionNotify, x=bx, y=by)
            xtest.fake_input(d, X.ButtonPress, 1)
            xtest.fake_input(d, X.ButtonRelease, 1)
            d.sync()
            d.close()
            embed_download = downloads / "embedded.pdf"
            wait("placeholder button downloads PDF",
                 lambda: embed_download.exists() and embed_download.read_bytes() == PDF)
            js("location.href='/policy.pdf'; 0")
            download = downloads / "policy.pdf"
            wait("disabled PDF navigation downloads original",
                 lambda: download.exists() and download.read_bytes() == PDF)
            js("""const child = document.createElement('iframe');
                child.src = '/redirect'; document.body.append(child); 0""")
            child = wait("disabled PDF iframe shows a subframe placeholder", lambda: next((
                f for f in frames() if not f["main"] and f["url"].startswith("data:text/html,")
                and js("!!document.getElementById('open-button')", f["id"])), None))
            assert js("origin === 'null' && " + PLAIN, child["id"])
            assert js("location.pathname === '/disabled' && " + PLAIN)
            assert not any(f["url"] == VIEWER for f in frames())
            return

        pair = wait("separate cross-origin iframe and embed viewers", lambda: viewers(2))
        assert js(PDF_ALIASES)
        print("PASS PDF compatibility aliases, enumeration and identity")
        assert js("typeof document.getElementById('internal').postMessage === 'undefined'")
        assert all(f["url"] != base + "/direct.pdf" for f in frames())
        print("PASS browser PDF MIME exposure and direct internal plugin rejection")
        assert {url.rsplit("/", 1)[1] for _, url in pair} == {"one.pdf", "two.pdf"}
        assert len({fid.split('-')[0] for fid, _ in pair} &
                   {f["id"].split('-')[0] for f in frames() if f["url"] != VIEWER}) == 0
        for fid, _ in pair:
            assert js("viewer.browserApi.getStreamInfo().embedded", fid)
        assert js(PLAIN)
        # A viewer has one preconnected document endpoint. Even its own JS
        # must not be able to reach a process-wide broker.
        assert js("""(() => {
            const pipe = Mojo.createMessagePipe();
            try {
                Mojo.bindInterface('pdf.mojom.ViewerHost', pipe.handle0, 'process');
                return false;
            } catch (e) {
                return e.name === 'NotAllowedError';
            } finally {
                pipe.handle1.close();
            }
        })()""", pair[0][0])
        print("PASS viewer cannot use process-wide Mojo interfaces")
        js("""window.loadedMessage = null;
            window.addEventListener('message', e => {
                if (e.origin === 'chrome-extension://mhjfbmdgcfjbbpaeojofohoefgiehjai'
                    && e.data?.type === 'documentLoaded')
                    window.loadedMessage = e.data.load_state;
            });
            document.getElementById('inline').postMessage({type: 'initialize'}); 0""")
        wait("embed postMessage reaches PDF viewer",
             lambda: js("window.loadedMessage === 'success'"))
        # Exercise page scripting with a positive same-origin control and a
        # cross-origin document. The viewer sends 'flush' only after handling
        # the text reply, avoiding a timeout-based assertion of non-delivery.
        js("""window.pdfReplies = [];
            window.addEventListener('message', e => {
                if (e.origin !== 'chrome-extension://mhjfbmdgcfjbbpaeojofohoefgiehjai')
                    return;
                if (e.data === 'flush' || e.data?.type === 'getSelectedTextReply')
                    pdfReplies.push(e.data);
            });
            const cross = document.createElement('embed');
            cross.id = 'cross';
            cross.type = 'application/pdf';
            cross.src = document.getElementById('frame').src.replace('/one.pdf', '/cross.pdf');
            document.body.append(cross); 0""")
        trio = wait("cross-origin embed", lambda: viewers(3))
        for element, path in [('inline', '/two.pdf'), ('cross', '/cross.pdf')]:
            fid = next(fid for fid, url in trio if url.endswith(path))
            js("viewer.overrideSendScriptingMessageForTest(); 0", fid)
            js(f"""window.pdfReplies = [];
                for (const type of ['initialize','selectAll','getSelectedText'])
                    document.getElementById('{element}').postMessage({{type}});
                0""")
            wait(f"{element} processed text request", lambda: js("pdfReplies.at(-1) === 'flush'"))
            replies = json.loads(js("JSON.stringify(pdfReplies)"))
            if element == 'inline':
                assert 'Document isolation' in replies[0]['selectedText'], replies
            else:
                assert replies == ['flush'], replies
        print("PASS cross-origin PDF text withheld")
        js("document.getElementById('cross').remove(); 0")
        wait("cross-origin embed detached", lambda: viewers(2))
        child = next(f for f in frames() if f["url"] == base + "/child")
        assert js(PLAIN, child["id"])
        assert js("document.querySelectorAll('iframe')[1].contentDocument?.URL !== " +
                  json.dumps(VIEWER))
        assert sum(f["url"] == VIEWER for f in frames()) == 2
        print("PASS ordinary top-level, iframe and direct viewer URL isolation")
        assert js(PDF_ALIASES, child["id"])
        assert js("""(() => {
            const subframe = document.querySelector('iframe[src="/child"]');
            const nav = subframe.contentWindow.navigator;
            const mime = nav.mimeTypes[0];
            if (mime.enabledPlugin !== nav.plugins[0] || mime === navigator.mimeTypes[0])
                return false;
            subframe.remove();
            return mime.enabledPlugin === null && mime.type === 'application/pdf';
        })()""")
        print("PASS detached iframe MIME wrapper loses its enabled plugin")
        js("document.getElementById('frame').src='/after'; 0")
        wait("viewer detached on iframe navigation", lambda: viewers(1))
        after = next(f for f in frames() if f["url"] == base + "/after")
        assert js(PLAIN, after["id"])
        js("location.href='/form.pdf'; 0")
        fid = wait("full-page PDF after ordinary web document",
                   lambda: next((fid for fid, url in (viewers(1) or [])
                                 if url == base + "/form.pdf"), None))
        assert not js("viewer.browserApi.getStreamInfo().embedded", fid)
        js("viewer.save_('ORIGINAL'); 0", fid)
        original = downloads / "form.pdf"
        wait("save unmodified PDF", lambda: original.exists() and original.read_bytes() == PDF)
        original.unlink()

        def edit_form(fid, filename, javascript):
            # Focus the second AcroForm field on the private X server.
            # Enter insert mode and type through the real Vimbrowser key path.
            from Xlib import display, X, XK
            from Xlib.ext import xtest

            d = display.Display(env["DISPLAY"])
            # The viewer can report load completion before a foreground tab
            # has presented its first frame and settled its viewport.
            js("""window.formPainted = false;
                requestAnimationFrame(() => requestAnimationFrame(() => {
                    window.formPainted = true;
                })); 0""", fid)
            wait("visible form layout", lambda: js(
                "window.formPainted && viewer.viewport_.getPageScreenRect(0).height > 0", fid))
            page, plugin, width, height = json.loads(js("""JSON.stringify([
                viewer.viewport_.getPageScreenRect(0),
                viewer.plugin_.getBoundingClientRect(), innerWidth, innerHeight])""", fid))
            window = d.get_input_focus().focus.get_geometry()
            x = window.x + window.width - width + plugin["x"] + page["x"] + page["width"] * 180 / 612
            y = window.y + window.height - height + plugin["y"] + page["y"] + page["height"] * (792 - 530) / 792
            xtest.fake_input(d, X.MotionNotify, x=round(x), y=round(y))
            xtest.fake_input(d, X.ButtonPress, 1)
            xtest.fake_input(d, X.ButtonRelease, 1)
            d.sync()
            wait("focus", lambda: js("viewer.formFieldFocus_ === 'text'", fid), 3)
            for ch in "i12345":
                key = d.keysym_to_keycode(XK.string_to_keysym(ch))
                xtest.fake_input(d, X.KeyPress, key)
                xtest.fake_input(d, X.KeyRelease, key)
            d.sync()
            xtest.fake_input(d, X.MotionNotify, x=round(x), y=round(y + 80))
            xtest.fake_input(d, X.ButtonPress, 1)
            xtest.fake_input(d, X.ButtonRelease, 1)
            d.sync()
            wait("user edited", lambda: js("viewer.hasEdits_", fid), 4)
            d.close()
            js("viewer.save_('EDITED'); 0", fid)
            saved = downloads / filename
            wait("edited PDF download", saved.exists)
            data = saved.read_bytes()
            marker = "VB276TEST"
            assert b"12345" in data, "missing typed value"
            assert data.startswith(b"%PDF-")
            ran_script = any(
                raw in data or raw.hex().encode() in data.lower()
                for raw in (marker.encode(), marker.encode("utf-16-be")))
            assert ran_script == javascript, (filename, ran_script)

        edit_form(fid, "form.pdf", True)
        print("PASS PDF JavaScript and serialized AcroForm value")
        js("viewer.browserApi.navigateInCurrentTab(" + json.dumps(base + "/done") + "); 0", fid)
        wait("viewer link to ordinary document",
             lambda: js("location.pathname === '/done' && " + PLAIN))
        # The viewer navigated without a click, so a further download would count
        # as an automatic one. Start again as the user.
        ipc("open", tab, base + "/done?user")
        wait("page opened by the user",
             lambda: js("location.search === '?user' && " + PLAIN))
        js("location.href='/download.pdf'; 0")
        wait("attachment bypasses viewer", lambda: (downloads / "download.pdf").exists())
        assert (downloads / "download.pdf").read_bytes() == PDF
        assert not any(f["url"] == VIEWER for f in frames())
        # MIME, disposition, and frame policy must take precedence over a URL
        # suffix. A viewer in a legitimate object is the positive control.
        js("""const obj = document.createElement('object');
            obj.type = 'application/pdf';
            obj.data = '/inline';
            document.body.append(obj);
            const fr = document.createElement('iframe');
            fr.onload = () => { window.deniedLoaded = true; };
            fr.src = '/denied.pdf';
            document.body.append(fr); 0""")
        wait("object handled by MIME without PDF suffix", lambda: viewers(1))
        assert js("typeof document.querySelector('object').postMessage === 'function'")
        wait("frame-ancestors denial complete", lambda: js("window.deniedLoaded === true"))
        denied = next(f for f in frames() if f["url"] == base + "/denied.pdf")
        assert js("location.protocol === 'chrome-error:' && " + PLAIN, denied["id"])
        assert [url for _, url in viewers(1)] == [base + "/inline"]
        # Reuse the denied frame node and exact URL for HTML with an initial
        # blank child. It must never be treated as a pending PDF embedder.
        server.replace_denied.set()
        js("""document.querySelector('iframe[src="/denied.pdf"]').src = '/denied.pdf'; 0""")
        wait("same-URL replacement is ordinary HTML", lambda: js("""(() => {
            const doc = document.querySelector('iframe[src="/denied.pdf"]').contentDocument;
            return doc?.readyState === 'complete' && doc.body?.id === 'replacement' &&
                doc.querySelector('iframe')?.contentDocument?.URL === 'about:blank';
        })()"""))
        replaced = next(f for f in frames() if f["url"] == base + "/denied.pdf")
        assert js(PLAIN, replaced["id"])
        assert [url for _, url in viewers(1)] == [base + "/inline"]

        js("""(async () => {
            const blob = await (await fetch('/two.pdf')).blob();
            const add = src => {
                const el = document.createElement('embed');
                el.type = 'application/pdf';
                el.src = src;
                document.body.append(el);
            };
            add(URL.createObjectURL(blob));
            const reader = new FileReader();
            reader.onload = () => add(reader.result);
            reader.readAsDataURL(blob);
        })(); 0""")
        docs = wait("blob and data PDF embeds", lambda: viewers(3))
        assert {url.split(":", 1)[0] for _, url in docs} == {"http", "blob", "data"}

        js("location.href='/plain.pdf'; 0")
        wait("PDF suffix never overrides plain text", lambda: js("""
            location.pathname === '/plain.pdf' && document.contentType === 'text/plain' &&
            document.body.innerText.includes('%PDF-1.7')"""))
        assert not any(f["url"] == VIEWER for f in frames())
        ipc("open", tab, base + "/binary.pdf")
        binary = downloads / "binary.pdf"
        wait("octet-stream PDF downloaded", lambda: binary.exists() and binary.read_bytes() == PDF)
        assert js("location.pathname === '/plain.pdf' && " + PLAIN)

        ipc("open", tab, base + "/child")
        wait("ordinary page before cancellation", lambda: js("location.pathname === '/child'"))
        js("""const partial = document.createElement('iframe');
            partial.id = 'partial'; partial.src = '/pending'; document.body.append(partial); 0""")
        try:
            wait("partial stream claimed", lambda: any(
                f["url"] == VIEWER and js(
                    "window.viewer?.browserApi?.getStreamInfo().originalUrl.endsWith('/pending')",
                    f["id"]) for f in frames()))
            js("document.getElementById('partial').src='/after'; 0")
            wait("pending PDF detached before EOF", lambda: any(
                f["url"] == base + "/after" and js(PLAIN, f["id"]) for f in frames()))
            assert not any(f["url"] == VIEWER for f in frames())
        finally:
            server.finish_response.set()
        js("document.getElementById('partial').src='/redirect'; 0")
        wait("replacement iframe follows redirect to streamed PDF", lambda: any(
            u == base + "/streamed" for _, u in (viewers(1) or [])))
        js("location.href='/redirect'; 0")
        wait("top-level redirect to chunked PDF", lambda: any(
            u == base + "/streamed" and not js("viewer.browserApi.getStreamInfo().embedded", fid)
            for fid, u in (viewers(1) or [])))

        def open_pdf(path, expected=None):
            ipc("open", tab, base + path)
            return wait("viewer for " + path, lambda: next((
                fid for fid, url in (viewers(1) or []) if url == (expected or base + path)), None))

        cross_url = base.replace("127.0.0.1", "localhost") + "/cross-final.pdf"
        fid = open_pdf("/cross-redirect", cross_url)
        assert js("viewer.browserApi.getStreamInfo().tabUrl", fid) == cross_url
        ipc("open", tab, base + "/sw/start")
        wait("ordinary document after cross-origin PDF", lambda: js(
            "location.pathname === '/sw/start' && " + PLAIN))
        js("""fetch('/range.pdf', {headers: {Range:'bytes=0-7'}}).then(async r => {
            window.partialOk = r.status === 206 && (await r.text()) === '%PDF-1.7';
        }); 0""")
        wait("range fetch gets PDF bytes, not viewer markup", lambda: js("window.partialOk"))
        js("navigator.serviceWorker.register('/sw/worker.js'); 0")
        wait("service worker controls page", lambda: js("!!navigator.serviceWorker.controller"))
        fid = open_pdf("/sw/document")
        js("viewer.save_('ORIGINAL'); 0", fid)
        worker_file = downloads / "document.pdf"
        wait("service worker PDF retained original bytes",
             lambda: worker_file.exists() and worker_file.read_bytes() == PDF)
        open_pdf("/range.pdf")
        fid = open_pdf("/cache.pdf")
        js("viewer.browserApi.reload(); 0", fid)
        wait("cache validator returned HTTP 304", server.revalidated.is_set)
        wait("new viewer after cache revalidation", lambda: any(
            v != fid and u == base + "/cache.pdf" for v, u in (viewers(1) or [])))

        for path, (_, _, opens) in BODIES.items():
            ipc("open", tab, base + path)
            state = "success" if opens else "failed"
            wait(f"{path} load {state}", lambda: any(
                f["url"] == VIEWER and js(
                    f"window.viewer?.loadState_ === '{state}' && "
                    f"viewer.browserApi.getStreamInfo().originalUrl.endsWith('{path}')",
                    f["id"]) for f in frames()))

        ipc("open", tab, base + "/large.pdf")
        fid = wait("large PDF", lambda: next((
            fid for fid, url in (viewers(1) or []) if url == base + "/large.pdf"), None))
        js("viewer.save_('ORIGINAL'); 0", fid)
        large = downloads / "large.pdf"
        wait("multi-block original save",
             lambda: large.exists() and large.stat().st_size == len(LARGE_PDF))
        assert large.read_bytes() == LARGE_PDF

        check_links(ipc, tab, base, scale, grab)

        # The same bytes must honor the second profile's own JavaScript rule.
        # A rendered form edit proves that the viewer still works when only
        # document scripts are blocked.
        pref = profile / "cef" / "contexts-blocked" / "Preferences"
        pref.parent.mkdir(parents=True)
        rule = {base + ",*": {"setting": 2}}
        pref.write_text(json.dumps({
            "profile": {"content_settings": {"exceptions": {"javascript": rule}}}
        }))
        tab = json.loads(ipc("open-background-context-tab-brief", "blocked",
                             base + "/restricted.pdf"))["tab"]["id"]
        ipc("tab-focus", tab)
        fid = wait("PDF in a separate context", lambda: next((
            f["id"] for f in frames() if f["url"] == VIEWER and
            js("window.viewer?.loadProgress_ === 100", f["id"])), None))
        assert js("""!viewer.browserApi.getStreamInfo().allowJavascript &&
            viewer.plugin_.getAttribute('javascript') === 'block'""", fid)
        # No script edit was made. An edited-save request is invalid until
        # the user types, and must reject without closing the PDF renderer.
        js("""window.rejectedEmptySave = false;
            viewer.save_('EDITED').catch(() => { window.rejectedEmptySave = true; });
            0""", fid)
        wait("empty edited save rejected", lambda: js("window.rejectedEmptySave", fid))
        assert not (downloads / "restricted.pdf").exists()
        edit_form(fid, "restricted.pdf", False)
        print("PASS PDF JavaScript blocked by context setting, edits still work")
    except Exception:
        if tab and browser.poll() is None:
            print(frames(), file=sys.stderr)
        raise
    finally:
        if browser and browser.poll() is None:
            os.killpg(browser.pid, signal.SIGTERM)
            try:
                browser.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(browser.pid, signal.SIGKILL)
                browser.wait()
        xvfb.terminate()
        xvfb.wait()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, nargs="?",
                        default=Path(__file__).resolve().parents[1] / "build-source")
    parser.add_argument("--viewer-only", action="store_true",
                        help="check links and scrolling using tab screenshots on Linux or macOS")
    args = parser.parse_args()
    if sys.platform != "linux" and not args.viewer_only:
        parser.error("the full test needs Linux and Xvfb, use --viewer-only for macOS")
    with tempfile.TemporaryDirectory(prefix="vb-pdf-") as temp, \
            http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        server.finish_response = threading.Event()
        server.revalidated = threading.Event()
        server.replace_denied = threading.Event()
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            release = args.build.resolve() / "Release"
            base = f"http://127.0.0.1:{server.server_port}"
            server.links_pdf = links_pdf(base)
            if args.viewer_only:
                exercise_viewer(release, base)
            else:
                exercise(release, Path(temp) / "enabled", base, server)
                exercise(release, Path(temp) / "disabled", base, server, disabled=True)
                exercise(release, Path(temp) / "scaled", base, server, scale=2)
        finally:
            server.finish_response.set()
            server.shutdown()
