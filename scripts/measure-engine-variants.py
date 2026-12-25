#!/usr/bin/env python3
"""Compare engine builds that differ only in how they were compiled.

  python3 scripts/measure-engine-variants.py --fetch
  python3 scripts/measure-engine-variants.py run --output results.jsonl --rounds 12 \
      base=/builds/base/vimbrowser pgo=/builds/pgo/vimbrowser lto=/builds/lto/vimbrowser
  python3 scripts/measure-engine-variants.py report results.jsonl

Each round runs every suite once in every build, in an order that rotates, with a new
profile each time. The report compares a build with the first one round by round, so a
slow stretch of the machine counts for both. Everything is served from this machine.

--lanes runs several rounds at once, each on its own CPUs, to save time on a big machine.
It is only fair because all builds in a round share those CPUs.

"pages" replays real sites that --record-pages saved with Web Page Replay (set WPR to
its binary, built from third_party/catapult's web_page_replay_go). Scripts and images
are the sites' own.
"""
import argparse
import collections
import contextlib
import functools
import http.server
import json
import math
import multiprocessing
import os
from pathlib import Path
import queue
import random
import signal
import statistics
import subprocess
import sys
import threading
import time

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tests"))
from engine_harness import MAC, launch, unused_port, until  # noqa: E402

CACHE = Path(os.environ.get("VIMBROWSER_BENCHMARKS",
                            Path.home() / ".cache/vimbrowser/benchmarks"))
SOURCES = {
    "speedometer": ("https://github.com/WebKit/Speedometer.git",
                    "1386415be8fef2f6b6bbdbe1828872471c5d802a"),  # release/3.1
    "jetstream2": ("https://github.com/WebKit/JetStream.git",
                   "332d8ee1e4d5c40d9492c56f6865e64a9525ee9f"),  # JetStream2.2
    "jetstream3": ("https://github.com/WebKit/JetStream.git",
                   "06785cf861ac44855f168cbbe829278c2802e6de"),  # JetStream3.0
}
PAGES = """https://en.wikipedia.org/wiki/Web_browser
https://github.com/torvalds/linux
https://developer.mozilla.org/en-US/docs/Web/CSS/Reference
https://stackoverflow.com/questions/tagged/javascript
https://www.bbc.com/news
https://www.theguardian.com/international
https://news.ycombinator.com/
https://www.youtube.com/
https://www.apple.com/
https://www.imdb.com/chart/top/
https://docs.python.org/3/library/functions.html
https://www.reddit.com/r/programming/""".split()

