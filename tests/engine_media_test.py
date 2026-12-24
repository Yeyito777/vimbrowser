#!/usr/bin/env python3
"""Opt-in check of capture, permissions, MediaRecorder and WebCodecs.

python3 tests/engine_media_test.py build-ci/Release/vimbrowser

Uses an isolated profile, local addresses, and Chromium's fake camera and
microphone. Audio output is fake too, so nothing opens a real device or makes a
sound. Takes about a minute. Every check runs even if an earlier one fails.

The prompts are vimbrowser's own, answered with the IPC key command, so this
must not pass --use-fake-ui-for-media-stream: that switch skips them.

Not covered: hardware encoding and decoding (the harness disables the GPU), real
devices and hotplug, screen capture, protected media, and real audio output.
WebRTC calls are in engine_rtc_test.py.
"""
import argparse
import http.server
import json
import re
import sys
import threading
import time

from engine_harness import MAC, launch, until


# The build has no AAC encoder on Linux and no AV1 encoder, so their decoders
# get fixed input: 0.25 s of a 440 Hz tone, and one red 64x64 frame.
#   ffmpeg -f lavfi -i sine=frequency=440:sample_rate=48000:duration=0.25
#       -af volume=4 -ac 1 -c:a aac -b:a 32k -bitexact -f adts tone.aac
#   ffmpeg -f lavfi -i color=c=red:s=64x64:r=1:d=1 -frames:v 1 -pix_fmt yuv420p
#       -c:v libaom-av1 -crf 40 -b:v 0 -f obu red.obu
AAC_TONE = (
    "//FMQBB//AFEUazQlEaaw6VMr7fFOI80vckSHhEk//fckCbphubFaetm2ukXV3B2zR34b3FgrZU1pkpEq5tqM5lo"
    "lIlIkTJSJQMDAyIGBjZs2DAyJEiNmzZtEiRSyy1jSJRT4DOJSREZQ6KnEYppmnkYhZWmkYYruk2LIJQxzLLJQSf/"
    "8UxAFN/8AUSU2sldlkurJdQU6b/fzq21qX/28fv51rjV6//s+P3861xq9f/2L/HnWta1Y2p2bdc88way2We4UXv9"
    "lAwboH0oV9KB9PprMB9Pp9KAPp9PprA+n0+mugwA+n0+mszYAzLxA5aovzNUkQhiZ8omfKJny+URMHy+XGJg+Xy4"
    "kwfL5fKKIgB8vl8uMUQAsues4EhISEhISEhISEhISEnO//FMQAgf/AFG8Yr6xk/j+n69cceeJqammruRv3JarSoH"
    "/htL7nx8Zm3ff3A+MwGfQBk+AM/uB8ZjDP7gH8WAcP/xTEAJf/wBDDGSAn1Qh0Lnv/j/+L/y/3/mLvWSZxl8yPPX"
    "dxuJMBv0ZfewNLXLLLKblRo5ZZZZZa1asVa6c2bqqOqzXCClmiO7gP/xTEAJ3/wBFjGSAn0Qh04iZz/0/+v+3/t/"
    "vKkkRVOKx2UpN3SYAkJCYsc1KCQkJmammXMuZeCXlMjawplvNLdG17w6Q2kyRgzcyaXU4P/xTEALH/wBFDGUxR0Q"
    "h0Yh0Yic8/3/7fr/6/4yS6ujjKkp33WRVKlDGbq6Yv7eJs8/N8pz806p9ijznnB51IWgGRFOFY5ZVxeKoQzl1Yug"
    "NtXHfQ4Jbjj/8UxACd/8AQoxmORxTqzCzv+//1/n/9PjJJINc3fdvXjldZJVaDW377Lg2nhyDqWB5555565nf3zJ"
    "cJy1605y1yWJSTngjs30E/3JX4D/8UxAC1/8AQYxrOkNUodCrf7f+n8/88acSqRV1V29W5dZEqgWuPrC26DeS4PW"
    "RN/TWkD6jwZ8s+WasDAw8GLmmmgWcd6S8TmaoF4PnTgpZHNt9ZBKTDlWr4D/8UxACx/8ARIxqOUNMIdGIk8fb/8P"
    "+f8e0alSTv28dTdvC9yFKqgCESUCVFlpPlnVNFDHGiiiiiiiIoookRIAQgIAVlmZEEoDivS5XDKnW1ypPRFbIdTg"
    "//FMQAtf/AEWMazokT6IQ6cRLr9P/T/T/b4pa4m7qTLduq7tuSr2BhUSFMwmYlAvqfn7y4RqISEhISEtBN0rdu0x"
    "JxwSlJaWGUpkujHfD17M5My1f3n2Lm44//FMQAtf/AEKMazlDRIHUIFW/4/6fX/t1VamqhdZannNbuqSqBCiZvT3"
    "ODa/0vJw/zAUDTzzzzzzxzzzznnV6rmUqf1UCXWgAVnQOaHnBfimDtyx929LsMcO//FMQAyf/AE8MZlozUERPnj/"
    "6fv/pTiRcS5JDski0+osdN/+61fy6zwtHTlOqlk2YxAAPSIyzB8wPER0qLbB+oPgR0iLZiuIjgorYbGJro/BASfS"
    "a+q/sPiYlM8hjX3R3VeEnP/xTEAK3/wBVDGZ5I1aBN8938cau7uTaRJHRFpJE/kV4X4xgNOOMwYDjNXJfjGFVM1e"
    "B4phJTMWC4pXzc+jN75HcsHM3oczvpmbhbayOnNHRopKiKs8")
