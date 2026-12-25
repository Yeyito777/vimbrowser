#!/usr/bin/env python3
"""Check the live Blink surface and/or libcef's compile graph.

  scripts/test-engine-blink.py --out out/Release_GN_x64 --generated
  xvfb-run -a scripts/test-engine-blink.py --browser build-ci/Release/vimbrowser --software-gl --decode-history
  scripts/test-engine-blink.py --out out/Release_GN_arm64 --require-gl \
      --browser /path/to/vimbrowser.app/Contents/MacOS/vimbrowser

Use --decode-history for sustained playback, the persisted decode sample,
H.264, MediaSource and a local audio/video WebRTC call without any devices.
Use --generated after building to check the generated bindings and IPC schemas.
Without it, --out needs only GN generation. Use --require-gl on a display with a working GL driver. Otherwise the test
checks the GL bindings and exercises any contexts the driver can create.
WebGPU is required on macOS and forbidden on Linux. Pass --webgpu for a
cross-platform Dawn build. Linux uses DISPLAY if set, otherwise a private
Xvfb. A staged Mac app runs in a hidden window. No external site, saved
profile or CDP required.
"""
import argparse
from collections import Counter
import http.server
import io
import json
import os
from pathlib import Path
import queue
import re
import subprocess
import sys
import tempfile
import threading
import wave

ROOT = Path(__file__).resolve().parents[1]
CHROMIUM = ROOT / "backend/chromium"


def grouped_units(source, out):
    """Return the sources that a compiled v8_group_*.cc includes.

    GN writes these files (see bindings/binding_groups.gni). Reading the one the
    compile command names, not the list it was made from, shows what is really
    compiled, both for units that must be there and for ones that must not.
    """
    lines = [line for line in (out / source).read_text().splitlines() if line]
    units = [re.fullmatch(r'#include "(\S+/v8_\w+\.cc)"', line) for line in lines]
    if not units or not all(units):
        raise SystemExit(f"{source} is not just a list of included bindings")
    return {f"gen/{unit[1]}" for unit in units}


