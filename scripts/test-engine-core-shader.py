#!/usr/bin/env python3
"""Native shader toggle tests. No access to existing profiles or running tabs.

  xvfb-run -a python3 scripts/test-engine-core-shader.py build-source/Release \
      --pdf build-smoke/smoke.pdf
"""
import argparse
import base64
import http.server
from io import BytesIO
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import tempfile
import threading
import time

from PIL import Image


PAGE = b"""<!doctype html><title>shader-test</title>
<style>
body {margin:0; height:5000px; background:white; color:black}
#pane {position:fixed; top:40px; width:320px; height:105px; overflow:auto}
#pane div {height:1500px; background:white; color:black}
iframe {position:fixed; left:360px; top:20px; width:450px; height:400px}
</style>
<input id=input value="abcdef">
<div id=pane><div><a href="#end">Local page</a></div></div>
<script>
const sample = () => getComputedStyle(document.body).backgroundColor;
const initial=sample();
let beforePaint=null, shown=null;
requestAnimationFrame(()=>{beforePaint=sample()});
addEventListener('pageshow',e=>{shown=[e.persisted,sample()]});
let mutations=0;
new MutationObserver(list=>mutations+=list.length).observe(document.documentElement,
  {attributes:true,attributeFilter:['style']});
const paneNode=document.getElementById('pane');
const inputNode=document.getElementById('input');
function setup() {
  inputNode.focus({preventScroll:true}); inputNode.setSelectionRange(1,4);
  scrollTo(0,651); paneNode.scrollTop=321;
  return read();
}
function read() {
  return [initial,sample(),mutations,scrollY,paneNode.scrollTop,
          document.activeElement===inputNode,inputNode.selectionStart,inputNode.selectionEnd];
}
</script>
"""


