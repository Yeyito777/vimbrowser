#!/usr/bin/env python3
"""Check video in a hidden tab and in picture-in-picture. Linux only.

Opt-in, no other script runs it:
python3 tests/engine_background_video_test.py build-ci/Release/vimbrowser

Ten seconds after its tab was hidden, a video with sound stops decoding
pictures and only plays its sound. The pictures must return, in step with the
sound, when the tab is shown. One tab does this with a plain file, Media Source
Extensions, HLS with separate sound, a short loop and a clip that ends while
hidden, and seeks, pauses and plays while hidden. A second tab holds a video in
picture-in-picture, which must keep its pictures. An HLS playlist with only
sound plays along, and both playlists must use the sound marked as default.

Takes about 40 seconds. Requires Xvfb, ffmpeg with libx264, and
python3-websocket. The audio output is fake.
"""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
import http.server
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import threading
import time

from engine_harness import launch, until

# Every playlist offers this sound first and the default second.
WRONG_TONE, RIGHT_TONE = 1900, 500

PAGE = """<!doctype html><meta charset=utf-8><title>Background video</title>
<style>video { width: 160px; height: 90px; }</style><button id=pip>PiP</button>
<script>
const players = {}, samples = [], failures = [], heard = {}, leaves = [];
onerror = message => { failures.push(message); };
onunhandledrejection = event => { failures.push(String(event.reason)); };
function add(name, tag = "video") {
  const player = players[name] = document.body.appendChild(document.createElement(tag));
  player.playsInline = true;
  player.onerror = () => failures.push(name + ": " + player.error.message);
  player.onleavepictureinpicture = () => leaves.push(name);
  player.shown = 0;
  if (tag === "video") {
    const frame = (now, data) => {
      player.behind = player.currentTime - data.mediaTime;
      ++player.shown;
      player.requestVideoFrameCallback(frame);
    };
    player.requestVideoFrameCallback(frame);
  }
  return player;
}
async function fromSource(name) {
  const player = add(name), source = new MediaSource();
  player.src = URL.createObjectURL(source);
  await new Promise(resolve => source.addEventListener("sourceopen", resolve, {once: true}));
  const buffer = source.addSourceBuffer('video/mp4; codecs="avc1.42c00d, mp4a.40.2"');
  const data = await (await fetch("fragmented.mp4")).arrayBuffer();
  buffer.appendBuffer(data);
  await new Promise(resolve => buffer.addEventListener("updateend", resolve, {once: true}));
  source.endOfStream();
}
const context = new AudioContext();
function listen(name) {
  const analyser = context.createAnalyser();
  analyser.fftSize = 2048;
  context.createMediaElementSource(players[name]).connect(analyser).connect(context.destination);
  const bins = new Float32Array(analyser.frequencyBinCount);
  setInterval(() => {
    analyser.getFloatFrequencyData(bins);
    const top = bins.indexOf(Math.max(...bins));
    if (bins[top] > -60)
      (heard[name] ||= []).push(Math.round(top * context.sampleRate / analyser.fftSize));
  }, 500);
}
function sample() {
  const now = {at: Date.now(), hidden: document.hidden,
               pip: !!document.pictureInPictureElement, players: {}};
  for (const [name, p] of Object.entries(players))
    now.players[name] = {time: p.currentTime, ended: p.ended, paused: p.paused, shown: p.shown,
      behind: p.behind, seeking: p.seeking, sound: p.webkitAudioDecodedByteCount,
      pictures: p.getVideoPlaybackQuality ? p.getVideoPlaybackQuality().totalVideoFrames : 0};
  samples.push(now);
}
setInterval(sample, 500);
const later = (seconds, action) => setTimeout(action, seconds * 1000);
document.onvisibilitychange = () => {
  sample();
  if (!document.hidden || !players.file) return;
  later(14, () => {
    for (const name of ["file", "source", "playlist", "sound"]) players[name].currentTime = 40;
  });
  later(17, () => { for (const p of [players.file, players.source, players.playlist]) p.pause(); });
  later(18, () => { for (const p of [players.file, players.source, players.playlist]) p.play(); });
};
const ready = (async () => {
  if (location.hash === "#pip") {
    add("floating").src = "plain.mp4";
    pip.onclick = () => players.floating.requestPictureInPicture();
  } else {
    add("file").src = "plain.mp4";
    await fromSource("source");
    add("playlist").src = "main.m3u8";
    add("sound", "audio").src = "sound.m3u8";
    add("loop").src = "short.mp4";
    players.loop.loop = true;
    add("ends").src = "ends.mp4";
    listen("playlist");
    listen("sound");
  }
  await Promise.all(Object.values(players).map(player => player.play()));
})();
</script>"""

