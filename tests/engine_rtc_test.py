#!/usr/bin/env python3
"""Opt-in check of WebRTC calls, their diagnostics and real-time Web Audio.

python3 tests/engine_rtc_test.py build-ci/Release/vimbrowser

Uses fake capture devices, an isolated profile and local addresses. There are
three parts, and --only runs one of them.

  call         Two pages in separate processes call each other as Discord and
               Meet do. Every frame is encrypted in a worker, through script
               transforms and through encodedInsertableStreams. Both pages read
               all statistics ten times a second, with performance.now() inside
               try. Covers offers from both sides at once, simulcast, mute,
               replaceTrack, codec changes, VP9 SVC, a shared screen, new keys,
               an ICE restart, DTMF, adaptivePtime, chat, one side reloading, and
               hanging up.
               Takes about a minute. The page is engine_rtc_call.html.
  diagnostics  getStats, chrome://webrtc-internals and the RTC event log's packet
               records for a call within one page, then playback through a
               panner, an AudioWorklet and a change of sink. About 20 seconds.
  transform    Frames reach a script transform whose worker collects garbage
               before the page's thread is free to attach it. A few seconds.

Not covered: TCP and TURN, hardware codecs, real devices and real screen
capture, and starting an event log from chrome://webrtc-internals during a call,
which needs its file dialog.
"""
import argparse
import http.server
import json
import os
from pathlib import Path
import re
import tempfile
import threading
import time
import urllib.request

from engine_harness import MAC, launch, until


