#!/usr/bin/env python3
"""A shared screen on which nothing changes: few frames are sent, the track is
never muted, and a change is there at once and at the full rate.

engine_screen_share_test.py BINARY

The page shares the private Xvfb screen that it is on, sends it to itself and
changes its own colour. Linux only: the Mac's capturers know what changed.
"""
import argparse
import http.server
import threading
import time

from engine_harness import launch, until
from engine_rtc_test import result, with_gesture

PAGE = b"""<!doctype html><meta charset=utf-8><title>share</title>
<style>html { background: rgb(20, 20, 20); height: 100% }
i { position: fixed; left: 8px; top: 8px; width: 2px; height: 2px }</style><i></i>
<script>
const sleep = ms => new Promise(done => setTimeout(done, ms));
const canvas = new OffscreenCanvas(1, 1).getContext("2d", {willReadFrequently: true});
const muted = [], shown = document.createElement("video");
let track, sender, pixel;
async function share() {  // Needs a user gesture.
  const stream = await navigator.mediaDevices.getDisplayMedia({video: {frameRate: 30}});
  [track] = stream.getVideoTracks();
  track.contentHint = "detail";
  track.onmute = () => muted.push(performance.now());
  const from = new RTCPeerConnection(), to = new RTCPeerConnection();
  from.onicecandidate = e => to.addIceCandidate(e.candidate);
  to.onicecandidate = e => from.addIceCandidate(e.candidate);
  to.ontrack = e => { shown.srcObject = new MediaStream([e.track]); };
  shown.muted = shown.autoplay = true;
  sender = from.addTrack(track, stream);
  await from.setLocalDescription();
  await to.setRemoteDescription(from.localDescription);
  await to.setLocalDescription();
  await from.setRemoteDescription(to.localDescription);
  return track.getSettings().deviceId;
}
async function frames() {
  for (const report of (await sender.getStats()).values())
    if (report.type == "media-source") return report.frames;
}
// The picture that arrives, away from the pointer in the middle. Greys, because
// other colours change on the way.
function near(colour) {
  if (!shown.videoWidth) return false;
  canvas.drawImage(shown, shown.videoWidth / 4, shown.videoHeight / 4, 1, 1, 0, 0, 1, 1);
  pixel = canvas.getImageData(0, 0, 1, 1).data;
  return colour.every((value, i) => Math.abs(pixel[i] - value) < 25);
}
async function paint(colour) {  // How long the other side takes to have it, in ms.
  const start = performance.now();
  document.documentElement.style.background = `rgb(${colour})`;
  while (!near(colour)) {
    if (performance.now() - start > 10000) throw Error(`${colour} didn't arrive but ${pixel}`);
    await sleep(10);
  }
  return Math.round(performance.now() - start);
}
async function dot(colour) { document.querySelector("i").style.background = colour; }
async function sent(ms) {  // Frames a second that the capturer sends.
  const count = await frames(), start = performance.now();
  await sleep(ms);
  return (await frames() - count) / (performance.now() - start) * 1000;
}
</script>"""


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(PAGE)))
        self.end_headers()
        self.wfile.write(PAGE)


def check(binary, url):
    # 15 is every kind of capture; the test is not about the question.
    grants = "".join(f"media_permission_grant=15\t{origin}\n" for origin in (url, url[:-1]))
    with launch(binary, url=url, state=grants,
                switches=["--autoplay-policy=no-user-gesture-required"]) as b:
        tab = b.json("tabs")["active_tabid"]
        until(lambda: b.js(tab, "typeof share === 'function'"), "page")

        def on(expression):
            return result(b, tab, expression)

        source = with_gesture(b, url, "share()")
        assert source.startswith("screen:"), source
        took = [on("paint([128, 128, 128])")]
        for colour in ([220, 220, 220], [60, 60, 60]):
            time.sleep(4)
            still = on("sent(3000)")
            # One in ten of 30, and the refresh frames that some sinks ask for.
            assert 2 <= still <= 6, f"{still:.1f} frames a second of a still screen"
            took.append(on(f"paint({colour})"))
            assert took[-1] < 1500, f"a change took {took[-1]} ms"
            time.sleep(4)
            on("dot('red')")
            moving = on("sent(1500)")
            # Up to 30, and fewer on a busy machine.
            assert moving > 8, f"{moving:.1f} frames a second after a small change"
            on("dot('')")
            print(f"PASS still screen {still:.1f} frames/s, after a change {moving:.1f},"
                  f" which took {took[-1]} ms to arrive", flush=True)
        assert on("Promise.resolve([muted.length, track.muted, track.readyState])") == [
            0, False, "live"]
        print("PASS the track was never muted", flush=True)


def run(binary):
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        server.daemon_threads = True
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            check(binary, f"http://127.0.0.1:{server.server_port}/")
        finally:
            server.shutdown()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