SOUND = '#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="{0}",LANGUAGE="{0}"{1},URI="{2}.m3u8"\n'
RENDITIONS = SOUND.format("fr", "", "wrong") + SOUND.format("en", ",DEFAULT=YES", "right")
MAIN = ("#EXTM3U\n" + RENDITIONS + "".join(
    f'#EXT-X-STREAM-INF:BANDWIDTH={rate},RESOLUTION={size},CODECS="avc1.42c00d,mp4a.40.2",AUDIO="a"\n'
    f"{name}.m3u8\n" for rate, size, name in ((200000, "160x90", "small"),
                                            (400000, "320x180", "large"))))
ONLY_SOUND = ("#EXTM3U\n" + RENDITIONS +
              '#EXT-X-STREAM-INF:BANDWIDTH=70000,CODECS="mp4a.40.2",AUDIO="a"\nright.m3u8\n')


def make_media(root):
    def encode(name, seconds, size="160x90", tone=RIGHT_TONE, picture=True, sound=True, extra=()):
        command = ["ffmpeg", "-v", "error", "-y"]
        if picture:
            command += ["-f", "lavfi", "-i", f"testsrc=size={size}:rate=20:duration={seconds}"]
        if sound:
            command += ["-f", "lavfi", "-i",
                        f"sine=frequency={tone}:sample_rate=48000:duration={seconds}"]
        if picture:
            command += ["-c:v", "libx264", "-profile:v", "baseline", "-level", "1.3",
                        "-pix_fmt", "yuv420p", "-g", "20", "-preset", "veryfast"]
        if sound:
            command += ["-c:a", "aac", "-b:a", "64k"]
        subprocess.run([*command, *extra, str(root / name)], check=True, timeout=60)

    hls = ("-f", "hls", "-hls_time", "2", "-hls_playlist_type", "vod")
    faststart = ("-movflags", "+faststart")
    jobs = [("plain.mp4", 90, dict(extra=faststart)),
            ("short.mp4", 3, dict(extra=faststart)),
            ("ends.mp4", 19, dict(extra=faststart)),
            ("fragmented.mp4", 90,
             dict(extra=("-movflags", "+frag_keyframe+empty_moov+default_base_moof"))),
            ("small.m3u8", 90, dict(sound=False, extra=hls)),
            ("large.m3u8", 90, dict(sound=False, size="320x180", extra=hls)),
            ("right.m3u8", 90, dict(picture=False, extra=hls)),
            ("wrong.m3u8", 90, dict(picture=False, tone=WRONG_TONE, extra=hls))]
    with ThreadPoolExecutor(4) as pool:
        for job in [pool.submit(encode, *job[:2], **job[2]) for job in jobs]:
            job.result()
    (root / "main.m3u8").write_text(MAIN)
    (root / "sound.m3u8").write_text(ONLY_SOUND)
    (root / "page.html").write_text(PAGE)