# Each scene changes everything it shows in every frame, so nothing is reused. With
# --disable-gpu the time is style, paint, Skia's raster code and the compositor.
PAINT = r"""<!doctype html><meta charset=utf-8><title>paint</title><style>
body{margin:0;overflow:hidden;font:14px/1.35 sans-serif}#s{position:relative;width:1250px;height:760px;overflow:hidden}
#s>*{position:absolute;box-sizing:border-box}
.card{width:150px;height:92px;padding:6px;border-radius:9px;border:1px solid #89a;
box-shadow:0 2px 7px #0005;background:linear-gradient(120deg,#fff,#cde);overflow:hidden}
.clip{width:120px;height:120px;clip-path:polygon(50% 0,100% 38%,82% 100%,18% 100%,0 38%)}
</style><div id=s></div><script>
const s=document.getElementById('s'),W=1250,H=760,NS='http://www.w3.org/2000/svg';
let seed=7;const rnd=n=>(seed=(seed*48271)%2147483647)%n;
const picture=document.createElement('canvas');picture.width=picture.height=160;
{const c=picture.getContext('2d');for(let i=0;i<60;i++){c.fillStyle=`hsl(${i*37},70%,55%)`;c.fillRect(rnd(160),rnd(160),40,40);}}
const words='Pack my box with five dozen liquor jugs. Žluťoučký kůň 漢字 Привет '.split(' ');
const scenes={
 text(){const p=[...Array(60)].map((_,i)=>{const e=document.createElement('div');e.style.cssText=`left:${i%3*415}px;top:${(i/3|0)*38}px;width:410px;height:38px;overflow:hidden`;
   e.textContent=Array.from({length:14},()=>words[rnd(words.length)]).join(' ');return s.appendChild(e);});
   return f=>p.forEach((e,i)=>{e.style.color=`hsl(${(f*7+i*11)%360},60%,30%)`;});},
 cards(){const p=[...Array(120)].map((_,i)=>{const e=document.createElement('div');e.className='card';e.textContent='Card '+i;return s.appendChild(e);});
   return f=>p.forEach((e,i)=>{e.style.left=(i*97+f*3)%W-40+'px';e.style.top=(i*53+f*2)%H-40+'px';});},
 clips(){const url=picture.toDataURL();const p=[...Array(90)].map((_,i)=>{const e=new Image;e.src=url;e.className='clip';return s.appendChild(e);});
   return f=>p.forEach((e,i)=>{e.style.left=(i*71+f*2)%W-40+'px';e.style.top=(i*37+f*3)%H-40+'px';e.style.transform=`rotate(${f*2+i*9}deg) scale(${1+(f+i)%9/20})`;e.style.opacity=.6+(i%5)/12;});},
 svg(){const v=document.createElementNS(NS,'svg');v.setAttribute('width',W);v.setAttribute('height',H);s.append(v);
   const p=[...Array(160)].map((_,i)=>{const e=document.createElementNS(NS,'path');e.setAttribute('fill',i%3?'none':`hsl(${i*9},60%,60%)`);e.setAttribute('stroke',`hsl(${i*17},60%,40%)`);e.setAttribute('stroke-width',1+i%6);return v.appendChild(e);});
   return f=>p.forEach((e,i)=>{const x=(i*83+f)%W,y=(i*47+f*2)%H;e.setAttribute('d',`M${x} ${y}q${40+f%30} -60 90 10t60 ${30+i%40}c-20 40 -90 60 -120 ${f%25}z`);});},
 canvas(){const c=document.createElement('canvas');c.width=W;c.height=H;s.append(c);const g=c.getContext('2d');
   return f=>{g.fillStyle='#fff';g.fillRect(0,0,W,H);for(let i=0;i<500;i++){const x=(i*89+f*3)%W,y=(i*61+f*2)%H;
     g.beginPath();g.lineWidth=1+i%9;g.strokeStyle=`hsl(${i*7},70%,50%)`;g.arc(x,y,8+i%30,f/20+i,f/20+i+4);g.stroke();
     if(i%10==0){g.drawImage(picture,x,y,60,60);g.fillStyle='#123';g.fillText('frame '+f,x,y);}}};}};
async function paint(name,frames){s.replaceChildren();seed=7;const step=scenes[name]();
 const next=()=>new Promise(requestAnimationFrame);
 for(let f=0;f<30;f++){step(f);await next();}
 const start=performance.now();for(let f=30;f<30+frames;f++){step(f);await next();}
 return (performance.now()-start)/frames;}
async function all(frames){const r={};for(const name in scenes)r[name]=await paint(name,frames);return r;}
</script>"""


# Short loops over strings that Blink has not seen before, and over ones it has.
STRINGS = """<!doctype html><div id=box></div><script>
function strings(count) {
  const box = document.getElementById('box'), times = {};
  const cases = {
    'fresh attribute': i => box.setAttribute('data-x', 'value ' + i),
    'known attribute': i => box.setAttribute('title', i & 1 ? 'one' : 'two'),
    'fresh class': i => { box.className = 'c' + i; },
    'text': i => { box.textContent = 'text ' + i; },
    'read attribute': i => box.getAttribute('title').length,
  };
  let next = 0;
  for (const [name, run] of Object.entries(cases)) {
    const all = [];
    for (let round = 0; round < 15; round++) {
      const start = performance.now();
      for (const end = next + count; next < end; next++) run(next);
      all.push((performance.now() - start) * 1e6 / count);
    }
    times[name] = all.sort((a, b) => a - b)[7];
  }
  return times;
}
</script>"""

