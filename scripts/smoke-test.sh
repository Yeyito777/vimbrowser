#!/usr/bin/env bash
# End-to-end smoke test of a built vimbrowser on a headless X server.
#
#   scripts/smoke-test.sh [build-dir] [output-dir]
#
# Starts a private Xvfb (unless SMOKE_DISPLAY is set), launches the built
# browser with a throwaway profile, and over native IPC checks: startup/IPC
# readiness, a local page load + JS evaluation, vim-style keys (hints, sidebar
# focus), a form (typing, JS form APIs, submit), an https page load, the
# built-in PDF viewer, and tab screenshots. Writes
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
# Downloads land in a throwaway XDG download dir inside the profile.
downloads_dir="${profile}/downloads"
mkdir -p "${downloads_dir}" "${profile}/xdg-config"
printf 'XDG_DOWNLOAD_DIR="%s"\n' "${downloads_dir}" > "${profile}/xdg-config/user-dirs.dirs"
export XDG_CONFIG_HOME="${profile}/xdg-config"
export VIMBROWSER_IPC="${profile}/ipc.sock"
pass=0; fail=0
log() { printf '%s\n' "$*" | tee -a "${out_dir}/summary.txt"; }
check() { # name, command...
  local name=$1; shift
  if out=$("$@" 2>&1); then pass=$((pass + 1)); log "PASS ${name}"; else fail=$((fail + 1)); log "FAIL ${name}: ${out:0:300}"; fi
}
# Every IPC call is time-limited so a hung page cannot block the run.
ipc() { timeout -k 5 "${SMOKE_IPC_TIMEOUT:-20}" "${ipc_bin}" "$@"; }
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
  # The browser runs in its own process group (setsid below): stop it and all
  # of its renderer/GPU/utility children, even if a page hangs.
  if [[ -n "${browser_pid:-}" ]]; then
    kill -TERM -- "-${browser_pid}" 2>/dev/null
    sleep 1
    kill -KILL -- "-${browser_pid}" 2>/dev/null
  fi
  [[ -n "${xvfb_pid}" ]] && kill "${xvfb_pid}" 2>/dev/null
  [[ -n "${http_pid:-}" ]] && kill "${http_pid}" 2>/dev/null
  rm -rf "${profile}"
}
trap cleanup EXIT
# Make an outer `timeout` (TERM) or Ctrl-C run the cleanup too.
trap 'exit 124' TERM INT