PAGE = r"""<!doctype html><meta charset=utf-8><title>RTC fixture</title>
<body><video id=remote autoplay muted playsinline></video><script>
const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
function expect(value, what) { if (!value) throw Error(what); }
async function waitFor(probe, what, ms = 15000) {
  const deadline = performance.now() + ms;
  for (;;) {
    const value = await probe();
    if (value) return value;
    if (performance.now() > deadline) throw Error("timed out: " + what);
    await sleep(100);
  }
}

let call;
async function createPeers() {
  const stream = await navigator.mediaDevices.getUserMedia(
      {audio: true, video: {width: 640, height: 480}});
  const a = new RTCPeerConnection({iceServers: []});
  const b = new RTCPeerConnection({iceServers: []});
  call = {a, b, stream};
  return true;
}

async function startCall() {
  const {a, b, stream} = call;
  const queue = [];
  for (const [from, to] of [[a, b], [b, a]]) {
    from.onicecandidate = ({candidate}) => {
      if (candidate) queue.push(() => to.addIceCandidate(candidate));
    };
  }
  const remote = document.querySelector("#remote");
  remote.srcObject = new MediaStream();
  b.ontrack = e => remote.srcObject.addTrack(e.track);
  b.ondatachannel = ({channel}) => {
    channel.onmessage = e => channel.send("echo " + e.data);
  };
  for (const track of stream.getTracks()) a.addTrack(track, stream);
  const channel = a.createDataChannel("probe");
  const echo = new Promise(resolve => { channel.onmessage = e => resolve(e.data); });
  channel.onopen = () => channel.send("hello");

  await a.setLocalDescription(await a.createOffer());
  await b.setRemoteDescription(a.localDescription);
  await b.setLocalDescription(await b.createAnswer());
  await a.setRemoteDescription(b.localDescription);
  await waitFor(async () => {
    for (const add of queue.splice(0)) await add();
    return a.connectionState === "connected" && b.connectionState === "connected";
  }, "both peers connected");
  expect(await Promise.race([echo, sleep(5000)]) === "echo hello", "data channel echo");
  await waitFor(async () => {
    const {inbound} = await stats();
    return inbound.audio?.totalSamplesReceived > 48000 &&
           inbound.video?.framesDecoded > 30 && remote.videoWidth > 0 &&
           remote.currentTime > 1;
  }, "decoded audio and video");
  return stats();
}

async function stats() {
  const result = {outbound: {}, inbound: {}, pair: null};
  // Read the receiver first, so it can't have more packets than the sender.
  // WebRTC can answer the sender from a report made before that: ask again.
  let received = 0;
  for (const report of (await call.b.getStats()).values())
    if (report.type === "inbound-rtp") {
      result.inbound[report.kind] = report;
      received = Math.max(received, report.timestamp);
    }
  let from;
  for (;;) {
    from = await call.a.getStats();
    const sent = [...from.values()].filter(r => r.type === "outbound-rtp");
    if (sent.every(report => report.timestamp >= received)) break;
    await new Promise(resolve => setTimeout(resolve, 10));
  }
  for (const report of from.values()) {
    if (report.type === "outbound-rtp") {
      const sender = call.a.getSenders().find(s => s.track?.kind === report.kind);
      const codec = from.get(report.codecId);
      result.outbound[report.kind] = {
        ...report, payloadType: codec?.payloadType, mimeType: codec?.mimeType,
        negotiated: sender.getParameters().codecs.map(
            c => [c.payloadType, c.mimeType.toLowerCase()])};
    }
    if (report.type === "transport" && report.selectedCandidatePairId)
      result.pair = from.get(report.selectedCandidatePairId);
  }
  return result;
}

async function endCall() {
  call.a.close();
  call.b.close();
  call.stream.getTracks().forEach(track => track.stop());
  document.querySelector("#remote").srcObject = null;
  return call.a.connectionState;
}

// The worker keeps only the streams of each transformer, then collects garbage
// while this thread waits in a synchronous request.
const TRANSFORM = `const frames = {};
async function collect({end, origin}) {
  await gc({type: "major", execution: "async"});
  fetch(origin + "/send", {method: "POST", body: JSON.stringify(
      {from: "worker", to: "page", message: end})});
}
// Not async: a suspended function would keep the event.
onrtctransform = ({transformer: {readable, writable, options}}) => {
  frames[options.end] = 0;
  readable.pipeThrough(new TransformStream({transform(frame, controller) {
    ++frames[options.end];
    controller.enqueue(frame);
  }})).pipeTo(writable).catch(() => {});
  setTimeout(collect, 0, options);
};
onmessage = () => postMessage(frames);`;

async function collectedTransforms() {
  const worker = new Worker(URL.createObjectURL(new Blob([TRANSFORM], {type: "text/javascript"})));
  const frames = () => new Promise(resolve => {
    worker.onmessage = e => resolve(e.data);
    worker.postMessage(null);
  });
  await frames();
  let collected = 0;
  const attach = end => {
    end.transform = new RTCRtpScriptTransform(
        worker, {end: end.constructor.name, origin: location.origin});
    const request = new XMLHttpRequest();
    request.open("GET", `/messages?to=page&next=${collected++}`, false);
    request.send();
    expect(JSON.parse(request.response).messages.length === 1, "a collection");
  };
  await createPeers();
  const {a, b, stream} = call;
  a.onicecandidate = ({candidate}) => b.addIceCandidate(candidate);
  b.onicecandidate = ({candidate}) => a.addIceCandidate(candidate);
  b.ontrack = ({receiver}) => attach(receiver);
  attach(a.addTrack(stream.getAudioTracks()[0], stream));
  await a.setLocalDescription();
  await b.setRemoteDescription(a.localDescription);
  await b.setLocalDescription();
  await a.setRemoteDescription(b.localDescription);
  await waitFor(() => a.connectionState === "connected", "connection");
  let counts;
  await waitFor(async () => {
    counts = await frames();
    return counts.RTCRtpSender > 20 && counts.RTCRtpReceiver > 20;
  }, "frames in both transforms").catch(error => {
    throw Error(`${error.message} ${JSON.stringify(counts)}`);
  });
  await endCall();
  worker.terminate();
  return counts;
}

const WORKLET = `registerProcessor("pass", class extends AudioWorkletProcessor {
  constructor() { super(); this.blocks = 0; this.port.onmessage = () => this.port.postMessage(this.blocks); }
  process([input], [output]) {
    ++this.blocks;
    input.forEach((samples, i) => output[i]?.set(samples));
    return true;
  }
});`;

// HRTF panner -> worklet -> analyser -> output, at the device rate or resampled.
async function webAudio(sampleRate) {
  const context = new AudioContext(sampleRate ? {sampleRate} : {});
  const url = URL.createObjectURL(new Blob([WORKLET], {type: "text/javascript"}));
  await context.audioWorklet.addModule(url);
  URL.revokeObjectURL(url);
  const tone = new OscillatorNode(context, {frequency: 440});
  const panner = new PannerNode(context, {panningModel: "HRTF", positionX: 1});
  const pass = new AudioWorkletNode(context, "pass", {outputChannelCount: [2]});
  const analyser = new AnalyserNode(context);
  tone.connect(panner).connect(pass).connect(analyser).connect(context.destination);
  tone.start();
  await context.resume();
  const blocks = () => new Promise(resolve => {
    pass.port.onmessage = e => resolve(e.data);
    pass.port.postMessage(null);
  });
  const samples = new Float32Array(analyser.fftSize);
  const playing = async what => {
    const from = context.currentTime, count = await blocks();
    await waitFor(async () => {
      analyser.getFloatTimeDomainData(samples);
      return context.currentTime > from + .4 && await blocks() > count &&
             samples.some(v => Math.abs(v) > .01);
    }, what);
  };
  await playing("playback");
  if (sampleRate) expect(context.sampleRate === sampleRate, "context sample rate");
  await context.setSinkId({type: "none"});
  await playing("playback without a device");
  await context.setSinkId("");
  await playing("playback on the default device again");
  await context.suspend();
  const stopped = context.currentTime;
  await sleep(200);
  expect(context.currentTime === stopped, "suspended context");
  await context.close();
  return {rate: context.sampleRate};
}
</script>""".encode()