# Work that the recording of Google's profile hardly touches: codecs, compression, ciphers,
# sound, filters, markup and storage. A build that treats unseen code as cold shows it here.
RARE = r"""<!doctype html><meta charset=utf-8><div id=box></div><script>
const W=1024,H=768,box=document.getElementById('box');
let seed=7;const rnd=n=>(seed=(seed*48271)%2147483647)%n;
function drawing(width,height,shift){const c=new OffscreenCanvas(width,height),g=c.getContext('2d',{willReadFrequently:true});
 g.fillStyle='#fff';g.fillRect(0,0,width,height);seed=7;
 for(let i=0;i<400;i++){g.fillStyle=`hsl(${i*37+shift},70%,55%)`;g.beginPath();g.arc((rnd(width)+shift*3)%width,rnd(height),5+rnd(60),0,7);g.fill();}
 g.fillStyle='#123';g.font='20px serif';for(let i=0;i<30;i++)g.fillText('The quick brown fox '+i,rnd(width),rnd(height));return c;}
const bytes=n=>{const a=new Uint8Array(n);seed=11;for(let i=0;i<n;i++)a[i]=(rnd(64)+i%7*3)&255;return a;};
const words=n=>{seed=13;const w='alpha beta gamma delta <b>bold</b> &amp; epsilon zeta theta iota kappa'.split(' ');let r='';while(r.length<n)r+=w[rnd(w.length)]+' ';return r;};
const pump=(stream,data)=>new Response(new Blob([data]).stream().pipeThrough(stream)).arrayBuffer();
async function image(type){const blob=await drawing(W,H,0).convertToBlob({type,quality:.8});
 return[()=>drawn.convertToBlob({type,quality:.8}),async()=>{const b=await createImageBitmap(blob);b.close();}];}
const drawn=drawing(W,H,0);
async function video(codec){const chunks=[];let config;const size={width:640,height:480};
 const frames=[...Array(30)].map((_,i)=>new VideoFrame(drawing(640,480,i),{timestamp:i*33333}));
 const encode=async keep=>{const e=new VideoEncoder({output:(c,m)=>{if(keep){chunks.push(c);config??=m.decoderConfig;}},error:x=>{throw x;}});
  e.configure({codec,...size,bitrate:2e6,framerate:30,latencyMode:'realtime',...(codec.startsWith('avc')?{avc:{format:'annexb'}}:{})});frames.forEach((f,i)=>e.encode(f,{keyFrame:!i}));await e.flush();e.close();};
 await encode(true);
 const decode=async()=>{let n=0;const d=new VideoDecoder({output:f=>{n++;f.close();},error:x=>{throw x;}});d.configure({...config,hardwareAcceleration:'prefer-software'});
  for(const c of chunks)d.decode(c);await d.flush();d.close();if(n!=30)throw Error(codec+' '+n);};
 return[()=>encode(false),decode];}
async function sound(){const a=new OfflineAudioContext(2,44100*6,44100),o=a.createOscillator(),f=a.createBiquadFilter(),d=a.createDynamicsCompressor(),c=a.createConvolver(),p=a.createPanner();
 o.type='sawtooth';p.panningModel='HRTF';p.positionX.value=2;const b=a.createBuffer(2,22050,44100);for(let k=0;k<2;k++){const x=b.getChannelData(k);for(let i=0;i<x.length;i++)x[i]=(rnd(200)/100-1)*(1-i/x.length);}
 c.buffer=b;o.connect(f).connect(d).connect(c).connect(p).connect(a.destination);o.start();await a.startRendering();}
const XSL='<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"><xsl:template match="/"><ul><xsl:for-each select="r/i[@k mod 3=1]"><xsl:sort select="@k" order="descending"/><li><xsl:value-of select="concat(@k,.)"/></li></xsl:for-each></ul></xsl:template></xsl:stylesheet>';
async function cases(){const data=bytes(4e6),text=words(2e6),r={};
 for(const t of['jpeg','png','webp']){[r['encode '+t],r['decode '+t]]=await image('image/'+t);}
 for(const[n,c]of[['vp8','vp8'],['vp9','vp09.00.10.08'],['h264','avc1.42001f']]){[r['encode '+n],r['decode '+n]]=await video(c);}
 r.sound=sound;
 for(const f of['gzip','deflate-raw']){const packed=await pump(new CompressionStream(f),text);r['pack '+f]=()=>pump(new CompressionStream(f),text);r['unpack '+f]=()=>pump(new DecompressionStream(f),packed);}
 const S=crypto.subtle,aes=await S.generateKey({name:'AES-GCM',length:256},false,['encrypt']),ec=await S.generateKey({name:'ECDSA',namedCurve:'P-256'},false,['sign','verify']),rsa=await S.generateKey({name:'RSASSA-PKCS1-v1_5',modulusLength:2048,publicExponent:new Uint8Array([1,0,1]),hash:'SHA-256'},false,['sign']);
 r.hash=async()=>{for(const h of['SHA-1','SHA-256','SHA-512'])await S.digest(h,data);};
 r.cipher=async()=>{for(let i=0;i<8;i++)await S.encrypt({name:'AES-GCM',iv:new Uint8Array(12)},aes,data);};
 r.sign=async()=>{for(let i=0;i<60;i++){await S.sign({name:'ECDSA',hash:'SHA-256'},ec.privateKey,data.subarray(0,64));await S.sign('RSASSA-PKCS1-v1_5',rsa.privateKey,data.subarray(0,64));}};
 r.html=()=>{for(let i=0;i<4;i++)new DOMParser().parseFromString('<p>'+text.slice(0,4e5),'text/html');};
 const xml='<r>'+[...Array(6000)].map((_,i)=>`<i k="${i}">v${i*7%100}</i>`).join('')+'</r>',xp=globalThis.XSLTProcessor&&new XSLTProcessor();
 r.xml=()=>{const d=new DOMParser().parseFromString(xml,'text/xml');new XMLSerializer().serializeToString(d);d.evaluate('count(//i[@k>100 and contains(.,"3")])',d,null,1,null);if(xp){xp.reset?.();xp.importStylesheet(new DOMParser().parseFromString(XSL,'text/xml'));xp.transformToFragment(d,document);}};
 r.unicode=()=>{const c=new Intl.Collator('de'),n=new Intl.NumberFormat('fr',{style:'currency',currency:'EUR'}),f=new Intl.DateTimeFormat('ja',{dateStyle:'full',timeStyle:'long'}),g=new Intl.Segmenter('th',{granularity:'word'});
  const w=text.slice(0,6e4).split(' ');w.sort(c.compare);for(let i=0;i<4000;i++){n.format(i*1.37);f.format(i*1e8);}[...g.segment('สวัสดีชาวโลกยินดีต้อนรับ'.repeat(80))];text.slice(0,2e5).normalize('NFKD');new TextDecoder('shift_jis').decode(data.subarray(0,4e5));new TextDecoder('gb18030').decode(data.subarray(0,4e5));};
 r.clone=()=>{for(let i=0;i<6;i++)structuredClone({a:[...Array(9000)].map((_,k)=>({k,s:'x'+k,d:new Date(k)})),m:new Map([...Array(3000)].map((_,k)=>[k,{k}]))});};
 r.database=async()=>{const open=indexedDB.open('b');open.onupgradeneeded=()=>open.result.createObjectStore('s',{keyPath:'k'}).createIndex('v','v');const db=await new Promise((y,n)=>{open.onsuccess=()=>y(open.result);open.onerror=()=>n(open.error);});
  const t=db.transaction('s','readwrite'),s=t.objectStore('s');s.clear();for(let i=0;i<1500;i++)s.put({k:i,v:i%50,x:'value '+i});await new Promise(y=>t.oncomplete=y);
  await new Promise(y=>{const q=db.transaction('s').objectStore('s').index('v').getAll(IDBKeyRange.bound(10,40));q.onsuccess=y;});db.close();};
 const g=new OffscreenCanvas(W,H).getContext('2d',{willReadFrequently:true});
 r.filters=()=>{for(const f of['blur(6px)','drop-shadow(4px 4px 5px red)','hue-rotate(40deg) contrast(1.4) saturate(2)','sepia(1) brightness(.8)']){g.filter=f;g.drawImage(drawn,0,0);}g.filter='none';
  for(const m of['multiply','luminosity','color-dodge','xor']){g.globalCompositeOperation=m;g.drawImage(drawn,5,5);}g.globalCompositeOperation='source-over';
  const p=g.createConicGradient(1,W/2,H/2);p.addColorStop(0,'red');p.addColorStop(1,'#00f8');g.fillStyle=p;g.fillRect(0,0,W,H);g.setTransform(1,.2,.1,.9,3,4);g.imageSmoothingQuality='high';g.drawImage(drawn,0,0,W/3,H/3);g.resetTransform();g.getImageData(0,0,W,H);};
 r.layout=()=>{box.innerHTML='<table>'+('<tr>'+'<td>cell text <b>bold</b>'.repeat(12)).repeat(150)+'</table><div style="columns:4;direction:rtl;hyphens:auto">'+words(3e4)+'</div><div style="writing-mode:vertical-rl;height:300px">漢字かな交じり文'.concat('漢字'.repeat(900),'</div><math><mfrac><msqrt><mi>x</mi></msqrt><mn>2</mn></mfrac></math>');box.offsetHeight;getSelection().selectAllChildren(box);getSelection().toString();getSelection().removeAllRanges();box.replaceChildren();};
 return r;}
async function rare(rounds){const all=await cases(),times={};for(const[name,run]of Object.entries(all)){await run();const t=[];for(let i=0;i<rounds;i++){const s=performance.now();await run();t.push(performance.now()-s);}times[name]=t.sort((a,b)=>a-b)[rounds>>1];}return times;}
</script>"""