AV1_RED = "EgAKCgAAAAKv/5//MAgyFBAA0AAAAoAAADatYZemxnfcIjPw"

CAMERA, MICROPHONE = 2, 1

PAGE = r"""<!doctype html><meta charset=utf-8><title>Media fixture</title>
<body><script>
const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
const bytes = text => Uint8Array.from(atob(text), c => c.charCodeAt(0));
const RAW = {echoCancellation: false, noiseSuppression: false, autoGainControl: false};
function expect(value, what) { if (!value) throw Error(what); }
async function waitFor(probe, what, ms = 15000) {
  const deadline = performance.now() + ms;
  for (;;) {
    const value = await probe();
    if (value) return value;
    if (performance.now() > deadline) throw Error("timed out: " + what);
    await sleep(50);
  }
}

// Never keep a track that is not one of Chromium's fake devices.
async function capture(constraints) {
  const stream = await navigator.mediaDevices.getUserMedia(constraints);
  const real = stream.getTracks().filter(t => !/^(fake_device_|Fake )/.test(t.label));
  if (real.length) {
    release(stream);
    throw Error("not a fake device: " + real.map(t => t.label));
  }
  return stream;
}
function release(stream) { stream.getTracks().forEach(track => track.stop()); }

async function ask(constraints) {
  try {
    const stream = await capture(constraints);
    const kinds = stream.getTracks().map(track => track.kind).sort();
    release(stream);
    return {granted: kinds};
  } catch (error) {
    if (!(error instanceof DOMException)) throw error;
    return {error: error.name};
  }
}

// Ask from a cross-origin frame, with or without the permission delegated.
function framed(url, allow) {
  const frame = document.createElement("iframe");
  frame.allow = allow;
  frame.src = url;
  return new Promise(resolve => {
    addEventListener("message", function got(event) {
      if (event.source !== frame.contentWindow) return;
      removeEventListener("message", got);
      frame.remove();
      resolve(event.data);
    });
    frame.onload = () => frame.contentWindow.postMessage("ask", url);
    document.body.append(frame);
  });
}
onmessage = async event => {
  if (parent === self || event.source !== parent || event.data !== "ask") return;
  const answer = await ask({video: true}).catch(error => ({failure: String(error)}));
  parent.postMessage(answer, event.origin);
};

const canvas = new OffscreenCanvas(32, 24);
const context2d = canvas.getContext("2d", {willReadFrequently: true});
function picture(source) {
  context2d.drawImage(source, 0, 0, 32, 24);
  return context2d.getImageData(0, 0, 32, 24).data;
}
function average(pixels) {
  const sum = [0, 0, 0];
  for (let i = 0; i < pixels.length; i += 4)
    for (let c = 0; c < 3; ++c) sum[c] += pixels[i + c];
  return sum.map(v => v * 4 / pixels.length);
}
// The channel that clearly dominates a picture, or -1.
function dominant(source) {
  const mean = average(picture(source));
  const top = mean.indexOf(Math.max(...mean));
  return mean.every((v, i) => i === top || mean[top] > v + 60) ? top : -1;
}

// Read a track until take() returns true, closing every frame.
async function read(track, take, what, ms = 15000) {
  const reader = new MediaStreamTrackProcessor({track}).readable.getReader();
  let timer;
  const late = new Promise((_, reject) => {
    timer = setTimeout(() => reject(Error("timed out: " + what)), ms);
  });
  late.catch(() => {});
  try {
    for (;;) {
      const {value, done} = await Promise.race([reader.read(), late]);
      expect(!done, "track ended early: " + what);
      try {
        if (await take(value)) return;
      } finally {
        value.close();
      }
    }
  } finally {
    clearTimeout(timer);
    await reader.cancel();
  }
}

async function samples(track, seconds, what) {
  let frames = 0, peak = 0, last = -Infinity, rate = 0;
  await read(track, data => {
    expect(data.timestamp > last, "microphone timestamps go forward");
    last = data.timestamp;
    rate = data.sampleRate;
    const plane = new Float32Array(data.numberOfFrames);
    data.copyTo(plane, {planeIndex: 0, format: "f32-planar"});
    for (const v of plane) peak = Math.max(peak, Math.abs(v));
    frames += plane.length;
    return frames >= rate * seconds;
  }, what);
  return {rate, peak: +peak.toFixed(3)};
}

async function microphone() {
  const raw = await capture({audio: RAW});
  const [track] = raw.getAudioTracks();
  expect(track.getSettings().echoCancellation === false, "echo cancellation off");
  // The fake microphone beeps twice a second.
  const heard = await samples(track, 1.3, "raw microphone");
  expect(heard.peak > .1, "the fake microphone's beeps: " + heard.peak);
  track.enabled = false;
  const muted = await samples(track, .7, "disabled microphone");
  expect(muted.peak === 0, "a disabled microphone is silent: " + muted.peak);
  track.enabled = true;
  expect((await samples(track, 1.3, "microphone again")).peak > .1, "beeps again");
  release(raw);
  expect(track.readyState === "ended", "stopped microphone");

  // Default constraints go through the browser's audio processing.
  const processed = await capture({audio: true});
  const settings = processed.getAudioTracks()[0].getSettings();
  expect(settings.echoCancellation === true, "echo cancellation on by default");
  const clean = await samples(processed.getAudioTracks()[0], 1.3, "processed microphone");
  release(processed);
  return {raw: heard, processed: clean};
}

async function camera() {
  const stream = await capture({video: {width: 640, height: 480, frameRate: 30}});
  const [track] = stream.getVideoTracks();
  const {width, height} = track.getSettings();
  expect(width === 640 && height === 480, `camera settings ${width}x${height}`);
  let count = 0, last = -Infinity;
  const seen = new Set();
  await read(track, frame => {
    expect(frame.timestamp > last, "camera timestamps go forward");
    last = frame.timestamp;
    expect(frame.displayWidth === 640 && frame.displayHeight === 480, "camera frame size");
    const pixels = picture(frame), [r, g, b] = average(pixels);
    expect(g > r + 20 && g > b + 20, `the fake camera is green: ${[r, g, b]}`);
    seen.add(pixels.join());
    return ++count >= 20;
  }, "camera frames");
  expect(seen.size > 5, "moving picture");

  const image = new ImageCapture(track);
  const photo = await createImageBitmap(await image.takePhoto());
  expect(photo.width > 0 && photo.height > 0, "photo");
  const grabbed = await image.grabFrame();
  expect(grabbed.width === 640, "grabbed frame");
  await image.getPhotoCapabilities();

  await track.applyConstraints({width: {exact: 320}, height: {exact: 240}});
  await read(track, frame => frame.displayWidth === 320 && frame.displayHeight === 240,
             "smaller camera frames");

  const devices = await navigator.mediaDevices.enumerateDevices();
  for (const kind of ["audioinput", "videoinput"])
    expect(devices.some(d => d.kind === kind && /^(fake_device_|Fake )/.test(d.label)),
           "labelled " + kind);
  release(stream);
  expect(track.readyState === "ended", "stopped camera");
  return {photo: [photo.width, photo.height], devices: devices.length};
}

// Record with a pause, then check the container by playing and decoding it.
async function recorder(mimeType, video) {
  expect(MediaRecorder.isTypeSupported(mimeType), "supported");
  const stream = await capture({audio: RAW, video: video && {width: 320, height: 240}});
  const media = new MediaRecorder(stream, {mimeType});
  const chunks = [], events = [];
  let failure;
  for (const name of ["start", "pause", "resume", "stop"])
    media.addEventListener(name, () => events.push(name));
  media.onerror = event => { failure = event.error; };
  media.ondataavailable = event => { if (event.data.size) chunks.push(event.data); };
  const reached = name => waitFor(() => {
    if (failure) throw failure;
    return events.includes(name);
  }, "recorder " + name);

  media.start(200);
  await reached("start");
  const began = performance.now();
  await sleep(1000);
  media.pause();
  const paused = performance.now();
  await reached("pause");
  expect(media.state === "paused", "paused state");
  await sleep(1500);
  media.resume();
  const resumed = performance.now();
  await reached("resume");
  await sleep(700);
  media.stop();
  const active = (paused - began + performance.now() - resumed) / 1000;
  await reached("stop");
  release(stream);
  expect(chunks.length > 1, "chunks while recording: " + chunks.length);

  const blob = new Blob(chunks, {type: media.mimeType});
  const sound = await new OfflineAudioContext(1, 1, 48000)
      .decodeAudioData(await blob.arrayBuffer());
  // A recording that kept the 1.5 s pause would be far longer than this.
  expect(sound.duration > active * .5 && sound.duration < active + .7,
         `recorded ${sound.duration} s in ${active} s`);
  const peak = sound.getChannelData(0).reduce((a, v) => Math.max(a, Math.abs(v)), 0);
  expect(peak > .03, "recorded beeps: " + peak);

  const player = document.createElement(video ? "video" : "audio");
  const url = URL.createObjectURL(blob);
  player.muted = true;
  player.src = url;
  document.body.append(player);
  let frames = 0;
  try {
    player.play().catch(error => { failure = error; });
    await waitFor(() => {
      if (failure || player.error) throw failure || Error(player.error.message);
      return player.ended;
    }, "playback of the recording", 20000);
    expect(player.currentTime > active * .5, "played " + player.currentTime);
    // The sound has to come out of the file too, not only its length or picture.
    expect(player.webkitAudioDecodedByteCount > 0, "played sound");
    if (video) {
      expect(player.videoWidth === 320 && player.videoHeight === 240, "recorded size");
      frames = player.getVideoPlaybackQuality().totalVideoFrames;
      expect(frames > 5, "played frames: " + frames);
      const [r, g, b] = average(picture(player));
      expect(g > r + 20 && g > b + 20, `recorded picture: ${[r, g, b]}`);
    }
  } finally {
    player.remove();
    URL.revokeObjectURL(url);
  }
  return {type: media.mimeType, bytes: blob.size, seconds: +sound.duration.toFixed(2), frames};
}

// Run a codec to the end and turn its error callback into a rejection.
function codec(Type, output) {
  let failed;
  const error = new Promise((_, reject) => { failed = reject; });
  error.catch(() => {});
  const instance = new Type({output, error: failed});
  return {
    instance,
    async finish() {
      const late = sleep(20000).then(() => { throw Error("codec flush timed out"); });
      late.catch(() => {});
      await Promise.race([instance.flush(), error, late]);
      instance.close();
    },
  };
}

async function videoCodec(name) {
  const COLORS = ["#f00", "#0f0", "#00f"], FRAMES = 30;
  const config = {codec: name, width: 320, height: 240, bitrate: 1_000_000, framerate: 30,
                  hardwareAcceleration: "prefer-software"};
  expect((await VideoEncoder.isConfigSupported(config)).supported, "encoder support");
  const chunks = [];
  let decoderConfig;
  const encoder = codec(VideoEncoder, (chunk, metadata) => {
    chunks.push(chunk);
    decoderConfig ??= metadata?.decoderConfig;
  });
  encoder.instance.configure(config);
  const source = new OffscreenCanvas(320, 240), paint = source.getContext("2d");
  for (let i = 0; i < FRAMES; ++i) {
    paint.fillStyle = COLORS[i % 3];
    paint.fillRect(0, 0, 320, 240);
    const frame = new VideoFrame(source, {timestamp: i * 33333});
    encoder.instance.encode(frame, {keyFrame: i === 0});
    frame.close();
  }
  await encoder.finish();
  expect(chunks.length === FRAMES, "encoded frames: " + chunks.length);
  expect(chunks[0].type === "key" && decoderConfig, "key frame and decoder config");
  expect(chunks.some(chunk => chunk.type === "delta"), "delta frames");

  const software = {...decoderConfig, hardwareAcceleration: "prefer-software"};
  expect((await VideoDecoder.isConfigSupported(software)).supported, "decoder support");
  const decoded = [];
  const decoder = codec(VideoDecoder, frame => {
    decoded.push([frame.timestamp, dominant(frame), frame.displayWidth, frame.displayHeight]);
    frame.close();
  });
  decoder.instance.configure(software);
  for (const chunk of chunks) decoder.instance.decode(chunk);
  await decoder.finish();
  expect(decoded.length === FRAMES, "decoded frames: " + decoded.length);
  decoded.forEach(([timestamp, color, width, height], i) => {
    expect(timestamp === i * 33333, `timestamp ${timestamp} of frame ${i}`);
    expect(color === i % 3, `color ${color} of frame ${i}`);
    expect(width === 320 && height === 240, `size ${width}x${height} of frame ${i}`);
  });
  return {codec: decoderConfig.codec, bytes: chunks.reduce((n, c) => n + c.byteLength, 0)};
}

async function av1Sample(data) {
  const decoded = [];
  const decoder = codec(VideoDecoder, frame => {
    decoded.push([dominant(frame), frame.displayWidth, frame.displayHeight]);
    frame.close();
  });
  decoder.instance.configure({codec: "av01.0.00M.08", hardwareAcceleration: "prefer-software"});
  decoder.instance.decode(
      new EncodedVideoChunk({type: "key", timestamp: 0, data: bytes(data)}));
  await decoder.finish();
  expect(decoded.join() === "0,64,64", "one red 64x64 frame: " + decoded.join());
  return {frames: decoded.length};
}

// Check decoded sound is a steady 440 Hz tone, ignoring the codec's edges.
function tone(parts, rate, seconds) {
  const all = new Float32Array(parts.reduce((n, part) => n + part.length, 0));
  let at = 0;
  for (const part of parts) { all.set(part, at); at += part.length; }
  expect(all.length > rate * seconds * .9, "decoded samples: " + all.length);
  const middle = all.subarray(all.length * .2, all.length * .8);
  let first = 0, last = 0, cycles = -1, power = 0;
  for (let i = 1; i < middle.length; ++i) {
    if (middle[i - 1] < 0 && middle[i] >= 0) {
      first ||= i;
      last = i;
      ++cycles;
    }
    power += middle[i] ** 2;
  }
  const hertz = cycles * rate / (last - first), level = Math.sqrt(power / middle.length);
  expect(cycles > 0 && Math.abs(hertz - 440) < 15, "decoded pitch: " + hertz);
  expect(level > .1, "decoded level: " + level);
  return {hertz: Math.round(hertz), level: +level.toFixed(2)};
}

async function decodeAudio(config, chunks, seconds) {
  expect((await AudioDecoder.isConfigSupported(config)).supported, "decoder support");
  const parts = [];
  let rate = 0;
  const decoder = codec(AudioDecoder, data => {
    const plane = new Float32Array(data.numberOfFrames);
    data.copyTo(plane, {planeIndex: 0, format: "f32-planar"});
    rate = data.sampleRate;
    parts.push(plane);
    data.close();
  });
  decoder.instance.configure(config);
  for (const chunk of chunks) decoder.instance.decode(chunk);
  await decoder.finish();
  return tone(parts, rate, seconds);
}

async function audioCodec(name) {
  const RATE = 48000, SIZE = 960, COUNT = 50;
  const config = {codec: name, sampleRate: RATE, numberOfChannels: 1, bitrate: 64000};
  expect((await AudioEncoder.isConfigSupported(config)).supported, "encoder support");
  const chunks = [];
  let decoderConfig;
  const encoder = codec(AudioEncoder, (chunk, metadata) => {
    chunks.push(chunk);
    decoderConfig ??= metadata?.decoderConfig;
  });
  encoder.instance.configure(config);
  for (let i = 0; i < COUNT; ++i) {
    const plane = Float32Array.from({length: SIZE}, (_, n) =>
        .5 * Math.sin(2 * Math.PI * 440 * (i * SIZE + n) / RATE));
    const data = new AudioData({format: "f32-planar", sampleRate: RATE, numberOfFrames: SIZE,
                                numberOfChannels: 1, timestamp: i * 20000, data: plane});
    encoder.instance.encode(data);
    data.close();
  }
  await encoder.finish();
  expect(chunks.length > 10 && decoderConfig, "encoded chunks: " + chunks.length);
  return decodeAudio(decoderConfig, chunks, SIZE * COUNT / RATE);
}

// The segments are missing, so both end in an error.
async function playlistFails(url) {
  const video = document.createElement("video");
  const failed = new Promise(resolve => { video.onerror = resolve; });
  video.src = url;
  video.play().catch(() => {});
  await Promise.race([failed, sleep(15000).then(() => { throw Error("no error"); })]);
  video.removeAttribute("src");
  return true;
}

async function aacSample(text) {
  const data = bytes(text), chunks = [];
  for (let at = 0; at < data.length;) {
    expect(data[at] === 0xff && (data[at + 1] & 0xf0) === 0xf0, "ADTS sync word");
    const size = (data[at + 3] & 3) << 11 | data[at + 4] << 3 | data[at + 5] >> 5;
    chunks.push(new EncodedAudioChunk({
      type: "key", timestamp: Math.round(chunks.length * 1024e6 / 48000),
      data: data.subarray(at, at + size)}));
    at += size;
  }
  return decodeAudio({codec: "mp4a.40.2", sampleRate: 48000, numberOfChannels: 1}, chunks, .25);
}
</script>""".encode()