def check_graph(out, dawn):
    # Inspect inputs to actual compile commands. A warm out directory may have
    # stale generated headers, sources and object files from an earlier build.
    ninja = CHROMIUM / "third_party/ninja/ninja"
    target = "cef_framework" if sys.platform == "darwin" else "libcef"
    sources = set()
    with subprocess.Popen([ninja, "-C", CHROMIUM / out, "-t", "commands", target],
                          stdout=subprocess.PIPE, text=True, errors="surrogateescape") as proc:
        for line in proc.stdout:
            if " -c " in line:
                match = re.search(r" -c (\S+\.(?:cc|cpp|mm))\b", line)
                if match:
                    sources.add(match[1])
    if proc.returncode:
        raise SystemExit(f"Cannot inspect {target} build graph")
    groups = {s for s in sources if re.search(r"/v8/v8_group_\w+\.cc$", s)}
    grouped = [(unit, group) for group in sorted(groups)
               for unit in grouped_units(group, CHROMIUM / out)]
    twice = sorted(unit for unit, count in
                   Counter([*(sources - groups), *(unit for unit, _ in grouped)]).items()
                   if count > 1)
    if twice:
        raise SystemExit(f"Units compiled both alone and in a group, or in two groups {twice}")
    sources |= {unit for unit, _ in grouped}
    required = ["webgl/webgl_rendering_context.cc", "webgl/webgl2_rendering_context.cc",
                "canvas/canvas2d/base_rendering_context_2d.cc",
                "v8/v8_union_rendering_context.cc", "v8/v8_union_offscreen_rendering_context.cc"]
    required += ["media/renderers/renderer_impl_factory.cc", "media/renderers/renderer_impl.cc",
                 "media/base/pipeline_impl.cc", "platform/media/web_media_player_impl.cc"]
    required += ["platform/media/video_decode_stats_reporter.cc",
                 "media/mojo/services/video_decode_stats_recorder.cc",
                 "media/mojo/services/video_decode_perf_history.cc"]
    required += ["background_sync/background_sync_manager.cc",
                 "background_sync/background_sync_context_impl.cc",
                 "background_sync/sync_manager.cc", "v8/v8_sync_manager.cc"]
    if dawn:
        required += ["webgpu/gpu.cc", "webgpu/gpu_canvas_context.cc", "v8/v8_gpu.cc",
                     "v8/v8_gpu_canvas_context.cc", "gpu/webgpu_mailbox_texture.cc",
                     "gpu/webgpu_canvas_resource_provider.cc", "wire/WireClient.cpp",
                     "client/webgpu_shared_image_access.cc", "client/webgpu_implementation.cc",
                     "service/webgpu_decoder_impl.cc", "service/webgpu_command_buffer_stub.cc",
                     "gpu/config/webgpu_blocklist_impl.cc"]
    missing = [item for item in required if not any(s.endswith("/" + item) for s in sources)]
    # Do not infer capability absence from a disabled runtime flag alone.
    forbidden = [
        r"/(background_sync/periodic_|v8/v8_periodic_sync_|v8/v8_background_sync_options)",
        r"/background_sync/(background_sync_(scheduler|proxy|metrics|registration_helper|"
        r"delegate_impl|controller_impl)|one_shot_background_sync_service_impl)\.cc$",
        r"/media/mojo/(mojom|services)/(media_metrics_provider|playback_events_recorder|watch_time_recorder)\.",
        r"/(watch_time_(component|reporter|keys)|simple_watch_timer|autoplay_uma_helper)\.cc$",
        r"/services/webnn/|/mojom/webnn/|/webnn_internals/|/renderer/modules/ml/",
        r"/renderer/modules/(presentation|remoteplayback)/|/content/browser/presentation/",
        r"/mojo_renderer(_factory|_service|_wrapper)?\.cc$|/decrypting_renderer(_factory)?\.cc$",
        r"/chrome/browser/media/router/|/components/media_router/",
        r"/media/(cast|remoting)/|/media/mojo/mojom/remoting(_common)?\.mojom",
        r"/media/mojo/mojom/renderer(_extensions)?\.mojom",
        r"/renderer_factory_selector\.cc$|/media_playback_renderer_type\.mojom",
        r"/media_control_cast_button_element\.cc$|/media_remoting_interstitial\.cc$",
        r"/remote_playback_controller\.cc$|/presentation/presentation\.mojom",
        r"/v8/v8_(presentation|remote_playback)",
        r"/modules/xr/|/platform/graphics/gpu/xr_|/v8/v8_xr_|/vr_service\.mojom-blink",
        r"/chrome/browser/vr/|/components/permissions/contexts/webxr_permission_context\.cc$",
        r"/renderer/modules/(locked_mode|managed_device)/|/chrome/browser/device_api/",
        r"/v8/v8_(locked_mode|navigator_managed_data)|/mojom/device/device\.mojom",
        r"/(renderer/(core|modules)|blink/public/mojom)/speech/|/speech_synthesis_impl\.cc$",
        r"/v8/v8_(speech_|observable_array_speech|availability_status)|/media/mojo/mojom/speech_recog",
        r"/speech_recognition_media_stream_audio_sink\.cc$",
        r"/blink/public/mojom/(facilitated_payments|payments)/|/payment_handler_permission_context\.cc$",
        r"/v8/v8_union_request_requestorusvstringsequence_usvstring\.cc$",
        r"/background_fetch/|/background_fetch_[^/]+\.cc$|/v8/v8_background_fetch_",
        r"/content_index/|/content_index_provider\.cc$|/v8/v8_content_(index|category|description|icon_definition)",
        r"/push_messaging/|/push_messaging_service\.cc$|/v8/v8_push_",
        r"/renderer/modules/(app_banner|awc|badging|installation|installedapp|launch|"
        r"subapps|web_install|webshare|window_controls_overlay)/",
        r"/renderer/core/html/html_install_element\.cc$",
        r"/content/browser/installedapp/|/installedapp/installed_app_provider\.mojom",
        r"/v8/v8_(app_banner|before_install_prompt|html_install_element|launch_queue|"
        r"related_application|share_data|sub_apps|web_install|window_controls_overlay)",
        r"/core/script_tools/|/script_tools\.mojom|/(form|inspector_web)_mcp_|"
        r"/v8/v8_(model_context|web_mcp_|tool_|tools_changed_|registered_tool|execute_tool_)",
    ]
    if not dawn:
        forbidden += [r"/third_party/dawn/", r"/gpu/command_buffer/[^/]+/webgpu_",
                      r"/gpu/ipc/service/webgpu_", r"/modules/webgpu/", r"/platform/graphics/gpu/(webgpu_|dawn_)",
                      r"/webgl/.*_webgpu", r"/bindings/[^/]+/v8/v8_.*(gpu|wgsl)",
                      r"/v8_union_undefined_unsignedlonglongenforcerange\.cc$"]
    leaks = sorted(s for s in sources if any(re.search(p, s) for p in forbidden))
    if missing or leaks:
        raise SystemExit(f"Missing units {missing}\nUnwanted units {leaks}")
    print(f"PASS {target} compile graph ({len(sources)} unique C++/ObjC++ inputs, "
          f"{len(grouped)} in {len(groups)} binding groups, Dawn={dawn})")


