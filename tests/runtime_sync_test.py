#!/usr/bin/env python3
"""Runtime identity regression; no browser/display is launched."""
import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
SYNC = ROOT / 'scripts/sync-chromium-runtime.sh'


def build_id(path):
    output = subprocess.check_output(['readelf', '-n', str(path)], text=True)
    return next(line.split('Build ID:')[1].strip() for line in output.splitlines() if 'Build ID:' in line)


class RuntimeSyncTest(unittest.TestCase):
    def test_graphics_and_resources_refresh_without_relink(self):
        with tempfile.TemporaryDirectory(prefix='vb runtime ') as tmp:
            root = Path(tmp)
            out, dist, build = root/'out', root/'CEF package', root/'build'
            (out/'locales').mkdir(parents=True)
            env = dict(os.environ, VIMBROWSER_KEEP_LOCALES='en-US', VIMBROWSER_PRUNE_LOCALES='1')

            def run(*args):
                return subprocess.run(args, check=True, env=env, capture_output=True)

            def package(version):
                (root/'graphics.c').write_text(f'int graphics(void) {{return {version};}}\n')
                run('cc', '-shared', '-fPIC', '-Wl,--build-id', root/'graphics.c',
                    '-o', out/'libGLESv2.so')
                for name in ('resources.pak', 'v8_context_snapshot.bin', 'locales/en-US.pak',
                             'locales/de.pak'):
                    (out/name).write_text(str(version))
                run(SYNC, '--to-distrib', out, dist)

            # Build an actual consumer using the production CMake rule. The
            # runtime input is deliberately absent from the shell link line.
            (root/'main.c').write_text(r'''
#include <dlfcn.h>
#include <stdio.h>
int main(void) {
    void *handle = dlopen("./libGLESv2.so", RTLD_NOW);
    if (!handle) return 1;
    int (*graphics)(void) = dlsym(handle, "graphics");
    if (!graphics) return 2;
    printf("%d\n", graphics());
    return dlclose(handle);
}
''')
            (root/'CMakeLists.txt').write_text('''
cmake_minimum_required(VERSION 3.21)
project(runtime_check LANGUAGES C)
include("${SCRIPTS}/cef-runtime.cmake")
set(CEF_BINARY_DIR "${PACKAGE}/Release")
set(CEF_BINARY_FILES libGLESv2.so v8_context_snapshot.bin)
set(CEF_RESOURCE_DIR "${PACKAGE}/Resources")
set(CEF_RESOURCE_FILES resources.pak locales)
set(CEF_TARGET_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}")
add_executable(shell main.c)
target_link_libraries(shell PRIVATE dl)
vimbrowser_sync_runtime(shell)
''')
            command = ['cmake', '--build', build, '--target', 'shell']
            def verify(version):
                run(*command)
                self.assertEqual(subprocess.check_output([build/'shell'], cwd=build, text=True),
                                 f'{version}\n')
                for name in ('resources.pak', 'v8_context_snapshot.bin', 'locales/en-US.pak'):
                    self.assertEqual((build/name).read_text(), str(version))
                self.assertFalse((build/'locales/de.pak').exists())

            package(1)
            run('cmake', '-S', root, '-B', build, '-G', 'Ninja',
                f'-DSCRIPTS={ROOT}/scripts', f'-DPACKAGE={dist}')
            verify(1)
            executable = (build/'shell').stat()
            future = time.time() + 3600
            for file in (dist/'Release/libGLESv2.so', build/'libGLESv2.so', build/'resources.pak'):
                os.utime(file, (future, future))
            with (build/'resources.pak').open() as old_pack:
                package(2)
                verify(2)
                self.assertEqual(old_pack.read(), '1')
            library = build/'libGLESv2.so'
            inode = library.stat().st_ino
            verify(2)
            self.assertEqual(library.stat().st_ino, inode)
            self.assertEqual(executable.st_mtime_ns, (build/'shell').stat().st_mtime_ns)
            library.unlink()
            verify(2)
            (dist/'Resources/resources.pak').unlink()
            with self.assertRaises(subprocess.CalledProcessError):
                run(*command)

    def test_newer_mtime_cannot_hide_an_older_backend(self):
        with tempfile.TemporaryDirectory(prefix='vb-runtime-sync-') as tmp:
            root = Path(tmp)
            src, dst = root/'source', root/'runtime'
            src.mkdir()
            dst.mkdir()
            for directory, value in ((src, 2), (dst, 1)):
                source = directory/'fixture.c'
                source.write_text(f'int fixture_version(void) {{ return {value}; }}\n')
                subprocess.run(['cc', '-shared', '-fPIC', '-Wl,--build-id', str(source), '-o', str(directory/'libcef.so')], check=True)
            expected = build_id(src/'libcef.so')
            self.assertNotEqual(expected, build_id(dst/'libcef.so'))
            future = time.time()+3600
            os.utime(dst/'libcef.so', (future, future))
            old_inode = (dst/'libcef.so').stat().st_ino
            with (dst/'libcef.so').open('rb') as existing_mapping:
                old_payload = existing_mapping.read()
                subprocess.run([SYNC, src, dst], check=True, capture_output=True)
                self.assertEqual(expected, build_id(dst/'libcef.so'))
                self.assertNotEqual(old_inode, (dst/'libcef.so').stat().st_ino)
                existing_mapping.seek(0)
                self.assertEqual(old_payload, existing_mapping.read())
            # An identity match is a real no-op, independent of timestamps.
            inode = (dst/'libcef.so').stat().st_ino
            subprocess.run([SYNC, src, dst], check=True, capture_output=True)
            self.assertEqual(inode, (dst/'libcef.so').stat().st_ino)


if __name__ == '__main__':
    unittest.main()