# Neither address says what it is: only the text tells an HLS playlist from others.
PLAYLISTS = {
    "/live": b"#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:2\n"
             b"#EXTINF:2.0,\n/live-segment\n#EXT-X-ENDLIST\n",
    "/songs": b"#EXTM3U\n#EXTINF:2,A song\n/songs-segment\n",
}


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.server.requests.append(self.path)
        body = PLAYLISTS.get(self.path, PAGE)
        if self.path.endswith("-segment"):
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type",
                         "text/html" if body is PAGE else "application/octet-stream")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def start(b, tab, expression):
    b.js(tab, f"window.done=null;({expression}).then(v=>window.done={{ok:v}},"
              "e=>window.done={error:String(e)});true")


def finish(b, tab, what, timeout=60):
    data = json.loads(until(lambda: b.js(tab, "window.done && JSON.stringify(window.done)"),
                            what, timeout=timeout))
    assert "ok" in data, data["error"]
    return data["ok"]


def result(b, tab, expression, timeout=60):
    start(b, tab, expression)
    return finish(b, tab, expression[:80], timeout)


def visit(b, tab, url):
    if b.js(tab, "location.href") != url:
        b.js(tab, f"location.href={json.dumps(url)};true")

    def ready():
        try:
            return b.js(tab, f"location.href==={json.dumps(url)} && "
                             "document.readyState==='complete' && typeof ask==='function'")
        except RuntimeError:
            return False  # The old document went away during the call.
    until(ready, url)


