#!/usr/bin/env python3
"""Exercise the desktop browser and all worker types on a loopback origin.

Run scripts/test-engine-platform.py build-ci after the Linux CEF and shell build.
Requires Python 3 and Xvfb. Uses a private display, profile and ephemeral ports.
Add --crash to deliberately crash a disposable renderer via CDP, navigate
the same target and verify a new worker and local diagnostics. Includes --diagnostics.
Add --renderer for scripts, layout, canvas, media and background sync.
Add --diagnostics for CDP histograms, Perfetto, process lifecycle and clean
shutdown. This requires websocket-client and the vimbrowser-ipc binary.
Add --histograms to check on-demand child histograms. Includes --diagnostics.
Add --perf for a renderer CPU comparison on the same host. Includes --diagnostics.
Run against each Release directory or its parent. Compare the five warmed
samples, in microseconds of renderer main-thread CPU per callback or response.
These are measurements, not pass thresholds.
Add --prediction to verify local origin and LCP learning. Includes --diagnostics.
Add --features plain, inline or forced to verify that worker features and
parameters reach the renderer using a Perfetto event. Includes --diagnostics.
Add --check-policy to build a throwaway copy of the shell with CEF platform
policy enabled. Managed and recommended JSON files exercise enforcement,
live reload, fallback and user override in the test profile.
Add --stress-policy N for N pairs of fresh Linux profiles. Each removes the
managed file as soon as CEF reads it, with a newer or older remaining file.
This mode needs the original CMake cache, distribution, and build tools.
"""

