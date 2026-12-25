#!/usr/bin/env python3
"""VIMBROWSER_SANDBOX=1 on macOS: what the kernel lets each process do.

sandbox_check() puts a question to the policy that the kernel holds for a
process. The same questions about the same processes without the sandbox, and
about the browser, must be answered with yes, or a no would prove nothing.
"""
import argparse
import ctypes
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

import psutil

from engine_harness import MAC, launch, until

PATH, GLOBAL_NAME = 1, 2  # sandbox_filter_type
NO_REPORT = 0x40000000

PAGE = """<!doctype html><title>loading</title><canvas></canvas><script>
  localStorage.x = 1;
  const audio = new AudioContext(), silent = audio.createGain();
  silent.gain.value = 0;
  audio.createOscillator().connect(silent).connect(audio.destination);
  indexedDB.open('x').onsuccess = () => document.title = 'ready';
</script>"""

SERVICES = {"network.mojom.NetworkService", "storage.mojom.StorageService",
            "audio.mojom.AudioService"}


def kernel():
    check = ctypes.CDLL(None, use_errno=True).sandbox_check
    check.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int]  # and "..."
    check.restype = ctypes.c_int

    def denied(pid, operation=None, kind=0, value=None):
        more = () if value is None else (ctypes.c_char_p(os.fsencode(value)),)
        result = check(pid, operation and operation.encode(),
                       kind | (NO_REPORT if operation else 0), *more)
        assert result in (0, 1), (pid, operation, value, os.strerror(ctypes.get_errno()))
        return bool(result)
    return denied


def answers(denied, pid, secret):
    """{what the process has no business doing: whether it is refused}"""
    return {
        "any policy": denied(pid),
        "read the home directory": denied(pid, "file-read-data", PATH, Path.home()),
        "read a file": denied(pid, "file-read-data", PATH, secret),
        "write a file": denied(pid, "file-write-data", PATH, secret),
        # sandbox_check() refuses any path that does not exist, under every policy.
        "create a file": denied(pid, "file-write-create", PATH, secret),
        "run a program": denied(pid, "process-exec*", PATH, "/bin/sh"),
        "read the clipboard": denied(pid, "mach-lookup", GLOBAL_NAME, "com.apple.pasteboard.1"),
    }


def processes(b):
    roles = {p["id"]: p["type"] for p in b.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]}
    found = {}
    for child in psutil.Process(b.process.pid).children(recursive=True):
        try:
            args = child.cmdline()
        except psutil.Error:
            continue
        kind = next((a[7:] for a in args if a.startswith("--type=")), None)
        if kind:
            found.setdefault(roles.get(child.pid) or kind, []).append((child.pid, args))
    return found


def session(binary, scratch, sandbox):
    os.environ["VIMBROWSER_SANDBOX"] = "1" if sandbox else "0"
    denied = kernel()
    # A policy names real paths; /tmp is a link.
    secret = scratch.resolve() / "secret"
    secret.write_text("secret")
    page = scratch / "page.html"
    page.write_text(PAGE)
    with launch(binary, url=page.as_uri(), gpu=True,
                switches=("--disable-audio-output",
                          "--autoplay-policy=no-user-gesture-required")) as b:
        until(lambda: b.json("status").get("title") == "ready", "page")
        until(lambda: SERVICES | {"GPU", "renderer"} <= set(processes(b)), "all services")
        own = answers(denied, b.process.pid, secret)
        assert not any(own.values()), own
        for role, members in processes(b).items():
            for pid, args in members:
                result = answers(denied, pid, secret)
                print(f"{'sandboxed' if sandbox else 'plain'} {role}: "
                      f"{[what for what, no in result.items() if not no]} allowed", flush=True)
                assert ("--no-sandbox" in args) != sandbox, (role, args)
                assert any(a.startswith("--seatbelt-client=") for a in args) == sandbox, (role, args)
                assert set(result.values()) == {sandbox}, (role, result)
        if sandbox:
            # The network process does need its own files, and only it does.
            b.browser_cdp("Storage.setCookies", cookies=[
                {"name": "a", "value": "b", "url": "https://example.test/",
                 "expires": time.time() + 9999}])
            cookies = Path(b.profile).resolve() / "cef/Default/Cookies"
            until(cookies.exists, "the network process's database")
            for role, members in processes(b).items():
                for pid, _ in members:
                    refused = denied(pid, "file-write-data", PATH, cookies)
                    assert refused == (role != "network.mojom.NetworkService"), (role, refused)


def check_refusals(binary, scratch):
    """Asked for and not possible is an error, before a profile is touched."""
    def start(value, *args, program=binary, wrapper=()):
        profile = scratch / "unused"
        env = dict(os.environ, HOME=str(scratch), VIMBROWSER_PROFILE_DIR=str(profile),
                   VIMBROWSER_TEST_NO_ACTIVATE="1", VIMBROWSER_SANDBOX=value)
        result = subprocess.run([*wrapper, program, *args], env=env, capture_output=True,
                                text=True, timeout=20)
        assert result.returncode == 1 and not profile.exists(), result
        return result.stderr

    assert "must be 0 or 1" in start("yes")
    for switch in ("--no-sandbox", "-no-sandbox", "--disable-gpu-sandbox", "--single-process"):
        assert "contradicts" in start("1", switch), switch
    assert "another sandbox" in start(
        "1", wrapper=("/usr/bin/sandbox-exec", "-p", "(version 1)(allow default)"))

    # An app without the library that the helpers enter the sandbox with. macOS
    # kills an executable that is not in its own signed bundle, so clone it all.
    app = scratch / "bare.app"
    subprocess.run(["/bin/cp", "-Rc", binary.parents[2], app], check=True)
    name = "Chromium Embedded Framework"
    (app / f"Contents/Frameworks/{name}.framework/Libraries/libcef_sandbox.dylib").unlink()
    assert "libcef_sandbox.dylib" in start("1", program=app / "Contents/MacOS" / binary.name)
    shutil.rmtree(app)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    binary = parser.parse_args().binary.resolve(strict=True)
    if not MAC:
        raise SystemExit("this test needs macOS; see engine_sandbox_test.py")
    with tempfile.TemporaryDirectory(prefix="vb-sandbox-", dir="/tmp") as tmp:
        check_refusals(binary, Path(tmp))
        for sandbox in (False, True):
            session(binary, Path(tmp), sandbox)
    print("PASS sandbox: files, programs, clipboard, network storage, refusals")


if __name__ == "__main__":
    main()