def decisions(b, origin):
    """Return the remembered (granted, denied) permission masks of an origin."""
    state = (b.profile / "state").read_text()
    def mask(kind):
        found = re.search(rf"^media_permission_{kind}=(\d+)\t{re.escape(origin)}$", state, re.M)
        return int(found[1]) if found else 0
    return mask("grant"), mask("deny")


def prompted(b, tab, constraints, key):
    """Request devices, check that a prompt holds the request, then answer it.

    The key is sent once: after the prompt closes it would reach the page or a
    normal mode command, and some of those use the system clipboard.
    """
    start(b, tab, f"ask({constraints})")
    time.sleep(1)
    early = b.js(tab, "JSON.stringify(window.done)")
    assert early == "null", f"answered without a prompt: {early}"

    b.ipc("key", key)
    return finish(b, tab, f"an answer to the {constraints} prompt after {key}", 10)


def check_permissions(b, tab, port):
    denied = {"error": "NotAllowedError"}
    camera, microphone, both = "{video:true}", "{audio:true}", "{audio:true,video:true}"

    # Every *.localhost name is its own origin and resolves to this machine.
    allow = f"http://allow.localhost:{port}/"
    visit(b, tab, allow)
    assert prompted(b, tab, both, "enter") == {"granted": ["audio", "video"]}
    until(lambda: decisions(b, allow) == (CAMERA | MICROPHONE, 0), "the saved grant")
    # Remembered, also for part of what was granted.
    assert result(b, tab, f"ask({camera})", 10) == {"granted": ["video"]}

    deny = f"http://deny.localhost:{port}/"
    visit(b, tab, deny)
    assert prompted(b, tab, microphone, "n") == denied
    until(lambda: decisions(b, deny) == (0, MICROPHONE), "the saved denial")
    assert result(b, tab, f"ask({microphone})", 10) == denied
    # A denied microphone says nothing about the camera. Dismissing the prompt
    # rejects the request without remembering anything, so the next one asks again.
    assert prompted(b, tab, camera, "escape") == denied
    assert decisions(b, deny) == (0, MICROPHONE)
    assert prompted(b, tab, camera, "enter") == {"granted": ["video"]}
    until(lambda: decisions(b, deny) == (CAMERA, MICROPHONE), "the saved camera grant")
    assert result(b, tab, f"ask({microphone})", 10) == denied