class Fixture(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        data = PAGE
        if self.path == '/root':
            data += f'<iframe src="http://localhost:{self.server.server_port}/child"></iframe>'.encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


def wait(check, timeout=15):
    deadline = time.monotonic() + timeout
    last = None
    while time.monotonic() < deadline:
        try:
            last = check()
            if last:
                return last
        except (KeyError, subprocess.CalledProcessError, json.JSONDecodeError) as error:
            last = error
        time.sleep(.05)
    raise TimeoutError(f'condition at line {check.__code__.co_firstlineno}, last result {last}')


def run(release, root, url, pdf, require_cache):
    env = dict(os.environ, VIMBROWSER_PROFILE_DIR=root, VIMBROWSER_IPC=str(root / 'ipc.sock'))
    def start(*args):
        return subprocess.Popen([release/'vimbrowser', '--disable-gpu', f'--profile-dir={root}', *args],
                                cwd=release, env=env, start_new_session=True, stdout=subprocess.DEVNULL)

    def stop(browser):
        if browser.poll() is None:
            os.killpg(browser.pid, signal.SIGTERM)
            try:
                browser.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(browser.pid, signal.SIGKILL)
                browser.wait()

    def ipc(*args):
        raw = subprocess.check_output([release/'vimbrowser-ipc', *map(str, args)],
                                      env=env, text=True, timeout=12)
        return json.loads(raw)

    def tabs():
        return ipc('tabs')['tabs']

    def screenshot(tab):
        return Image.open(BytesIO(subprocess.check_output(
            [release/'vimbrowser-ipc', 'screenshot', str(tab)], env=env, timeout=35))).convert('RGB')

    def match(tab, css_color, points):
        rgb = tuple(map(int, re.findall(r'\d+', css_color)))
        image = screenshot(tab)
        return all(image.getpixel(pt) == rgb for pt in points)

    def pixel_match(tab, css_color):
        # Body below the fixed pane and the same spot in the OOPIF.
        return match(tab, css_color, [(120, 201), (450, 221)])

    def body_match(tab, css_color):
        return match(tab, css_color, [(120, 201)])

    def evaluate(tab, fid, expr):
        # The IPC value converter does not preserve nested JS values.
        code = 'JSON.stringify((' + expr + '))'
        data = base64.b64encode(code.encode()).decode()
        return json.loads(ipc('frame-js-base64', tab, fid, data)['result'])

    def frame(tab, child=False, path=None):
        def get():
            for f in ipc('frame-tree', tab)['frames']:
                if f['main'] != child and f['url'].endswith(path or ('/child' if child else '/root')):
                    return f
        f = wait(get)
        if child:
            assert f['out_of_process'], f
        fid = f['id']

        def js(expr):
            return evaluate(tab, fid, expr)

        wait(lambda: js("document.readyState==='complete' && typeof read==='function'"))
        return js

    def opened():
        return (root/'ipc.sock').exists() and tabs()

    # What is painted. Pages read their own white all the time.
    white, shaded = 'rgb(255, 255, 255)', 'rgb(0, 5, 15)'
    browser = start(url+'/root')
    try:
        first = wait(opened)[0]['id']
        main, child = frame(first), frame(first, True)
        for js in (main, child):
            assert js('initial') == white and wait(lambda: js('beforePaint')) == white
        wait(lambda: pixel_match(first, shaded))
        ipc('shader', 'off')
        wait(lambda: pixel_match(first, white))
        assert main('sample()') == white and child('sample()') == white
    finally:
        stop(browser)

    # Reopen the saved tab without a switch. The disabled state must be
    # present for the first synchronous style query and the first frame.
    (root/'ipc.sock').unlink(missing_ok=True)
    browser = start()
    try:
        first = wait(opened)[0]['id']
        main, child = frame(first), frame(first, True)
        for js in (main, child):
            assert js('initial') == white and wait(lambda: js('beforePaint')) == white
        wait(lambda: pixel_match(first, white))
        assert main('setup()') == [white, white, 0, 651, 321, True, 1, 4]
        assert child('setup()') == [white, white, 0, 651, 321, True, 1, 4]
        # Focus is per frame tree. Snapshot it after the child receives focus.
        original = [js('read()') for js in (main, child)]
        ipc('shader', 'on')
        wait(lambda: pixel_match(first, shaded))
        ipc('open-focus-tab', url+'/root')
        second = tabs()[-1]['id']
        assert second != first
        foreground = frame(second)
        assert wait(lambda: foreground('beforePaint')) == white
        assert foreground('initial') == white
        assert foreground('setup()') == [white, white, 0, 651, 321, True, 1, 4]
        for target, color in [('off', white), ('on', shaded), ('off', white)]:
            ipc('shader', target)
            wait(lambda: pixel_match(second, color))
            for js, expect in zip((main, child), original):
                actual = js('read()')
                assert actual == expect, (actual, expect)
            assert foreground('read()') == [white, white, 0, 651, 321, True, 1, 4]
            wait(lambda: pixel_match(first, color))
        ipc('open-focus-tab', url+'/root')
        third = tabs()[-1]['id']
        assert frame(third)('initial') == white
        wait(lambda: pixel_match(third, white))
        ipc('open-focus-tab', url+'/cache')
        cache_tab = tabs()[-1]['id']
        old = frame(cache_tab, path='/cache')
        assert old('initial') == white
        ipc('open', cache_tab, url.replace('127.0.0.1', 'localhost')+'/away')
        away = frame(cache_tab, path='/away')
        ipc('shader', 'on')
        wait(lambda: body_match(cache_tab, shaded))
        assert away('sample()') == white
        ipc('back', cache_tab)
        restored = frame(cache_tab, path='/cache')
        persisted, on_show = wait(lambda: restored('shown'))
        assert on_show == white and restored('sample()') == white
        wait(lambda: body_match(cache_tab, shaded))
        if not persisted:
            assert not require_cache, restored('performance.getEntriesByType("navigation")[0].notRestoredReasons')
        ipc('shader', 'off')
        wait(lambda: body_match(cache_tab, white))
        if pdf:
            ipc('open-focus-tab', pdf.as_uri())
            pdf_tab = tabs()[-1]['id']

            def viewer():
                return next((f['id'] for f in ipc('frame-tree', pdf_tab)['frames']
                             if f['url'].startswith('chrome-extension://mhjfbmdgcfjbbpaeojofohoefgiehjai/')), None)

            view = wait(viewer)
            def pdf_ready():
                return evaluate(pdf_tab, view, '''(()=>{
                  const viewer=document.querySelector('pdf-viewer');
                  return !!viewer && viewer.loadProgress_===100 &&
                    !!viewer.shadowRoot.querySelector('.vimbrowser-pdf-link-hint-target');
                })()''')

            def pdf_painted():
                pixels = screenshot(pdf_tab).resize((160,100))
                return sum(min(p)>235 for p in pixels.getdata()) > 2400

            wait(pdf_ready)
            for target, color in [('on', shaded), ('off', white)]:
                ipc('shader', target)
                wait(lambda: body_match(cache_tab, color))
                assert viewer() == view
                wait(pdf_ready)
                wait(pdf_painted)
        print(f'PASS shader off={white} on={shaded}, unchanged DOM/scroll/focus, '
              f'startup, session restore, background, OOPIF, BFCache={persisted}, PDF={bool(pdf)}')
    finally:
        stop(browser)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('release', type=Path)
    parser.add_argument('--pdf', type=Path)
    parser.add_argument('--require-bfcache', action='store_true')
    opts = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='vb-shader-') as directory, \
            http.server.ThreadingHTTPServer(('127.0.0.1', 0), Fixture) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            run(opts.release.resolve(), Path(directory),
                f'http://127.0.0.1:{server.server_port}', opts.pdf.resolve() if opts.pdf else None,
                opts.require_bfcache)
        finally:
            server.shutdown()