CALL_PAGE = Path(__file__).with_name("engine_rtc_call.html")


class Page(http.server.BaseHTTPRequestHandler):
    # Signalling: every message sent to each side, so a page which reloads can
    # start after the ones its predecessor got.
    messages = {"alice": [], "bob": [], "page": [], "worker": []}
    arrived = threading.Condition()

    def log_message(self, *_):
        pass

    def reply(self, body, kind="application/json"):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except BrokenPipeError:
            pass  # A page waiting for messages has reloaded.

    def do_GET(self):
        waiting = re.fullmatch(r"/messages\?to=(\w+)&next=(\d+)", self.path)
        if waiting:
            queue, start = self.messages[waiting[1]], int(waiting[2])
            with self.arrived:
                self.arrived.wait_for(lambda: len(queue) > start, timeout=20)
                reply = {"messages": queue[start:], "next": len(queue)}
            self.reply(json.dumps(reply).encode())
        else:
            self.reply(CALL_PAGE.read_bytes() if self.path == "/call" else PAGE, "text/html")

    def do_POST(self):
        sent = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        with self.arrived:
            reply = {"next": len(self.messages[sent["from"]])}
            self.messages[sent["to"]].append(sent["message"])
            self.arrived.notify_all()
        self.reply(json.dumps(reply).encode())


def result(b, tab, expression):
    b.js(tab, f"window.done=null;(async()=>(await ({expression}))??true)()"
              ".then(v=>window.done={ok:v},e=>window.done={error:String(e)});true")
    data = json.loads(until(lambda: b.js(tab, "window.done && JSON.stringify(window.done)"),
                            expression, timeout=60))
    assert "ok" in data, f"{expression}: {data}"
    return data["ok"]