class Files(http.server.BaseHTTPRequestHandler):
    """Static files with byte ranges, which seeking in a plain file needs."""
    TYPES = {".html": "text/html", ".mp4": "video/mp4", ".ts": "video/mp2t",
             ".m3u8": "application/vnd.apple.mpegurl"}

    def log_message(self, *_):
        pass

    def do_GET(self):
        path = self.server.root / self.path.strip("/")
        if path.parent != self.server.root or not path.is_file():
            return self.send_error(404)
        data = path.read_bytes()
        asked = re.fullmatch(r"bytes=(\d+)-(\d*)", self.headers.get("Range", ""))
        first = int(asked[1]) if asked else 0
        last = min(int(asked[2]), len(data) - 1) if asked and asked[2] else len(data) - 1
        self.send_response(206 if asked else 200)
        if asked:
            self.send_header("Content-Range", f"bytes {first}-{last}/{len(data)}")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Type", self.TYPES[path.suffix])
        self.send_header("Content-Length", str(last - first + 1))
        self.end_headers()
        try:
            self.wfile.write(data[first:last + 1])
        except (BrokenPipeError, ConnectionResetError):
            pass  # The browser stops reading when it seeks.


def click(b, tab, selector):
    def send(command, **payload):
        request = base64.b64encode(json.dumps(dict(version=1, **payload)).encode()).decode()
        reply = b.json(command, tab, request)
        assert reply["ok"], reply
        return reply
    x, y = json.loads(b.js(tab, f"""(() => {{
        const r = document.querySelector({json.dumps(selector)}).getBoundingClientRect();
        return JSON.stringify([Math.round(r.x + r.width / 2), Math.round(r.y + r.height / 2)]);
    }})()"""))
    handle = send("input-region", frame_id=b.json("frame-tree", tab)["main_frame_id"],
                  x=x, y=y)["handle"]
    send("pointer-gesture", handle=handle, bound="element",
         steps=[dict(type=step, x=x, y=y) for step in ("down", "up")])


def watch(binary, url, floating):
    """Play, hide the tab for 23 seconds, show it for 5, return what the page saw."""
    with launch(binary, url=url, debugging=False,
                switches=("--disable-audio-output",
                          "--autoplay-policy=no-user-gesture-required")) as b:
        tab = b.json("tabs")["active_tabid"]
        playing = "Object.values(players).every(p => p.currentTime > 1)"
        until(lambda: b.js(tab, f"failures.length > 0 || Object.keys(players).length > 0 && {playing}"),
              "playback", 30)
        assert b.js(tab, "JSON.stringify(failures)") == "[]", b.js(tab, "JSON.stringify(failures)")
        if floating:
            click(b, tab, "#pip")
            until(lambda: b.js(tab, "document.pictureInPictureElement === players.floating"),
                  "picture-in-picture")
        b.ipc("open-focus-tab", "about:blank")
        b.ipc("tab-activity", tab, 0)
        time.sleep(23)  # Calling js here would keep the page awake.
        b.ipc("tab-focus", tab)
        time.sleep(5)
        if floating:
            b.js(tab, "document.exitPictureInPicture().then(() => {}); true")
            until(lambda: b.js(tab, "leaves.length === 1 && !document.pictureInPictureElement"),
                  "the end of picture-in-picture")
            time.sleep(1.5)
        else:
            b.js(tab, "players.ends.play(); true")
            time.sleep(2)
        return json.loads(b.js(tab, "JSON.stringify({samples, failures, heard})"))


def report(seen, name):
    """Reduce one player's samples to what must hold."""
    samples = seen["samples"]
    hidden = [s for s in samples if s["hidden"]]
    start, end = hidden[0]["at"], hidden[-1]["at"]
    assert end - start > 20000, (start, end)

    def between(first, last, of=None):
        return [s["players"][name] for s in samples
                if (of or start) + first * 1000 <= s["at"] <= (of or start) + last * 1000]

    def gain(part, key):
        return part[-1][key] - part[0][key]
    early, late = between(-1.6, 8), between(11.5, 13.9)
    after_seek, shown = between(18.6, 22.5), between(1, 4.9, end)
    again = [s["players"][name] for s in samples if s["at"] > end + 5000]
    return dict(
        pictures_before=gain(early, "pictures"), pictures_hidden=gain(late, "pictures"),
        sound_hidden=gain(late, "sound"), time_hidden=round(gain(late, "time"), 1),
        time_after_seek=round(gain(after_seek, "time"), 1),
        sound_after_seek=gain(after_seek, "sound"), at_seek=round(after_seek[0]["time"], 1),
        pictures_after_seek=gain(after_seek, "pictures"),
        pictures_back=gain(shown, "shown"), time_back=round(gain(shown, "time"), 1),
        behind=round(shown[-1].get("behind") or 0, 3), ended=after_seek[-1]["ended"],
        pictures_again=gain(again, "pictures"))


