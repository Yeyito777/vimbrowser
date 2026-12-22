#!/usr/bin/env python3
"""Run python3 scripts/test-engine-host-fonts.py build-ci after Linux CI.

Build a disposable shell against the same CEF distribution. Only that test
shell exposes the font probe. Use real CEF profile preferences and measure
layout in existing documents, including a second site and a separate context.
Requires CMake, Ninja, Xvfb and DejaVu fonts.
"""
import argparse
import http.server
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
import threading

ROOT = Path(__file__).resolve().parents[1]
HOST = runpy.run_path(str(ROOT / "scripts/test-engine-host.py"))

# Inserted at the start of HandleSyncIpcCommand in the temporary copy only.
# No general pref setter or test-only switch enters the shipped binary.
PROBE = r"""
  if (argv.size() == 3 && argv[0] == "font-probe") {
    uint64_t id = 0;
    std::string error;
    if (!ParseUint64Arg(argv[1], &id)) return "ERR bad id";
    auto browser = BrowserForTabId(id, &error);
    if (!browser || !browser->GetHost()) return "ERR missing browser";
    auto ctx = browser->GetHost()->GetRequestContext();
    if (!ctx) return "ERR missing context";
    const std::string base = "webkit.webprefs.fonts.serif.";
    if (argv[2] == "enumerate") {
      const auto root = ctx->GetAllPreferences(true);
      auto values = root;
      for (const auto* key : {"webkit", "webprefs", "fonts"}) {
        if (!values) return "ERR missing font tree";
        values = values->GetDictionary(key);
      }
      for (const auto* key : {"cursive", "fantasy", "fixed", "math",
                              "sansserif", "serif", "standard"}) {
        auto fonts = values ? values->GetDictionary(key) : nullptr;
        if (!fonts || fonts->GetSize() != 152)
          return std::string("ERR incomplete ") + key + " size " +
                 std::to_string(fonts ? fonts->GetSize() : 0);
      }
      if (ctx->HasPreference(base + "XXXX")) return "ERR invalid script";
      return "complete";
    }
    const bool japanese = argv[2].starts_with("jp-");
    const std::string name = base + (japanese ? "Jpan" : "Cyrl");
    if (!ctx->HasPreference(name) || !ctx->CanSetPreference(name))
      return "ERR unavailable font";
    if (argv[2] != "get" && argv[2] != "jp-get") {
      CefRefPtr<CefValue> value;
      if (argv[2] == "mono" || argv[2] == "jp-mono" || argv[2] == "sans") {
        value = CefValue::Create();
        value->SetString(argv[2] == "sans" ? "DejaVu Sans" : "DejaVu Sans Mono");
      } else if (argv[2] != "reset" && argv[2] != "jp-reset") {
        return "ERR unexpected operation";
      }
      CefString reason;
      if (!ctx->SetPreference(name, value, reason))
        return "ERR " + reason.ToString();
    }
    auto value = ctx->GetPreference(name);
    if (!value || value->GetType() != VTYPE_STRING) return "ERR bad font";
    return "font=" + value->GetString().ToString();
  }
"""

# Keep the original nodes alive. A reload or a recreated document fails the test.
DOCUMENT = """(() => {
  document.documentElement.lang = 'ru';
  const nodes = ['serif', '"DejaVu Sans Mono"', '"DejaVu Sans"'].map(font => {
    const s = document.createElement('span');
    s.style.cssText = 'font: 48px ' + font + ';display:inline-block';
    s.textContent = 'Ширина и ритм 12345';
    document.body.appendChild(s);
    return s;
  });
  window.widths = () => nodes.map(s => s.getBoundingClientRect().width).join(',');
  return widths();
})()"""


def build_probe(build, tmp):
    cache = (build / "CMakeCache.txt").read_text().splitlines()
    cef = next(line.split("=", 1)[1] for line in cache if line.startswith("CEF_ROOT:"))
    source = tmp / "source"
    shutil.copytree(ROOT / "src", source / "src")
    shutil.copy2(ROOT / "CMakeLists.txt", source)
    (source / "scripts").mkdir()
    shutil.copy2(ROOT / "scripts/vimbrowser-ipc", source / "scripts")
    ipc = source / "src/browser_window_ipc.cc"
    text = ipc.read_text()
    marker = "std::string BrowserWindow::HandleSyncIpcCommand("
    if text.count(marker) != 1:
        raise AssertionError("locate the test shell IPC handler")
    pos = text.index("{", text.index(marker)) + 1
    ipc.write_text(text[:pos] + PROBE + text[pos:])
    out = tmp / "build"
    subprocess.run(["cmake", "-G", "Ninja", "-S", source, "-B", out,
                    "-DBUILD_TESTING=OFF", "-DCEF_ROOT=" + cef], check=True)
    subprocess.run(["cmake", "--build", out, "--target", "vimbrowser", "vimbrowser-ipc"],
                   check=True)
    release = out / "Release"
    if not (release / "libcef.so").samefile(build / "Release/libcef.so"):
        import filecmp
        if not filecmp.cmp(release / "libcef.so", build / "Release/libcef.so", shallow=False):
            raise AssertionError("test shell and CI artifacts differ")
    return release


