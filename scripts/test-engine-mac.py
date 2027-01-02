#!/usr/bin/env python3
"""Verify a staged arm64 build. Browser checks use hidden windows and temporary profiles."""

import argparse
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
from engine_harness import MAC, check_test_binary, release_binary


def run(*args):
    print("==", *args, flush=True)
    subprocess.run(args, check=True, cwd=ROOT)


def imports(binary):
    output = subprocess.check_output(["/usr/bin/otool", "-L", binary], text=True)
    return [s.strip().split(" (", 1)[0] for s in output.splitlines()[1:]]


def check_musescore(app):
    """The downloader's libraries must not load when the browser starts."""
    foreign = [lib for lib in imports(app / "Contents/MacOS/vimbrowser")
               if "libcurl" in lib or not lib.startswith(("/usr/lib/", "/System/Library/"))]
    if foreign:
        raise RuntimeError(f"The browser loads {foreign} at every start")
    library = app / "Contents/Frameworks/libvimbrowser-musescore.dylib"
    symbols = subprocess.check_output(["/usr/bin/nm", "-gUj", library], text=True).split()
    if "_VimbrowserDownloadMuseScorePdf" not in symbols:
        raise RuntimeError(f"Unexpected exports of the MuseScore library: {symbols}")
    if not any("librsvg" in lib for lib in imports(library)):
        raise RuntimeError("The MuseScore library doesn't use librsvg")
    print("PASS browser loads system libraries only; MuseScore library is separate")