def check_generated(out, dawn):
    # Inspect files both configurations actively generate. Missing bindings on
    # disk alone are inconclusive because incremental builds leave stale files.
    root = CHROMIUM / out / "gen"
    failures = []

    def check(path, common, optional=(), retired=()):
        data = (root / path).read_text()
        for name in (*common, *optional, *retired):
            expected = name in common or (name in optional and dawn)
            if (name in data) != expected:
                failures.append(f"{path}: {name} should be {'present' if expected else 'absent'}")

    check("gpu/ipc/common/gpu_channel.mojom.h",
          ["GLESCreationAttribs", "RasterCreationAttribs"], ["WebGPUCreationAttribs"])
    viz = "services/viz/privileged/mojom/gl/"
    check(viz + "gpu_host.mojom.h", ["DidUpdateGPUInfo"], ["GetIsolationKey"],
          ["CreateWebNNWeightsFile"])
    check(viz + "gpu_service.mojom.h", ["EstablishGpuChannel"], ["GetDawnInfo"],
          ["BindWebNNContextProvider", "GetVideoMemoryUsageStats"])
    check("media/mojo/mojom/media_types.mojom.h", ["PredictionFeatures", "PredictionTargets"],
          retired=["AudioPipelineInfo", "VideoPipelineInfo", "WatchTimeKey", "RendererType"])
    check("third_party/blink/public/mojom/background_sync/background_sync.mojom.h",
          ["OneShotBackgroundSyncService"], retired=["PeriodicBackgroundSyncService", "min_interval"])
    check("third_party/blink/public/mojom/service_worker/service_worker.mojom.h",
          ["DispatchSyncEvent"], retired=["DispatchPeriodicSyncEvent"])
    v8 = "third_party/blink/renderer/bindings/modules/v8/v8_"
    for prefix, two_d in [("", "CanvasRenderingContext2D"),
                          ("offscreen_", "OffscreenCanvasRenderingContext2D")]:
        check(v8 + f"union_{prefix}rendering_context.h",
              [two_d, "WebGLRenderingContext", "WebGL2RenderingContext", "ImageBitmapRenderingContext"],
              ["GPUCanvasContext"])
    # navigator.serviceWorker in dedicated workers was never on.
    for prefix, present, retired in [("", ['"serviceWorker"'], []),
                                     ("worker_", [], ['"serviceWorker"'])]:
        check(v8 + prefix + "navigator.cc", ['"locks"', '"storage"', *present], ['"gpu"'],
              ['"ml"', '"share"', '"xr"', '"presentation"', '"setAppBadge"', *retired])
    check(v8 + "service_worker_registration.cc", ['"showNotification"', '"sync"'],
          retired=['"backgroundFetch"', '"index"', '"paymentManager"', '"periodicSync"', '"pushManager"'])
    check(v8 + "window.cc", ['"documentPictureInPicture"'],
          retired=['"speechSynthesis"', '"launchQueue"', '"onbeforeinstallprompt"'])

    if failures:
        raise SystemExit("\n".join(failures))
    print(f"PASS generated V8, canvas unions, GPU and media IPC (Dawn={dawn})")


def decode_samples(root):
    # Proto DB uses shared_proto_db with a numeric client prefix by default.
    # VideoDecodeStats is its dedicated-store fallback. Restrict matches to
    # VIDEO_DECODE_STATS_DB (22), VP8PROFILE_ANY (11) and our fixture size.
    keys = set()
    for directory, prefix in (("shared_proto_db", b"22_"), ("VideoDecodeStats", b"")):
        pattern = re.compile(prefix + rb"11\|360x240\|[1-9]\d*")
        for path in root.rglob(directory + "/*"):
            if path.suffix in (".log", ".ldb") and path.is_file():
                keys.update(match.decode() for match in pattern.findall(path.read_bytes()))
    return sorted(keys)