import argparse
import contextlib
import http.server
import json
import os
from pathlib import Path
import queue
import selectors
import shutil
import signal
import socket
import statistics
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
  const response = await fetch('/bounce');
  const bytes = new Uint8Array(await response.arrayBuffer());
  require(response.redirected && response.url.endsWith('/body') &&
          response.headers.get('X-Probe') === 'ok' && bytes.length === 131072 &&
          bytes.every((value, i) => value === (i & 255)), 'redirected response');
  const timed = performance.getEntriesByName(location.origin + '/bounce').at(-1);
  require(timed && timed.encodedBodySize === bytes.length &&
          timed.redirectStart > 0 && timed.redirectEnd >= timed.redirectStart,
          'redirect resource timing');
  const manual = await fetch('/bounce', {redirect:'manual'});
  require(manual.type === 'opaqueredirect' && manual.status === 0 &&
          !manual.headers.has('Location'), 'manual redirect exposed the target');
  const controller = new AbortController();
  try {
    const stream = (await fetch('/partial', {signal:controller.signal})).body.getReader();
    require(!(await stream.read()).done, 'incomplete streaming response');
    controller.abort();
    let aborted = false;
    try { await stream.read(); } catch (e) { aborted = e.name === 'AbortError'; }
    require(aborted, 'stream cancellation');
  } finally {
    await fetch('/release');
  }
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
  require(result.answer === 42, 'module worker');
  require(result.redirected && result.path === '/body' && result.header === 'ok' &&
          result.size === 131072 && result.last === 255,
          'worker redirected response: ' + JSON.stringify(result));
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
  const frame = document.createElement('iframe');
  frame.width = 256;
  frame.srcdoc = '<!doctype html><div style="height:2400px"></div>';
  await new Promise(resolve => {
    frame.onload = resolve;
    document.body.append(frame);
  });
  const child = frame.contentWindow;
  const query = child.matchMedia('(min-width: 300px)');
  require(!query.matches, 'initial viewport');
  const events = [];
  child.addEventListener('scroll', () => events.push('scroll'), {once:true});
  child.addEventListener('resize', () => events.push('resize'), {once:true});
  query.addEventListener('change', () => events.push('media'), {once:true});
  frame.width = 360;
  child.scrollTo(0, 120);
  const timestamps = [];
  await new Promise(resolve => child.requestAnimationFrame(first => {
    events.push('raf');
    timestamps.push([first, child.document.timeline.currentTime]);
    child.requestAnimationFrame(second => {
      timestamps.push([second, child.document.timeline.currentTime]);
      resolve();
    });
  }));
  require(timestamps.every(([raf, timeline]) => Number.isFinite(raf) && raf === timeline) &&
          timestamps[1][0] > timestamps[0][0], 'child animation timeline: ' + timestamps);
  require(child.scrollY === 120 && query.matches &&
          ['resize','scroll','media','raf'].every(e => events.includes(e)),
          'frame callbacks: ' + events);
  frame.remove();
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
async function policyLayer() {
  const frame = document.createElement('iframe');
  frame.src = '/policy-layer';
  const actual = await new Promise((resolve, reject) => {
    const timeout = setTimeout(() => reject(Error('no policy layer response')), 5000);
    const receive = event => {
      if (event.origin !== location.origin || event.source !== frame.contentWindow) return;
      removeEventListener('message', receive);
      clearTimeout(timeout);
      resolve(event.data);
    };
    addEventListener('message', receive);
    document.body.append(frame);
  });
  frame.remove();
  return actual;
}
async function expectPolicyLayer(expected) {
  const actual = await policyLayer();
  if (actual !== expected) throw Error('expected ' + expected + ', got ' + actual);
}
async function check() {
  if (await imageLoads() === CHECK_POLICY) throw Error('unexpected initial image policy');
  if (CHECK_POLICY) {
    // The frame's image setting may be cached. Cookie access, in contrast,
    // consults the browser's current content settings on each request.
    await expectPolicyLayer('managed');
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
    await expectPolicyLayer('recommended');
    // Adding the first file to the now-empty managed directory must work
    // without recreating the profile or losing the recommended layer.
    if (!(await fetch('/restore', {method: 'POST'})).ok) throw Error('restore failed');
    const deadline = performance.now() + 20000;
    while (await policyLayer() !== 'managed') {
      if (performance.now() > deadline) throw Error('policy restore timed out');
      await new Promise(resolve => setTimeout(resolve, 250));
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
        elif self.path == '/bounce':
            self.send_response(302)
            self.send_header('Location', '/body')
            self.end_headers()
            return
        elif self.path == '/body':
            self.send_response(200)
            self.send_header('Content-Type', 'application/octet-stream')
            self.send_header('Content-Length', '131072')
            self.send_header('X-Probe', 'ok')
            self.end_headers()
            self.wfile.write(bytes(range(256)) * 512)
            return
        elif self.path == '/policy-layer' and self.server.policy:
            body, mime = '<!doctype html><title>policy</title>', 'text/html'
        elif self.path == '/wide':
            self.server.wide_requests += 1
            self.send_response(200)
            self.send_header('Content-Type', 'text/plain')
            self.send_header('Content-Length', '2')
            self.send_header('Cache-Control', 'private, max-age=300')
            for i in range(16):
                self.send_header(f'X-Probe-{i}', 'a' * 1024)
            self.end_headers()
            self.wfile.write(b'ok')
            return
        elif self.path == '/partial':
            self.send_response(200)
            self.send_header('Content-Type', 'application/octet-stream')
            self.send_header('Content-Length', '8192')
            self.end_headers()
            self.wfile.write(b'x' * 2048)
            self.wfile.flush()
            self.server.release.wait(timeout=10)
            return
        elif self.path == '/release':
            self.server.release.set()
            self.send_response(204)
            self.end_headers()
            return
        elif self.path.startswith('/train?'):
            body = f"""<!doctype html>
            <script src="http://static.test:{self.server.server_port}/classic.js"></script>
            <img id="hero" width=640 height=480 src="/hero.svg">"""
            mime = 'text/html'
        elif self.path == '/hero.svg':
            body = ('<svg xmlns="http://www.w3.org/2000/svg" width="640" height="480">'
                    '<rect width="100%" height="100%" fill="red"/>'
                    + ''.join(f'<circle cx="{i}" cy="{i//2}" r="30"/>' for i in range(640))
                    + '</svg>')
            mime = 'image/svg+xml'
        elif self.path == '/activation':
            body = """<!doctype html><h1>Before restoration</h1>
            <script>
            window.addEventListener('pageshow', event => {
                if (!event.persisted) return;
                const observer = new PerformanceObserver(list => {
                    if (!list.getEntriesByName('first-contentful-paint').length) return;
                    observer.disconnect();
                    fetch('/activation-result', {method:'POST', body:JSON.stringify({
                        restored:event.persisted, painted:true})});
                });
                observer.observe({type:'paint', buffered:true});
            });
            </script>"""
            mime = 'text/html'
        elif self.path == '/activated':
            body = '<!doctype html><h1>Next page</h1>'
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
            body = """import {answer} from './module.js';
              const response = await fetch('/bounce');
              const body = new Uint8Array(await response.arrayBuffer());
              postMessage({answer:answer(20), redirected:response.redirected,
                path:new URL(response.url).pathname, header:response.headers.get('X-Probe'),
                size:body.length, last:body.at(-1)});"""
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
            if self.server.image_requests:
                self.send_error(409, 'Image request reached server under policy')
                return
            if self.server.handoff:
                if self.server.policy.exists():
                    self.send_error(409, 'Startup policy deletion did not run')
                    return
            else:
                self.server.policy.unlink()
            self.send_response(204)
            self.end_headers()
            return
        if self.path == '/restore' and self.server.policy:
            self.server.policy.write_text(json.dumps({
                'HomepageLocation': 'https://managed.test/',
            }))
            self.send_response(204)
            self.end_headers()
            return
        if self.path == '/activation-result':
            self.server.activation.put(json.loads(self.rfile.read(int(self.headers['Content-Length']))))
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
    (tmp / 'scripts').mkdir()
    shutil.copy2(repo / 'scripts/vimbrowser-ipc', tmp / 'scripts')
    main = tmp / 'src/main.cc'
    source = main.read_text()
    marker = '  CefSettings settings;'
    if source.count(marker) != 1:
        raise RuntimeError('Cannot locate CEF settings in the test shell')
    main.write_text(source.replace(marker, marker +
        '\n  SetCefString(&settings.chrome_policy_id, config.profile_dir + "/policies");'))
    # The throwaway shell probes the profile PrefService through CEF's real
    # UI-thread request context. No production JS bridge or test switch.
    client = tmp / 'src/browser_client.cc'
    source = client.read_text()
    marker = 'void BrowserClient::OnLoadEnd('
    if source.count(marker) != 1:
        raise RuntimeError('Cannot locate the test shell load callback')
    pos = source.index('{', source.index(marker)) + 1
    fixture = """
  if (browser && frame && !frame->IsMain() &&
      frame->GetURL().ToString().find("/policy-layer") != std::string::npos) {
    auto context = browser->GetHost()->GetRequestContext();
    auto homepage = [&] {
      auto pref = context->GetPreference("homepage");
      return pref ? pref->GetString().ToString() : std::string();
    };
    auto value = CefValue::Create();
    value->SetString("https://user.test/");
    CefString error;
    std::string result = "invalid";
    if (homepage() == "https://managed.test/" &&
        !context->CanSetPreference("homepage") &&
        !context->SetPreference("homepage", value, error) &&
        homepage() == "https://managed.test/") {
      result = "managed";
    } else if (homepage() == "https://recommended.test/" &&
               context->CanSetPreference("homepage") &&
               context->SetPreference("homepage", value, error) &&
               homepage() == "https://user.test/" &&
               context->SetPreference("homepage", nullptr, error) &&
               homepage() == "https://recommended.test/") {
      result = "recommended";
    }
    frame->ExecuteJavaScript("parent.postMessage('" + result + "', location.origin)",
                             frame->GetURL(), 0);
  }
"""
    client.write_text('#include "include/cef_request_context.h"\n' +
                      source[:pos] + fixture + source[pos:])
    out = tmp / 'build'
    subprocess.run(['cmake', '-S', tmp, '-B', out, '-GNinja', '-DBUILD_TESTING=OFF',
                    f'-DCEF_ROOT={cef}'], check=True)
    subprocess.run(['cmake', '--build', out, '--target', 'vimbrowser'], check=True)
    return out / 'Release'


def check_prediction(browser, page, evaluate, url, server):
    target = url.replace('127.0.0.1', 'learn.test') + 'train'
    page.send('Page.enable')

    def navigate(address):
        result = page.send('Page.navigate', url=address)
        if 'errorText' in result:
            raise RuntimeError(result)
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            if page.receive().get('method') == 'Page.loadEventFired':
                break
        else:
            raise TimeoutError(address)
        if evaluate('location.href') != address:
            raise RuntimeError(f'Failed to load {address}')

    for iteration in range(5):
        navigate(f'{target}?{iteration}')
        timing = evaluate("""(async () => {
            const lcp = await new Promise(resolve => {
                const observer = new PerformanceObserver(list => {
                    for (const entry of list.getEntries()) {
                        if (entry.element?.id === 'hero') {
                            observer.disconnect();
                            resolve(entry);
                        }
                    }
                });
                observer.observe({type: 'largest-contentful-paint', buffered: true});
                setTimeout(() => resolve(null), 5000);
            });
            return [performance.getEntriesByType('navigation')[0]?.loadEventEnd,
                    performance.getEntriesByName('first-contentful-paint')[0]?.startTime,
                    performance.getEntriesByType('resource').some(
                        e => e.name.includes('static.test') && e.duration > 0),
                    lcp?.size, lcp?.startTime];
        })()""")
        if not all(timing):
            raise RuntimeError(f'Missing paint or resource timing: {timing}')
    navigate(url + 'activation')
    histograms = {h['name']: h for h in browser.send(
        'Browser.getHistograms', query='LoadingPredictor')['histograms']}
    hints = histograms.get('LoadingPredictor.SetLCPPNavigationHint.Status', {})
    if not any(b['low'] == 0 and b['count'] for b in hints.get('buckets', [])):
        raise RuntimeError(f'No learned hint supplied to later navigation: {histograms}')
    for name in ('NavigationToFirstContentfulPaint', 'NavigationToLargestContentfulPaint'):
        full = 'PageLoad.Clients.LCPP.PaintTiming.' + name
        if not browser.send('Browser.getHistogram', name=full)['histogram']['count']:
            raise RuntimeError(f'Missing predictor paint diagnostic: {full}')
    print('PASS PerformanceObserver LCP, paint/resource timing and learned navigation hints')
    print('PASS loading predictor FCP and LCP diagnostics')
    # CEF Alloy explicitly disables prerender. Exercise its supported
    # activation path using a back-forward cache restore instead.
    page.send('Preload.enable')
    evaluate("""(() => {
        const rules = document.createElement('script');
        rules.type = 'speculationrules';
        rules.textContent = JSON.stringify({
            prerender: [{source:'list', urls:['/activated']}]
        });
        document.head.append(rules);
    })()""")
    deadline = time.monotonic() + 10
    while not page.prerender and time.monotonic() < deadline:
        page.receive()
    if page.prerender != 'PreloadingDisabled':
        raise RuntimeError(f'Unexpected CEF prerender status: {page.prerender}')
    print('PASS CEF prerender remains disabled')
    navigate(url + 'activated')
    evaluate('history.back()')
    report = server.activation.get(timeout=10)
    if not report['restored'] or not report['painted']:
        raise RuntimeError(f'No paint timing after restoration: {report}')
    print('PASS back-forward cache activation with page state and paint timing')


def wait_for_prediction_database(profile, learned=False):
    deadline = time.monotonic() + (50 if learned else 20)
    while time.monotonic() < deadline:
        path = next(Path(profile).rglob('Network Action Predictor'), None)
        if path and path.stat().st_size:
            # Chromium holds an exclusive lock and coalesces writes for 30s.
            # Wait for the rows to reach disk, then verify SQLite after exit.
            if not learned or b'hero' in path.read_bytes():
                return
        time.sleep(0.25)
    raise TimeoutError('Loading predictor database did not flush')


def check_prediction_database(profile):
    import sqlite3
    path = next(Path(profile).rglob('Network Action Predictor'))
    with sqlite3.connect(f'file:{path}?mode=ro', uri=True) as db:
        origins = db.execute('SELECT * FROM resource_prefetch_predictor_origin').fetchall()
        locators = db.execute('SELECT * FROM lcp_critical_path_predictor').fetchall()
    if not any(row[0] == 'learn.test' and b'static.test' in row[1] for row in origins):
        raise RuntimeError(f'Missing learned script origin: {origins!r}')
    if not any('learn.test' in row[0] and b'hero' in row[1] for row in locators):
        raise RuntimeError(f'Missing LCP locator: {locators!r}')
    print('PASS persisted resource origin and LCP element learning')


def check_histogram_import(browser, other, page, evaluate, page_url):
    # Only the renderer emits this sample. Reading CDP by itself must not
    # aggregate child histograms. The WebUI requests them asynchronously.
    name = 'Blink.ResourceRequest.CompletionTimeOutOfRange'

    def count():
        histograms = browser.send('Browser.getHistograms', query=name)['histograms']
        return sum(h['count'] for h in histograms if h['name'] == name)

    pings = browser.send('Browser.getHistograms', query='UMA.ChildProcess.Ping.')['histograms']
    if any(h['count'] for h in pings):
        raise RuntimeError('Unexpected UMA child startup or periodic ping')
    if count():
        raise RuntimeError('Renderer histograms were imported before a local request')
    page.send('Page.enable')
    address = 'chrome://histograms/#' + name
    result = page.send('Page.navigate', url=address)
    if 'errorText' in result:
        raise RuntimeError(result)
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        if page.receive().get('method') == 'Page.loadEventFired':
            break
    else:
        raise TimeoutError(address)
    if evaluate('location.href') != address:
        raise RuntimeError('Histograms WebUI failed to load')
    refresh = """(async () => {
        const panel = document.getElementById('histograms');
        const done = new Promise(resolve =>
          panel.addEventListener('histograms-updated-for-test', () => resolve(), {once:true}));
        document.getElementById('refresh').click();
        await done;
        return [...panel.querySelectorAll('[histogram-name]')].map(
            item => item.getAttribute('histogram-name'));
    })()"""
    # The initial query and first refresh can race with renderer replies.
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        if name in evaluate(refresh) and count():
            break
        time.sleep(0.1)
    else:
        raise RuntimeError('No live renderer histogram deltas')

    def delta(client):
        return client.send('Browser.getHistogram', name=name, delta=True)['histogram']['count']

    initial = count()
    if delta(browser) != initial or delta(browser) != 0:
        raise RuntimeError('CDP did not reset the first histogram snapshot')
    evaluate("document.getElementById('subprocess_checkbox').click()")
    evaluate("""(async () => {
        for (let i = 0; i < 5; ++i) {
            const sheet = document.createElement('link');
            sheet.rel = 'stylesheet';
            sheet.href = '/histograms_internals.css?' + i;
            await new Promise((resolve, reject) => {
                sheet.onload = resolve;
                sheet.onerror = () => reject(Error('missing WebUI resource'));
                document.head.append(sheet);
            });
            sheet.remove();
        }
    })()""")
    evaluate(refresh)
    if count() != initial:
        raise RuntimeError('Renderer histogram changed with subprocesses excluded')
    evaluate("document.getElementById('subprocess_checkbox').click()")
    deadline = time.monotonic() + 10
    while count() < initial + 5 and time.monotonic() < deadline:
        evaluate(refresh)
        time.sleep(0.1)
    if count() < initial + 5:
        raise RuntimeError('New samples were not imported on demand')
    final = count()
    if final != initial + 5:
        raise RuntimeError(f'Duplicate samples: {initial} -> {final}')
    histograms = browser.send('Browser.getHistograms', query=name, delta=True)['histograms']
    if [h['count'] for h in histograms if h['name'] == name] != [5] or delta(browser):
        raise RuntimeError('CDP single and bulk delta snapshots disagree')
    if delta(other) != final or delta(other) != 0 or count() != final:
        raise RuntimeError('CDP reset changed another session or the cumulative histogram')
    # Return to a regular tab before driving the shell's keyboard shortcuts.
    page.send('Page.navigate', url=page_url + 'activated')
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        if page.receive().get('method') == 'Page.loadEventFired':
            break
    if evaluate('location.href') != page_url + 'activated':
        raise RuntimeError('WebUI teardown did not return to the ordinary renderer')
    print(f'PASS chrome://histograms live renderer imports {initial} -> {final}')


def measure_renderer(page, evaluate, server):
    """Compare fixed work counts without using wall time or assuming a refresh rate."""
    def cpu():
        return next(m['value'] for m in page.send('Performance.getMetrics')['metrics']
                    if m['name'] == 'ThreadTime')

    def measure(name, expression, count):
        if evaluate(expression) != count:
            raise RuntimeError(f'{name} warmup failed')
        requests = server.wide_requests
        samples = []
        for _ in range(5):
            start = cpu()
            completed = evaluate(expression)
            elapsed = cpu() - start
            if completed != count or elapsed <= 0:
                raise RuntimeError(f'{name}: {completed} operations in {elapsed}s CPU')
            samples.append(round(1e6 * elapsed / completed, 3))
        if server.wide_requests != requests:
            raise RuntimeError('HTTP cache missed during warmed samples')
        print(f'PERF renderer main thread us/{name} median={statistics.median(samples)} '
              f'samples={samples}')

    page.send('Performance.enable')
    try:
        # Warm the HTTP cache to exercise the response path without relying on
        # Python server throughput. Read the last header and body every time.
        measure('cached-response', """(async () => {
          let completed = 0;
          for (let i = 0; i < 64; ++i) {
            const response = await fetch('/wide');
            if (response.headers.get('X-Probe-15') !== 'a'.repeat(1024) ||
                await response.text() !== 'ok') throw Error('cached response corrupted');
            ++completed;
          }
          return completed;
        })()""", 64)
        # Lay out visible same-origin frames once, outside the timed region.
        evaluate("""(async () => {
          window.benchFrames = Array.from({length:32}, (_, i) => {
            const frame = document.createElement('iframe');
            frame.style.cssText = 'position:fixed;border:none;width:24px;height:24px;' +
                'top:' + Math.floor(i / 8)*26 + 'px;left:' + (i % 8)*26 + 'px';
            document.body.append(frame);
            return frame;
          });
          await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
        })()""")
        measure('iframe-raf', """(async () => {
          let completed = 0;
          await Promise.all(benchFrames.map(frame => new Promise(resolve => {
            let remaining = 32;
            function tick() {
              ++completed;
              if (--remaining) frame.contentWindow.requestAnimationFrame(tick);
              else resolve();
            }
            frame.contentWindow.requestAnimationFrame(tick);
          })));
          return completed;
        })()""", 32 * 32)
        evaluate('benchFrames.forEach(frame => frame.remove()); delete window.benchFrames')
    finally:
        page.send('Performance.disable')


def report_feature_memory(browser):
    if not Path('/proc/self/smaps_rollup').exists():
        return  # Linux only
    # Sample stable processes only. The 256-KiB mapping on the old build is
    # shared by the browser and its renderer children. PSS divides those pages
    # between mappers, unlike RSS. Linux zygote argv may omit launch switches.
    totals = {'Pss': 0, 'Pss_Anon': 0}
    regions = {}
    processes = browser.send('SystemInfo.getProcessInfo')['processInfo']
    for p in processes:
        root = Path(f"/proc/{p['id']}")
        for line in (root / 'smaps_rollup').read_text().splitlines():
            key, _, value = line.partition(':')
            if key in totals:
                totals[key] += int(value.split()[0])
        inode = None
        for line in (root / 'smaps').read_text().splitlines():
            if '-' in line.split()[0]:
                addr, perms, _, device, number, *_ = line.split()
                lo, hi = (int(v, 16) for v in addr.split('-'))
                inode = ((device, number) if perms.endswith('s') and
                         number != '0' and hi - lo == 256 * 1024 else None)
            elif inode and line.startswith('Rss:'):
                rss = int(line.split()[1])
            elif inode and line.startswith('Pss:'):
                regions.setdefault(inode, []).append((p['type'], rss, int(line.split()[1])))
    common = [v for v in regions.values()
              if {'browser', 'renderer'} <= {name.lower() for name, _, _ in v}]
    print(f'Process memory KiB ({len(processes)} processes): {totals}, '
          f'common 256 KiB mappings (name, RSS, PSS): {common}')


def check_diagnostics(port, page_url, server, profile_dir):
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
            self.worker_delays = []
            self.breakdowns = []
            self.prerender = None

        def receive(self):
            message = json.loads(self.socket.recv())
            if message.get('method') == 'Preload.prerenderStatusUpdated':
                self.prerender = message['params'].get('prerenderStatus')
            if message.get('method') == 'Tracing.dataCollected':
                for item in message['params']['value']:
                    self.events.add(item.get('name'))
                    if item.get('name') == 'DedicatedWorkerAblationStudyEnabled':
                        self.worker_delays.append(item['args']['DedicatedWorkerStartDelayInMs'])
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

    def recover_renderer():
        page.send('Page.enable')
        page.send('Inspector.enable')
        # Page.crash intentionally has no successful command response.
        page.serial += 1
        page.socket.send(json.dumps(dict(id=page.serial, method='Page.crash')))
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            event = page.receive()
            if event.get('method') == 'Inspector.targetCrashed':
                break
            if event.get('id') == page.serial:
                raise RuntimeError(event)
        else:
            raise TimeoutError('Renderer crash was not observed')
        result = page.send('Page.navigate', url=page_url + 'activated')
        if 'errorText' in result:
            raise RuntimeError(result)
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            if page.receive().get('method') == 'Page.loadEventFired':
                break
        else:
            raise TimeoutError('Failed to reload a crashed target')
        if not evaluate("""(async () => {
          if (document.querySelector('h1')?.textContent !== 'Next page') return false;
          const worker = new Worker('/worker.js');
          const ready = await new Promise(resolve => {
            worker.onmessage = e => resolve(!!e.data.ua);
            worker.onerror = () => resolve(false);
          });
          worker.terminate();
          return ready;
        })()"""):
            raise RuntimeError('Page or worker failed after renderer crash')
        current = browser.send('Browser.getHistogram', name=histogram['name'])['histogram']
        if current['count'] < histogram['count']:
            raise RuntimeError('Browser lost its local histogram across a renderer crash')
        print('PASS renderer crash notification, recovery, new worker and local histograms')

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
        if server.features:
            report_feature_memory(browser)
            picker = evaluate("typeof showOpenFilePicker === 'function'")
            if picker != (server.features == 'plain'):
                raise RuntimeError(f'Unexpected file picker exposure: {picker}')
            print(f'PASS normal renderer file picker override ({picker})')
        if server.perf:
            measure_renderer(page, evaluate, server)
        page.send('Profiler.enable')
        page.send('Profiler.start')
        browser.send('Tracing.start', transferMode='ReportEvents', categories=(
            'devtools.timeline,benchmark,blink,blink.worker,cc,disabled-by-default-cpu_profiler'))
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
        if server.features and not evaluate("""(async () => {
            const worker = new Worker('/worker.js');
            const ok = await new Promise(resolve => {
                worker.onmessage = e => resolve(!!e.data.ua);
                worker.onerror = () => resolve(false);
            });
            worker.terminate();
            return ok;
        })()"""):
            raise RuntimeError('Trial worker failed to start')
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
        if server.features:
            expected = {'plain': 0, 'inline': 23, 'forced': 41}[server.features]
            if browser.worker_delays != [expected]:
                raise RuntimeError(f'Expected worker delay {expected}, got {browser.worker_delays}')
            print(f'PASS {server.features} feature override, renderer parameter {expected}')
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
        if server.prediction:
            wait_for_prediction_database(profile_dir)
            check_prediction(browser, page, evaluate, page_url, server)
            wait_for_prediction_database(profile_dir, learned=True)
        if server.histograms:
            other = CDP(endpoint('version')['webSocketDebuggerUrl'])
            try:
                check_histogram_import(browser, other, page, evaluate, page_url)
            finally:
                other.socket.close()
        if server.crash:
            recover_renderer()
    finally:
        page.socket.close()
        browser.socket.close()


@contextlib.contextmanager
def watch_initial_policy(server):
    if not server.handoff:
        yield None
        return

    # Watch the first synchronous read, before the provider posts watcher
    # installation to the thread pool. No fixed startup delay is assumed.
    import ctypes
    libc = ctypes.CDLL(None, use_errno=True)
    fd = libc.inotify_init1(os.O_CLOEXEC | os.O_NONBLOCK)
    if fd < 0:
        raise OSError(ctypes.get_errno(), 'inotify_init1')
    try:
        close_nowrite = 0x10  # IN_CLOSE_NOWRITE
        if libc.inotify_add_watch(fd, os.fsencode(server.policy), close_nowrite) < 0:
            raise OSError(ctypes.get_errno(), 'inotify_add_watch')

        def remove_after_read():
            with selectors.DefaultSelector() as ready:
                ready.register(fd, selectors.EVENT_READ)
                if not ready.select(10):
                    raise TimeoutError('CEF did not read the initial managed policy')
            os.read(fd, 4096)
            server.policy.unlink()
            print(f'Removed managed policy after initial read ({server.handoff})', flush=True)

        yield remove_after_read
    finally:
        os.close(fd)


def run(release, profile, server):
    if server.policy:
        server.policy.parent.mkdir(parents=True)
        server.policy.write_text(json.dumps({
            'DefaultImagesSetting': 2, 'DefaultCookiesSetting': 2,
            'HomepageLocation': 'https://managed.test/',
        }))
        recommended = server.policy.parents[1] / 'recommended'
        recommended.mkdir()
        (recommended / 'test.json').write_text(json.dumps({
            'HomepageLocation': 'https://recommended.test/',
        }))
        if server.handoff:
            # Deleting the older of two files leaves max(mtime) unchanged.
            older = server.policy if server.handoff == 'older' else recommended / 'test.json'
            age = time.time() - 60
            os.utime(older, (age, age))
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
            features = []
            if server.prediction:
                features.append('LCPCriticalPathPredictor')
                flags.append('--host-resolver-rules=MAP *.test 127.0.0.1')
            if server.features:
                name = 'DedicatedWorkerAblationStudyEnabled'
                if server.features != 'plain':
                    flags.append('--disable-features=FileSystemAccessLocal')
                if server.features == 'inline':
                    name += ':DedicatedWorkerStartDelayInMs/23'
                elif server.features == 'forced':
                    flags += ['--force-fieldtrials=*WorkerTrial/Group/',
                              '--force-fieldtrial-params=WorkerTrial.Group:DedicatedWorkerStartDelayInMs/41']
                    name += '<WorkerTrial'
                features.append(name)
            if features:
                flags.append('--enable-features=' + ','.join(features))
            if server.diagnostics:
                with socket.socket() as sock:
                    sock.bind(('127.0.0.1', 0))
                    port = sock.getsockname()[1]
                    flags.append(f'--remote-debugging-port={port}')
            with watch_initial_policy(server) as remove_after_read, subprocess.Popen(
                    ['./vimbrowser', '--disable-gpu', *flags,
                     f'--profile-dir={profile}', url],
                    cwd=release, env=env, start_new_session=True) as browser:
                try:
                    if remove_after_read:
                        remove_after_read()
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
                            print('PASS manual and worker redirects, response headers, timing and stream cancellation')
                            print('PASS intersection, frame resize, scroll, media query, history and canvas')
                            print('PASS Web Audio rendering, Clear Key CDM and background sync')
                        if server.policy:
                            print('PASS Linux image and cookie policy enforcement and live cookie reload')
                            print('PASS managed homepage lock, recommended fallback, user override, reset and live restore')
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
                            check_diagnostics(port, url, server, profile)
                            for key in ('escape', ':', 'q', 'enter'):
                                subprocess.run([server.ipc, 'key', key], env=env,
                                               timeout=5, check=True, stdout=subprocess.DEVNULL)
                            if browser.wait(timeout=15) != 0:
                                raise RuntimeError('Browser did not shut down cleanly')
                            print('PASS clean browser shutdown')
                            if server.prediction:
                                check_prediction_database(profile)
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
    parser.add_argument('build', type=Path, help='CMake build directory or its Release directory')
    parser.add_argument('--diagnostics', action='store_true')
    parser.add_argument('--crash', action='store_true')
    parser.add_argument('--renderer', action='store_true')
    parser.add_argument('--histograms', action='store_true')
    parser.add_argument('--perf', action='store_true')
    parser.add_argument('--features', choices=('plain', 'inline', 'forced'))
    parser.add_argument('--check-policy', action='store_true')
    parser.add_argument('--stress-policy', type=int, default=0, metavar='N')
    parser.add_argument('--prediction', action='store_true')
    args = parser.parse_args()
    if args.stress_policy < 0:
        parser.error('--stress-policy cannot be negative')
    address = ('127.0.0.1', 0)
    with (tempfile.TemporaryDirectory() as tmp,
          http.server.ThreadingHTTPServer(address, Handler) as server,
          http.server.ThreadingHTTPServer(address, OtherOrigin) as other):
        server.policy = None
        release = args.build.resolve()
        if not (release / 'vimbrowser').is_file():
            release /= 'Release'
        server.crash = args.crash
        if server.crash:
            import resource
            resource.setrlimit(resource.RLIMIT_CORE, (0, resource.getrlimit(resource.RLIMIT_CORE)[1]))
        server.prediction = args.prediction
        server.histograms = args.histograms
        server.perf = args.perf
        server.features = args.features
        server.diagnostics = (args.diagnostics or args.prediction or args.perf
                              or args.histograms or args.features or args.crash)
        server.ipc = release / 'vimbrowser-ipc'
        if args.check_policy or args.stress_policy:
            release = build_policy_shell(release.parent, Path(tmp))
        server.renderer = args.renderer
        for host in (server, other):
            threading.Thread(target=host.serve_forever, daemon=True).start()
        try:
            cases = ['older', 'newer'] * args.stress_policy if args.stress_policy else [None]
            for handoff in cases:
                with tempfile.TemporaryDirectory() as profile:
                    server.handoff = handoff
                    if args.check_policy or args.stress_policy:
                        server.policy = Path(profile) / 'policies/managed/test.json'
                    server.sync_received = threading.Event()
                    server.image_requests = 0
                    server.wide_requests = 0
                    server.release = threading.Event()
                    server.activation = queue.Queue()
                    server.results = queue.Queue()
                    server.other = other
                    other.requests = set()
                    other.preflights = set()
                    run(release, profile, server)
        finally:
            server.shutdown()
            other.shutdown()
