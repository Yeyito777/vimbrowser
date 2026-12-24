#!/usr/bin/env python3
"""Run python3 scripts/test-engine-host-fonts.py build-ci after Linux CI.

Per-script font preferences come only from a profile's Preferences file.
Seed several profiles, measure layout in each of them and on a second site,
restart, and check that values persist and that removing one restores the
default. Requires Xvfb, DejaVu fonts and the backend sources.
"""
import argparse
import http.server
import json
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
import threading

ROOT = Path(__file__).resolve().parents[1]
HOST = runpy.run_path(str(ROOT / "scripts/test-engine-host.py"))
MONO, SANS = "DejaVu Sans Mono", "DejaVu Sans"
# CSS generic families and the preference that supplies each of them.
FAMILIES = {"cursive": "cursive", "fantasy": "fantasy", "monospace": "fixed",
            "math": "math", "sans-serif": "sansserif", "serif": "serif",
            "initial": "standard"}

WIDTHS = """((cases) => JSON.stringify(cases.map(([lang, font]) => {
  const s = document.createElement('span');
  s.lang = lang;
  s.style.cssText = 'font-size:48px;display:inline-block;font-family:' + font;
  s.textContent = 'Ширина и ритм 12345';
  document.body.appendChild(s);
  const width = s.getBoundingClientRect().width;
  s.remove();
  return width;
})))"""


def script_names():
    source = ROOT / "backend/chromium/chrome/common/pref_font_script_names-inl.h"
    names = [line.split('"')[1] for line in source.read_text().splitlines()
             if "EXPAND_SCRIPT_FONT(" in line and '"' in line]
    if len(names) != 152 or len(set(names)) != 152:
        raise AssertionError(f"expected 152 font scripts, found {len(names)}")
    return names


def language_scripts():
    # Script subtags that Blink accepts in a lang attribute.
    source = ROOT / "backend/chromium/third_party/blink/renderer/platform/text/locale_to_script_mapping.cc"
    table = source.read_text().split("kScriptNameCodeList[] = {", 1)[1].split("};", 1)[0]
    return {line.split('"')[1].title() for line in table.splitlines() if '{"' in line}


def seed(root, name, fonts):
    path = root / "cef" / name / "Preferences"
    path.parent.mkdir(parents=True)
    path.write_text(json.dumps({"webkit": {"webprefs": {"fonts": fonts}}}))


def fonts(root, name):
    data = json.loads((root / "cef" / name / "Preferences").read_text())
    return data.get("webkit", {}).get("webprefs", {}).get("fonts", {})


def check(ipc, until, url, restart):
    def new(site, context=None):
        command = ("open-focus-context-tab", context) if context else ("open-focus-tab",)
        tab = str(json.loads(ipc(*command, site + "fonts"))["active_tabid"])
        until(lambda: json.loads(ipc("js", tab, "document.title"))["result"] == "host-storage-test")
        return tab

    def widths(tab, *cases):
        reply = json.loads(ipc("js", tab, WIDTHS + "(" + json.dumps(cases) + ")"))
        return json.loads(reply["result"])

    def serif(tab):
        value, mono, sans = widths(tab, ("ru", "serif"), ("ru", f'"{MONO}"'), ("ru", f'"{SANS}"'))
        return "mono" if value == mono else "sans" if value == sans else value

    def expect(tab, wanted):
        if serif(tab) != wanted:
            raise AssertionError(f"serif for Russian is {serif(tab)}, expected {wanted}")

    other = url.replace("127.0.0.1", "localhost")
    plain = new(url, "plain")
    original = serif(plain)
    if original in ("mono", "sans"):
        raise AssertionError(f"the default serif font is {original}")
    # Japanese has a localized default. Other scripts use the shell's font.
    japanese, = widths(plain, ("ja", "serif"))
    if japanese == original:
        raise AssertionError("missing localized Japanese default")
    main = new(url)
    expect(main, "mono")
    value, mono = widths(main, ("ja", "serif"), ("ja", f'"{MONO}"'))
    if value != mono:
        raise AssertionError("the stored Japanese font did not replace the default")
    expect(new(other), "mono")
    # The restart follows a reset of this profile's own value.
    expect(new(url, "named"), original if restart else "sans")
    expect(new(other, "named"), original if restart else "sans")
    if restart:
        return

    # The shell chooses the font for the common script, Zyyy.
    scripts = sorted(language_scripts().intersection(script_names()) - {"Zyyy"})
    if len(scripts) < 98:
        raise AssertionError(f"only {len(scripts)} scripts are reachable from a page")
    tab = new(url, "scripts")
    sans, = widths(tab, ("en", f'"{SANS}"'))
    cases = [("und-" + script, family) for family in FAMILIES for script in scripts]
    wrong = [case for case, width in zip(cases, widths(tab, *cases)) if width != sans]
    if wrong:
        raise AssertionError(f"{len(wrong)} script fonts did not reach the page: {wrong[:8]}")
    print(f"PASS two sites, profile isolation, localized default, {len(cases)} script fonts", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    args = parser.parse_args()
    release = args.build.resolve() / "Release"
    with tempfile.TemporaryDirectory(prefix="vb-fonts-") as path, \
            http.server.ThreadingHTTPServer(("127.0.0.1", 0), HOST["Page"]) as server:
        tmp = Path(path)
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
                env.update(VIMBROWSER_PROFILE_DIR=str(root), VIMBROWSER_IPC=str(root / "ipc.sock"))
                seeds = {"Default": {"serif": {"Cyrl": MONO, "Jpan": MONO}},
                         "contexts-named": {"serif": {"Cyrl": SANS}},
                         "contexts-scripts": {family: dict.fromkeys(script_names(), SANS)
                                              for family in FAMILIES.values()}}
                for name, values in seeds.items():
                    seed(root, name, values)
                for restart in (False, True):
                    HOST["exercise"](release, root, env, url, restart,
                                     probe=lambda *args: check(*args, restart),
                                     extra_args=("--lang=" + language,))
                    for name, values in seeds.items():
                        if fonts(root, name) != values:
                            raise AssertionError(f"{name} did not keep its fonts: {fonts(root, name)}")
                    if not restart:
                        path = root / "cef/contexts-named/Preferences"
                        data = json.loads(path.read_text())
                        del data["webkit"]["webprefs"]["fonts"]["serif"]
                        path.write_text(json.dumps(data))
                        seeds["contexts-named"] = {}
                print(f"PASS {language} restart, isolated persistence and reset", flush=True)
        finally:
            server.shutdown()
            xvfb.terminate()
            xvfb.wait()


if __name__ == "__main__":
    main()
