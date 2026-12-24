#!/usr/bin/env python3
"""Compare the web platform surface of two vimbrowser builds.

  xvfb-run -a scripts/test-engine-exposure.py --software-gl \\
      --control build-old/Release/vimbrowser --browser build-ci/Release/vimbrowser

Lists every global, constructor, prototype and namespace member with its
attributes in secure and insecure windows, dedicated, shared and service
workers. In windows it also lists CSS properties, permissions policy features
and the interface of each HTML element. Property order is not compared. Uses
disposable profiles and no external site. --save keeps the listings, and
--switch passes a switch to both browsers.
"""
import argparse
import http.server
import json
import os
from pathlib import Path
import queue
import signal
import subprocess
import sys
import tempfile
import threading

SCRIPT = r"""
function surface() {
  const found = {};
  const members = (path, object) => {
    for (const key of Reflect.ownKeys(object)) {
      const d = Object.getOwnPropertyDescriptor(object, key);
      const kind = d.get || d.set ? `${d.get ? "get" : ""}${d.set ? "set" : ""}` : typeof d.value;
      const length = typeof d.value === "function" ? d.value.length : "";
      found[`${path}.${String(key)}`] =
          `${kind}${length} ${+!!d.writable}${+d.enumerable}${+d.configurable}`;
      if (path !== "global" || Object(d.value) !== d.value || d.value === self) continue;
      if (typeof d.value === "function") {
        members(String(key), d.value);
        if (d.value.prototype) {
          members(`${String(key)}.prototype`, d.value.prototype);
          const parent = Object.getPrototypeOf(d.value.prototype);
          found[`${String(key)} extends`] = parent?.constructor?.name ?? "null";
        }
      } else if (Object.prototype.toString.call(d.value) !== "[object Object]") {
        members(String(key), d.value);
      }
    }
  };
  members("global", globalThis);
  if (globalThis.document) {
    for (const key in getComputedStyle(document.documentElement))
      found[`CSS property ${key}`] = "";
    for (const key of document.featurePolicy?.features() ?? [])
      found[`permissions policy ${key}`] = "";
    for (const name of Object.getOwnPropertyNames(globalThis)) {
      const tag = /^HTML(\w+)Element$/.exec(name)?.[1].toLowerCase();
      if (tag) found[`<${tag}>`] = document.createElement(tag).constructor.name;
    }
  }
  return found;
}
const send = (name, data) => fetch("/result?" + name, {method: "POST", body: JSON.stringify(data)});
if (globalThis.document) {
  const name = isSecureContext ? "window" : "insecure window";
  send(name, surface());
  new Worker("/test.js").postMessage(isSecureContext ? "worker" : "insecure worker");
  if (isSecureContext) {
    new SharedWorker("/test.js").port.start();
    navigator.serviceWorker.register("/test.js");
    const frame = document.createElement("iframe");
    frame.src = `http://insecure.test:${location.port}/`;
    // Framed by a secure page it is still an insecure context of its own.
    document.body.append(frame);
  }
} else if (globalThis.SharedWorkerGlobalScope && self instanceof SharedWorkerGlobalScope) {
  send("shared worker", surface());
} else if (globalThis.ServiceWorkerGlobalScope && self instanceof ServiceWorkerGlobalScope) {
  oninstall = e => e.waitUntil(send("service worker", surface()));
} else {
  onmessage = e => send(e.data, surface());
}
"""
CONTEXTS = {"window", "insecure window", "worker", "insecure worker",
            "shared worker", "service worker"}


def collect(binary, switches):
    results = queue.Queue()

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            pages = {"/": ("text/html", '<!doctype html><body><script src="/test.js"></script>'),
                     "/test.js": ("text/javascript", SCRIPT)}
            if self.path not in pages:
                self.send_error(404)
                return
            mime, body = pages[self.path]
            self.send_response(200)
            self.send_header("Content-Type", mime)
            self.end_headers()
            self.wfile.write(body.encode())

        def do_POST(self):
            name = self.path.partition("?")[2].replace("%20", " ")
            data = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            self.send_response(204)
            self.end_headers()
            results.put((name, data))

    binary = binary.resolve()
    found = {}
    with tempfile.TemporaryDirectory(prefix="exposure-test-") as root, \
            http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        env = dict(os.environ, VIMBROWSER_PROFILE_DIR=root, VIMBROWSER_IPC=root + "/ipc",
                   VIMBROWSER_STATE_PATH=root + "/state")
        command = [binary, *switches, "--host-resolver-rules=MAP insecure.test 127.0.0.1",
                   f"--profile-dir={root}", f"http://127.0.0.1:{server.server_port}/"]
        with subprocess.Popen(command, cwd=binary.parent, env=env,
                              start_new_session=True) as browser:
            try:
                while set(found) != CONTEXTS:
                    name, data = results.get(timeout=45)
                    found[name] = data
            except queue.Empty:
                raise SystemExit(f"{binary}: no report from {sorted(CONTEXTS - set(found))}, "
                                 f"browser exit {browser.poll()}")
            finally:
                if browser.poll() is None:
                    os.killpg(browser.pid, signal.SIGTERM)
                    try:
                        browser.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        os.killpg(browser.pid, signal.SIGKILL)
                server.shutdown()
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--control", type=Path, required=True)
    parser.add_argument("--browser", type=Path, required=True)
    parser.add_argument("--software-gl", action="store_true")
    parser.add_argument("--switch", action="append", default=[])
    parser.add_argument("--save", type=Path)
    args = parser.parse_args()
    switches = list(args.switch)
    if args.software_gl:
        switches += ["--use-gl=angle", "--use-angle=swiftshader"]
    listings = [collect(x, switches) for x in (args.control, args.browser)]
    if args.save:
        args.save.write_text(json.dumps(listings, indent=1, sort_keys=True))
    failed = False
    for context in sorted(CONTEXTS):
        before, after = (x[context] for x in listings)
        lines = [f"  gone: {k}" for k in sorted(before.keys() - after.keys())]
        lines += [f"  new: {k}" for k in sorted(after.keys() - before.keys())]
        lines += [f"  changed: {k}: {before[k]} -> {after[k]}"
                  for k in sorted(before.keys() & after.keys()) if before[k] != after[k]]
        print(f"{'FAIL' if lines else 'PASS'} {context}: {len(after)} entries")
        print("\n".join(lines), end="\n" if lines else "")
        failed |= bool(lines)
    sys.exit(failed)


if __name__ == "__main__":
    main()