def run(binary):
    failures = []

    def check(name, value, holds):
        print("PASS" if holds else "FAIL", name, value, flush=True)
        if not holds:
            failures.append(name)
    with tempfile.TemporaryDirectory(prefix="vb-video-") as directory, \
            http.server.ThreadingHTTPServer(("127.0.0.1", 0), Files) as server:
        server.root = Path(directory)
        make_media(server.root)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = f"http://127.0.0.1:{server.server_port}/page.html"
        try:
            with ThreadPoolExecutor(2) as pool:
                tabs = pool.submit(watch, binary, page, False)
                pips = pool.submit(watch, binary, page + "#pip", True)
                hidden, floating = tabs.result(), pips.result()
        finally:
            server.shutdown()
    check("no media error", hidden["failures"] + floating["failures"],
          not hidden["failures"] + floating["failures"])
    for name in ("file", "source", "playlist", "loop", "ends"):
        r = report(hidden, name)
        print("    ", name, json.dumps(r))
        check(f"{name}: pictures at first", r["pictures_before"], r["pictures_before"] > 60)
        check(f"{name}: no pictures while hidden", r["pictures_hidden"], r["pictures_hidden"] == 0)
        check(f"{name}: sound while hidden", r["sound_hidden"], r["sound_hidden"] > 0)
        if name == "ends":
            check("ends: ended while hidden", r["ended"], r["ended"])
            check("ends: pictures when played again", r["pictures_again"], r["pictures_again"] > 10)
            continue
        if name != "loop":
            check(f"{name}: time while hidden", r["time_hidden"], 1.3 < r["time_hidden"] < 3)
            check(f"{name}: sought while hidden", r["at_seek"], 42 < r["at_seek"] < 45)
            check(f"{name}: plays after the seek", (r["time_after_seek"], r["sound_after_seek"]),
                  2.5 < r["time_after_seek"] < 4.5 and r["sound_after_seek"] > 0)
            check(f"{name}: time when shown", r["time_back"], 2.8 < r["time_back"] < 4.5)
        check(f"{name}: pictures when shown", r["pictures_back"], r["pictures_back"] > 25)
        check(f"{name}: in step when shown", r["behind"], abs(r["behind"]) < .3)
    r = report(hidden, "sound")
    print("     sound", json.dumps(r))
    check("sound: plays while hidden", (r["time_hidden"], r["at_seek"], r["time_after_seek"]),
          1.3 < r["time_hidden"] < 3 and 43 < r["at_seek"] < 46 and 2.5 < r["time_after_seek"] < 4.5)
    for name in ("playlist", "sound"):
        tones = hidden["heard"].get(name, [])
        check(f"{name}: default sound", sorted(set(tones)),
              len(tones) > 20 and all(abs(tone - RIGHT_TONE) < 60 for tone in tones))
    r = report(floating, "floating")
    print("     floating", json.dumps(r))
    check("picture-in-picture: pictures while its tab is hidden",
          (r["pictures_hidden"], r["pictures_after_seek"], r["time_hidden"]),
          r["pictures_hidden"] > 20 and r["pictures_after_seek"] > 40 and 1.3 < r["time_hidden"] < 3)
    check("picture-in-picture: plays on after it",
          (r["pictures_back"], r["pictures_again"], r["behind"]),
          r["pictures_back"] > 25 and r["pictures_again"] > 10 and abs(r["behind"]) < .3)
    if failures:
        sys.exit(f"{len(failures)} failed: {', '.join(failures)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