page="${out_dir}/smoke.html"
cat > "${page}" <<'HTML'
<!doctype html><title>vimbrowser smoke</title>
<style>body{font:20px sans-serif;background:#fff;color:#000;margin:40px}</style>
<h1>vimbrowser smoke test</h1>
<p><a href="https://example.com/">example.com link</a> <a href="#two">second link</a></p>
<p><input id="field" placeholder="text field"></p>
<p><input id="upload" type="file"></p>
<form id="login" action="smoke-form-done.html" method="get">
<p><input id="user" name="user" autocomplete="username" required>
<input id="pass" name="pass" type="password" autocomplete="current-password" required>
<button>Sign in</button></p>
</form>
<div style="height:3000px">tall content</div>
HTML
cat > "${out_dir}/smoke-form-done.html" <<'HTML'
<!doctype html><title>vimbrowser form done</title><p>submitted</p>
HTML

start_ns=$(date +%s%N)
(cd "${build_dir}/Release" && exec setsid ./vimbrowser --disable-gpu --profile-dir="${profile}" "file://${page}") \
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
    t=$(timeout 5 "${ipc_bin}" js "$1" 'document.title' 2>/dev/null) && [[ "${t}" == *"$2"* ]] && return 0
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
# File chooser: native-activate the <input type=file> (Chrome's
# FileSelectHelper -> CEF file dialog manager, the path Aurelio's file-chooser
# patches change) and supply a file to the chooser it opens.
upload_file="${out_dir}/smoke-upload.txt"
echo "vimbrowser smoke upload" > "${upload_file}"
file_chooser() {
  local payload
  payload=$(printf '{"version":1,"target":{"kind":"activate","value":"#upload"},"paths":["%s"]}' \
    "${upload_file}" | base64 -w0)
  ipc upload-file "${tab1}" "${payload}" >/dev/null || { echo "upload-file failed"; return 1; }
  for _ in $(seq 1 20); do
    r=$(ipc js "${tab1}" 'document.getElementById("upload").files.length' 2>/dev/null)
    [[ "${r}" == *'"result":1'* ]] && return 0
    sleep 0.5
  done
  echo "files on input: ${r:-<none>}"; return 1
}
check "file chooser (native activate + supply)" file_chooser
check "scroll" ipc scroll 400

top_level_windows() { # pid
  xdotool search --onlyvisible --pid "$1" 2>/dev/null | wc -l
}
# Forms (autofill, the password manager and payments are removed): trusted
# clicks and typing into a text and a password field, the JS form APIs, and a
# GET submission by Enter that navigates without opening any extra window
# (no save-password bubble).
b64() { printf '%s' "$1" | base64 -w0; }
json_get() { python3 -c 'import json,sys; print(json.load(sys.stdin)[sys.argv[1]])' "$1"; }
form_main_frame() {
  local f
  for _ in $(seq 1 20); do
    f=$(ipc frame-tree "${tab1}" 2>/dev/null | json_get main_frame_id 2>/dev/null)
    [[ -n "${f}" ]] && { echo "${f}"; return 0; }
    sleep 0.25
  done
  return 1
}
form_point() { # element id -> "x y", its centre once scrolled into view and still
  # (re-scrolled each try: the smooth scroll of an earlier check may still run)
  local p= q=
  for _ in $(seq 1 40); do
    q=$(ipc js-base64 "${tab1}" "$(b64 "(()=>{const e=document.getElementById('$1');
      let r=e.getBoundingClientRect();
      if (r.top < 0 || r.bottom > innerHeight) {
        e.scrollIntoView({block:'center',behavior:'instant'}); r=e.getBoundingClientRect(); }
      return Math.round(r.x+r.width/2)+' '+Math.round(r.y+r.height/2);})()")" | json_get result 2>/dev/null)
    [[ -n "${q}" && "${q}" == "${p}" && "${q}" != *-* ]] && { echo "${q}"; return 0; }
    p=${q}
    sleep 0.25
  done
  echo "#$1 did not settle in view: ${q:-<none>}" >&2; return 1
}
form_ipc() { # command tab json -> runs it, fails unless the reply is ok
  local r; r=$(ipc "$1" "${tab1}" "$(b64 "$2")" 2>&1)
  [[ "${r}" == *'"ok":true'* ]] || { echo "$1 refused ($2): ${r:0:200}" >&2; return 1; }
  printf '%s\n' "${r}"
}
form_handle() { # x y -> input-region handle on the main frame
  local main_frame; main_frame=$(form_main_frame) || { echo "no main frame id" >&2; return 1; }
  form_ipc input-region "{\"version\":1,\"frame_id\":\"${main_frame}\",\"x\":$1,\"y\":$2}" | json_get handle
}
form_click() { # x y
  local h; h=$(form_handle "$1" "$2") || return 1
  form_ipc pointer-gesture "{\"version\":1,\"handle\":\"${h}\",\"bound\":\"element\",\"steps\":[{\"type\":\"down\",\"x\":$1,\"y\":$2},{\"type\":\"up\",\"x\":$1,\"y\":$2}]}" >/dev/null
}
form_keys() { # x y json-fragment ("text":"..." or "key":"...")
  local h; h=$(form_handle "$1" "$2") || return 1
  form_ipc key-input "{\"version\":1,\"handle\":\"${h}\",$3}" >/dev/null
}
form_type() { # element id, text
  local xy x y r
  xy=$(form_point "$1") || return 1; read -r x y <<< "${xy}"
  form_click "${x}" "${y}" || return 1
  for _ in $(seq 1 20); do
    r=$(ipc js "${tab1}" "document.activeElement.id" 2>/dev/null)
    [[ "${r}" == *"\"result\":\"$1\""* ]] && break
    sleep 0.25
  done
  [[ "${r}" == *"\"result\":\"$1\""* ]] || { echo "click did not focus #$1: ${r:-<none>}"; return 1; }
  form_keys "${x}" "${y}" "\"text\":\"$2\"" || return 1
  for _ in $(seq 1 20); do
    r=$(ipc js "${tab1}" "document.getElementById('$1').value" 2>/dev/null)
    [[ "${r}" == *"\"result\":\"$2\""* ]] && return 0
    sleep 0.25
  done
  echo "#$1 value: ${r:-<none>}"; return 1
}
check "form: type into text field" form_type user vbuser
check "form: type into password field" form_type pass vbpass
form_apis() {
  local r
  r=$(ipc js-base64 "${tab1}" "$(b64 "(()=>{const f=document.forms.login, u=f.elements.user;
    const d=new FormData(f); u.setSelectionRange(1,3);
    return f.checkValidity() && d.get('user')==='vbuser' && d.get('pass')==='vbpass' &&
      u.autocomplete==='username' && f.elements.pass.autocomplete==='current-password' &&
      typeof f.requestSubmit==='function' && u.selectionStart===1 && u.selectionEnd===3 &&
      document.activeElement===f.elements.pass;})()")")
  [[ "${r}" == *'"result":true'* ]] || { echo "${r:-<none>}"; return 1; }
}
check "form: JS form APIs (FormData, validity, selection)" form_apis
form_submit() {
  local xy x y r
  xy=$(form_point pass) || return 1; read -r x y <<< "${xy}"
  form_keys "${x}" "${y}" '"key":"Enter"' || return 1
  wait_title "${tab1}" "vimbrowser form done" || return 1
  r=$(ipc js "${tab1}" 'location.search' 2>/dev/null)
  [[ "${r}" == *'user=vbuser&pass=vbpass'* ]] || { echo "query: ${r:-<none>}"; return 1; }
  sleep 1
  [[ "$(top_level_windows "${browser_pid}")" == 1 ]] || { echo "extra top-level window after submit"; return 1; }
}
check "form: Enter submits (GET navigation, no extra window)" form_submit
# A page-initiated download (blob URL + <a download>) is saved to the
# download dir without a prompt, and the browser stays up.
page_download() {
  local clicked
  clicked=$(ipc js "${tab1}" "(()=>{const a=document.createElement('a');
    a.href=URL.createObjectURL(new Blob(['vimbrowser smoke download'],{type:'text/plain'}));
    a.download='vb-smoke-download.txt';document.body.appendChild(a);a.click();return 'clicked';})()" \
    2>&1) || { echo "js click failed"; return 1; }
  [[ "$clicked" == *'"result":"clicked"'* ]] || {
    echo "multiline click script failed: $clicked"; return 1;
  }
  for _ in $(seq 1 40); do
    if [[ -f "${downloads_dir}/vb-smoke-download.txt" ]] &&
       grep -q 'vimbrowser smoke download' "${downloads_dir}/vb-smoke-download.txt"; then
      kill -0 "${browser_pid}" 2>/dev/null || { echo "browser exited"; return 1; }
      return 0
    fi
    sleep 0.5
  done
  echo "not saved; downloads dir: $(ls -A "${downloads_dir}" | tr '\n' ' ')"; return 1
}
check "download: page-initiated file saved" page_download

