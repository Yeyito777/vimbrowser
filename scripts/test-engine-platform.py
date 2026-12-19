#!/usr/bin/env python3
"""Exercise the desktop browser and all worker types on a loopback origin.

Run scripts/test-engine-platform.py build-ci after the Linux CEF and shell build.
Requires Python 3 and Xvfb. Uses a private display, profile and ephemeral ports.
Add --renderer for scripts, layout, canvas, media and background sync.
Add --diagnostics for CDP histograms, Perfetto, process lifecycle and clean
shutdown. This requires websocket-client and the vimbrowser-ipc binary.
Add --check-policy to build a throwaway copy of the shell with CEF platform
policy enabled and check initial policy enforcement and live config reload.
This mode needs the original CMake cache, distribution, and build tools.
"""

import argparse
import http.server
import json
import os
from pathlib import Path
import queue
import selectors
import shutil
import signal
import socket
import subprocess
import tempfile
import threading
import time
import urllib.request


PROBE = """
async function probe() {
  const response = await fetch('/headers', {cache: 'no-store'});
  const headers = await response.json();
  const exposed = ['LanguageModel', 'LanguageDetector', 'Translator', 'Writer',
                   'Rewriter', 'Summarizer', 'Proofreader'].filter(k => k in self);
  return {headers, exposed, ua: navigator.userAgent, lang: navigator.language,
          languages: navigator.languages, secure: isSecureContext,
          brands: navigator.userAgentData?.brands.map(b => b.brand)};
}
"""
WORKER = PROBE + """
function reply(port) {
  probe().then(data => port.postMessage(data), e => port.postMessage(String(e)));
}
if ('onconnect' in self) {
  onconnect = e => reply(e.ports[0]);
} else if ('clients' in self) {
  self.addEventListener('sync', e => {
    if (e.tag === 'platform-sync') e.waitUntil(fetch('/sync', {method: 'POST'}));
  });
  onmessage = e => e.waitUntil(probe().then(data => e.ports[0].postMessage(data)));
} else {
  reply(self);
}
"""
RENDERER = """
async function checkRenderer(registration) {
  function require(value, message) {
    if (!value) throw Error(message);
  }
  const data = await fetch('data:text/plain;base64,aGVsbG8=');
  require(await data.text() === 'hello', 'data URL response');
  const script = document.createElement('script');
  script.src = '/classic.js';
  await new Promise((resolve, reject) => {
    script.onload = resolve;
    script.onerror = () => reject(Error('classic script failed'));
    document.head.append(script);
  });
  require(window.scriptProbe(20) === 42, 'classic JS');
  const mod = await import('/module.js');
  require(mod.answer(20) === 42, 'module import');
  const worker = new Worker('/module-worker.js', {type: 'module'});
  const result = await new Promise((resolve, reject) => {
    worker.onmessage = e => resolve(e.data);
    worker.onerror = () => reject(Error('module worker failed'));
  });
  worker.terminate();
  require(result === 42, 'module worker');
  const {instance} = await WebAssembly.instantiate(
      Uint8Array.of(0,97,115,109,1,0,0,0));
  require(instance instanceof WebAssembly.Instance, 'Wasm instance');

  const marker = document.createElement('div');
  marker.style.cssText = 'position:fixed;top:0;left:0;width:30px;height:20px';
  document.body.append(marker);
  const observations = [];
  await new Promise(resolve => {
    const observer = new IntersectionObserver(entries => {
      observations.push(entries.at(-1).isIntersecting);
      if (observations.length === 1) marker.style.left = '-200px';
      else {
        observer.disconnect();
        resolve();
      }
    });
    observer.observe(marker);
  });
  require(observations.join() === 'true,false', 'intersection and layout');
  const start = performance.mark('before-animation');
  await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
  require(performance.measure('animation', start.name).duration > 0, 'frame timing');
  history.pushState({ok: true}, '', '#platform');
  require(history.state.ok && location.hash === '#platform', 'history state');

  for (const canvas of [document.createElement('canvas'), new OffscreenCanvas(4,4)]) {
    const ctx = canvas.getContext('2d');
    ctx.fillStyle = '#123456';
    ctx.fillRect(0,0,3,3);
    require(ctx.getImageData(1,1,1,1).data.join() === '18,52,86,255', 'canvas pixels');
  }
  const audio = new OfflineAudioContext(1, 128, 44100);
  const osc = audio.createOscillator();
  osc.connect(audio.destination);
  osc.start();
  const buffer = await audio.startRendering();
  require(buffer.getChannelData(0).some(x => x !== 0), 'Web Audio rendering');
  const access = await navigator.requestMediaKeySystemAccess('org.w3.clearkey',
      [{initDataTypes: ['webm'], videoCapabilities: [{contentType: 'video/webm; codecs="vp8"'}]}]);
  require(await access.createMediaKeys() instanceof MediaKeys, 'Clear Key CDM');
  await registration.sync.register('platform-sync');
  const deadline = performance.now() + 15000;
  while (await (await fetch('/sync')).text() !== 'ok') {
    if (performance.now() > deadline) throw Error('sync delivery timed out');
    await new Promise(resolve => setTimeout(resolve, 200));
  }
}
"""
PAGE = """<!doctype html><title>platform probe</title><body><script>
""" + PROBE + RENDERER + """
async function imageLoads() {
  const image = new Image();
  const loaded = new Promise(resolve => {
    image.onload = () => resolve(true);
    image.onerror = () => resolve(false);
  });
  image.src = '/pixel.svg?' + performance.now();
  // Content settings can suppress an image request without firing onerror.
  return Promise.race([loaded, new Promise(resolve =>
      setTimeout(() => resolve(false), 1000))]);
}
async function check() {
  if (await imageLoads() === CHECK_POLICY) throw Error('unexpected initial image policy');
  if (CHECK_POLICY) {
    // The frame's image setting may be cached. Cookie access, in contrast,
    // consults the browser's current content settings on each request.
    document.cookie = 'policy_probe=blocked; Path=/';
    if (document.cookie.includes('policy_probe')) throw Error('cookie allowed with policy');
    const reply = await fetch('/unblock', {method: 'POST'});
    if (!reply.ok) throw Error('could not update policy');
    const limit = performance.now() + 30000;
    while (!document.cookie.includes('policy_probe=allowed')) {
      if (performance.now() > limit) throw Error('cookie policy reload timed out');
      document.cookie = 'policy_probe=allowed; Path=/';
      await new Promise(resolve => setTimeout(resolve, 200));
    }
  }
  document.cookie = 'platform_probe=yes; SameSite=Strict; Path=/';
  const win = await probe();
  const otherOrigin = 'http://127.0.0.1:OTHER_PORT';
  const headers = {'X-Client-Data': 'script-request'};
  const echo = await fetch(otherOrigin + '/allowed', {headers});
  if (await echo.text() !== 'script-request') throw Error('CORS allow failed');
  let blocked = false;
  try {
    await fetch(otherOrigin + '/denied', {headers});
  } catch (e) {
    blocked = e.name === 'TypeError';
  }
  if (!blocked) throw Error('CORS did not enforce preflight');
  const worker = new Worker('/worker.js');
  const dedicated = await new Promise(resolve => worker.onmessage = e => resolve(e.data));
  const sharedWorker = new SharedWorker('/worker.js');
  const shared = await new Promise(resolve => sharedWorker.port.onmessage = e => resolve(e.data));
  await navigator.serviceWorker.register('/service.js');
  const registration = await navigator.serviceWorker.ready;
  const channel = new MessageChannel();
  const message = new Promise(resolve => channel.port1.onmessage = e => resolve(e.data));
  registration.active.postMessage('probe', [channel.port2]);
  const service = await message;
  if (CHECK_RENDERER) await checkRenderer(registration);
  return {win, dedicated, shared, service};
}
check().catch(e => ({error: String(e)})).then(data =>
    fetch('/result', {method: 'POST', body: JSON.stringify(data)}));
</script>"""


