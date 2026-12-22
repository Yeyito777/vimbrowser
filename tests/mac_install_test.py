#!/usr/bin/env python3
"""Exercise real app/client file operations with a private home and fake macOS tools."""
from contextlib import redirect_stderr, redirect_stdout
import io
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

INSTALL = Path(__file__).resolve().parents[1] / "scripts/install-mac-app-when-stopped.py"
EXECUTABLE = "Contents/MacOS/vimbrowser"


class InstallTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        # macOS exposes /var through /private/var. Match the installer's real paths.
        self.home = Path(tmp.name).resolve() / "private home"
        self.staged = self.home / "my build/vimbrowser.app"
        self.dest = self.home / "Applications/vimbrowser.app"
        self.cli = self.home / ".local/bin/vimbrowser-ipc"
        self.helper = self.cli.with_name("vimbrowser-ipc-screenshot")
        for path in (self.staged / EXECUTABLE, self.dest / EXECUTABLE,
                     self.cli, self.helper):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("new" if self.staged in path.parents else "old")
        for target in (self.cli, self.helper):
            (self.staged.parent / target.name).write_text("new-" + target.name)
        self.scans = ["", ""]
        self.arch = "arm64"
        self.tools = []

    def output(self, argv, **kwargs):
        if argv[0] == "/bin/ps":
            return self.scans.pop(0)
        self.assertEqual(argv[0], "/usr/bin/lipo")
        return self.arch

    def run_tool(self, argv, **kwargs):
        tool = Path(argv[0]).name
        self.tools.append(tool)
        if tool == "ditto":
            shutil.copytree(*argv[1:])
        elif tool == "codesign":
            self.assertIn("--strict", argv)
            self.assertEqual((Path(argv[-1]) / EXECUTABLE).read_text(), "new")
        else:
            self.assertEqual(tool, "lsregister")

    def install(self, *args):
        argv = [str(INSTALL), "--staged-app", str(self.staged),
                "--ipc-binary", str(self.staged.parent / self.cli.name), *args]
        with patch.dict(os.environ, HOME=str(self.home)), patch.object(sys, "argv", argv), \
                patch.object(subprocess, "check_output", self.output), \
                patch.object(subprocess, "run", self.run_tool), \
                redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            runpy.run_path(str(INSTALL), run_name="__main__")

    def unchanged(self):
        for path in (self.dest / EXECUTABLE, self.cli, self.helper):
            self.assertEqual(path.read_text(), "old")
        self.assertEqual((self.staged / EXECUTABLE).read_text(), "new")
        self.assertFalse(list(self.home.rglob(".vimbrowser-*")))

    def test_running_browser(self):
        self.scans = [f" 47 {self.dest / EXECUTABLE}\n"]
        with self.assertRaises(SystemExit) as error:
            self.install("--check")
        self.assertEqual(error.exception.code, 2)
        self.assertFalse(self.tools)
        self.unchanged()

    def test_helper_appears_during_copy(self):
        self.scans[1] = f" 51 {self.dest}/Contents/Frameworks/Helper App/Helper\n"
        with self.assertRaises(SystemExit) as error:
            self.install("--copy")
        self.assertEqual(error.exception.code, 2)
        self.assertEqual(self.tools, ["ditto", "codesign"])
        self.unchanged()

    def test_check_only(self):
        self.scans[0] = f" 24 {self.dest}.previous/{EXECUTABLE}\n"
        self.install("--check")
        self.assertEqual(self.tools, ["codesign"])
        self.unchanged()

    def test_invalid_bundle(self):
        self.arch = "x86_64"
        with self.assertRaises(SystemExit):
            self.install("--copy")
        self.unchanged()

    def test_failed_signature(self):
        def reject_signature(argv, **kwargs):
            if Path(argv[0]).name == "codesign":
                raise subprocess.CalledProcessError(1, argv)
            self.fail(f"unexpected installation step {argv}")

        self.run_tool = reject_signature
        with self.assertRaises(subprocess.CalledProcessError):
            self.install()
        self.unchanged()

    def test_missing_helper(self):
        (self.staged.parent / self.helper.name).unlink()
        with self.assertRaises(SystemExit):
            self.install()
        self.unchanged()

    def test_failed_app_move_restores_all_three(self):
        original = Path.rename

        def rename(source, target):
            if source == self.staged:
                raise OSError("cannot move staged bundle")
            return original(source, target)

        with patch.object(Path, "rename", rename), self.assertRaisesRegex(OSError, "cannot move"):
            self.install()
        self.unchanged()

    def test_replace_and_keep_build(self):
        self.install("--copy")
        self.assertEqual((self.staged / EXECUTABLE).read_text(), "new")
        self.assertEqual((self.dest / EXECUTABLE).read_text(), "new")
        for path in (self.cli, self.helper):
            self.assertEqual(path.read_text(), "new-" + path.name)
            self.assertTrue(os.access(path, os.X_OK))
        previous, = self.dest.parent.glob(".vimbrowser-rollback-*/vimbrowser.app")
        self.assertEqual((previous / EXECUTABLE).read_text(), "old")
        self.assertFalse(list(self.home.rglob(".vimbrowser-install-*")))

    def test_custom_destinations(self):
        dest = self.home / "custom folder/my browser.app"
        client = self.home / "bin/client"
        helper = self.home / "helpers/decoder"
        self.install("--copy", "--destination", str(dest),
                     "--ipc-destination", str(client), "--screenshot-destination", str(helper))
        self.assertEqual((dest / EXECUTABLE).read_text(), "new")
        self.assertEqual(client.read_text(), "new-" + self.cli.name)
        self.assertEqual(helper.read_text(), "new-" + self.helper.name)
        self.unchanged()

    def test_first_install_consumes_stage(self):
        shutil.rmtree(self.dest)
        self.cli.unlink()
        self.helper.unlink()
        self.install()
        self.assertFalse(self.staged.exists())
        self.assertEqual((self.dest / EXECUTABLE).read_text(), "new")
        self.assertFalse(list(self.home.rglob(".vimbrowser-*")))


if __name__ == "__main__":
    unittest.main()
