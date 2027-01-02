#!/usr/bin/env python3
"""Isolated Blink heap and layout regression test for a Linux Vimbrowser build.

Run with python3-websocket, Xvfb, xauth, and a built Release directory.

  xvfb-run -a python3 scripts/test-engine-core.py build-source/Release > before.json
  xvfb-run -a python3 scripts/test-engine-core.py build-source/Release --compare before.json

Use identical fonts and display settings. Geometry, pixels and DOM counts must
agree. Bytes are renderer Oilpan live bytes after forced GC, not process RSS.
Timing samples include forced layout and exclude CDP round trips and GC.
With --shader-cycle on both builds, also compare two color toggles on the grid.
The CDP counters include the old script's second refresh at 300 ms.
Use --shader-off for the original fixture without color overrides. Use --dom
to run the shader-disabled DOM, selection and accessibility comparison instead.
Use --churn for repeated creation, editing, cloning and deletion of hidden
DOM subtrees. For visible grid/text creation, editing and teardown, use
--layout-churn --rows 500. Tracing records natural MinorGC and MajorGC events,
excluding the forced collections used for the live heap measurements.
Layout churn alternates grid and text passes. Use grid_build_ms and
text_build_ms for separate medians after the first pair, and total_ms
for all passes including the first pair.
Both runs of a pair need identical options. The hidden probes isolate DOM
storage. Allocations outside Oilpan (e.g. overflowing attribute vectors in
older builds) are not included in these measurements.

For a fresh process per population, use --population with python3-psutil.
Measure renderer USS and PSS in bytes before and after creation, then again
after grid resizing and text reflow. Compare medians over alternating pairs.
"inbox", "textflow", "gridcards", "widegrid" and "subgrid" use
visible rows, the other modes use --rows hidden elements each. Try --rows 1000
for the dashboard and nested subgrid tests. The latter test checks weak
references and DOM counts after GC and records the renderer footprint after
every removal cycle. Use --grid-names for a separate invalidation check
against a fresh placement after changing only inherited named areas.
For textflow, --reflow-cycles 15 records 30 alternating widths. Compare
complete narrow/wide cycles to avoid mixing different timing distributions.

  xvfb-run -a python3 scripts/test-engine-core.py build-source/Release --population mixed --rows 100000
"""
import argparse
import base64
from contextlib import closing
import hashlib
import io
import json
import os
from pathlib import Path
import signal
import socket
import statistics
import subprocess
import tempfile
import time
import urllib.request

from PIL import Image
import websocket


