#!/usr/bin/env python3
"""Trusted PiP and audible tab regression. Run on a disposable display.

xvfb-run -a scripts/test-engine-playback.py build-ci/Release
"""
import argparse
import base64
import json
import math
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import time
import wave


PAGE = """<!doctype html><title>Playback</title>
<button id="start">Play audio</button>
<button id="pip">Video PiP</button>
<button id="doc">Document PiP</button>
<video muted playsinline></video><audio src="tone.wav" preload="auto"></audio>
<script>
const video = document.querySelector("video");
const audio = document.querySelector("audio");
const canvas = document.createElement("canvas");
const ctx = canvas.getContext("2d");
video.srcObject = canvas.captureStream(20);
let frames = 0, volumeEvents = 0, enters = 0, leaves = 0;
let hiddenAt, backgroundSeconds = 0;
const fail = error => { window.failureForTest = String(error); };
audio.onerror = () => fail(audio.error.message);
video.onerror = () => fail(video.error.message);
window.onunhandledrejection = event => fail(event.reason);
window.onerror = message => fail(message);
setInterval(() => {
  ctx.fillStyle = frames++ % 2 ? "green" : "blue";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
}, 50);
video.onenterpictureinpicture = () => ++enters;
video.onleavepictureinpicture = () => ++leaves;
audio.onvolumechange = () => ++volumeEvents;
document.onvisibilitychange = () => {
  if (document.hidden) {
    hiddenAt = audio.currentTime;
    document.title = "Background";
  }
};
audio.ontimeupdate = () => {
  if (document.hidden && hiddenAt !== undefined && !audio.paused && !audio.muted)
    backgroundSeconds = Math.max(backgroundSeconds, audio.currentTime - hiddenAt);
  if (backgroundSeconds > .75 && document.title === "Background")
    document.title = "Playing in background";
};
document.querySelector("#start").onclick = () => {
  audio.volume = 0.25;
  audio.play();
};
document.querySelector("#pip").onclick = () => video.requestPictureInPicture();
let popup;
document.querySelector("#doc").onclick = async () => {
  popup = await documentPictureInPicture.requestWindow({width: 340, height: 220});
  popup.document.body.textContent = "playback";
};
video.play();
</script>"""


def exercise(release, root):
    page = root / "test.html"
    page.write_text(PAGE)
    # Non-silent PCM drives the real audible-tab indicator, even on Xvfb.
    with wave.open(str(root / "tone.wav"), "wb") as wav:
        wav.setparams((1, 1, 8000, 0, "NONE", ""))
        wav.writeframes(bytes(round(128 + 64 * math.sin(i * math.pi / 10))
                              for i in range(20)) * 12000)
    env = dict(os.environ, VIMBROWSER_PROFILE_DIR=str(root),
               VIMBROWSER_STATE_PATH=str(root / "state"), VIMBROWSER_IPC=str(root / "ipc.sock"))
    process = subprocess.Popen([release / "vimbrowser", f"--profile-dir={root}", page.as_uri()],
                               env=env, cwd=release, start_new_session=True)

    def ipc(*args):
        reply = subprocess.check_output([release / "vimbrowser-ipc", *args],
                                        cwd=release, env=env, text=True, timeout=8)
        return None if reply.strip() == "OK" else json.loads(reply)

    def until(label, probe):
        deadline = time.monotonic() + 15
        while process.poll() is None and time.monotonic() < deadline:
            if probe():
                print("PASS", label, flush=True)
                return
            time.sleep(.1)
        raise AssertionError(f"{label} timed out, browser exit={process.poll()}")

    def js(code):
        return ipc("js", tab, code.replace("\n", " "))["result"]

    def check(label, condition):
        def probe():
            answer = js(f'window.failureForTest || ({condition})')
            if isinstance(answer, str):
                raise AssertionError(f"{label}: {answer}")
            return answer is True
        until(label, probe)

    def click(button):
        def send(command, **payload):
            request = base64.b64encode(json.dumps(dict(version=1, **payload)).encode()).decode()
            reply = ipc(command, tab, request)
            if not reply["ok"]:
                raise AssertionError(reply)
            return reply
        point = js(f"""(() => {{
          const r = document.querySelector('#{button}').getBoundingClientRect();
          return Math.round(r.x + r.width/2) + ',' + Math.round(r.y + r.height/2);
        }})()""")
        x, y = map(int, point.split(","))
        frame = ipc("frame-tree", tab)["main_frame_id"]
        handle = send("input-region", frame_id=frame, x=x, y=y)["handle"]
        send("pointer-gesture", handle=handle, bound="element",
             steps=[dict(type=step, x=x, y=y) for step in ("down", "up")])

    def state():
        return next(t for t in ipc("tabs")["tabs"] if str(t["id"]) == tab)

    try:
        until("IPC", lambda: (root / "ipc.sock").is_socket() and ipc("tabs")["tabs"])
        tab = str(ipc("tabs")["tabs"][0]["id"])
        until("local page", lambda: js('document.title') == 'Playback')
        check("foreground video", "video.currentTime > 0 && video.readyState >= 2")
        click("pip")
        check("video PiP entered", "document.pictureInPictureElement === video && enters === 1")
        js("document.exitPictureInPicture(); true")
        check("video PiP exited", "!document.pictureInPictureElement && leaves === 1")
        click("doc")
        check("document PiP entered", "!!popup && documentPictureInPicture.window === popup")
        js("popup.close(); true")
        check("document PiP exited", "popup.closed && !documentPictureInPicture.window")
        click("start")
        check("audio advancing", "audio.currentTime > .25 && !audio.paused")
        until("foreground audible", lambda: state()["audible"])
        js("audio.muted = true; audio.volume = .5; true")
        check("volume + mute", "audio.muted && audio.volume === .5 && volumeEvents >= 3")
        until("muted tab silent", lambda: not state()["audible"])
        js("audio.pause(); audio.currentTime = 2; true")
        check("paused seek", "audio.paused && !audio.seeking && Math.abs(audio.currentTime - 2) < .01")
        js("audio.muted = false; audio.play(); true")
        until("unmuted tab audible", lambda: state()["audible"])
        ipc("open-focus-tab", "about:blank")
        ipc("tab-activity", tab, "0")

        def background_audio():
            current = state()
            return not current["active"] and current["audible"] and not current["activity_remaining_ms"]

        until("background audible", background_audio)
        # Reading JS via IPC leases rendering. Only query browser tab state here.
        until("background playback advancing", lambda: state()["title"] == "Playing in background"
              and background_audio())
        js("audio.pause(); true")
        until("paused tab silent", lambda: not state()["audible"])
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGTERM)
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("release", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="playback-") as profile:
        exercise(args.release.resolve(), Path(profile))