class Files(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      ".mjs": "text/javascript", ".js": "text/javascript",
                      ".wasm": "application/wasm"}

    def log_message(self, *_):
        pass

    def do_GET(self):
        page = {"/paint": PAINT, "/strings": STRINGS, "/rare": RARE}.get(self.path.split("?")[0])
        if page:
            data = page.encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        super().do_GET()

    def do_POST(self):
        ANSWERS.put(self.rfile.read(int(self.headers["Content-Length"])))
        self.send_response(204)
        self.end_headers()


ANSWERS = queue.SimpleQueue()


class Server(http.server.ThreadingHTTPServer):
    request_queue_size = 128
    daemon_threads = True

    def handle_error(self, *_):
        pass  # The browser is closed while a benchmark still loads something.


@contextlib.contextmanager
def served():
    handler = functools.partial(Files, directory=str(CACHE))
    with Server(("127.0.0.1", 0), handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{server.server_address[1]}"
        server.shutdown()


def tree(browser):
    import psutil
    root = psutil.Process(browser.process.pid)
    return [root, *root.children(recursive=True)]


def cpu_seconds(browser):
    """CPU time of the browser's live processes and of those they waited for."""
    import psutil
    total = 0
    for process in tree(browser):
        with contextlib.suppress(psutil.Error):
            t = process.cpu_times()
            total += t.user + t.system + getattr(t, "children_user", 0) + \
                getattr(t, "children_system", 0)
    return total


@contextlib.contextmanager
def opened(binary, url, *switches, **options):
    if MAC:  # The hidden window's pages would only run on the slow cores.
        switches += ("--disable-renderer-backgrounding",)
    with launch(binary, url=url, switches=switches, **options) as browser:
        yield browser, browser.json("tabs")["active_tabid"]


def finish(browser, tab, start, timeout):
    """Run a promise in the page and wait for what it gives. The page sends it to the
    server: a page that computes for a long time does not answer when asked."""
    with contextlib.suppress(queue.Empty):
        while True:
            ANSWERS.get_nowait()
    browser.js(tab, "(async()=>{let r;try{r={value:await(" + start + ")}}catch(e){"
                    "r={error:String(e&&e.stack||e)}}"
                    "fetch('/answer',{method:'POST',body:JSON.stringify(r)})})();1")
    deadline = time.monotonic() + timeout
    lease = 0
    while time.monotonic() < deadline:
        # The hidden window of macOS is only drawn while a tab is in use, which ends a
        # minute after the last script.
        if MAC and time.monotonic() > lease:
            browser.ipc("tab-activity", tab, 300000)
            lease = time.monotonic() + 60
        with contextlib.suppress(queue.Empty):
            result = json.loads(ANSWERS.get(timeout=1))
            if "error" in result:
                raise RuntimeError(result["error"])
            return result["value"]
        if browser.process.poll() is not None:
            raise RuntimeError("the browser has exited")
    raise TimeoutError(f"{start} took more than {timeout} s")


def speedometer(binary, root, args):
    url = (f"{root}/speedometer/index.html?iterationCount={args.speedometer_iterations}"
           "&startAutomatically=true&viewport=1000x700")
    with opened(binary, url, screen="1600x1000x24") as (browser, tab):
        cpu = cpu_seconds(browser)
        until(lambda: browser.js(tab, "!!globalThis.benchmarkClient?.metrics?.Score?.mean"),
              "Speedometer", 600)
        data = json.loads(browser.js(tab, "JSON.stringify(Object.fromEntries(Object.values("
                                          "benchmarkClient.metrics).filter(m=>!m.parent&&"
                                          "!m.name.startsWith('Iteration-'))"
                                          ".map(m=>[m.name,m.mean])))"))
        result = {"score": data.pop("Score"), "cpu_s": cpu_seconds(browser) - cpu}
        return result | {f"ms:{name}": value for name, value in data.items()}


def jetstream(version, binary, root, args):
    with opened(binary, f"{root}/jetstream{version}/index.html") as (browser, tab):
        until(lambda: browser.js(tab, "typeof JetStream!=='undefined'&&"
                                      "(!!JetStream.isReady||!!document.querySelector("
                                      "'#status a'))"), "JetStream", 180)
        scores = json.loads(finish(
            browser, tab, "JetStream.start().then(()=>JSON.stringify(Object.fromEntries("
            "JetStream.benchmarks.map(b=>[b.name,b.score]))))", 1200))
        bad = [name for name, value in scores.items() if not value or value <= 0]
        if bad:
            raise RuntimeError(f"JetStream {version} has no score for {bad}")
        return {"score": statistics.geometric_mean(scores.values())} | {
            f"score:{name}": value for name, value in scores.items()}


def painting(binary, root, args):
    switches = ["--disable-frame-rate-limit", "--disable-gpu-vsync"]
    with opened(binary, f"{root}/paint", *switches, screen="1600x1000x24") as (browser, tab):
        until(lambda: browser.js(tab, "typeof all==='function'"), "the paint page", 30)
        cpu = cpu_seconds(browser)
        times = finish(browser, tab, f"all({args.frames})", 300)
        return {f"ms:{name}": value for name, value in times.items()} | {
            "ms": statistics.geometric_mean(times.values()),
            "cpu_s": cpu_seconds(browser) - cpu}


def strings(binary, root, args):
    with opened(binary, f"{root}/strings") as (browser, tab):
        until(lambda: browser.js(tab, "typeof strings==='function'"), "the strings page", 30)
        times = finish(browser, tab, "strings(200000)", 300)
        return {"ns": statistics.geometric_mean(times.values())} | {
            f"ns:{name}": value for name, value in times.items()}


def rarely(binary, root, args):
    with opened(binary, f"{root}/rare") as (browser, tab):
        until(lambda: browser.js(tab, "typeof rare==='function'"), "the page of rare work", 30)
        cpu = cpu_seconds(browser)
        times = finish(browser, tab, "rare(7)", 300)
        return {"ms": statistics.geometric_mean(times.values()),
                "cpu_s": cpu_seconds(browser) - cpu} | {
            f"ms:{name}": value for name, value in times.items()}


def startup(binary, root, args):
    result = collections.defaultdict(list)
    for _ in range(5):
        with opened(binary, "about:blank") as (browser, tab):
            result["ms"].append(browser.start_ms)
            time.sleep(1.5)
            result["cpu_s"].append(cpu_seconds(browser))
            memory = browser.memory()
            for name in ("pss_kib", "rss_kib"):
                if name in memory:
                    result[name].append(memory[name])
    return {name: statistics.median(values) for name, values in result.items()}


@contextlib.contextmanager
def replay(mode):
    wpr = os.environ.get("WPR")
    source = os.environ.get("WPR_SOURCE")
    if not wpr or not source:
        raise SystemExit("set WPR to the binary and WPR_SOURCE to web_page_replay_go")
    http_port, https_port = unused_port(), unused_port()
    files = [f"{source}/{kind}" for kind in ("wpr_cert.pem", "wpr_key.pem")]
    process = subprocess.Popen(
        [wpr, mode, f"--http_port={http_port}", f"--https_port={https_port}",
         f"--https_cert_file={files[0]}", f"--https_key_file={files[1]}",
         f"--inject_scripts={source}/deterministic.js", str(CACHE / "pages.wprgo")],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        time.sleep(2 if mode == "record" else 1)
        yield [f"--host-resolver-rules=MAP *:80 127.0.0.1:{http_port},"
               f"MAP *:443 127.0.0.1:{https_port},EXCLUDE localhost",
               # Only ever used against this replay server.
               "--ignore-certificate-errors", "--disable-quic"]
    finally:
        # SIGINT writes the archive. A background job of a shell starts with it ignored,
        # which replaying leaves that way.
        process.send_signal(signal.SIGINT if mode == "record" else signal.SIGTERM)
        process.wait(timeout=60)


def visit(browser, tab, url, timeout=45):
    browser.js(tab, f"window.vbOld=1;location.href={json.dumps(url)};1")

    def loaded():
        with contextlib.suppress(RuntimeError):  # Between two documents.
            return browser.js(tab, "!window.vbOld&&document.readyState==='complete'&&"
                                   "performance.getEntriesByType('navigation')[0]?.loadEventEnd>0")
    until(loaded, url, timeout)
    time.sleep(1.5)
    return json.loads(browser.js(tab, """JSON.stringify({
        load:performance.getEntriesByType('navigation')[0].loadEventEnd,
        parsed:performance.getEntriesByType('navigation')[0].domContentLoadedEventEnd,
        paint:performance.getEntriesByName('first-contentful-paint')[0]?.startTime??null,
        nodes:document.getElementsByTagName('*').length})"""))


def name_of(url):
    return url.split("/")[2].removeprefix("www.")


def pages(binary, root, args):
    chosen = json.loads((CACHE / "pages.json").read_text())
    result = {}
    # "about:blank" cannot navigate by script to every site. Start on a local page.
    with replay("replay") as switches, \
            opened(binary, f"{root}/paint", *switches) as (browser, tab):
        total = cpu_seconds(browser)
        for url in chosen:
            cpu = cpu_seconds(browser)
            seen = visit(browser, tab, url)
            result[f"load_ms:{name_of(url)}"] = seen["load"]
            if seen["paint"]:
                result[f"paint_ms:{name_of(url)}"] = seen["paint"]
            # The renderer of the page before may exit in between and take its time along.
            result[f"cpu_s:{name_of(url)}"] = max(0.001, cpu_seconds(browser) - cpu)
        result["cpu_s"] = max(0.001, cpu_seconds(browser) - total)
        result["pss_kib"] = browser.memory().get("pss_kib") or 1
    result["load_ms"] = statistics.geometric_mean(
        v for k, v in result.items() if k.startswith("load_ms:"))
    return result


def record_pages(binary):
    kept = []
    with served() as root, replay("record") as switches, \
            opened(binary, f"{root}/paint", *switches) as (browser, tab):
        for url in PAGES:
            try:
                seen = visit(browser, tab, url)
                time.sleep(3)
            except (AssertionError, RuntimeError) as error:
                print(f"{url}: left out ({error})", file=sys.stderr)
                continue
            print(url, seen)
            if seen["nodes"] >= 150:  # Not a consent or "are you a robot" page.
                kept.append(url)
    (CACHE / "pages.json").write_text(json.dumps(kept, indent=1))
    print(f"kept {len(kept)} pages")


SUITES = {"startup": startup, "paint": painting, "strings": strings, "rare": rarely,
          "pages": pages,
          "speedometer": speedometer,
          "jetstream2": functools.partial(jetstream, 2),
          "jetstream3": functools.partial(jetstream, 3)}


def fetch():
    CACHE.mkdir(parents=True, exist_ok=True)
    for name, (url, revision) in SOURCES.items():
        path = CACHE / name
        if not (path / ".git").exists():
            subprocess.run(["git", "init", "-q", path], check=True)
            subprocess.run(["git", "-C", path, "remote", "add", "origin", url], check=True)
        head = subprocess.run(["git", "-C", path, "rev-parse", "-q", "--verify", "HEAD"],
                              capture_output=True, text=True).stdout.strip()
        if head != revision:
            subprocess.run(["git", "-C", path, "fetch", "-q", "--depth=1", "origin", revision],
                           check=True)
            subprocess.run(["git", "-C", path, "checkout", "-q", "--detach", revision], check=True)
        print(f"{name}: {revision}")


def lane(index, rounds, variants, cpus, args, lock):
    if cpus and not MAC:
        os.sched_setaffinity(0, cpus)
    names = list(variants)
    with served() as root:
        for number in rounds:
            order = names[number % len(names):] + names[:number % len(names)]
            if number // len(names) % 2:
                order.reverse()
            for suite in args.suites:
                for name in order:
                    for attempt in range(2):
                        started = time.time()
                        try:
                            metrics = SUITES[suite](variants[name], root, args)
                            row = {"metrics": metrics}
                            break
                        except Exception as error:  # noqa: BLE001 - recorded below
                            row = {"error": f"{type(error).__name__}: {error}"[:500]}
                    row |= {"suite": suite, "variant": name, "round": number, "lane": index,
                            "started": started, "seconds": time.time() - started}
                    with lock, open(args.output, "a", encoding="utf-8") as output:
                        output.write(json.dumps(row) + "\n")
                    note = row.get("error") or next(iter(metrics.items()))
                    print(f"[{number}] {suite} {name}: {note}", flush=True)


def run(args):
    variants = {}
    for item in args.variants:
        name, _, path = item.partition("=")
        if not path or not os.access(path, os.X_OK):
            raise SystemExit(f"{item!r} is not NAME=EXECUTABLE")
        variants[name] = path
    with open(args.output, "a", encoding="utf-8") as output:
        output.write(json.dumps({"variants": list(variants)}) + "\n")
    # Whole cores: hyperthreads of one core are often half the count apart.
    cores = [] if MAC else sorted({tuple(int(c) for c in Path(p).read_text().strip()
                                         .replace("-", ",").split(","))
                                   for p in Path("/sys/devices/system/cpu").glob(
                                       "cpu[0-9]*/topology/thread_siblings_list")})
    # taskset chooses the part of the machine to use.
    if cores:
        allowed = os.sched_getaffinity(0)
        cores = [core for core in cores if allowed.issuperset(core)]
    if args.lanes * args.cores > max(len(cores), 1) and args.lanes > 1:
        raise SystemExit(f"{args.lanes} lanes of {args.cores} cores need more than {len(cores)}")
    lock = multiprocessing.Lock()
    workers = []
    for index in range(args.lanes):
        cpus = {c for core in cores[index * args.cores:(index + 1) * args.cores] for c in core}
        workers.append(multiprocessing.Process(target=lane, args=(
            index, range(index, args.rounds, args.lanes), variants, cpus, args, lock)))
        workers[-1].start()
    for worker in workers:
        worker.join()
    report(args.output, args.details)


def interval(logs):
    """95% bootstrap interval of the mean of paired log ratios."""
    pick = random.Random(1)
    means = sorted(statistics.fmean(pick.choices(logs, k=len(logs))) for _ in range(2000))
    return math.exp(means[50]), math.exp(means[1949])


def report(path, details):
    order, rows, errors = [], collections.defaultdict(dict), collections.Counter()
    for line in open(path, encoding="utf-8"):
        row = json.loads(line)
        if "variants" in row:
            order += [v for v in row["variants"] if v not in order]
        elif "error" in row:
            errors[row["suite"], row["variant"], row["error"][:160]] += 1
        else:
            for name, value in row["metrics"].items():
                rows[row["suite"], name].setdefault(row["variant"], {})[row["round"]] = value
    base = order[0]
    for (suite, name), by in rows.items():
        if base not in by or (":" in name and not details):
            continue
        better = "higher" if name.startswith("score") else "lower"
        cells = [f"{base} {statistics.median(by[base].values()):.4g}"]
        for variant in order[1:]:
            shared = [r for r in by[base] if r in by.get(variant, {})
                      and by[base][r] > 0 and by[variant][r] > 0]
            if not shared:
                continue
            logs = [math.log(by[variant][r] / by[base][r]) for r in shared]
            low, high = interval(logs)
            change = (math.exp(statistics.fmean(logs)) - 1) * 100
            sure = "" if low <= 1 <= high else " *"
            cells.append(f"{variant} {statistics.median(by[variant].values()):.4g} "
                         f"{change:+.1f}% [{(low - 1) * 100:+.1f}, {(high - 1) * 100:+.1f}]"
                         f"{sure} n={len(shared)}")
        print(f"{suite}/{name} ({better} is better): " + " | ".join(cells))
    for (suite, variant, error), count in errors.items():
        print(f"FAILED {count}x {suite} {variant}: {error}")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--fetch", action="store_true", help="download the pinned benchmarks")
    parser.add_argument("--record-pages", metavar="BINARY",
                        help="save the real pages with this browser")
    commands = parser.add_subparsers(dest="command")
    runner = commands.add_parser("run")
    runner.add_argument("variants", nargs="+", metavar="NAME=EXECUTABLE")
    runner.add_argument("--output", required=True)
    runner.add_argument("--rounds", type=int, default=12)
    runner.add_argument("--lanes", type=int, default=1)
    runner.add_argument("--cores", type=int, default=8, help="cores for each lane")
    runner.add_argument("--suites", type=lambda s: s.split(","), default=list(SUITES))
    runner.add_argument("--speedometer-iterations", type=int, default=10)
    runner.add_argument("--frames", type=int, default=200)
    runner.add_argument("--details", action="store_true")
    reporter = commands.add_parser("report")
    reporter.add_argument("output")
    reporter.add_argument("--details", action="store_true", help="also every subtest")
    args = parser.parse_args()
    if args.fetch:
        fetch()
    if args.record_pages:
        record_pages(args.record_pages)
    if args.command == "run":
        if unknown := set(args.suites) - set(SUITES):
            parser.error(f"unknown suites {unknown}")
        run(args)
    elif args.command == "report":
        report(args.output, args.details)
    elif not args.fetch and not args.record_pages:
        parser.error("nothing to do")


if __name__ == "__main__":
    main()
