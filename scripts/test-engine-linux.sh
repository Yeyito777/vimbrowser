#!/usr/bin/env bash
# Test an existing Linux x64 build on private X servers and disposable profiles.
# Run from the repository root. See docs/engine.md for the optional fixtures.
# VIMBROWSER_TEST_KEEP_GOING=1 runs every check and lists the failures at the end.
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
test_jobs=${VIMBROWSER_TEST_JOBS:-1}
if [[ ! $test_jobs =~ ^[1-9][0-9]*$ ]]; then
  echo "VIMBROWSER_TEST_JOBS must be a positive integer" >&2
  exit 2
fi
parallel=0
running=0
artifacts=$(mktemp -d)
cleanup() {
  # On failure, let the other tests close their own profiles and displays.
  wait || true
  if [[ $1 -eq 0 ]]; then
    rm -rf "$artifacts"
  else
    echo "Test output retained in $artifacts" >&2
  fi
}
trap 'cleanup $?' EXIT

check() {
  local code log="$artifacts/check-$BASHPID.log"
  if timeout --kill-after=10 600 "$@" >"$log" 2>&1; then
    return 0
  else
    code=$?
    printf 'Failed (%s): %s\n' "$code" "$*" >&2
    tail -n 45 "$log" >&2
    if [[ -n ${VIMBROWSER_TEST_KEEP_GOING:-} ]]; then
      printf '%s\n' "$*" >>"$artifacts/failed"
      return 0
    fi
    return "$code"
  fi
}
run() {
  if (( !parallel || test_jobs == 1 )); then
    printf '== %s\n' "$*"
    check "$@"
    return
  fi
  # Only checks run in the background. Reuse the first available slot
  # and propagate every exit status, including the last batch below.
  if (( running == test_jobs )); then
    wait -n
  else
    running=$((running + 1))
  fi
  printf '== %s\n' "$*"
  check "$@" &
}
finish_checks() {
  while (( running )); do
    wait -n
    running=$((running - 1))
  done
  parallel=0
}
private_display() {
  run scripts/private-display.sh "$@"
}
shell_test() {
  local name=$1
  shift
  run python3 "tests/engine_${name}_test.py" "$binary" "$@"
}

run ctest --test-dir "$build" --output-on-failure --no-tests=error
run python3 tests/runtime_sync_test.py
run python3 tests/backend_build_test.py
run python3 tests/measure_pages_test.py
run python3 tests/mac_install_test.py
private_display bash -c 'SMOKE_DISPLAY=$DISPLAY exec scripts/smoke-test.sh "$@"' _ "$build" "$artifacts"
# The smoke test supplies smoke.pdf. Each following browser gets a private
# display and profile, and each standalone compiler test has its own output.
parallel=1
if (( backend )); then
  # Building the private policy shell is one of the longest checks.
  run python3 scripts/test-engine-platform.py "$build" --check-policy --diagnostics --stress-policy 2
fi
shell_test subprocess
shell_test sandbox
shell_test command
shell_test late_keys
shell_test early_keys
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
shell_test speculation
shell_test storage_locks --require-bfcache
shell_tests=(
  fast_call
  integer_sums
  wasm_trap
  wasm_jspi
  wasm_cache
  session
  frame_rate
  popup
  popup_race
  datalist
  audio
  lifecycle
  pending
  workload
  style_sharing
  page_colors
  color_scheme
  columns
  endless_layout
  inline_container
  box_moves
  list_numbers
  nested_css
  tokenizer
  xpath
  svg_image
  filter_chain
  mutation
  teardown
  text_breaking
  text_fragment
  media
  media_prompt
  rtc
  gl
  paint
  v8
  resources
  permission
  https_first
  opaque_origin
  navigate_abort
  google_login
  dialog_keys
  crash
  dialog_close
  download
  pdf_load
  form_reload
  menu
  tracing
  tab_switch
  gpu_handles
  pointer_lock
  screen_share
)
for name in "${shell_tests[@]}"; do
  shell_test "$name"
done
if [[ -n ${VIMBROWSER_EXPOSURE_REFERENCE:-} ]]; then
  private_display python3 scripts/test-engine-exposure.py --software-gl \
    --control "$VIMBROWSER_EXPOSURE_REFERENCE" --browser "$binary"
fi
shell_test eval --limit
run python3 scripts/test-engine-pdf.py "$build"
run python3 scripts/test-engine-host.py "$build" --devtools-contexts
run python3 scripts/test-engine-platform.py "$build" --renderer --prediction --features params --crash
private_display python3 scripts/test-engine-blink.py --browser "$binary" --software-gl --decode-history
private_display python3 scripts/test-engine-playback.py "$release"
private_display python3 scripts/test-engine-reports.py "$binary"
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
  run python3 scripts/check-mojo-endpoints.py --self-test
  run python3 scripts/check-mojo-endpoints.py --known scripts/mojo-endpoints-known.txt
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
  finish_checks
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
    run "$out/vimbrowser_hid_check"
    run "$out/vimbrowser_mojo_check"
    run "$out/vimbrowser_prefs_check"
    run python3 ../../tests/trace_json_test.py "$binary" "$out/vimbrowser_trace_json_check"
  )
else
  finish_checks
fi
if [[ -e $artifacts/failed ]]; then
  echo "Failed checks:" >&2
  cat "$artifacts/failed" >&2
  exit 1
fi
echo "Engine checks passed."