def check(ipc, until, url, restart):
    def js(tab, code):
        return json.loads(ipc("js", tab, code))["result"]

    def new(site, isolated=False):
        command = ("open-focus-context-tab", "fonts") if isolated else ("open-focus-tab",)
        tab = str(json.loads(ipc(*command, site + "fonts"))["active_tabid"])
        until(lambda: js(tab, "document.title") == "host-storage-test")
        js(tab, DOCUMENT)
        return tab

    def widths(tab):
        return tuple(map(float, js(tab, "widths()").split(",")))

    def pref(tab, action, expected=None):
        response = ipc("font-probe", tab, action).strip()
        if expected is not None and response != "font=" + expected:
            raise AssertionError((tab, action, response, expected))
        return response

    def expect(tab, column):
        def ready():
            values = widths(tab)
            return values[0] == values[column]
        try:
            until(ready)
        except AssertionError as exc:
            raise AssertionError(f"tab {tab} widths {widths(tab)} expected column {column}") from exc

    other = url.replace("127.0.0.1", "localhost")
    main, peer = new(url), new(other)
    named = new(url, isolated=True)
    original = widths(main)
    if len(set(original)) != 3 or widths(peer) != original:
        raise AssertionError(f"need distinct serif, mono and sans metrics, got {original}")
    pref(main, "get", "")
    mono, sans = "DejaVu Sans Mono", "DejaVu Sans"
    if restart:
        pref(named, "get", mono)
        expect(named, 1)
        pref(named, "reset", "")
        until(lambda: widths(named) == original)
        return

    pref(named, "get", "")
    japanese = pref(main, "jp-get")
    if not japanese.startswith("font=") or japanese == "font=":
        raise AssertionError(f"missing localized Japanese default: {japanese}")
    pref(main, "jp-mono", mono)
    pref(main, "jp-reset", japanese[5:])
    pref(main, "mono", mono)
    expect(main, 1)
    expect(peer, 1)
    if widths(named) != original:
        raise AssertionError("font leaked into named context")
    pref(named, "sans", sans)
    expect(named, 2)
    enumeration = pref(main, "enumerate")
    if enumeration != "complete":
        raise AssertionError(f"missing registered font scripts: {enumeration}")
    pref(main, "reset", "")
    until(lambda: widths(main) == original and widths(peer) == original)
    expect(named, 2)
    pref(named, "mono", mono)
    expect(named, 1)
    expect(new(other, isolated=True), 1)
    if widths(main) != original:
        raise AssertionError("font leaked from named context")
    print(f"PASS live updates, two sites, two profiles, localized default {japanese}, "
          f"1,064 keys, widths {original}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="vb-fonts-") as path, \
            http.server.ThreadingHTTPServer(("127.0.0.1", 0), HOST["Page"]) as server:
        tmp = Path(path)
        release = build_probe(args.build.resolve(), tmp)
        env = dict(os.environ)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/"
        xvfb = subprocess.Popen(["Xvfb", "-displayfd", "1", "-screen", "0",
                                 "1280x900x24", "-nolisten", "tcp"],
                                stdout=subprocess.PIPE, text=True)
        try:
            env["DISPLAY"] = f":{int(xvfb.stdout.readline())}"
            for language in ("en-US", "en-GB"):
                root = tmp / language
                root.mkdir()
                env.update(VIMBROWSER_PROFILE_DIR=str(root), VIMBROWSER_IPC=str(root / "ipc.sock"))
                for restart in (False, True):
                    HOST["exercise"](release, root, env, url, restart,
                                     probe=lambda *args: check(*args, restart),
                                     extra_args=("--lang=" + language,))
                print(f"PASS {language} restart, isolated persistence and reset", flush=True)
        finally:
            server.shutdown()
            xvfb.terminate()
            xvfb.wait()


if __name__ == "__main__":
    main()