class OtherOrigin(http.server.BaseHTTPRequestHandler):
    def do_OPTIONS(self):
        if self.headers.get('Access-Control-Request-Headers') != 'x-client-data':
            self.send_error(400)
            return
        self.server.preflights.add(self.path)
        self.send_response(204)
        self.send_header('Access-Control-Allow-Origin', '*')
        if self.path == '/allowed':
            self.send_header('Access-Control-Allow-Headers', 'X-Client-Data')
        self.end_headers()

    def do_GET(self):
        self.server.requests.add(self.path)
        self.send_response(200)
        self.send_header('Access-Control-Allow-Origin', '*')
        self.end_headers()
        self.wfile.write(self.headers.get('X-Client-Data', '').encode())


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/':
            body = PAGE.replace('OTHER_PORT', str(self.server.other.server_port))
            body = body.replace('CHECK_POLICY', json.dumps(bool(self.server.policy)))
            body = body.replace('CHECK_RENDERER', json.dumps(self.server.renderer))
            mime = 'text/html'
        elif self.path == '/child-frame':
            body = """<script>
              const worker = new Worker('/worker.js');
              worker.onmessage = e => parent.postMessage(!!e.data.ua, '*');
            </script>"""
            mime = 'text/html'
        elif self.path in ('/classic.js', '/module.js'):
            name = 'self.scriptProbe =' if self.path == '/classic.js' else 'export const answer ='
            body = name + ' x => 2*(x+1);' + ' ' * 18000
            mime = 'text/javascript'
        elif self.path == '/module-worker.js':
            body = "import {answer} from './module.js'; postMessage(answer(20));"
            mime = 'text/javascript'
        elif self.path == '/sync':
            body = 'ok' if self.server.sync_received.is_set() else 'pending'
            mime = 'text/plain'
        elif self.path.startswith('/pixel.svg?'):
            self.server.image_requests += 1
            body = '<svg xmlns="http://www.w3.org/2000/svg" width="1" height="1"/>'
            mime = 'image/svg+xml'
        elif self.path in ('/worker.js', '/service.js'):
            body, mime = WORKER, 'text/javascript'
        elif self.path == '/headers':
            body = json.dumps({k.lower(): v for k, v in self.headers.items()})
            mime = 'application/json'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', mime)
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(body.encode())

    def do_POST(self):
        if self.path == '/sync':
            self.server.sync_received.set()
            self.send_response(204)
            self.end_headers()
            return
        if self.path == '/unblock' and self.server.policy:
            if self.server.image_requests or not self.server.policy.exists():
                self.send_error(409, 'Image request reached server under policy')
                return
            self.server.policy.unlink()
            self.send_response(204)
            self.end_headers()
            return
        if self.path != '/result':
            self.send_error(404)
            return
        data = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        self.send_response(204)
        self.end_headers()
        self.server.results.put(data)