def check_frames(b, tab, port):
    # The framed origin has a remembered grant, so only the embedder's
    # permissions policy can refuse it.
    framed = f"http://127.0.0.1:{port}/"
    visit(b, tab, f"http://embedder.localhost:{port}/")
    for allow, answer in (("", {"error": "NotAllowedError"}),
                          ("camera", {"granted": ["video"]})):
        got = result(b, tab, f"framed({json.dumps(framed)},{json.dumps(allow)})", 15)
        assert got == answer, (allow, got)


def check_playlists(b, tab, server):
    for name in ("live", "songs"):
        result(b, tab, f"playlistFails('/{name}')")
    assert "/live-segment" in server.requests, server.requests
    assert "/songs-segment" not in server.requests, server.requests


def run(binary):
    failures = []

    def check(name, action):
        try:
            detail = action()
            print("PASS", name, json.dumps(detail) if detail else "", flush=True)
        except (AssertionError, RuntimeError, OSError, ValueError) as error:
            failures.append(name)
            print("FAIL", name, error, flush=True)

    switches = ["--use-fake-device-for-media-stream", "--disable-audio-input",
                "--disable-audio-output", "--autoplay-policy=no-user-gesture-required"]
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        server.requests = []
        threading.Thread(target=server.serve_forever, daemon=True).start()
        port = server.server_port
        url = f"http://127.0.0.1:{port}/"
        try:
            # A grant saved by an earlier session, so the media checks need no prompt.
            with launch(binary, url=url, switches=switches, debugging=False,
                        state=f"media_permission_grant={CAMERA | MICROPHONE}\t{url}\n") as b:
                tab = b.json("tabs")["active_tabid"]
                visit(b, tab, url)

                def page(name, expression):
                    check(name, lambda: result(b, tab, expression))

                # Without a camera the fake microphone beeps by itself. Starting the
                # fake camera can turn that off, so these two come first.
                page("microphone", "microphone()")
                page("record webm opus", "recorder('audio/webm;codecs=opus', false)")
                page("camera", "camera()")
                types = ["video/webm;codecs=vp8,opus", "video/webm;codecs=vp9,opus",
                         "video/mp4;codecs=avc1.42001f,opus"]
                if MAC:
                    types.append("video/mp4;codecs=avc1.42001f,mp4a.40.2")
                for kind in types:
                    page(f"record {kind}", f"recorder({json.dumps(kind)}, true)")
                for name in ("vp8", "vp09.00.10.08", "avc1.42001f"):
                    page(f"encode and decode {name}", f"videoCodec({json.dumps(name)})")
                page("decode AV1", f"av1Sample({json.dumps(AV1_RED)})")
                for name in ("opus", "mp4a.40.2") if MAC else ("opus",):
                    page(f"encode and decode {name}", f"audioCodec({json.dumps(name)})")
                page("decode AAC", f"aacSample({json.dumps(AAC_TONE)})")
                check("HLS playlist found by its text",
                      lambda: check_playlists(b, tab, server))
                check("permission prompts", lambda: check_permissions(b, tab, port))
                check("permissions in frames", lambda: check_frames(b, tab, port))
        finally:
            server.shutdown()
    if failures:
        sys.exit(f"{len(failures)} failed: {', '.join(failures)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