check "open https tab" ipc open-focus-tab https://example.com/
sleep 1
tab2=$(ipc tabs 2>/dev/null | python3 -c 'import json,sys; d=json.load(sys.stdin); t=d.get("tabs",d); print(t[-1].get("id",2) if isinstance(t,list) and t else 2)' 2>/dev/null || echo 2)
check "https page load (example.com)" wait_title "${tab2}" "Example Domain"
# The Privacy Sandbox web APIs are removed: pages must feature-detect them as
# absent (in a secure context, where they would otherwise be exposed).
privacy_sandbox_absent() {
  local r
  r=$(ipc js-base64 "${tab2}" "$(b64 "(()=>{const n=navigator,d=document,w=window;
    const present=[['joinAdInterestGroup',n],['runAdAuction',n],['createAuctionNonce',n],
      ['sharedStorage',w],['fence',w],['HTMLFencedFrameElement',w],['FencedFrameConfig',w],
      ['browsingTopics',d],
      ['hasPrivateToken',d],['attributionSrc',HTMLAnchorElement.prototype]]
      .filter(([k,o])=>k in o).map(([k])=>k);
    if (!(d.createElement('fencedframe') instanceof HTMLUnknownElement)) present.push('fencedframe');
    return isSecureContext ? (present.length ? 'present:'+present.join(',') : 'absent')
                           : 'insecure';})()")")
  [[ "${r}" == *'"result":"absent"'* ]] || { echo "${r:-<none>}"; return 1; }
}
check "privacy sandbox web APIs absent" privacy_sandbox_absent
# The built-in AI and translation web APIs are removed: pages must
# feature-detect them as absent.
builtin_ai_absent() {
  local r
  r=$(ipc js-base64 "${tab2}" "$(b64 "(()=>{const present=['LanguageModel','Summarizer',
      'Writer','Rewriter','Proofreader','Translator','LanguageDetector','ai']
      .filter((k)=>k in self);
    return present.length ? 'present:'+present.join(',') : 'absent';})()")")
  [[ "${r}" == *'"result":"absent"'* ]] || { echo "${r:-<none>}"; return 1; }
}
check "built-in AI web APIs absent" builtin_ai_absent
# FedCM stays: the IdentityCredential interface and credentials.get are exposed.
fedcm_present() {
  local r
  r=$(ipc js-base64 "${tab2}" "$(b64 "(()=>{if (!isSecureContext) return 'insecure';
    const ok='IdentityCredential' in self && !!navigator.credentials &&
      typeof navigator.credentials.get === 'function';
    return ok ? 'present' : 'missing';})()")")
  [[ "${r}" == *'"result":"present"'* ]] || { echo "${r:-<none>}"; return 1; }
}
check "FedCM API present (IdentityCredential)" fedcm_present
# There is no push service (no GCM): the Push API is absent and feature-detects
# so, while web Notifications and service workers stay.
push_absent_notifications_kept() {
  local r
  r=$(ipc js-base64 "${tab2}" "$(b64 "(()=>{const w=window;
    if (!isSecureContext) return 'insecure';
    const bad=[];
    if ('PushManager' in w) bad.push('PushManager');
    if ('PushSubscription' in w) bad.push('PushSubscription');
    if (w.ServiceWorkerRegistration && 'pushManager' in ServiceWorkerRegistration.prototype)
      bad.push('pushManager');
    if (typeof w.Notification !== 'function' ||
        typeof Notification.requestPermission !== 'function') bad.push('no Notification');
    if (!('serviceWorker' in navigator)) bad.push('no serviceWorker');
    return bad.length ? 'bad:'+bad.join(',') : 'ok';})()")")
  [[ "${r}" == *'"result":"ok"'* ]] || { echo "${r:-<none>}"; return 1; }
}
check "push API absent, notifications kept" push_absent_notifications_kept
# Battery Status, Vibration, Idle Detection, Device Posture, Shape Detection,
# Handwriting Recognition and Web NFC are removed and must feature-detect as
# absent (so sites fall back or polyfill), while gamepad and the device
# orientation/motion and Generic Sensor APIs stay.
device_apis_absent_sensors_kept() {
  local r
  r=$(ipc js-base64 "${tab2}" "$(b64 "(()=>{const n=navigator,w=window;
    if (!isSecureContext) return 'insecure';
    const bad=[['getBattery',n],['vibrate',n],['devicePosture',n],
      ['createHandwritingRecognizer',n],['queryHandwritingRecognizer',n],
      ['BatteryManager',w],['IdleDetector',w],['DevicePosture',w],
      ['BarcodeDetector',w],['FaceDetector',w],['TextDetector',w],
      ['HandwritingRecognizer',w],['NDEFReader',w]]
      .filter(([k,o])=>k in o).map(([k])=>'present:'+k);
    for (const k of ['Accelerometer','Gyroscope','LinearAccelerationSensor',
        'GravitySensor','AbsoluteOrientationSensor','RelativeOrientationSensor',
        'DeviceOrientationEvent','DeviceMotionEvent','Gamepad','GamepadEvent'])
      if (typeof w[k] !== 'function') bad.push('missing:'+k);
    if (typeof n.getGamepads !== 'function') bad.push('missing:getGamepads');
    else if (!Array.isArray(n.getGamepads())) bad.push('getGamepads not an array');
    return bad.length ? 'bad:'+bad.join(',') : 'ok';})()")")
  [[ "${r}" == *'"result":"ok"'* ]] || { echo "${r:-<none>}"; return 1; }
}
check "removed device APIs absent, gamepad + sensors kept" device_apis_absent_sensors_kept
# Keep-alive requests (fetch keepalive + sendBeacon), sent both while the page
# is live and from a pagehide handler while it navigates away (cross-site, so
# the old renderer may already be gone when they finish), must reach a local
# server, and the browser and the next page's renderer must stay alive.
keepalive_server() {
  python3 - "${out_dir}" <<'PY' > "${out_dir}/http.log" 2>&1 &
import http.server, sys
out = sys.argv[1]
pages = {
  "/ka.html": b"""<!doctype html><title>ka page</title><script>
const hit = id => '/hit?id=' + id;
fetch(hit('fetch'), {method: 'POST', body: 'x', keepalive: true});
navigator.sendBeacon(hit('beacon'), 'x');
addEventListener('pagehide', () => {
  fetch(hit('pagehide-fetch'), {method: 'POST', body: 'x', keepalive: true});
  navigator.sendBeacon(hit('pagehide-beacon'), 'x');
});
</script>""",
  "/next.html": b"<!doctype html><title>ka next</title>",
}
class H(http.server.BaseHTTPRequestHandler):
    def _hit(self):
        if self.path.startswith("/hit?id="):
            with open(out + "/keepalive-hits.txt", "a") as f:
                f.write(self.command + " " + self.path[8:] + "\n")
            self.send_response(204); self.end_headers(); return
        body = pages.get(self.path)
        if body is None:
            self.send_response(404); self.end_headers(); return
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers(); self.wfile.write(body)
    def do_GET(self): self._hit()
    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length") or 0)); self._hit()
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
open(out + "/http.port", "w").write(str(s.server_address[1]))
s.serve_forever()
PY
  http_pid=$!
}
# Started here, not inside check's subshell, so cleanup can stop it.
rm -f "${out_dir}/http.port" "${out_dir}/keepalive-hits.txt"
keepalive_server
keepalive_requests() {
  local port tab id
  for _ in $(seq 1 20); do [[ -s "${out_dir}/http.port" ]] && break; sleep 0.2; done
  port=$(<"${out_dir}/http.port") || { echo "test server did not start"; return 1; }
  ipc open-focus-tab "http://127.0.0.1:${port}/ka.html" >/dev/null || return 1
  sleep 1
  tab=$(ipc tabs 2>/dev/null | python3 -c 'import json,sys; d=json.load(sys.stdin); t=d.get("tabs",d); print(t[-1]["id"])' 2>/dev/null) || return 1
  wait_title "${tab}" "ka page" >/dev/null || { echo "ka page did not load"; return 1; }
  ipc js-base64 "${tab}" "$(b64 "location.href='http://localhost:${port}/next.html'")" >/dev/null
  for _ in $(seq 1 30); do
    [[ "$(grep -c '^POST ' "${out_dir}/keepalive-hits.txt" 2>/dev/null)" -ge 4 ]] && break
    sleep 0.5
  done
  for id in fetch beacon pagehide-fetch pagehide-beacon; do
    grep -qx "POST ${id}" "${out_dir}/keepalive-hits.txt" 2>/dev/null ||
      { echo "server never got ${id}; hits: $(tr '\n' ' ' < "${out_dir}/keepalive-hits.txt" 2>/dev/null)"; return 1; }
  done
  wait_title "${tab}" "ka next" >/dev/null || { echo "next page renderer did not answer"; return 1; }
  kill -0 "${browser_pid}" || { echo "browser died"; return 1; }
  ipc close-tab "${tab}" >/dev/null 2>&1
  return 0
}
check "keepalive fetch + sendBeacon (live and on pagehide)" keepalive_requests
ipc screenshot "${tab2}" -o "${out_dir}/tab-example.png" >/dev/null 2>&1
check "tab screenshot (https)" test -s "${out_dir}/tab-example.png"
command -v import >/dev/null && import -display "${DISPLAY}" -window root "${out_dir}/window.png" 2>/dev/null

