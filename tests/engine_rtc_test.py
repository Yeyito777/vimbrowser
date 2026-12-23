#!/usr/bin/env python3
"""Opt-in check of a WebRTC call, its diagnostics and real-time Web Audio.

python3 tests/engine_rtc_test.py build-ci/Release/vimbrowser

Uses fake capture devices, an isolated profile and local addresses. It covers
getUserMedia, audio, video and data over ICE, getStats, chrome://webrtc-internals,
the RTC event log's packet records, and playback through a panner, an
AudioWorklet and a change of sink. Takes about 20 seconds.

Not covered: TCP and TURN, screen capture, real devices, and starting an event
log from chrome://webrtc-internals during a call, which needs its file dialog.
"""
import argparse
import http.server
import json
import os
from pathlib import Path
import tempfile
import threading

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
  for (const report of (await call.b.getStats()).values())
    if (report.type === "inbound-rtp") result.inbound[report.kind] = report;
  const from = await call.a.getStats();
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


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(PAGE)))
        self.end_headers()
        self.wfile.write(PAGE)


def result(b, tab, expression):
    b.js(tab, f"window.done=null;({expression}).then(v=>window.done={{ok:v}},"
              "e=>window.done={error:String(e)});true")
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
    try:
        return until(probe, why, timeout=20)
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


def run(binary):
    flags = ["--use-fake-device-for-media-stream", "--use-fake-ui-for-media-stream",
             "--autoplay-policy=no-user-gesture-required",
             "--mute-audio" if MAC else "--alsa-output-device=null"]
    with (http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server,
          tempfile.TemporaryDirectory(prefix="vb-rtc-log-") as logs):
        if not MAC:
            # The null ALSA device is only used when PulseAudio can't be reached.
            os.environ["PULSE_SERVER"] = f"unix:{logs}/no-pulse"
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            url = f"http://127.0.0.1:{server.server_port}/"
            with launch(binary, url=url,
                        switches=[*flags, f"--webrtc-event-logging={logs}"]) as b:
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
                stats = result(b, page, "stats()")
                check_stats(stats)
                for kind in ("audio", "video"):
                    assert counts[f"{kind}_sent"] <= stats["outbound"][kind]["packetsSent"], (
                        counts, stats["outbound"][kind])
                assert result(b, page, "endCall()") == "closed"
                print("PASS call, getStats, webrtc-internals and event logs", json.dumps(counts))

                for rate in ("0", "22050"):
                    print("PASS Web Audio", json.dumps(result(b, page, f"webAudio({rate})")))
        finally:
            server.shutdown()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