def validate(data):
    if 'error' in data:
        raise RuntimeError(data['error'])
    for name in ('win', 'dedicated', 'shared', 'service'):
        result = data[name]
        headers = result['headers']
        if (result['exposed'] or not result['secure'] or not result.get('brands')
                or result['ua'] != headers['user-agent'] or 'Chrome/' not in result['ua']
                or result['lang'] != result['languages'][0]
                or not headers['accept-language']
                # The desktop baseline sends Sec-CH-UA on window requests.
                # Worker fetches expose UAData but omit the network header.
                or ('sec-ch-ua' in headers) != (name == 'win')
                or (name == 'win' and 'Chromium' not in headers['sec-ch-ua'])
                or 'platform_probe=yes' not in headers['cookie']
                or 'x-client-data' in headers):
            raise RuntimeError(f'{name} probe failed: {result}')
        for key in ('ua', 'lang', 'brands'):
            if result[key] != data['win'][key]:
                raise RuntimeError(f'{name} disagrees with window on {key}')
        print(f'PASS {name} user agent, languages, client hints, cookies, API exposure')


def build_policy_shell(build, tmp):
    # The production shell never accepts a policy path from the command line.
    # Exercise the embedder API without adding such a switch or editing the tree.
    cache = (build / 'CMakeCache.txt').read_text().splitlines()
    cef = next(line.split('=', 1)[1] for line in cache if line.startswith('CEF_ROOT:'))
    repo = Path(__file__).resolve().parents[1]
    shutil.copy(repo / 'CMakeLists.txt', tmp)
    shutil.copytree(repo / 'src', tmp / 'src')
    main = tmp / 'src/main.cc'
    source = main.read_text()
    marker = '  CefSettings settings;'
    if source.count(marker) != 1:
        raise RuntimeError('Cannot locate CEF settings in the test shell')
    main.write_text(source.replace(marker, marker +
        '\n  SetCefString(&settings.chrome_policy_id, config.profile_dir + "/policies");'))
    out = tmp / 'build'
    subprocess.run(['cmake', '-S', tmp, '-B', out, '-GNinja', '-DBUILD_TESTING=OFF',
                    f'-DCEF_ROOT={cef}'], check=True)
    subprocess.run(['cmake', '--build', out, '--target', 'vimbrowser'], check=True)
    return out / 'Release'