# Built-in OOPIF PDF viewer: the
# document must become the PDF embedder, and the viewer must paint (its grey
# background, not a blank or download page).
pdf="${out_dir}/smoke.pdf"
python3 - "${pdf}" <<'PY'
import sys
# One page: a text line that is also a link (for vimbrowser's PDF hints) and a
# form text field.
objs = [b"<</Type/Catalog/Pages 2 0 R/AcroForm<</Fields[7 0 R]"
        b"/DR<</Font<</Helv 5 0 R>>>>/DA(/Helv 12 Tf 0 g)>>>>",
        b"<</Type/Pages/Kids[3 0 R]/Count 1>>",
        b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Contents 4 0 R"
        b"/Resources<</Font<</F1 5 0 R>>>>/Annots[6 0 R 7 0 R]>>",
        None,
        b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>",
        b"<</Type/Annot/Subtype/Link/Rect[72 690 400 740]/Border[0 0 0]"
        b"/A<</S/URI/URI(https://example.com/)>>>>",
        b"<</Type/Annot/Subtype/Widget/FT/Tx/T(name)/F 4/P 3 0 R"
        b"/Rect[72 600 372 630]/DA(/Helv 12 Tf 0 g)>>"]
text = b"BT /F1 36 Tf 72 700 Td (vimbrowser pdf) Tj ET"
objs[3] = b"<</Length %d>>stream\n" % len(text) + text + b"\nendstream"
out = bytearray(b"%PDF-1.4\n")
offsets = []
for i, body in enumerate(objs, 1):
    offsets.append(len(out))
    out += b"%d 0 obj\n" % i + body + b"\nendobj\n"