def varint(data, at):
    value = shift = 0
    while True:
        byte = data[at]
        at += 1
        value |= (byte & 127) << shift
        if byte < 128:
            return value, at
        shift += 7


def fields(data):
    """Yield the (number, value) pairs of a serialized protocol buffer."""
    at = 0
    while at < len(data):
        tag, at = varint(data, at)
        kind = tag & 7
        if kind == 0:
            value, at = varint(data, at)
        else:
            size = {1: 8, 5: 4}.get(kind)
            if kind == 2:
                size, at = varint(data, at)
            assert size is not None, f"wire type {kind}"
            value = data[at:at + size]
            if len(value) < size:
                raise IndexError("truncated")
            at += size
            if kind != 2:
                value = int.from_bytes(value, "little")
        yield tag >> 3, value


# Field numbers from rtc_event_log2.proto.
INCOMING, OUTGOING, BEGIN = 2, 3, 16
ICE_CONFIG = 25
PAYLOAD_TYPE, SSRC, PAYLOAD_SIZE, HEADER_SIZE, DELTAS = 3, 6, 8, 9, 11
TRANSPORT_SEQUENCE, SEND_TIME, AUDIO_LEVEL = 15, 17, 19


def read_log(path):
    """Return the event kinds and RTP batches, or None if a write is in progress."""
    try:
        events = list(fields(path.read_bytes()))
        rtp = {INCOMING: {}, OUTGOING: {}}
        for number, value in events:
            if number in rtp:
                batch = dict(fields(value))
                rtp[number].setdefault(batch[SSRC], []).append(batch)
        return {number for number, _ in events}, rtp
    except IndexError:
        return None


def describe_logs(directory):
    """Size, event counts and first and last timestamps (ms) by kind, for a failure."""
    out = []
    for path in sorted(directory.iterdir()):
        data, kinds, note = path.read_bytes(), {}, ""
        try:
            for number, value in fields(data):
                time = dict(fields(value)).get(1) if isinstance(value, bytes) else None
                count, first, _ = kinds.get(number, (0, time, time))
                kinds[number] = count + 1, first, time
        except IndexError:
            note = " truncated"
        out.append(f"{path.name}: {len(data)} bytes{note}, kind: (count, first, last) "
                   f"{dict(sorted(kinds.items()))}")
    return "\n".join(out) or "no event logs"


def until_logs(directory, probe, why):
    # The log's files are written by background tasks. Chromium holds these back
    # until a visible page has loaded, or for three minutes, and the hidden test
    # windows of macOS don't count as visible.
    try:
        return until(probe, why, timeout=200 if MAC else 20)
    except AssertionError as error:
        raise AssertionError(f"{error}\n{describe_logs(directory)}") from None


def logs_started(directory):
    logs = [read_log(path) for path in directory.glob("event_log_*.log")]
    return len(logs) == 2 and all(log and BEGIN in log[0] for log in logs)


def media_payload_types(kind, sent):
    """Payload types allowed on a media SSRC. RTX and FlexFEC have their own SSRCs."""
    assert sent["mimeType"].lower().startswith(kind + "/"), sent
    types = {sent["payloadType"]}
    if kind == "video":
        # With ULPFEC, WebRTC wraps every video packet in the negotiated RED type.
        types |= {number for number, name in sent["negotiated"] if name == "video/red"}
    return types