FIXTURE = r"""
<!DOCTYPE html><meta charset=utf-8><title>core-test</title>
<style>
* {box-sizing:border-box}
body {margin:0; font:14px/20px sans-serif}
#app {width:800px}
section {display:grid; grid-template-columns:100px 1fr 140px; gap:8px;
  padding:6px; border-bottom:1px solid #bbb}
section:nth-child(2n) {background:#eee}
section div {min-width:0}
b {display:block; overflow:hidden; white-space:nowrap; text-overflow:ellipsis}
small {display:block; font:12px/18px sans-serif}
#columns {position:relative; width:720px; column-gap:0; line-height:20px}
#columns div {position:relative}
#columns p {margin:0}
#columns i {position:absolute; left:1px; top:120px; width:7px; height:34px; background:red}
#columns p::before {content:"lead "; color:teal}
#columns p::first-line {color:navy}
iframe {width:300px; height:80px; border:0}
</style>
<main id=app></main>
<script>
const app = document.querySelector('main');
const verify = (test,msg) => {if(!test) throw Error(msg)};
const paint = () => new Promise(done => requestAnimationFrame(() => requestAnimationFrame(()=>done(true))));
function rows(n) {
  const t=performance.now();
  const template = document.createElement("template");
  template.innerHTML = '<section><div>Open</div><div><b></b><small>Assigned to Robin</small></div><div>Updated today</div></section>';
  const batch = document.createDocumentFragment();
  for(let i=0;i<n;i++) {
    const row=template.content.firstElementChild.cloneNode(true);
    row.querySelector('b').textContent='Ticket '+i+' — Review the latest changes before publishing this release';
    batch.append(row);
  }
  app.replaceChildren(batch);
  verify(app.offsetHeight === n*51,'row heights '+app.offsetHeight);
  return performance.now()-t;
}
function resize() {
  let times=[];
  for (const width of [560,800,560,800,560,800]) {
    const start=performance.now();
    app.style.width=width+'px';
    const row=app.lastElementChild;
    verify(row.offsetWidth===width && row.offsetTop===(app.childElementCount-1)*51,'grid geometry');
    times.push(performance.now()-start);
  }
  return times;
}
function mutate() {
  for(let i=0;i<app.children.length;i+=4) {
    const row=app.children[i];
    row.querySelector('b').textContent="Edited "+i;
    row.lastElementChild.replaceWith(row.lastElementChild.cloneNode(true));
  }
  const r=document.createRange();
  r.selectNodeContents(app.querySelector('b'));
  verify(r.toString()==='Edited 0' && r.getBoundingClientRect().width>0,'text range');
  const first=app.querySelector('b').getBoundingClientRect();
  verify(document.elementFromPoint(first.left+1,first.top+2)===app.querySelector('b'),'hit test');
  return [app.offsetHeight,first.width,r.getBoundingClientRect().width];
}
function columns() {
  app.innerHTML='<article id="columns"><div><i></i><p></p></div></article>'+
    '<svg width="360" height="50"><text x="0" y="30" textLength="220">SVG <tspan>label</tspan></text></svg>'+
    '<div style="writing-mode:vertical-rl;height:160px"><ruby>word<rt>annotation</rt></ruby> שלום hello</div>';
  const host=document.querySelector('article'),p=host.querySelector('p');
  const marks=[];
  for(const count of [3,1,4,1,2,3]) {
    host.style.columns=String(count);
    host.style.height=count===1?'auto':'100px';
    p.innerHTML='abc <strong>def</strong> ghi שלום<br>'.repeat(13);
    const boxes=p.getClientRects();
    verify(count===1 ? boxes.length===1 : boxes.length>=3,'fragment count '+boxes.length);
    const range=document.createRange();
    range.selectNodeContents(p);
    verify(range.getClientRects().length>=13,'fragmented range');
    marks.push([boxes.length,boxes[boxes.length-1].x,host.offsetHeight,range.getClientRects().length]);
    p.textContent='single';
    verify(p.getClientRects().length===1,'shrink to one fragment');
  }
  p.innerHTML='abc <strong>def</strong> ghi שלום<br>'.repeat(13);
  const svg=document.querySelector('text');
  verify(svg.getComputedTextLength()>0,'svg text');
  return [marks,svg.getBBox().width,app.offsetHeight];
}
async function frames(n) {
  const pending=[];
  for(let i=0;i<n;i++) {
    const f=document.createElement("iframe");
    pending.push(new Promise(done=>f.onload=()=>done()));
    f.srcdoc='<!doctype html><style>div{height:32px}</style><div>Frame '+i+'</div>';
    app.append(f);
  }
  await Promise.all(pending);
  for (const f of app.children) verify(f.contentDocument.querySelector("div").offsetHeight===32,'frame layout');
  return [app.children.length,app.offsetHeight];
}
async function animation() {
  // First materialize the document timeline during a frame, after the idle
  // animation clock has already advanced. rAF must observe the same time.
  const t=await new Promise(requestAnimationFrame);
  const timeline=document.timeline;
  verify(t===timeline.currentTime && timeline===document.timeline,'default timeline origin');
  const shifted=new DocumentTimeline({originTime:250});
  verify(Math.abs(t-shifted.currentTime-250)<.01,'custom timeline origin');
  app.innerHTML=`<style>
    @keyframes shift { from { transform:translateX(0) } to { transform:translateX(40px) } }
    #card {position:relative; background:#def; width:180px; height:80px;
      animation:shift 2s -1s linear paused both; overflow:scroll}
    #card q {quotes:"[" "]" "<<" ">>"}
    #card div {height:200px; transform:translateX(2px)}
    #card strong {position:sticky; top:0; display:block; background:#fea}
    </style><article id=card><div><strong>sticky</strong><q>abc<q>abc</q></q></div></article>`;
  const card=document.querySelector('#card');
  const q=card.querySelector('q');
  verify(card.offsetWidth===180 && card.getBoundingClientRect().left===20,'CSS animation');
  verify(document.getAnimations().length===1,'animation registry');
  const full=q.offsetWidth;
  q.style.contain='style';
  const scoped=q.offsetWidth;
  q.style.contain='none';
  verify(full===q.offsetWidth,'restored quotes');
  card.scrollTop=40;
  await paint();
  verify(document.elementFromPoint(34,8)===card.querySelector('strong'),'transformed sticky hit');
  const player=card.animate([{opacity:1},{opacity:.5}],{duration:80,fill:'both'});
  await player.ready;
  await player.finished;
  verify(getComputedStyle(card).opacity==='0.5','WAAPI finish');
  player.cancel();
  await paint();
  verify(getComputedStyle(card).opacity==='1' && document.getAnimations().length===1,'cancel');
  return [full,scoped,card.scrollTop,card.getBoundingClientRect().left];
}
function highlight() {
  app.innerHTML='<style>::highlight(review) { color:blue; background:gold; text-decoration:underline }</style><p>A long selection wraps over several words.</p>';
  const p=app.querySelector('p');
  const range=new Range();
  range.setStart(p.firstChild,2);
  range.setEnd(p.firstChild,16);
  CSS.highlights.set('review',new Highlight(range));
  p.firstChild.insertData(0,'note: ');
  verify(range.toString()==='long selection','highlight after text edits');
  const rect=range.getBoundingClientRect();
  verify(rect.width>0,'highlight bounds');
  return [rect.x,rect.width,range.startOffset,range.endOffset];
}
function clearHighlight() {
  const p=app.querySelector('p');
  const d=document.implementation.createHTMLDocument('');
  d.body.append(p);
  app.append(p);
  verify(CSS.highlights.delete('review'),'highlight removal');
  return p.offsetWidth;
}
function colors() {
  // The shader changes the RGB channels even at alpha zero. Check the CSSOM
  // values as well as the screenshot and stress later copy-on-write changes.
  app.innerHTML=`<style>
    #tiles {display:grid;grid-template-columns:repeat(3,160px);gap:8px}
    #tiles>* {padding:8px;height:55px}
    #tiles .image {background-image:linear-gradient(90deg,#e005,#00d9),
      radial-gradient(#fff,#0002);background-repeat:no-repeat;background-size:50% 80%,cover}
    #tiles .effect {box-shadow:inset 0 0 4px red,1px 0 5px #00f6;
      border-radius:8px;border:3px solid #333;outline:1px solid purple}
    #tiles .mixed {color:#324ea8;background:rgba(255,0,0,0);overflow:hidden;isolation:isolate}
    #tiles .bg {background-color:rgba(240,240,240,.6);color:transparent}
    #tiles a {text-decoration-color:rgb(134,65,19);border-bottom:2px solid currentcolor}
    #tiles a:visited {outline-color:indigo}
    </style><div id=tiles><div>one</div><div>two</div><div>three</div>
    <div class=image>image</div><div class=effect>shadow</div><div class=mixed>mixed</div>
    <div class=bg>invisible</div><a href="#here">link</a><div>host</div></div>`;
  const tiles=document.querySelector('#tiles');
  const shadow=tiles.lastChild.attachShadow({mode:'open'});
  shadow.innerHTML='<span style="background-color:transparent">inside</span>';
  const [a,b,c]=tiles.children;
  const sample=element=>{
    const s=getComputedStyle(element);
    return [s.color,s.backgroundColor,s.backgroundImage,s.backgroundSize,s.boxShadow,
            s.borderBottomColor,s.borderTopLeftRadius,s.outlineColor,s.isolation,s.textDecorationColor];
  };
  const initial=sample(a);
  for (const klass of ['image','effect','mixed','bg','']) {
    b.className=klass;
    b.style.backgroundPosition=klass?'4px 7px':'';
    verify(JSON.stringify(sample(a))===JSON.stringify(initial),'changed preceding sibling');
    verify(JSON.stringify(sample(c))===JSON.stringify(initial),'changed following sibling');
    verify(b.offsetHeight===55,'color mutation geometry');
  }
  verify(JSON.stringify(sample(b))===JSON.stringify(initial),'restored default style');
  return [...tiles.children,shadow.firstChild].map(sample);
}
function boxGeometry() {
  // Exercise sparse and dense geometry, both with and without inline items.
  app.innerHTML='<article style="display:grid;grid-template-columns:repeat(4,180px)"></article>';
  const host=app.firstChild;
  const cases=[];
  for(let mask=0;mask<32;mask++) {
    const box=host.appendChild(document.createElement('div'));
    const label=box.appendChild(document.createElement('span'));
    label.textContent='Ticket '+mask;
    cases.push({box,label});
  }
  const geometry=[];
  for(const direction of ['ltr','rtl','ltr']) {
    host.dir=direction;
    for (let i=0;i<cases.length;i++) {
      const {box,label}=cases[i];
      const mask=direction==='ltr' ? i : i^31;
      box.style.cssText='width:143px;height:47px;background:#eee;'+
        (mask&1?'border:3px solid teal;':'')+
        (mask&2?'padding:4px 5% 2px 6px;':'')+
        (mask&4?'margin:3px 1px 4px auto;':'')+
        (mask&8?'overflow:scroll;':'');
      label.style.cssText=mask&16 ? 'display:block;width:160px;height:65px' : '';
    }
    const round=cases.map(({box,label})=>{
      box.scrollTop=0;
      const rect=box.getBoundingClientRect(), child=label.getBoundingClientRect();
      verify(rect.width===143 && rect.height===47,'border box dimensions');
      box.scrollTop=8;
      return [rect.x,rect.y,child.x-rect.x,child.y-rect.y,child.width,child.height,
              box.clientWidth,box.clientHeight,box.scrollWidth,box.scrollHeight,box.scrollTop];
    });
    geometry.push(round);
  }
  verify(JSON.stringify(geometry[0])===JSON.stringify(geometry[2]),'geometry after style changes');
  return geometry[0].concat(geometry[1]);
}
function markerGroup() {
  app.innerHTML=`<style>
    #rail {display:flex; width:250px; overflow-x:scroll; scroll-marker-group:after}
    #rail::scroll-marker-group {display:flex; gap:3px}
    #rail article {flex:0 0 200px; background:#def}
    #rail article::scroll-marker {content:"•"; display:block}
    </style><div id="rail"></div>`;
  const rail=document.querySelector('#rail');
  const widths=[];
  for (const count of [5,1,8,0,4]) {
    rail.innerHTML='<article>item</article>'.repeat(count);
    widths.push(rail.scrollWidth);
    verify(rail.scrollWidth===Math.max(250,200*count),'rail width');
  }
  return widths;
}
async function loading() {
  app.replaceChildren();
  window.scriptOrder=[];
  function load(name,mode) {
    return new Promise((resolve,reject)=>{
      const script=document.createElement('script');
      script.async=mode!=='ordered';
      if(mode==='module') script.type='module';
      script.onload=()=>{script.remove();resolve()};
      script.onerror=()=>reject(Error('load '+name));
      script.src='data:text/javascript,'+encodeURIComponent('window.scriptOrder.push("'+name+'")');
      app.append(script);
    });
  }
  await Promise.all([load('first','ordered'),load('second','ordered'),
                     load('async','async'),load('module','module')]);
  verify(scriptOrder.length===4 && scriptOrder.indexOf('first')<scriptOrder.indexOf('second'),
         'script ordering');
  const frame=document.createElement('iframe');
  const target='<!DOCTYPE html><p id="landing">jump</p><script>'+
      'parent.postMessage([location.hash,document.fragmentDirective===document.fragmentDirective],"*");<\/script>';
  const landing=new Promise((resolve,reject)=>{
    const timer=setTimeout(()=>reject(Error('timed out waiting for refresh')),5000);
    function receive(event) {
      if(event.source!==frame.contentWindow) return;
      clearTimeout(timer);
      removeEventListener('message',receive);
      resolve(event.data);
    }
    addEventListener('message',receive);
  });
  frame.srcdoc='<meta http-equiv=refresh content="0;url=data:text/html,'+
      encodeURIComponent(target)+'#landing:~:text=jump">';
  app.append(frame);
  const result=await landing;
  verify(result[0]==='#landing' && result[1],'fragment visibility '+JSON.stringify(result));
  frame.remove();
  return [scriptOrder.sort(),result];
}
function detached(n) {
  window.docs=Array.from({length:n},()=>document.implementation.createHTMLDocument(''));
  for (const d of docs) d.body.innerHTML='<div><span>detached</span></div>';
  return docs.length;
}
</script>
"""