xref = len(out)
out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
out += b"".join(b"%010d 00000 n \n" % o for o in offsets)
out += b"trailer\n<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, xref)
open(sys.argv[1], "wb").write(out)
PY
check "open pdf tab" timeout 10 "${ipc_bin}" open-focus-tab "file://${pdf}"
tab3=$(timeout 10 "${ipc_bin}" tabs 2>/dev/null | python3 -c 'import json,sys; d=json.load(sys.stdin); t=d.get("tabs",d); print(t[-1].get("id",3) if isinstance(t,list) and t else 3)' 2>/dev/null || echo 3)
# A working viewer commits the PDF embedder page and titles the tab after the
# file; a PDF that falls through to "download" leaves the tab untitled.
pdf_titled() {
  for _ in $(seq 1 30); do
    t=$(timeout 5 "${ipc_bin}" tabs 2>/dev/null | python3 -c 'import json,sys; print(" ".join(t.get("title","") for t in json.load(sys.stdin)["tabs"]))' 2>/dev/null)
    [[ "${t}" == *smoke.pdf* ]] && return 0
    sleep 0.5
  done
  echo "tab titles: ${t:-<none>}"; return 1
}
check "pdf viewer loaded (tab title)" pdf_titled
pdf_painted() {
  command -v import >/dev/null || { echo "ImageMagick import missing"; return 1; }
  for _ in $(seq 1 20); do
    sleep 1
    import -display "${DISPLAY}" -window root "${out_dir}/window-pdf.png" 2>/dev/null || continue
    # The rendered page is white on vimbrowser's dark chrome; nothing else is.
    python3 - "${out_dir}/window-pdf.png" <<'PY' && return 0
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGB").resize((160, 100))
b = im.tobytes()
white = sum(1 for i in range(0, len(b), 3) if min(b[i:i + 3]) > 235)
sys.exit(0 if white > 0.15 * (len(b) // 3) else 1)
PY
  done
  echo "no rendered PDF page in ${out_dir}/window-pdf.png"; return 1
}
check "pdf page rendered" pdf_painted
# The isolated viewer must use its document-scoped host. Check loaded
# translations, plugin policy, hints, two-way zoom and find-in-PDF.
pdf_viewer_frame() {
  ipc frame-tree "${tab3}" 2>/dev/null | python3 -c '
import json, sys
for f in json.load(sys.stdin).get("frames", []):
    if f.get("url", "").startswith("chrome-extension://mhjfbmdgcfjbbpaeojofohoefgiehjai/"):
        print(f["id"]); break'
}
pdf_js() { # javascript -> JSON result of that expression in the viewer frame
  local fid; fid=$(pdf_viewer_frame)
  [[ -n "${fid}" ]] || { echo "no PDF viewer frame"; return 1; }
  ipc frame-js-base64 "${tab3}" "${fid}" "$(printf '%s' "$1" | base64 -w0)"
}
pdf_poll() { # javascript returning true when done, tries
  local r
  for _ in $(seq 1 "${2:-20}"); do
    r=$(pdf_js "$1" 2>&1)
    [[ "${r}" == *'"result":true'* ]] && return 0
    sleep 0.5
  done
  echo "${r:-<none>}"; return 1
}
pdf_v='document.querySelector("pdf-viewer")'
check "pdf viewer APIs + document loaded" pdf_poll "(()=>{const v=${pdf_v};
  return !!v && v.loadProgress_ === 100 &&
    v.browserApi.getStreamInfo().originalUrl.endsWith('/smoke.pdf') &&
    v.browserApi.getStreamInfo().allowJavascript &&
    v.browserApi.getStrings().tooltipZoomIn.length > 0 &&
    v.shadowRoot.querySelector('#plugin').getAttribute('javascript') === 'allow' &&
    !['tabs','pdfViewerPrivate','mimeHandlerPrivate','fileSystem','resourcesPrivate',
      'contentSettings'].some(k => window.chrome?.[k]) &&
    typeof window.__vimbrowserPdfScrollBy === 'function';})()"