def check_diagnostics(port, page_url):
    import websocket

    def endpoint(path):
        with urllib.request.urlopen(f'http://127.0.0.1:{port}/json/{path}', timeout=5) as r:
            return json.load(r)

    class CDP:
        def __init__(self, url):
            self.socket = websocket.create_connection(url, suppress_origin=True, timeout=10)
            self.serial = 0
            self.events = set()
            self.finished = False
            self.breakdowns = []

        def receive(self):
            message = json.loads(self.socket.recv())
            if message.get('method') == 'Tracing.dataCollected':
                for item in message['params']['value']:
                    self.events.add(item.get('name'))
                    breakdown = item.get('args', {}).get('send_begin_mainframe_to_commit_breakdown')
                    if breakdown:
                        self.breakdowns.append(breakdown)
            if message.get('method') == 'Tracing.tracingComplete':
                self.finished = True
            return message

        def send(self, method, **params):
            self.serial += 1
            self.socket.send(json.dumps(dict(id=self.serial, method=method, params=params)))
            deadline = time.monotonic() + 20
            while time.monotonic() < deadline:
                message = self.receive()
                if message.get('id') != self.serial:
                    continue
                if 'error' in message:
                    raise RuntimeError(f'{method} failed: {message["error"]}')
                return message['result']
            raise TimeoutError(method)

    def evaluate(expression):
        result = page.send('Runtime.evaluate', expression=expression,
                           awaitPromise=True, returnByValue=True)
        if 'exceptionDetails' in result:
            raise RuntimeError(result['exceptionDetails'])
        return result['result'].get('value')

    def renderers():
        processes = browser.send('SystemInfo.getProcessInfo')['processInfo']
        return {p['id'] for p in processes if p['type'].lower() == 'renderer'}

    target = next(t for t in endpoint('list')
                  if t['type'] == 'page' and t['url'].partition('#')[0] == page_url)
    browser = CDP(endpoint('version')['webSocketDebuggerUrl'])
    page = CDP(target['webSocketDebuggerUrl'])
    try:
        histogram = next(h for h in browser.send('Browser.getHistograms')['histograms']
                         if h['count'] and h['buckets'])
        updated = browser.send('Browser.getHistogram', name=histogram['name'])['histogram']
        if not updated['count'] or updated['name'] != histogram['name']:
            raise RuntimeError('Invalid histogram lookup')
        print('PASS local CDP histogram enumeration and lookup')
        before = renderers()
        if not before:
            raise RuntimeError('No renderer processes')
        page.send('Profiler.enable')
        page.send('Profiler.start')
        browser.send('Tracing.start', transferMode='ReportEvents', categories=(
            'devtools.timeline,benchmark,blink,cc,disabled-by-default-cpu_profiler'))
        if not evaluate("""(async () => {
          const box = document.body.appendChild(document.createElement('div'));
          box.textContent = 'trace';
          for (let i = 0; i < 24; ++i) {
            await new Promise(requestAnimationFrame);
            box.style.paddingTop = (i + 1) + 'px';
            if (box.offsetHeight < i + 1) return false;
            box.style.backgroundColor = i % 2 ? 'gold' : 'blue';
          }
          return performance.getEntriesByName('first-contentful-paint').length > 0;
        })()"""):
            raise RuntimeError('Layout or FCP failed under tracing')
        profile = page.send('Profiler.stop')['profile']
        page.send('Profiler.disable')
        if not profile['nodes'] or not profile.get('samples'):
            raise RuntimeError('Missing V8 CPU samples')
        browser.send('Tracing.end')
        deadline = time.monotonic() + 20
        while not browser.finished and time.monotonic() < deadline:
            browser.receive()
        if not browser.finished or not {'Layout', 'FireAnimationFrame'} <= browser.events:
            raise RuntimeError(f'Missing trace events, {len(browser.events)} distinct names')
        if not any(b.get('paint_us', 0) > 0 for b in browser.breakdowns):
            raise RuntimeError('No compositor paint durations in Perfetto trace')
        if any(b.get('begin_main_sent_to_started_us', 0) >= 2**63 for b in browser.breakdowns):
            raise RuntimeError('Compositor queued duration wrapped')
        print('PASS V8 CPU profile, Perfetto animation, layout and compositor stage timings')
        if not evaluate("""(async () => {
          const target = new URL('/child-frame', location.href);
          target.hostname = 'localhost';
          const child = document.createElement('iframe');
          const ready = new Promise(resolve => addEventListener('message', event => {
            if (event.origin === target.origin && event.source === child.contentWindow)
              resolve(event.data);
          }));
          child.id = 'isolated-frame';
          child.src = target;
          document.body.appendChild(child);
          return await ready;
        })()"""):
            raise RuntimeError('Isolated frame worker did not start')
        if not renderers() - before:
            raise RuntimeError('No additional cross-site renderer process')
        if not evaluate("""(async () => {
          document.querySelector('#isolated-frame').remove();
          const registration = await navigator.serviceWorker.ready;
          return await registration.unregister();
        })()"""):
            raise RuntimeError('Worker registration was not removed')
        print('PASS cross-site renderer and worker startup, frame removal, service worker unregister')
    finally:
        page.socket.close()
        browser.socket.close()


