#!/usr/bin/env python3
"""Check the process boundary and the inherited media policy on Linux."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import wave

import psutil

from engine_harness import launch, until


def check_launch_errors(binary, scratch):
    # Stage an incomplete release separately. Never move a running helper.
    browser = scratch / binary.name
    helper = scratch / "vimbrowser-helper"
    profile = scratch / "unused-profile"
    shutil.copy2(binary, browser)
    (scratch / "libcef.so").symlink_to(binary.with_name("libcef.so"))
    env = dict(os.environ, HOME=str(scratch), VIMBROWSER_PROFILE_DIR=str(profile),
               VIMBROWSER_DWM_SAVE_ARGV="off")
    env.pop("DISPLAY", None)

    def reject(*args):
        result = subprocess.run([browser, *args], cwd=scratch, env=env,
                                capture_output=True, timeout=5)
        assert result.returncode == 1 and b"vimbrowser-helper" in result.stderr, result
        assert not profile.exists(), "a failed child launch opened a profile"

    reject()
    helper.mkdir()
    reject()
    helper.rmdir()
    helper.write_bytes(b"")
    helper.chmod(0o600)
    reject()
    helper.unlink()
    helper.symlink_to(binary.with_name("vimbrowser-helper"))
    reject("--type=renderer")
    reject("-type=utility")


def check_children(browser, helper):
    # Zygote forks can inherit the command line. Use CDP to identify roles
    # and check the actual executable inode in this fixture's process tree.
    info = browser.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]
    roles = {p["id"]: p["type"] for p in info}
    seen = set()
    for child in psutil.Process(browser.process.pid).children(recursive=True):
        try:
            exe = Path(child.exe())
            role = roles.get(child.pid)
            if not role and "--type=zygote" in child.cmdline():
                role = "zygote"
        except psutil.NoSuchProcess:
            continue
        if role:
            assert exe.samefile(helper), (role, exe)
            seen.add(role)
    assert {"renderer", "GPU", "network.mojom.NetworkService", "zygote"} <= seen, seen


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    binary = parser.parse_args().binary.resolve(strict=True)
    helper = binary.with_name("vimbrowser-helper")
    deps = subprocess.check_output(["readelf", "-dW", helper], text=True)
    assert "[libcef.so]" in deps and "[libcurl" not in deps and "[librsvg" not in deps

    with tempfile.TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        check_launch_errors(binary, scratch)
        with wave.open(str(scratch / "silence.wav"), "wb") as wav:
            wav.setparams((1, 2, 8000, 0, "NONE", ""))
            wav.writeframes(bytes(4000))
        page = scratch / "autoplay.html"
        page.write_text("""<!doctype html><title>loading</title>
            <audio src="silence.wav"></audio>
            <script>document.querySelector('audio').play().then(
              () => document.title = 'played', e => document.title = e.name);
            </script>""")
        for flags, expected in [((), "NotAllowedError"),
                                (("--autoplay-policy=no-user-gesture-required",), "played")]:
            with launch(binary, url=page.as_uri(),
                        switches=("--alsa-output-device=null", *flags)) as browser:
                until(lambda: browser.json("status").get("title") == expected,
                      f"autoplay result {expected}")
                check_children(browser, helper)
                browser.close_window()
    print("Helper packaging, process identity and autoplay policy passed.")


if __name__ == "__main__":
    main()