def check_logs(directory, stats):
    """Compare the packets the event logs recorded with what getStats reported."""
    ssrcs = {kind: stats["outbound"][kind]["ssrc"] for kind in ("audio", "video")}

    def find():
        found = {}
        for path in directory.glob("event_log_*.log"):
            log = read_log(path)
            for direction in (INCOMING, OUTGOING):
                if (log and {BEGIN, ICE_CONFIG} <= log[0] and
                        all(ssrc in log[1][direction] for ssrc in ssrcs.values())):
                    found[direction] = log
        return found if len(found) == 2 else None

    # WebRTC writes its events every five seconds.
    logs = until_logs(directory, find, "start, ICE and RTP events in the logs of both peers")
    counts = {}
    for direction, (_, rtp) in logs.items():
        for kind, ssrc in ssrcs.items():
            payload_types = media_payload_types(kind, stats["outbound"][kind])
            batches = rtp[direction][ssrc]
            for batch in batches:
                assert 12 <= batch[HEADER_SIZE] <= 200, batch
                assert 0 < batch[PAYLOAD_SIZE] < 1500, batch
                assert batch[PAYLOAD_TYPE] in payload_types, (
                    payload_types, stats["outbound"][kind]["negotiated"], batch)
                assert TRANSPORT_SEQUENCE in batch or SEND_TIME in batch, batch
                assert kind == "video" or AUDIO_LEVEL in batch, batch
            name = "sent" if direction == OUTGOING else "received"
            counts[f"{kind}_{name}"] = sum(1 + batch.get(DELTAS, 0) for batch in batches)
    assert min(counts.values()) > 20, counts
    return counts


def check_stats(stats):
    for kind in ("audio", "video"):
        sent, got = stats["outbound"][kind], stats["inbound"][kind]
        assert sent["ssrc"] == got["ssrc"], (sent, got)
        assert sent["packetsSent"] >= got["packetsReceived"] > 0, (sent, got)
        assert sent["bytesSent"] > 0 and sent["headerBytesSent"] > 0, sent
        assert got["jitterBufferEmittedCount"] > 0, got
    video = stats["outbound"]["video"]
    assert video["framesEncoded"] > 0 and video["totalEncodeTime"] > 0, video
    assert video["qualityLimitationReason"] in {"none", "cpu", "bandwidth", "other"}, video
    assert set(video["qualityLimitationDurations"]) == {"none", "cpu", "bandwidth", "other"}, video
    assert "totalPacketSendDelay" in video and video["frameWidth"] > 0, video
    assert stats["pair"]["state"] == "succeeded", stats["pair"]
    assert stats["pair"]["availableOutgoingBitrate"] > 0, stats["pair"]


def check_internals(b, tab, url):
    state = json.loads(b.js(tab, """JSON.stringify({
        text: document.body.textContent,
        connected: [...document.querySelectorAll(".connectionstate")]
            .filter(e => e.textContent.includes("connected")).length,
        reports: [...document.querySelectorAll(".stats-table-container summary")]
            .map(e => e.textContent)})"""))
    return (url in state["text"] and state["connected"] >= 2 and
            any("outbound-rtp" in label for label in state["reports"]) and
            any("inbound-rtp" in label for label in state["reports"]))


# The fake camera of macOS needs a GPU process for its frames.
FAKE_CAPTURE = ["--use-fake-device-for-media-stream", "--use-fake-ui-for-media-stream",
                "--autoplay-policy=no-user-gesture-required"]


def with_gesture(b, url, expression):
    """Await an expression which needs a click, in the page at url."""
    import websocket
    with urllib.request.urlopen(f"http://127.0.0.1:{b.port}/json/list", timeout=5) as r:
        address = next(t["webSocketDebuggerUrl"] for t in json.load(r) if t["url"] == url)
    sock = websocket.create_connection(address, timeout=30, suppress_origin=True)
    try:
        sock.send(json.dumps({"id": 1, "method": "Runtime.evaluate", "params": {
            "expression": expression, "awaitPromise": True, "userGesture": True,
            "returnByValue": True}}))
        while True:
            reply = json.loads(sock.recv())
            if reply.get("id") == 1:
                assert "exceptionDetails" not in reply.get("result", {}), reply
                return reply["result"]["result"].get("value")
    finally:
        sock.close()


