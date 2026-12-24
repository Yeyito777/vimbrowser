#!/usr/bin/env bash
# Test an existing Linux x64 build on private X servers and disposable profiles.
# Run from the repository root. See docs/engine.md for the optional fixtures.
set -euo pipefail

cd "$(dirname "$0")/.."
build=${BUILD_DIR:-build-source}
backend=0
if [[ $# -gt 0 && $1 != --* ]]; then
  build=$1
  shift
fi
if [[ ${1:-} == --backend ]]; then
  backend=1
  shift
fi
if [[ $# -ne 0 || $(uname -s) != Linux ]]; then
  echo "Usage on Linux: $0 [build-directory] [--backend]" >&2
  exit 2
fi
build=$(realpath "$build")
release=$build/Release
binary=$release/vimbrowser
[[ -x $binary ]] || { echo "Missing $binary" >&2; exit 2; }
artifacts=$(mktemp -d)
cleanup() {
  if [[ $1 -eq 0 ]]; then
    rm -rf "$artifacts"
  else
    echo "Test output retained in $artifacts" >&2
  fi
}
trap 'cleanup $?' EXIT

run() {
  printf '== %s\n' "$*"
  local code
  if timeout --kill-after=10 600 "$@" >"$artifacts/last.log" 2>&1; then
    return 0
  else
    code=$?
    tail -n 45 "$artifacts/last.log" >&2
    return "$code"
  fi
}
private_display() {
  run xvfb-run -a -s "-screen 0 1600x1000x24 -nolisten tcp" "$@"
}
shell_test() {
  local name=$1
  shift
  run python3 "tests/engine_${name}_test.py" "$binary" "$@"
}

run ctest --test-dir "$build" --output-on-failure --no-tests=error
run python3 tests/runtime_sync_test.py
run python3 tests/backend_build_test.py
run python3 tests/mac_install_test.py
private_display bash -c 'SMOKE_DISPLAY=$DISPLAY exec scripts/smoke-test.sh "$@"' _ "$build" "$artifacts"
shell_test subprocess
shell_test command
shell_test frames --require-bfcache
shell_test registry --frames 256
shell_test registry --frames 100 --kind empty
shell_test registry --frames 60 --kind http
shell_test sidebar --samples 5
shell_test sidebar --samples 1 --scale 1.25
if [[ -n ${VIMBROWSER_CLI:-} ]]; then
  run python3 tests/upload_file_e2e.py --xvfb --binary "$binary" --cli "$VIMBROWSER_CLI"
  for case_name in pointer_input fedcm_chooser; do
    private_display env VIMBROWSER_E2E_NESTED_X11=1 python3 "tests/${case_name}_e2e.py" \
      --binary "$binary" --cli "$VIMBROWSER_CLI"
  done
else
  echo "Skipping upload, pointer and FedCM tests. Set VIMBROWSER_CLI to the vimbrowser-cli executable."
fi
shell_test loader --restart-network
shell_test network --wrap
shell_test storage_locks --require-bfcache
for name in session frame_rate popup popup_race audio lifecycle workload \
    style_sharing text_breaking media media_prompt rtc gl paint v8 resources permission dialog_keys download; do
  shell_test "$name"
done
if [[ -n ${VIMBROWSER_EXPOSURE_REFERENCE:-} ]]; then
  private_display python3 scripts/test-engine-exposure.py --software-gl \
    --control "$VIMBROWSER_EXPOSURE_REFERENCE" --browser "$binary"
fi
shell_test eval --limit
run python3 scripts/test-engine-pdf.py "$build"
run python3 scripts/test-engine-host.py "$build" --devtools-contexts
run python3 scripts/test-engine-platform.py "$build" --renderer --prediction --histograms --features forced --crash
private_display python3 scripts/test-engine-blink.py --browser "$binary" --software-gl --decode-history
private_display python3 scripts/test-engine-playback.py "$release"
if [[ -n ${VIMBROWSER_SYNC_REFERENCE:-} ]]; then
  shell_test session --upgrade-from "$VIMBROWSER_SYNC_REFERENCE"
  run python3 scripts/test-engine-host.py "$build" --upgrade-from "$VIMBROWSER_SYNC_REFERENCE"
  private_display python3 scripts/test-engine-sync.py "$VIMBROWSER_SYNC_REFERENCE" "$release"
fi
private_display python3 scripts/test-engine-core-shader.py "$release" --require-bfcache --pdf "$artifacts/smoke.pdf"
for mode in --dom --grid-names --shader-cycle; do
  private_display python3 scripts/test-engine-core.py "$release" "$mode"
done
for mode in "" --ignition --strings --jobs; do
  private_display python3 scripts/test-engine-v8.py "$build" --runs 1 --workers 32 ${mode:+"$mode"}
done
for tier in maglev turbofan; do
  private_display python3 scripts/test-engine-v8.py "$build" --runs 1 --codegen "$tier"
done

if (( backend )); then
  out=backend/chromium/out/${CHROMIUM_BUILD_DIR:-Release_GN_x64}
  run python3 tests/engine_link_test.py
  run python3 tests/locale_packs_test.py
  run python3 scripts/check-blink-bindings.py
  run python3 scripts/test-pdf-loader.py
  run python3 scripts/test-pdf-paint-aggregator.py
  run python3 scripts/test-update-pipeline.py
  run python3 scripts/test-engine-blink.py --out "$(realpath "$out")" --generated
  run python3 scripts/test-engine-containers.py "$out"
  run python3 scripts/test-engine-text-positions.py
  for mode in "" --roots --maglev-jobs --isolates; do
    run python3 scripts/test-engine-v8-snapshots.py "$out" ${mode:+"$mode"}
  done
  run python3 scripts/test-engine-host-fonts.py "$build"
  run python3 scripts/test-engine-platform.py "$build" --check-policy --diagnostics --stress-policy 2
  # Preserve the builder's exact compiler flags and restore the shipping graph.
  (
    export PATH="$PWD/backend/depot_tools:$PATH" DEPOT_TOOLS_UPDATE=0
    cd backend/chromium
    out=${out#backend/chromium/}
    run gn check "$out" --root-pattern=//:vimbrowser '//cef/*'
    trap 'gn gen "$out" --root-pattern=//:vimbrowser' EXIT
    run gn gen "$out" --root-pattern=//:vimbrowser --root-pattern=//:vimbrowser_checks
    run autoninja -C "$out" -j "${JOBS:-8}" vimbrowser_checks
    run "$out/vimbrowser_crl_storage_check"
    run "$out/vimbrowser_stack_check"
    run "$out/vimbrowser_mojo_check"
    run "$out/vimbrowser_prefs_check"
  )
fi
echo "Engine checks passed."