check "pdf link hint targets" pdf_poll "${pdf_v}.shadowRoot.querySelectorAll('.vimbrowser-pdf-link-hint-target').length >= 1"
# Capture an actual browser ZoomController notification after viewer zoom.
pdf_zoom() {
  pdf_js "(()=>{const v=${pdf_v}; window.__vbZ0=v.viewport_.getZoom();
    window.__vbTabZ = null;
    v.browserApi.addZoomEventListener(z => window.__vbTabZ = z);
    v.viewport_.zoomIn(); return 0;})()" >/dev/null || return 1
  local r
  for _ in $(seq 1 20); do
    sleep 0.5
    r=$(pdf_js "(()=>{const z=${pdf_v}.viewport_.getZoom();
      return z > window.__vbZ0 + 0.01 && Math.abs(z - window.__vbTabZ) < 0.01;})()")
    [[ "${r}" == *'"result":true'* ]] && { pdf_js "${pdf_v}.viewport_.zoomOut(), 0" >/dev/null; return 0; }
  done
  echo "${r:-<none>}; $(pdf_js '[window.__vbZ0, document.querySelector("pdf-viewer").viewport_.getZoom(), window.__vbTabZ].join(" ")')"
  return 1
}
check "pdf zoom (viewer <-> browser)" pdf_zoom
# vimbrowser's own zoom (keys, ipc zoom) is CEF page zoom: the viewer manages
# the tab's zoom and must follow it through the document channel.
pdf_browser_zoom() {
  pdf_js "window.__vbZ1 = ${pdf_v}.viewport_.getZoom(), 0" >/dev/null || return 1
  ipc zoom "${tab3}" in >/dev/null || return 1
  pdf_poll "${pdf_v}.viewport_.getZoom() > window.__vbZ1 + 0.01" || return 1
  pdf_js "window.__vbZ2 = ${pdf_v}.viewport_.getZoom(), 0" >/dev/null
  ipc zoom "${tab3}" out >/dev/null
  pdf_poll "${pdf_v}.viewport_.getZoom() < window.__vbZ2 - 0.01"
}
check "pdf zoom (vimbrowser zoom -> viewer)" pdf_browser_zoom
# Find in the PDF plugin: vimbrowser marks matches on its scrollbar (yellow).
pdf_find() {
  command -v import >/dev/null || { echo "ImageMagick import missing"; return 1; }
  sleep 1
  import -display "${DISPLAY}" -window root "${out_dir}/window-pdf-prefind.png" 2>/dev/null || return 1
  ipc key / >/dev/null || return 1
  for c in v i m b r o w s e r; do ipc key "${c}" >/dev/null; done
  ipc key enter >/dev/null
  for _ in $(seq 1 10); do
    sleep 1
    import -display "${DISPLAY}" -window root "${out_dir}/window-pdf-find.png" 2>/dev/null || continue
    python3 - "${out_dir}/window-pdf-prefind.png" "${out_dir}/window-pdf-find.png" <<'PY' && { ipc key escape >/dev/null; return 0; }
import sys
from PIL import Image
def marks(path):
    b = Image.open(path).convert("RGB").tobytes()
    return sum(1 for i in range(0, len(b), 3)
               if b[i] > 230 and 190 < b[i + 1] < 245 and b[i + 2] < 40)
sys.exit(0 if marks(sys.argv[2]) >= marks(sys.argv[1]) + 4 else 1)
PY
  done
  ipc key escape >/dev/null
  echo "no find match marks in ${out_dir}/window-pdf-find.png"; return 1
}
check "pdf find (/vimbrowser)" pdf_find