def check_browser(binary, dawn, require_gl, software_gl, decode_history):
    sys.path.insert(0, str(ROOT / "tests"))
    from engine_harness import MAC, BrowserExited, launch, until

    result = queue.Queue()
    js = Path(__file__).with_suffix(".js").read_text()
    settings = json.dumps(dict(dawn=dawn, requireGL=require_gl or software_gl,
                               decodeHistory=decode_history))
    page = f'<!doctype html><body><script>const settings = {settings};</script><script defer src="/test.js"></script>'

    # Exercise the regular demuxer and media pipeline without external assets.
    sample = io.BytesIO()
    with wave.open(sample, "wb") as audio:
        audio.setparams((1, 2, 8000, 0, "NONE", ""))
        audio.writeframes(b"\x00" * 8000)

    fixture = CHROMIUM / "third_party/catapult/telemetry/telemetry/internal/testing/vid.mp4"
    avc = fixture.read_bytes() if decode_history else None
    # ffmpeg -f lavfi -i color=c=blue:s=360x240:r=30:d=7.5 -map_metadata -1 -an \
    #   -bitexact -c:v libvpx -threads 1 -g 60 -b:v 500k -pix_fmt yuv420p tests/vp8-30fps.webm
    vp8 = (ROOT / "tests/vp8-30fps.webm").read_bytes() if decode_history else None

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            resources = {
                "/": ("text/html", page.encode()),
                "/clip.wav": ("audio/wav", sample.getvalue()),
                "/test.js": ("text/javascript", js.encode()),
                "/sw.js": ("text/javascript", js.encode()),
            }
            if decode_history:
                resources["/clip.mp4"] = ("video/mp4", avc)
                resources["/clip.webm"] = ("video/webm", vp8)
            if self.path not in resources:
                self.send_error(404)
                return
            mime, body = resources[self.path]
            if self.path == "/clip.wav":
                # A media demuxer needs range support to seek through HTTP.
                total = len(body)
                span = re.fullmatch(r"bytes=(\d+)-(\d*)", self.headers.get("Range", ""))
                if span:
                    start = int(span[1])
                    end = min(int(span[2] or total - 1), total - 1)
                    if start > end:
                        self.send_error(416)
                        return
                    self.send_response(206)
                    self.send_header("Content-Range", f"bytes {start}-{end}/{total}")
                    body = body[start:end + 1]
                else:
                    self.send_response(200)
                self.send_header("Accept-Ranges", "bytes")
            else:
                self.send_response(200)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_POST(self):
            if self.path != "/result":
                self.send_error(404)
                return
            data = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            self.send_response(204)
            self.end_headers()
            result.put(data)

    with (tempfile.TemporaryDirectory(prefix="blink-test-", dir="/tmp" if MAC else None,
                                      ignore_cleanup_errors=MAC) as root,
          http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server):
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/"
        # A hardware decoder can still be selected on a machine running Xvfb.
        # SwiftShader cannot import its native buffers. Keep the software
        # fixture self-contained and leave normal driver selection unchanged.
        gl = ["--use-gl=angle", "--use-angle=swiftshader",
              "--disable-accelerated-video-decode"] if software_gl else []
        try:
            # Use the caller's X server on Linux. A hidden Mac window must
            # draw before the page starts its video and GPU frame checks.
            with launch(binary, fixture=root, url="about:blank", x11_display=os.getenv("DISPLAY"),
                        debugging=False, gpu=True, switches=gl) as browser:
                tab = browser.json("tabs")["active_tabid"]
                browser.ipc("tab-activity", tab, 300000)
                browser.ipc("open", tab, url)

                def read_report():
                    if (code := browser.process.poll()) is not None:
                        raise BrowserExited(code, "Blink checks")
                    try:
                        return result.get_nowait()
                    except queue.Empty:
                        return None

                report = until(read_report, f"Blink report from {url}", 65 if decode_history else 45)
                browser.ipc("tab-activity", tab, 0)
        finally:
            server.shutdown()
        if decode_history and report.get("ok"):
            report["decodeHistory"] = decode_samples(Path(root))
            if not any(key.endswith("|30") for key in report["decodeHistory"]):
                report["ok"] = False
                report["error"] = "No 30 fps VP8 playback sample persisted in the disposable profile"
    print(json.dumps(report, indent=2))
    if report.get("ok") is not True:
        raise SystemExit("Blink live capability check failed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--generated", action="store_true",
                        help="also inspect the generated bindings and IPC under --out")
    parser.add_argument("--browser", type=Path)
    parser.add_argument("--webgpu", action="store_true", default=sys.platform == "darwin")
    parser.add_argument("--require-gl", action="store_true")
    parser.add_argument("--decode-history", action="store_true",
                        help="verify sustained playback updates the disposable profile's decode history")
    parser.add_argument("--software-gl", action="store_true",
                        help="require WebGL with bundled SwiftShader and decode video in software")
    args = parser.parse_args()
    if not (args.out or args.browser):
        parser.error("specify --out and/or --browser")
    if args.decode_history and not args.browser:
        parser.error("--decode-history needs --browser")
    if args.generated and not args.out:
        parser.error("--generated needs --out")
    if args.out:
        check_graph(args.out, args.webgpu)
        if args.generated:
            check_generated(args.out, args.webgpu)
    if args.browser:
        check_browser(args.browser, args.webgpu, args.require_gl, args.software_gl, args.decode_history)