def run(release, profile, server):
    if server.policy:
        server.policy.parent.mkdir(parents=True)
        server.policy.write_text(json.dumps({
            'DefaultImagesSetting': 2, 'DefaultCookiesSetting': 2,
        }))
        (server.policy.parents[1] / 'recommended').mkdir()
    env = dict(os.environ, VIMBROWSER_PROFILE_DIR=profile,
               VIMBROWSER_IPC=f'{profile}/ipc.sock')
    with subprocess.Popen(['Xvfb', '-displayfd', '1', '-nolisten', 'tcp',
                           '-screen', '0', '1280x900x24'], stdout=subprocess.PIPE) as x:
        try:
            with selectors.DefaultSelector() as ready:
                ready.register(x.stdout, selectors.EVENT_READ)
                if not ready.select(10):
                    raise TimeoutError('Xvfb did not start')
            env['DISPLAY'] = f':{int(x.stdout.readline())}'
            url = f'http://127.0.0.1:{server.server_port}/'
            flags = []
            if server.diagnostics:
                with socket.socket() as sock:
                    sock.bind(('127.0.0.1', 0))
                    port = sock.getsockname()[1]
                    flags.append(f'--remote-debugging-port={port}')
            with subprocess.Popen(['./vimbrowser', '--disable-gpu', *flags,
                                   f'--profile-dir={profile}', url],
                                  cwd=release, env=env, start_new_session=True) as browser:
                try:
                    deadline = time.monotonic() + 60
                    while browser.poll() is None and time.monotonic() < deadline:
                        try:
                            result = server.results.get(timeout=0.25)
                        except queue.Empty:
                            continue
                        validate(result)
                        if server.renderer:
                            if not server.sync_received.is_set():
                                raise RuntimeError('No background sync event received')
                            print('PASS classic and module scripts, module worker, Wasm, data URLs')
                            print('PASS intersection, frame timing, history and canvas')
                            print('PASS Web Audio rendering, Clear Key CDM and background sync')
                        if server.policy:
                            print('PASS Linux image and cookie policy enforcement and live cookie reload')
                        else:
                            print('PASS image loading with default policy')
                        if (server.other.preflights != {'/allowed', '/denied'}
                                or server.other.requests != {'/allowed'}):
                            raise RuntimeError('Unexpected CORS request sequence')
                        print('PASS cross-origin header preflight and denial')
                        if list(Path(profile).rglob('BrowserMetrics*')):
                            raise RuntimeError('Unexpected persistent UMA storage')
                        print('PASS no persistent browser histogram files')
                        if server.diagnostics:
                            check_diagnostics(port, url)
                            for key in ('escape', ':', 'q', 'enter'):
                                subprocess.run([server.ipc, 'key', key], env=env,
                                               timeout=5, check=True, stdout=subprocess.DEVNULL)
                            if browser.wait(timeout=15) != 0:
                                raise RuntimeError('Browser did not shut down cleanly')
                            print('PASS clean browser shutdown')
                        return
                    raise RuntimeError(f'No result, browser exit status {browser.poll()}')
                finally:
                    try:
                        if browser.poll() is None:
                            os.killpg(browser.pid, signal.SIGTERM)
                            browser.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        os.killpg(browser.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
        finally:
            x.terminate()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('--diagnostics', action='store_true')
    parser.add_argument('--renderer', action='store_true')
    parser.add_argument('--check-policy', action='store_true')
    args = parser.parse_args()
    address = ('127.0.0.1', 0)
    with (tempfile.TemporaryDirectory() as profile,
          tempfile.TemporaryDirectory() as tmp,
          http.server.ThreadingHTTPServer(address, Handler) as server,
          http.server.ThreadingHTTPServer(address, OtherOrigin) as other):
        server.policy = None
        release = args.build.resolve() / 'Release'
        server.diagnostics = args.diagnostics
        server.ipc = release / 'vimbrowser-ipc'
        if args.check_policy:
            release = build_policy_shell(args.build.resolve(), Path(tmp))
            server.policy = Path(profile) / 'policies/managed/test.json'
        server.renderer = args.renderer
        server.sync_received = threading.Event()
        server.image_requests = 0
        server.results = queue.Queue()
        server.other = other
        other.requests = set()
        other.preflights = set()
        for host in (server, other):
            threading.Thread(target=host.serve_forever, daemon=True).start()
        try:
            run(release, profile, server)
        finally:
            server.shutdown()
            other.shutdown()
