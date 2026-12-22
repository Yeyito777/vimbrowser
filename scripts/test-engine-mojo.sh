#!/usr/bin/env bash
# Run against the local Chromium checkout, after bootstrapping its dependencies.
set -euo pipefail
cd "$(dirname "$0")/.."
build_dir=${CHROMIUM_BUILD_DIR:-Release_GN_x64}
if [[ "$(uname -s)" = Darwin ]]; then
  build_dir=${CHROMIUM_BUILD_DIR:-Release_GN_arm64}
fi
CHROMIUM_BUILD_DIR="$build_dir" CEF_TARGET=vimbrowser_mojo_check \
  GN_ARGUMENTS=--root-pattern=//:vimbrowser_mojo_check \
  ./scripts/build-chromium-cef.sh
python3 - "backend/chromium/out/$build_dir/vimbrowser_mojo_check" <<'PY'
import subprocess
import sys

subprocess.run([sys.argv[1]], timeout=30, check=True)
PY