def connect(port, browser, url):
    end = time.monotonic() + 30
    while time.monotonic() < end:
        if browser.poll() is not None:
            raise RuntimeError(f'browser exited {browser.returncode}')
        try:
            with urllib.request.urlopen(f'http://127.0.0.1:{port}/json/list', timeout=2) as r:
                for target in json.load(r):
                    if target.get('url') == url:
                        return websocket.create_connection(target['webSocketDebuggerUrl'],
                                                           suppress_origin=True, timeout=90)
        except OSError:
            pass
        time.sleep(.05)
    raise TimeoutError('no CDP target for local fixture')


def test(ws, args, env, port, initial_shader, fixture_url):
    serial = 0

    def call(method, *, channel=ws, **params):
        nonlocal serial
        serial += 1
        channel.send(json.dumps(dict(id=serial, method=method, params=params)))
        while True:
            message = json.loads(channel.recv())
            if message.get('id') == serial:
                if 'error' in message:
                    raise RuntimeError(message)
                return message['result']

    def renderer_memory():
        import psutil

        # Older CEF renderers still have --type=zygote in /proc. Use the
        # browser's process roles and check the PID set across snapshots.
        with urllib.request.urlopen(f'http://127.0.0.1:{port}/json/version', timeout=5) as response:
            endpoint = json.load(response)['webSocketDebuggerUrl']
        with closing(websocket.create_connection(endpoint, suppress_origin=True, timeout=5)) as channel:
            processes = call('SystemInfo.getProcessInfo', channel=channel)['processInfo']
        pids = [p['id'] for p in processes if p['type'].lower() == 'renderer']
        if not pids:
            raise RuntimeError('no renderer in test browser')
        return {pid: psutil.Process(pid).memory_full_info() for pid in pids}

    def js(expr):
        out = call('Runtime.evaluate', expression=expr, returnByValue=True, awaitPromise=True)
        if 'exceptionDetails' in out:
            raise RuntimeError(out)
        return out['result'].get('value')

    def snapshot(pixels=False):
        js('paint()')
        out = {}
        if pixels:
            data = call('Page.captureScreenshot', format='png')['data']
            out['image'] = hashlib.sha256(base64.b64decode(data)).hexdigest()
        for _ in range(2):
            call('HeapProfiler.collectGarbage')
        out['dom'] = call('Memory.getDOMCounters')
        out['bytes'] = int(call('Runtime.getHeapUsage')['embedderHeapUsedSize'])
        assert out['bytes'] > 0
        return out

    def churn():
        if args.churn == 'layoutChurn':
            # Warm up the template contents document outside the measurement.
            js('layoutChurn(2, 2)')
        out = {'empty': snapshot()}
        renderers = renderer_memory()
        events = []
        call('Tracing.start', transferMode='ReportEvents', categories='devtools.timeline,v8')
        checksum, samples = js(f'{args.churn}({args.rows})')
        call('Tracing.end')
        while True:
            message = json.loads(ws.recv())
            if message.get('method') == 'Tracing.tracingComplete':
                break
            if message.get('method') == 'Tracing.dataCollected':
                events.extend(e for e in message['params']['value']
                              if e.get('pid') in renderers and e.get('ph') == 'X')
        if not events:
            raise RuntimeError('no renderer trace events')
        sample = snapshot()
        assert sample['dom'] == out['empty']['dom'], sample
        sample['geometry'] = checksum
        for key, values in samples.items():
            sample[key + '_ms'] = statistics.median(values[2:])
        if args.churn == 'layoutChurn':
            sample['samples_ms'] = samples
            # layoutChurn mounts a grid on even passes and text on odd ones.
            # Exclude the first pass of each kind from the medians above and
            # below, but keep them in total time and natural GC statistics.
            for offset, kind in enumerate(('grid', 'text')):
                for key, values in samples.items():
                    sample[f'{kind}_{key}_ms'] = statistics.median(values[2 + offset::2])
                sample[f'{kind}_total_ms'] = sum(sum(v[offset::2]) for v in samples.values())
        sample['total_ms'] = sum(sum(values) for values in samples.values())
        for name in ('MinorGC', 'MajorGC'):
            durations = [e['dur'] for e in events if e['name'] == name]
            sample[name] = {'count': len(durations), 'ms': sum(durations) / 1000}
        out['churn'] = sample
        return out

    def population():
        kind = args.population
        out = {'empty': snapshot()}
        before = renderer_memory()

        def record_memory(sample, processes):
            if before.keys() != processes.keys():
                raise RuntimeError('renderer population changed during test')
            sample['renderers'] = len(processes)
            sample['uss'] = sum(info.uss for info in processes.values())
            sample['pss'] = sum(info.pss for info in processes.values())

        record_memory(out['empty'], before)
        builder = {'inbox': 'inbox', 'textflow': 'textFlow'}.get(kind)
        panels = kind in ('gridcards', 'widegrid', 'subgrid')
        visible = builder is not None or panels
        if kind == 'widegrid':
            duration = js(f'wideGrid({args.rows})')
        elif panels:
            duration = js(f'gridPanels({args.rows},{json.dumps(kind == "subgrid")})')
        else:
            duration = js(f'{builder}({args.rows})' if visible else f'populate("{kind}",{args.rows})')
        out[kind] = snapshot(visible)
        record_memory(out[kind], renderer_memory())
        out[kind]['create_ms'] = duration
        if panels:
            times, metrics = js('gridChanges()')
            out['gridChanges'] = snapshot(True)
            record_memory(out['gridChanges'], renderer_memory())
            out['gridChanges']['resize_ms'] = statistics.median(times)
            out['gridChanges']['resize_cycle_ms'] = sum(times) / (len(times) // 2)
            out['gridChanges']['geometry'] = metrics
            metrics = js('gridEdges()')
            out['gridEdges'] = snapshot(True)
            out['gridEdges']['geometry'] = metrics
            if kind == 'subgrid':
                for cycle in range(3):
                    metrics = js('gridLifetime()')
                    sample = snapshot()
                    if js('gridRefs.some(ref => ref.deref() !== undefined)'):
                        raise AssertionError('removed subgrid still reachable after GC')
                    record_memory(sample, renderer_memory())
                    if cycle:
                        first = out['reinsert0']
                        if metrics != first['geometry'] or sample['dom'] != first['dom']:
                            raise AssertionError('inconsistent subgrid geometry or retained nodes')
                    else:
                        sample['geometry'] = metrics
                    out[f'reinsert{cycle}'] = sample
        if kind == 'textflow':
            times, metrics = js(f'reflow({args.reflow_cycles})')
            out['reflow'] = snapshot(True)
            record_memory(out['reflow'], renderer_memory())
            out['reflow']['resize_ms'] = statistics.median(times)
            out['reflow']['resize_samples_ms'] = times
            out['reflow']['resize_cycle_ms'] = sum(times) / args.reflow_cycles
            out['reflow']['geometry'] = metrics
            metrics = js('shapedGraphics()')
            out['graphics'] = snapshot(True)
            out['graphics']['geometry'] = metrics
            metrics = js('textPositions()')
            out['positions'] = snapshot(True)
            out['positions']['geometry'] = metrics
            metrics = js('complexLines()')
            out['complexLines'] = snapshot(True)
            out['complexLines']['geometry'] = metrics
        return out

    def dom_fixture():
        out = {'empty': snapshot()}
        for kind in ('bare', 'text', 'class', 'pair', 'parser', 'mixed'):
            duration = js(f'populate("{kind}",{args.rows}*4)')
            out[kind] = snapshot()
            out[kind]['create_ms'] = duration
            js('app.replaceChildren()')
        duration = js(f'inbox({args.rows})')
        out['inbox'] = snapshot(True)
        out['inbox']['create_ms'] = duration
        out['inbox']['traverse_ms'] = statistics.median(js('traverse()'))
        for name in ('editInbox', 'editText', 'attributes', 'reactions', 'afterGC', 'roots', 'scripts'):
            dims = js(name + '()')
            out[name] = snapshot(True)
            out[name]['geometry'] = dims
        # AX can create node wrappers, style and layout data. Enable it only
        # after collecting the uninstrumented measurements.
        call('Accessibility.enable')
        for changed in (False, True):
            js('accessibility(' + json.dumps(changed) + ')')
            sample = snapshot(True)
            tree = call('Accessibility.getFullAXTree')['nodes']
            sample['geometry'] = [
                [node['role']['value'], node.get('name', {}).get('value'),
                 node.get('value', {}).get('value'),
                 [[p['name'], p['value'].get('value')] for p in node.get('properties', [])
                  if p['name'] in ('checked', 'expanded', 'selected', 'disabled', 'level')]]
                for node in tree if not node['ignored']
            ]
            assert ['checkbox', 'Done' if changed else 'Ready', None,
                    [['checked', 'true' if changed else 'false']]] in sample['geometry'], sample
            out['axChanged' if changed else 'ax'] = sample
        call('Accessibility.disable')
        return out

    def shader_cycle():
        def metrics():
            names = {'LayoutCount', 'RecalcStyleCount', 'LayoutDuration', 'RecalcStyleDuration'}
            return {m['name']: m['value'] for m in call('Performance.getMetrics')['metrics']
                    if m['name'] in names}

        call('Performance.enable')
        original = js("""(() => {
          window.rootMutations=0;
          window.observer=new MutationObserver(changes=>rootMutations+=changes.length);
          observer.observe(document.documentElement,{attributes:true,attributeFilter:['style']});
          window.sampleColor=()=>getComputedStyle(app.children[1]).backgroundColor;
          return sampleColor();
        })()""")
        before = metrics()
        colors, painted = [], []

        def painted_color():
            x, y = js("(({left, top}) => [left + 2, top + 2])"
                      "(app.children[1].getBoundingClientRect())")
            data = call('Page.captureScreenshot', format='png')['data']
            image = Image.open(io.BytesIO(base64.b64decode(data))).convert('RGB')
            return image.getpixel((int(x), int(y)))

        for target in ('off', 'on'):
            subprocess.run([args.release.resolve()/'vimbrowser-ipc', 'shader', target],
                           env=env, stdout=subprocess.DEVNULL, check=True, timeout=10)
            # The previous refresh repeated after 300 ms. Include it even if
            # style resolution of the first change was synchronous.
            color = js("""(async () => {
              const elapsed = performance.now();
              while(performance.now()-elapsed<500) await paint();
              return sampleColor();
            })()""")
            colors.append(color)
            # Pages read their own colors. Only the screen shows the shader.
            painted.append(painted_color())
        after = metrics()
        call('Performance.disable')
        mutations = js("observer.disconnect(), delete window.observer, rootMutations")
        assert original == 'rgb(238, 238, 238)' and colors == [original] * 2, (original, colors)
        assert painted[0] == (238, 238, 238) != painted[1] and max(painted[1]) < 64, painted
        probe = snapshot(True)
        probe['geometry'] = colors
        probe['mutations'] = mutations
        probe.update({key: after[key]-value for key, value in before.items()})
        return probe

    call('Emulation.setDeviceMetricsOverride', width=900, height=700, deviceScaleFactor=1, mobile=False)
    # CDP can advertise the navigation's target URL while the renderer is
    # still on the initial, already complete, empty document.
    deadline = time.monotonic() + 30
    while True:
        state = js('[location.href, document.readyState, typeof paint]')
        if state == [fixture_url, 'complete', 'function']:
            break
        if time.monotonic() >= deadline:
            raise TimeoutError(f'fixture {fixture_url} did not load: {state}')
        time.sleep(.04)
    if initial_shader == 'off':
        js('paint()')
        color = js('getComputedStyle(document.body).color')
        assert color == 'rgb(0, 0, 0)', color
    if args.grid_names:
        cases = js('[...gridNames(1), ...gridNames(2)]')
        for case in cases:
            first, other = case['first'], case['other']
            if (first[0] == other[0] or first[1] == other[1] or
                    other != case['fresh'] or first != case['restored']):
                raise AssertionError(('stale named area placement', cases))
        return {'gridNames': {'geometry': cases}}
    if args.churn:
        return churn()
    if args.population:
        return population()
    if args.dom:
        return dom_fixture()
    out = {'empty': snapshot()}
    create = js(f'rows({args.rows})')
    out['grid'] = snapshot(True)
    out['grid']['create_ms'] = create
    if args.shader_cycle:
        out['shader'] = shader_cycle()
        assert out['shader']['image'] == out['grid']['image']
    timings = js('resize()')
    out['grid']['resize_ms'] = statistics.median(timings)
    dims = js('mutate()')
    out['edit'] = snapshot(True)
    out['edit']['geometry'] = dims
    dims = js('columns()')
    out['columns'] = snapshot(True)
    out['columns']['geometry'] = dims
    js('app.replaceChildren()')
    out['clear'] = snapshot()
    dims = js(f'frames({args.frames})')
    out['frames'] = snapshot(True)
    out['frames']['geometry'] = dims
    js('app.replaceChildren()')
    out['removed'] = snapshot()
    assert js(f'detached({args.documents})') == args.documents
    out['detached'] = snapshot()
    js('window.docs=null')
    out['final'] = snapshot()
    for name, expr in [('animation', 'animation()'), ('highlight', 'highlight()'),
                       ('adopt', 'clearHighlight()'), ('boxes', 'boxGeometry()'),
                       ('markers', 'markerGroup()'), ('colors', 'colors()'), ('loading', 'loading()')]:
        dims = js(expr)
        out[name] = snapshot(True)
        out[name]['geometry'] = dims
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('release', type=Path)
    parser.add_argument('--compare', type=Path)
    parser.add_argument('--rows', type=int, default=5000)
    parser.add_argument('--reflow-cycles', type=int, default=3)
    parser.add_argument('--frames', type=int, default=64)
    parser.add_argument('--documents', type=int, default=1000)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--shader-cycle', action='store_true')
    mode.add_argument('--shader-off', action='store_true')
    mode.add_argument('--dom', action='store_true')
    mode.add_argument('--churn', action='store_const', const='churn')
    mode.add_argument('--layout-churn', dest='churn', action='store_const', const='layoutChurn')
    mode.add_argument('--grid-names', action='store_true')
    mode.add_argument('--population', choices=(
        'bare', 'text', 'class', 'pair', 'mixed', 'inbox', 'textflow',
        'gridcards', 'widegrid', 'subgrid'))
    args = parser.parse_args()
    if args.reflow_cycles < 3:
        parser.error('--reflow-cycles must be at least 3 to verify layout stability')
    if args.rows < 1:
        parser.error('--rows must be positive')
    if args.shader_cycle and args.rows < 2:
        parser.error('--shader-cycle requires at least two rows')
    if args.dom and args.rows < 10:
        parser.error('--dom requires at least ten rows')
    release = args.release.resolve()
    with tempfile.TemporaryDirectory(prefix='vb-core-') as root:
        profile = Path(root)
        page = profile / 'fixture.html'
        if args.dom or args.population or args.churn or args.grid_names:
            page.write_bytes(Path(__file__).with_name('test-engine-core-dom.html').read_bytes())
        else:
            page.write_text(FIXTURE)
        with socket.socket() as sock:
            sock.bind(('127.0.0.1', 0))
            port = sock.getsockname()[1]
        # Start both binaries in the measured state. A post-load toggle leaves
        # the old renderer with a pending style refresh during the first sample.
        plain = args.dom or args.population or args.churn or args.grid_names or args.shader_off
        initial_shader = 'off' if plain else 'on'
        # Older subprocesses reread the profile even though the browser was
        # given a command-line override.
        (profile / 'state').write_text(f'shader={initial_shader}\n')
        env = dict(os.environ, VIMBROWSER_PROFILE_DIR=root, VIMBROWSER_IPC=str(profile / 'ipc.sock'),
                   VIMBROWSER_STATE_PATH=str(profile / 'state'))
        browser = subprocess.Popen([release / 'vimbrowser', '--disable-gpu', f'--profile-dir={root}',
                                    f'--vimbrowser-shader={initial_shader}',
                                    f'--remote-debugging-port={port}', page.as_uri()],
                                   env=env, cwd=release, start_new_session=True,
                                   stdout=subprocess.DEVNULL)
        try:
            ws = connect(port, browser, page.as_uri())
            try:
                results = test(ws, args, env, port, initial_shader, page.as_uri())
            finally:
                ws.close()
        finally:
            if browser.poll() is None:
                os.killpg(browser.pid, signal.SIGTERM)
                try:
                    browser.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    os.killpg(browser.pid, signal.SIGKILL)
                    browser.wait()
    print(json.dumps(results, indent=2))
    if args.compare:
        before = json.loads(args.compare.read_text())
        for name, case in results.items():
            for key in ('dom', 'geometry', 'image', 'renderers'):
                if case.get(key) != before[name].get(key):
                    raise AssertionError((name, key, case.get(key), before[name].get(key)))


if __name__ == '__main__':
    main()
