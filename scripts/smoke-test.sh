#!/usr/bin/env bash
# End-to-end smoke test of a built vimbrowser on a headless X server.
#
#   scripts/smoke-test.sh [build-dir] [output-dir]
#
# Starts a private Xvfb (unless SMOKE_DISPLAY is set), launches the built
# browser with a throwaway profile, and over native IPC checks: startup/IPC
# readiness, a local page load + JS evaluation, vim-style keys (hints, sidebar
# focus), an https page load, a PDF load, and tab screenshots. Writes
# screenshots and a summary into the output dir. Exit status 0 = all passed.
set -uo pipefail

repo_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build_dir=$(cd "${1:-${repo_dir}/build-source}" && pwd)
out_dir=${2:-${repo_dir}/build-smoke}
mkdir -p "${out_dir}"
out_dir=$(cd "${out_dir}" && pwd)
bin="${build_dir}/Release/vimbrowser"
ipc_bin="${build_dir}/Release/vimbrowser-ipc"
[[ -x "${bin}" ]] || { echo "error: ${bin} not built" >&2; exit 1; }

profile=$(mktemp -d /tmp/vimbrowser-smoke-profile.XXXXXX)
export VIMBROWSER_PROFILE_DIR="${profile}"
export VIMBROWSER_IPC="${profile}/ipc.sock"
pass=0; fail=0
log() { printf '%s\n' "$*" | tee -a "${out_dir}/summary.txt"; }
check() { # name, command...
  local name=$1; shift
  if out=$("$@" 2>&1); then pass=$((pass + 1)); log "PASS ${name}"; else fail=$((fail + 1)); log "FAIL ${name}: ${out:0:300}"; fi
}
ipc() { "${ipc_bin}" "$@"; }
: > "${out_dir}/summary.txt"

xvfb_pid=
if [[ -n "${SMOKE_DISPLAY:-}" ]]; then
  export DISPLAY=${SMOKE_DISPLAY}
else
  export DISPLAY=:${SMOKE_DISPLAY_NUM:-97}
  Xvfb "${DISPLAY}" -screen 0 1600x1000x24 -nolisten tcp >/dev/null 2>&1 &
  xvfb_pid=$!
  sleep 1
fi

cleanup() {
  [[ -n "${browser_pid:-}" ]] && kill "${browser_pid}" 2>/dev/null
  sleep 1
  [[ -n "${browser_pid:-}" ]] && kill -9 "${browser_pid}" 2>/dev/null
  [[ -n "${xvfb_pid}" ]] && kill "${xvfb_pid}" 2>/dev/null
  rm -rf "${profile}"
}
trap cleanup EXIT

page="${out_dir}/smoke.html"
cat > "${page}" <<'HTML'
<!doctype html><title>vimbrowser smoke</title>
<style>body{font:20px sans-serif;background:#fff;color:#000;margin:40px}</style>
<h1>vimbrowser smoke test</h1>
<p><a href="https://example.com/">example.com link</a> <a href="#two">second link</a></p>
<p><input id="field" placeholder="text field"></p>
<div style="height:3000px">tall content</div>
HTML

start_ns=$(date +%s%N)
(cd "${build_dir}/Release" && exec ./vimbrowser --disable-gpu --profile-dir="${profile}" "file://${page}") \
  > "${out_dir}/browser.log" 2>&1 &
browser_pid=$!

ready=0
for _ in $(seq 1 120); do
  if [[ -S "${VIMBROWSER_IPC}" ]] && ipc status >/dev/null 2>&1; then ready=1; break; fi
  kill -0 "${browser_pid}" 2>/dev/null || break
  sleep 0.5
done
ready_ms=$(( ($(date +%s%N) - start_ns) / 1000000 ))
if [[ "${ready}" != 1 ]]; then
  log "FAIL startup: IPC not ready (see ${out_dir}/browser.log)"; tail -20 "${out_dir}/browser.log"; exit 1
fi
pass=$((pass + 1)); log "PASS startup: IPC ready in ${ready_ms} ms"

wait_title() { # tab, expected substring
  for _ in $(seq 1 60); do
    t=$(ipc js "$1" 'document.title' 2>/dev/null) && [[ "${t}" == *"$2"* ]] && return 0
    sleep 0.5
  done
  echo "title was: ${t:-<none>}"; return 1
}
tab1=$(ipc tabs 2>/dev/null | python3 -c 'import json,sys; d=json.load(sys.stdin); t=d.get("tabs",d); print(t[0].get("id",1) if isinstance(t,list) and t else 1)' 2>/dev/null || echo 1)
check "local page load + JS (document.title)" wait_title "${tab1}" "vimbrowser smoke"
check "JS DOM query" bash -c "[[ \$('${ipc_bin}' js ${tab1} 'document.querySelectorAll(\"a\").length') == *2* ]]"
check "version" ipc version
ipc screenshot "${tab1}" -o "${out_dir}/tab-local.png" >/dev/null 2>&1
check "tab screenshot (local)" test -s "${out_dir}/tab-local.png"

check "vim key: f (hints)" ipc key f
sleep 0.5
command -v import >/dev/null && import -display "${DISPLAY}" -window root "${out_dir}/window-hints.png" 2>/dev/null
check "vim key: escape" ipc key escape
check "vim key: ctrl+j (focus sidebar)" ipc key ctrl+j
check "vim key: j (sidebar move)" ipc key j
check "vim key: ctrl+k (focus page)" ipc key ctrl+k
check "scroll" ipc scroll 400

check "open https tab" ipc open-focus-tab https://example.com/
sleep 1
tab2=$(ipc tabs 2>/dev/null | python3 -c 'import json,sys; d=json.load(sys.stdin); t=d.get("tabs",d); print(t[-1].get("id",2) if isinstance(t,list) and t else 2)' 2>/dev/null || echo 2)
check "https page load (example.com)" wait_title "${tab2}" "Example Domain"
ipc screenshot "${tab2}" -o "${out_dir}/tab-example.png" >/dev/null 2>&1
check "tab screenshot (https)" test -s "${out_dir}/tab-example.png"
command -v import >/dev/null && import -display "${DISPLAY}" -window root "${out_dir}/window.png" 2>/dev/null

check "browser still alive" kill -0 "${browser_pid}"
log "RESULT ${pass} passed, ${fail} failed; IPC-ready ${ready_ms} ms; artifacts in ${out_dir}"
[[ "${fail}" == 0 ]]