# DevTools opens docked next to the page: an Alloy-style frontend browser
# (CefDevToolsFrontend) running Chrome's DevToolsUIBindings.
# It must not open a top-level window of its own.
devtools_open() {
  local m n
  ipc key ctrl+shift+i >/dev/null || return 1
  for _ in $(seq 1 30); do
    m=$(ipc status 2>/dev/null | grep -o '"mode":"[^"]*"')
    [[ "${m}" == *DEV* ]] && break
    sleep 0.5
  done
  [[ "${m}" == *DEV* ]] || { echo "status mode: ${m:-<none>}"; return 1; }
  sleep 2
  n=$(top_level_windows "${browser_pid}")
  [[ "${n}" == 1 ]] || { echo "${n} top-level windows (DevTools not docked?)"; return 1; }
}
check "devtools docked (Ctrl+Shift+I)" devtools_open
sleep 3
check "browser alive after devtools" kill -0 "${browser_pid}"
check "browser still alive" kill -0 "${browser_pid}"
# Second launch with an https start URL (a cut once left a null view on this
# startup path and the browser segfaulted on its first tab before any IPC was
# possible).
https_start() {
  local prof2 pid2 ok=1
  prof2=$(mktemp -d /tmp/vimbrowser-smoke-profile2.XXXXXX)
  (cd "${build_dir}/Release" && VIMBROWSER_PROFILE_DIR="${prof2}" \
     VIMBROWSER_IPC="${prof2}/ipc.sock" exec setsid ./vimbrowser --disable-gpu \
     --profile-dir="${prof2}" "https://example.com/") \
    > "${out_dir}/browser-https-start.log" 2>&1 &
  pid2=$!
  for _ in $(seq 1 40); do
    [[ -S "${prof2}/ipc.sock" ]] && VIMBROWSER_IPC="${prof2}/ipc.sock" \
      timeout 5 "${ipc_bin}" status >/dev/null 2>&1 && break
    kill -0 "${pid2}" 2>/dev/null || break
    sleep 0.5
  done
  sleep 4
  # The URL opens as an ordinary tab of the one vimbrowser window.
  if kill -0 "${pid2}" 2>/dev/null &&
     VIMBROWSER_IPC="${prof2}/ipc.sock" ipc tabs 2>/dev/null |
       grep -Eq '"url": ?"https://example.com/"' &&
     [[ "$(top_level_windows "${pid2}")" == 1 ]]; then
    ok=0
  fi
  kill -TERM -- "-${pid2}" 2>/dev/null; sleep 1; kill -KILL -- "-${pid2}" 2>/dev/null
  rm -rf "${prof2}"
  [[ "${ok}" == 0 ]] || { echo "browser died, no example.com tab or extra windows; see browser-https-start.log"; return 1; }
}
check "startup with https URL" https_start

log "RESULT ${pass} passed, ${fail} failed; IPC-ready ${ready_ms} ms; artifacts in ${out_dir}"
[[ "${fail}" == 0 ]]