def check_call(binary, port):
    # The fake output device plays in real time and makes no sound.
    with launch(binary, gpu=MAC, url=f"http://127.0.0.1:{port}/call#alice",
                switches=[*FAKE_CAPTURE, "--disable-audio-output"]) as b:
        # Two sites, so the sides are in separate processes.
        tabs = {"alice": b.json("tabs")["active_tabid"],
                "bob": b.json("open-background-tab",
                              f"http://localhost:{port}/call#bob")["tabs"][-1]["id"]}

        def on(side, expression):
            return result(b, tabs[side], expression)

        def both(expression):
            return [on(side, expression) for side in tabs]

        def step(name, detail=""):
            nonlocal started
            now = time.monotonic()
            print(f"PASS call: {name} ({now - started:.1f} s) {detail}".rstrip(), flush=True)
            started = now

        def loaded(side, old=None):
            """Wait for a call page other than the one with the old session."""
            def probe():
                try:
                    session = b.js(tabs[side], "typeof peerLeft === 'function' && session")
                except RuntimeError as error:  # Caught while changing documents.
                    if "disconnected" not in str(error):
                        raise
                    return None
                return session if session != old else None
            return until(probe, f"{side}'s page")

        def connected():
            both("flowing()")
            both("chat()")
            return on("bob", "layers()")

        try:
            started = time.monotonic()
            sessions = {side: loaded(side) for side in tabs}
            both("join()")
            step("connected, encrypted, with simulcast", connected())

            on("alice", "setLayer('f', false)")
            on("bob", "layerStopped('f')")
            on("alice", "setLayer('f', true)")
            on("bob", "layers()")
            step("simulcast layer off and on")

            both("sound(true)")
            on("bob", "picture('camera')")
            on("alice", "[mute('audio', true), mute('video', true)]")
            on("bob", "sound(false)")
            on("bob", "picture('black')")
            on("alice", "[mute('audio', false), mute('video', false)]")
            on("bob", "sound(true)")
            on("bob", "picture('camera')")
            step("mute")

            offers = both("Promise.resolve(offers)")
            on("alice", "replaceCamera('red')")
            on("bob", "picture('red')")
            on("alice", "replaceCamera(null)")
            on("bob", "videoStopped()")
            on("alice", "replaceCamera('camera')")
            on("bob", "picture('camera')")
            assert both("Promise.resolve(offers)") == offers, "replaceTrack negotiated"
            step("replaceTrack")

            for _ in range(2):
                assert with_gesture(b, f"http://127.0.0.1:{port}/call#alice",
                                    "share()") == "monitor"
                on("bob", "screenShown(true)")
                on("alice", "unshare()")
                on("bob", "screenShown(false)")
            step("screen shared twice")

            codecs = on("alice", "videoCodecs()")
            assert {"video/VP8", "video/VP9", "video/H264"} <= set(codecs), codecs
            for codec, mode in (("VP9", "L3T3_KEY"), ("H264", None), ("VP8", "L1T3")):
                on("alice", f"useCodec('video/{codec}', {json.dumps(mode)})")
                both(f"flowing('video/{codec}')")
            step("codec changes", codecs)

            both("askWorker({key: 2})")
            both("flowing()")
            on("bob", "restartIce()")
            both("flowing()")
            on("alice", "dtmf('12#')")
            step("new keys, ICE restart and DTMF")

            rates = on("alice", "adaptPacketTime()")
            both("flowing()")
            on("bob", "sound(true)")
            step("adaptive packet time", f"packets a second: {rates}")

            left = on("bob", "({problems, polled})")
            assert not left["problems"], left
            b.js(tabs["bob"], "location.reload(); true")
            loaded("bob", sessions["bob"])
            on("bob", "join()")
            on("alice", "waitFor(() => calls === 2, 'a new call')")
            connected()
            on("bob", "sound(true)")
            both("chat(400, 250000)")
            step("one side reloaded")

            reports = [on("bob", "leave()")]
            on("alice", "peerLeft()")
            reports.append(on("alice", "leave()"))
        except Exception:
            for side in tabs:
                try:
                    print(side, b.js(tabs[side], "JSON.stringify({problems, polled, calls, offers,"
                          "state: [call?.pc?.connectionState, call?.simulcast?.connectionState]})"))
                except Exception as error:
                    print(side, "does not answer:", error)
            raise
        for report in reports:
            counts, polled = report["counts"], report["polled"]
            assert not report["problems"], report
            assert counts["failed"] == 0, report
            assert min(counts["encrypted"], counts["decrypted"]) > 100, report
            assert polled["clocks"] > 10000 and polled["levels"] > 0, report
        step("hung up", json.dumps([{**r["counts"], **r["polled"]} for r in reports]))