def check_helpers(app, scratch):
    frameworks = app / "Contents/Frameworks"
    names = {"vimbrowser Helper" + (f" ({role})" if role else "")
             for role in ("", "GPU", "Plugin", "Renderer")}
    found = {p.stem for p in frameworks.glob("vimbrowser Helper*.app")}
    if found != names:
        raise RuntimeError(f"Missing or unexpected helpers: {found ^ names}")
    for name in sorted(names):
        bundle = frameworks / (name + ".app") / "Contents"
        with (bundle / "Info.plist").open("rb") as stream:
            info = plistlib.load(stream)
        for field in ("CFBundleExecutable", "CFBundleName", "CFBundleDisplayName"):
            if info[field] != name:
                raise RuntimeError(f"{name} has {field}={info[field]!r}")
        # otool can parse the parentheses in helper names as archive members.
        binary = scratch / "helper"
        shutil.copyfile(bundle / "MacOS" / name, binary)
        libraries = imports(binary)
        if not libraries or any("libcurl" in lib or not lib.startswith(
                ("/usr/lib/", "/System/Library/")) for lib in libraries):
            raise RuntimeError(f"Unexpected dependencies for {name}: {libraries}")
        print(f"PASS {name} ({binary.stat().st_size:,} bytes, {len(libraries)} system libraries)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, nargs="?", default=ROOT / "build-mac.noindex")
    parser.add_argument("--bundle-only", action="store_true", help="only inspect the signed package")
    parser.add_argument("--upgrade-from", type=Path, help="earlier staged Release directory")
    parser.add_argument("--cli", type=Path, help="vimbrowser-cli for the two focus checks")
    parser.add_argument("--crash", action="store_true", help="test disposable renderer crash recovery")
    parser.add_argument("--v8", action="store_true", help="test JS, Wasm, profiles and worker groups")
    parser.add_argument("--graphics", action="store_true",
                        help="test WebGPU and WebGL hardware paths and restart the test GPU process")
    args = parser.parse_args()
    if not MAC:
        parser.error("This check needs macOS")
    if args.bundle_only and (args.cli or args.upgrade_from or args.crash or args.v8 or args.graphics):
        parser.error("--bundle-only excludes runtime checks")
    build = args.build.resolve(strict=True)
    release = build / "Release"
    binary = check_test_binary(release_binary(release))
    if args.upgrade_from:
        previous = args.upgrade_from.resolve(strict=True)
        check_test_binary(release_binary(previous))
    if args.cli:
        cli = args.cli.resolve(strict=True)
    for key in ("VIMBROWSER_IPC", "VIMBROWSER_PROFILE_DIR", "VIMBROWSER_STATE_PATH"):
        os.environ.pop(key, None)
    os.environ.update(TMPDIR="/tmp", VIMBROWSER_TEST_NO_ACTIVATE="1")
    python = sys.executable
    with tempfile.TemporaryDirectory(prefix="vb-test-", dir="/tmp") as tmp:
        scratch = Path(tmp)
        check_musescore(binary.parents[2])
        # Use the installer's own signature and architecture checks against
        # a disposable destination, even if the installed browser is running.
        run(python, "scripts/install-mac-app-when-stopped.py", "--check",
            "--staged-app", binary.parents[2], "--destination", scratch / "vimbrowser.app",
            "--ipc-binary", release / "vimbrowser-ipc", "--ipc-destination", scratch / "ipc",
            "--screenshot-destination", scratch / "screenshot")
        check_helpers(binary.parents[2], scratch)
        frameworks = binary.parents[1] / "Frameworks"
        version = frameworks / "Chromium Embedded Framework.framework/Versions/A"
        contents = {p.name for p in version.iterdir()}
        expected = {"Chromium Embedded Framework", "Libraries", "Resources", "_CodeSignature"}
        if contents != expected:
            raise RuntimeError(f"Unexpected files in the framework: {contents ^ expected}")
        run(python, "scripts/check-cef-exports.py",
            frameworks / "Chromium Embedded Framework.framework/Chromium Embedded Framework",
            binary, *sorted(frameworks.glob("vimbrowser Helper*.app/Contents/MacOS/*")),
            "--loader", "backend/chromium/cef/libcef_dll/wrapper/libcef_dll_dylib.cc")
        if args.bundle_only:
            return
        run("ctest", "--test-dir", build, "--output-on-failure", "--no-tests=error")
        run(python, "tests/mac_install_test.py")
        run(python, "tests/engine_offscreen_test.py", binary)
        if args.graphics:
            run(python, "scripts/test-engine-blink.py", "--browser", binary, "--require-gl")
            run(python, "tests/engine_gl_test.py", binary, "--mode", "hardware")
        run(python, "tests/engine_lifecycle_test.py", binary)
        run(python, "tests/engine_pending_test.py", binary)
        run(python, "tests/engine_crash_test.py", binary)
        run(python, "tests/engine_sandbox_mac_test.py", binary)
        run(python, "tests/engine_command_test.py", binary)
        run(python, "tests/engine_late_keys_test.py", binary)
        run(python, "tests/engine_early_keys_test.py", binary)
        run(python, "tests/engine_eval_test.py", binary, "--limit")
        run(python, "tests/engine_fast_call_test.py", binary)
        run(python, "tests/engine_integer_sums_test.py", binary)
        run(python, "tests/engine_wasm_trap_test.py", binary)
        run(python, "tests/engine_wasm_jspi_test.py", binary)
        run(python, "tests/engine_wasm_cache_test.py", binary)
        run(python, "tests/engine_style_sharing_test.py", binary)
        run(python, "tests/engine_page_colors_test.py", binary)
        run(python, "tests/engine_columns_test.py", binary)
        run(python, "tests/engine_endless_layout_test.py", binary)
        run(python, "tests/engine_list_numbers_test.py", binary)
        run(python, "tests/engine_nested_css_test.py", binary)
        run(python, "tests/engine_tokenizer_test.py", binary)
        run(python, "tests/engine_filter_chain_test.py", binary)
        run(python, "tests/engine_teardown_test.py", binary)
        run(python, "tests/engine_paint_test.py", binary, "--gpu")
        run(python, "scripts/test-engine-pdf.py", build, "--viewer-only")
        run(python, "tests/engine_text_breaking_test.py", binary)
        run(python, "tests/engine_text_fragment_test.py", binary)
        run(python, "tests/engine_frames_test.py", binary, "--require-bfcache")
        run(python, "tests/engine_https_first_test.py", binary)
        run(python, "tests/engine_opaque_origin_test.py", binary)
        run(python, "tests/engine_navigate_abort_test.py", binary)
        run(python, "tests/engine_inline_container_test.py", binary)
        run(python, "tests/engine_box_moves_test.py", binary)
        run(python, "tests/engine_google_login_test.py", binary)
        run(python, "tests/engine_network_test.py", binary, "--wrap")
        run(python, "tests/engine_speculation_test.py", binary)
        run(python, "tests/engine_session_test.py", binary)
        if args.upgrade_from:
            run(python, "tests/engine_session_test.py", binary, "--upgrade-from", previous)
        platform = (python, "scripts/test-engine-platform.py", build)
        run(*platform, "--renderer", "--features", "plain")
        run(*platform, "--features", "params", *(["--crash"] if args.crash else []))
        if args.v8:
            run(python, "tests/engine_v8_test.py", binary)
        if args.cli:
            monitor = scratch / "monitor"
            run("swiftc", "tests/foreground_monitor.swift", "-o", monitor)
            for test in ("background_focus", "folder_open"):
                run(python, f"tests/{test}_e2e.py", "--binary", binary, "--cli", cli,
                    "--foreground-monitor", monitor)
    print("Engine checks passed.")


if __name__ == "__main__":
    main()
