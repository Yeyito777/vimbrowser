#!/usr/bin/env python3
"""Run the component update pipeline without a Chromium build.

Run scripts/test-update-pipeline.py. It needs a C++23 compiler ($CXX or g++).
The real pipeline.cc and cancellation.cc are compiled against the small base
stand-in in the .cc file, with recording download, xz and install steps. This
covers step order and fallback between pipelines. Downloading, hash checks and
CRX signature checks are not exercised here.
Also checks that the formats offered to the server are the ones handled.
"""

import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1] / 'backend/chromium'
UPDATE = ROOT / 'components/update_client'
# Compiled as they are. Every other project header is replaced by an empty
# file, because the .cc file declares what they would provide.
REAL = {f'components/update_client/{name}' for name in (
    'action_runner.h', 'cancellation.cc', 'cancellation.h', 'crx_cache.h',
    'op_download.h', 'op_install.h', 'op_xz.h', 'pipeline.cc', 'pipeline.h',
    'pipeline_util.h', 'protocol_parser.h', 'update_client_errors.h')}


def check_formats():
    handled = set(re.findall(r'operation\.type == "(\w+)"\) \{\s*\n\s*//',
                             (UPDATE / 'pipeline.cc').read_text()))
    offered = re.findall(r'"acceptformat", "([^"]+)"',
                         (UPDATE / 'protocol_serializer_json.cc').read_text())
    assert len(offered) == 2, offered
    compat, current = (set(value.split(',')) for value in offered)
    assert current == handled, (current, handled)
    assert compat < handled and 'crx3' in compat and 'download' in compat, compat
    print('PASS offered formats', ','.join(sorted(current)))


def main():
    check_formats()
    with tempfile.TemporaryDirectory() as tmp:
        for source in REAL:
            for name in re.findall(r'^#include "([^"]+)"',
                                   (ROOT / source).read_text(), re.M):
                if name not in REAL:
                    stub = Path(tmp) / 'stubs' / name
                    stub.parent.mkdir(parents=True, exist_ok=True)
                    stub.touch()
        binary = Path(tmp) / 'test'
        subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++23', '-O0',
                        '-I', Path(tmp) / 'stubs',
                        '-I', ROOT, Path(__file__).with_suffix('.cc'),
                        '-o', binary], check=True, timeout=300)
        subprocess.run([binary], check=True, timeout=20)


if __name__ == '__main__':
    main()