def check_diagnostics(binary, port, logs):
    if not MAC:
        # The null ALSA device is only used when PulseAudio can't be reached.
        os.environ["PULSE_SERVER"] = f"unix:{logs}/no-pulse"
    output = "--mute-audio" if MAC else "--alsa-output-device=null"
    url = f"http://127.0.0.1:{port}/"
    with launch(binary, gpu=MAC, url=url, switches=[*FAKE_CAPTURE, output,
                                                    f"--webrtc-event-logging={logs}"]) as b:
        page = b.json("tabs")["active_tabid"]
        until(lambda: b.js(page, "typeof webAudio === 'function'"), "fixture")
        internals = b.json("open-background-tab",
                           "chrome://webrtc-internals")["tabs"][-1]["id"]
        # The page replaces the checkbox with this note once the browser
        # tells it that the switch turned event logging on.
        until(lambda: b.js(internals, "document.querySelector("
                           "'#packet-recording-label')?.textContent || ''")
              .endswith("was set by a command line flag."), "webrtc-internals")

        result(b, page, "createPeers()")
        # Until a log starts, WebRTC only remembers the last 10,000 events.
        # The null device plays without pause, and its playout events can
        # push out the ICE events within a second. Start both logs first.
        until_logs(Path(logs), lambda: logs_started(Path(logs)),
                   "the event logs of both peers to start")
        started = result(b, page, "startCall()")
        until(lambda: check_internals(b, internals, url), "webrtc-internals statistics")
        counts = check_logs(Path(logs), started)
        # WebRTC can answer getStats from a report that is a moment old.
        until(lambda: all(counts[f"{kind}_sent"] <= sent[kind]["packetsSent"]
                          for sent in [result(b, page, "stats()")["outbound"]]
                          for kind in ("audio", "video")),
              f"getStats to reach the packets in the event logs: {counts}")
        check_stats(result(b, page, "stats()"))
        assert result(b, page, "endCall()") == "closed"
        print("PASS call, getStats, webrtc-internals and event logs", json.dumps(counts))

        for rate in ("0", "22050"):
            print("PASS Web Audio", json.dumps(result(b, page, f"webAudio({rate})")))


def check_transform(binary, port):
    with launch(binary, gpu=MAC, url=f"http://127.0.0.1:{port}/",
                switches=[*FAKE_CAPTURE, "--disable-audio-output",
                          "--js-flags=--expose-gc"]) as b:
        page = b.json("tabs")["active_tabid"]
        until(lambda: b.js(page, "typeof collectedTransforms === 'function'"), "fixture")
        print("PASS script transforms after a collection",
              json.dumps(result(b, page, "collectedTransforms()")), flush=True)


def run(binary, only=None):
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        server.daemon_threads = True
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            if only in (None, "transform"):
                check_transform(binary, server.server_port)
            if only in (None, "call"):
                check_call(binary, server.server_port)
            if only in (None, "diagnostics"):
                with tempfile.TemporaryDirectory(prefix="vb-rtc-log-") as logs:
                    check_diagnostics(binary, server.server_port, logs)
        finally:
            server.shutdown()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("--only", choices=("call", "diagnostics", "transform"))
    options = parser.parse_args()
    run(options.binary, options.only)
