#!/usr/bin/env python3
"""Test the incremental Linux build and cache with a small CMake consumer."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class BackendBuildTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="vb build ")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.scripts = self.root / "scripts"
        self.scripts.mkdir()
        self.decoder = self.scripts / "vimbrowser-ipc"
        self.decoder.write_text("#!/bin/sh\necho first\n")
        self.decoder.chmod(0o755)
        for name in ("backend-cache.sh", "build-chromium-cef.sh", "backend-dev-build.sh",
                     "sync-chromium-cef-distrib.sh", "sync-chromium-runtime.sh",
                     "slim-cef-runtime.sh", "cef-runtime.cmake"):
            shutil.copy2(ROOT / "scripts" / name, self.scripts)
        # These would download a file.
        for name in ("fetch-builtins-profile.py", "fetch-pgo-profile.py"):
            (self.scripts / name).write_text("#!/bin/sh\nexit 0\n")
            (self.scripts / name).chmod(0o755)
        self.engine = self.root / "backend/chromium"
        self.header = self.engine / "cef/include/internal/vimbrowser_private_api.h"
        self.header.parent.mkdir(parents=True)
        self.header.write_text("#define REV 1\n")
        (self.engine / "BUILD.gn").touch()
        self.env = dict(os.environ, GN_DEFINES="", GN_ARGUMENTS="", CHROMIUM_BUILD_DIR="Test",
                        VIMBROWSER_BACKEND_CACHE=str(self.root / "cache"),
                        VIMBROWSER_BACKEND_CACHE_URL="", VIMBROWSER_LOW_MEMORY="0",
                        VIMBROWSER_KEEP_LOCALES="en-US,en-GB", VIMBROWSER_GN_ONLY="0",
                        VIMBROWSER_STRIP_RELEASE="1", VIMBROWSER_PRUNE_LOCALES="1")
        for key in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"):
            self.env.pop(key, None)

    def command(self, *args, **extra):
        proc = subprocess.run(args, cwd=self.root, env=dict(self.env, **extra),
                              text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.assertEqual(proc.returncode, 0, f"{args}\n{proc.stdout}")
        return proc.stdout

    def mock_toolchain(self):
        tools = self.root / "backend/depot_tools"
        tools.mkdir()
        for name in ("gn", "autoninja"):
            file = tools / name
            file.write_text("#!/bin/sh\nexit 0\n")
            file.chmod(0o755)

    def commit_engine(self):
        self.command("git", "init", "-q")
        self.command("git", "add", "backend/chromium")
        self.command("git", "-c", "user.name=test", "-c", "user.email=build@example.test",
                     "-c", "commit.gpgsign=false", "commit", "-qm", "test engine")

    def test_generated_flags_are_the_cache_key(self):
        self.commit_engine()
        cache = self.scripts / "backend-cache.sh"
        build = self.scripts / "build-chromium-cef.sh"
        original = self.command(cache, "key")
        (self.root / "shell.cc").touch()
        self.assertEqual(self.command(cache, "key", JOBS="2"), original)
        self.assertFalse((self.engine / "out").exists())
        self.mock_toolchain()
        for env in ({"GN_DEFINES": "v8_enable_temporal_support=true\nuse_dawn=true"},
                    {"VIMBROWSER_LOW_MEMORY": "1"}):
            self.assertNotEqual(self.command(cache, "key", **env), original)
            self.command(build, VIMBROWSER_GN_ONLY="1", **env)
            self.assertEqual(self.command(build, "--print-args", **env),
                             (self.engine / "out/Test/args.gn").read_text())
        self.assertNotEqual(self.command(cache, "key", VIMBROWSER_KEEP_LOCALES="de"), original)
        self.header.write_text("#define REV 2\n")
        self.assertNotEqual(self.command(cache, "key"), original)

    def test_linux_relocation_formats_do_not_share_artifacts(self):
        self.commit_engine()
        cache = self.scripts / "backend-cache.sh"
        build = self.scripts / "build-chromium-cef.sh"
        getconf = self.root / "getconf"
        getconf.write_text('#!/bin/sh\necho "$TEST_LIBC"\n')
        getconf.chmod(0o755)
        keys = {True: set(), False: set()}
        for libc, supported in (("glibc 2.35", False), ("", False),
                                ("glibc 2.36", True), ("glibc 2.43", True)):
            env = dict(PATH=f"{self.root}:{self.env['PATH']}", TEST_LIBC=libc)
            args = self.command(build, "--print-args", **env)
            self.assertIn(f"vimbrowser_linux_relr={str(supported).lower()}", args.splitlines())
            keys[supported].add(self.command(cache, "key", **env))
        self.assertEqual(len(keys[True]), 1)
        self.assertEqual(len(keys[False]), 1)
        self.assertNotEqual(keys[True], keys[False])

    def test_switching_to_older_cache_rebuilds_only_changed_inputs(self):
        self.commit_engine()
        cache = self.scripts / "backend-cache.sh"
        package = self.engine / "cef/binary_distrib/cef_binary_test_linux64_minimal"
        header = package / "include/revision.h"
        header.parent.mkdir(parents=True)
        stable = package / "include/stable.h"
        stable.write_text("#define EXTRA 0\n")
        header.write_text("#define REV 1\n")
        os.utime(header, (1, 1))
        self.command(cache, "save")
        header.write_text("#define REV 2\n")
        obsolete = package / "include/removed.h"
        obsolete.touch()
        (self.root / "main.c").write_text(
            '#include "revision.h"\n#include "stable.h"\n#include <stdio.h>\n'
            'int main(void) { printf("%d", REV + EXTRA); }\n')
        (self.root / "CMakeLists.txt").write_text(
            'cmake_minimum_required(VERSION 3.21)\nproject(cache LANGUAGES C)\n'
            'add_executable(reader main.c)\n'
            'target_include_directories(reader PRIVATE "${CEF_ROOT}/include")\n')
        self.command("cmake", "-B", "out", "-G", "Ninja", f"-DCEF_ROOT={package}")
        self.command("cmake", "--build", "out")
        exe = self.root / "out/reader"
        self.assertEqual(self.command(exe), "2")
        stable_time = stable.stat().st_mtime_ns
        self.command(cache, "restore")
        self.command("cmake", "--build", "out")
        self.assertEqual(self.command(exe), "1")
        self.assertFalse(obsolete.exists())
        self.assertEqual(stable.stat().st_mtime_ns, stable_time)
        first = exe.stat().st_mtime_ns
        other = package.with_name("cef_binary_z_linux64_minimal")
        other.mkdir()
        # Echo the recursive make invocation without launching a real build.
        result = self.command("make", "-s", "-f", ROOT / "Makefile", "fast", "MAKE=echo")
        self.assertEqual(result.strip(), f"build-shell CEF_ROOT={package}")
        self.assertTrue(other.exists())
        self.command("cmake", "--build", "out")
        self.assertEqual(exe.stat().st_mtime_ns, first)

    def test_truncated_cache_preserves_current_package(self):
        self.commit_engine()
        cache = self.scripts / "backend-cache.sh"
        package = self.engine / "cef/binary_distrib/cef_binary_test_linux64_minimal"
        package.mkdir(parents=True)
        payload = package / "resources.pak"
        payload.write_bytes(b"cached")
        self.command(cache, "save")
        payload.write_bytes(b"current")
        archive, = (self.root / "cache").glob("*.tar.*")
        with archive.open("r+b") as stream:
            stream.truncate(archive.stat().st_size - 2)
        proc = subprocess.run([cache, "restore"], cwd=self.root, env=self.env,
                              capture_output=True)
        self.assertNotEqual(proc.returncode, 0)
        self.assertEqual(payload.read_bytes(), b"current")
        self.assertEqual(list(package.parent.iterdir()), [package])

    def test_backend_then_shell_keeps_current_runtime(self):
        self.mock_toolchain()
        out = self.engine / "out/Test"
        out.mkdir(parents=True)
        dist = self.engine / "cef/binary_distrib/cef_binary_test_linux64_minimal"
        dist.mkdir(parents=True)
        build = self.root / "shell build"
        binary = build / "Release/vimbrowser"
        (self.root / "main.c").write_text(
            '#include "internal/vimbrowser_private_api.h"\n#include <stdio.h>\n'
            'int main(void) { printf("%d", REV); }\n')
        (self.root / "CMakeLists.txt").write_text('''
cmake_minimum_required(VERSION 3.21)
project(incremental LANGUAGES C)
set(CEF_ROOT "" CACHE PATH "package")
include(scripts/cef-runtime.cmake)
set(CEF_BINARY_DIR "${CEF_ROOT}/Release")
set(CEF_RESOURCE_DIR "${CEF_ROOT}/Resources")
set(CEF_BINARY_FILES v8_context_snapshot.bin)
set(CEF_RESOURCE_FILES resources.pak)
set(CEF_TARGET_OUT_DIR "${CMAKE_BINARY_DIR}/Release")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CEF_TARGET_OUT_DIR}")
add_executable(vimbrowser main.c)
add_executable(vimbrowser-helper helper.c)
add_dependencies(vimbrowser vimbrowser-helper)
target_include_directories(vimbrowser PRIVATE "${CEF_ROOT}/include")
vimbrowser_sync_runtime(vimbrowser)
vimbrowser_stage_ipc_decoder(vimbrowser)
''')
        (self.root / "helper.c").write_text("int main(void) { return 0; }\n")
        backend = [self.scripts / "backend-dev-build.sh", build, dist, "1"]
        for version in ("1", "2"):
            (out / "resources.pak").write_text(version)
            (out / "v8_context_snapshot.bin").write_text(version)
            self.command(*backend)
            if version == "1":
                first = binary.stat().st_mtime_ns
                decoder = binary.with_name("vimbrowser-ipc-screenshot")
                self.assertEqual(self.command(decoder).strip(), "first")
                decoder.unlink()
            self.command("cmake", "--build", build)
            self.assertEqual(self.command(decoder).strip(), "first")
            self.assertEqual(binary.stat().st_mtime_ns, first)
            for file in ("resources.pak", "v8_context_snapshot.bin"):
                self.assertEqual(binary.with_name(file).read_text(), version)
        self.decoder.write_text("#!/bin/sh\necho second\n")
        self.command(*backend)
        self.assertEqual(self.command(decoder).strip(), "second")
        self.assertEqual(binary.stat().st_mtime_ns, first)
        self.assertEqual((build / ".backend-dev-changed").read_text().strip(), "1")
        self.command(*backend)
        self.assertEqual((build / ".backend-dev-changed").read_text().strip(), "0")
        # A missing subprocess binary must be restored and counted as a
        # release change without forcing a relink of the browser itself.
        helper = binary.with_name("vimbrowser-helper")
        helper.unlink()
        self.command(*backend)
        self.command(helper)
        self.assertEqual(binary.stat().st_mtime_ns, first)
        self.assertEqual((build / ".backend-dev-changed").read_text().strip(), "1")
        self.header.write_text("#define REV 2\n")
        os.utime(self.header, (1, 1))
        self.command(*backend)
        self.assertEqual(self.command(binary), "2")

    def test_changed_api_needs_a_new_package(self):
        out = self.engine / "out/Test"
        dist = self.engine / "cef/binary_distrib/cef_binary_test_linux64_minimal"
        built = out / "gen/cef/include/cef_api_versions.h"
        packaged = dist / "include/cef_api_versions.h"
        for header in (built, packaged):
            header.parent.mkdir(parents=True)
            header.write_text("hash 1\n")
        resources = dist / "Resources/resources.pak"
        sync = self.scripts / "sync-chromium-cef-distrib.sh"
        (out / "resources.pak").write_text("1")
        self.command(sync, CEF_DIST_DIR=str(dist))
        self.assertEqual(resources.read_text(), "1")
        # The package still has the previous headers and wrapper: leave it alone.
        built.write_text("hash 2\n")
        (out / "resources.pak").write_text("2")
        proc = subprocess.run([sync], cwd=self.root, env=dict(self.env, CEF_DIST_DIR=str(dist)),
                              capture_output=True, text=True)
        self.assertEqual(proc.returncode, 1)
        self.assertIn("make source-distrib", proc.stderr)
        self.assertEqual(resources.read_text(), "1")
        packaged.write_text("hash 2\n")
        self.command(sync, CEF_DIST_DIR=str(dist))
        self.assertEqual(resources.read_text(), "2")


if __name__ == "__main__":
    unittest.main()
