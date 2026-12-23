#!/usr/bin/env python3
"""Check that the engine builds every string pack that packaging will keep.

Run python3 tests/locale_packs_test.py. Needs gn, ninja, bash and git, no build.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CHROMIUM = ROOT / "backend/chromium"
GN = shutil.which("gn") or ROOT / "backend/depot_tools/gn"
NINJA = shutil.which("ninja") or CHROMIUM / "third_party/ninja/ninja"
CONTROLS = ("VIMBROWSER_KEEP_LOCALES", "VIMBROWSER_PRUNE_LOCALES", "GN_DEFINES", "GN_ARGUMENTS")
GENDERS = ("", "_FEMININE", "_MASCULINE", "_NEUTER")
LISTS = "only_pak_locales platform_pak_locales supported_platform_locales".split()

# One real string target, repacked for each locale as //chrome does. It also
# names its own locales, as //cef:cef_strings does.
PROJECT = """
import("//tools/grit/repack.gni")
grit_strings("strings") {
  source = "ui/strings/app_locale_settings.grd"
  outputs = [ "grit/app_locale_settings.h" ]
  output_prefix = "app_locale_settings_"
  if (only_pak_locales != []) {
    locales = supported_platform_locales
  }
  resource_ids = ""
}
repack_locales("packs") {
  source_patterns = [ "$target_gen_dir/app_locale_settings_" ]
  input_locales = platform_pak_locales
  output_locales = platform_pak_locales
  output_dir = "$root_out_dir/locales"
  deps = [ ":strings" ]
}
group("default") {
  deps = [ ":packs" ]
}
"""

# Settings, and the packs to build ("all" for every supported locale).
DEFAULT = ["en-US", "en-GB"]
CASES = {
    "default": ({}, DEFAULT),
    "empty": ({"VIMBROWSER_KEEP_LOCALES": ""}, DEFAULT),
    "same as default": ({"VIMBROWSER_KEEP_LOCALES": "en-US,en-GB"}, DEFAULT),
    "one": ({"VIMBROWSER_KEEP_LOCALES": "en-US"}, ["en-US"]),
    "custom": ({"VIMBROWSER_KEEP_LOCALES": "en-US,es,es-419,pt-BR"},
               ["en-US", "es", "es-419", "pt-BR"]),
    "without en-US": ({"VIMBROWSER_KEEP_LOCALES": "de"}, ["en-US", "de"]),
    "untidy": ({"VIMBROWSER_KEEP_LOCALES": " de, en-US,,de ,fr"}, ["en-US", "de", "fr"]),
    "only commas": ({"VIMBROWSER_KEEP_LOCALES": ","}, ["en-US"]),
    "full": ({"VIMBROWSER_PRUNE_LOCALES": "0"}, "all"),
    "full, keep ignored": ({"VIMBROWSER_PRUNE_LOCALES": "0",
                            "VIMBROWSER_KEEP_LOCALES": "de"}, "all"),
    "GN_DEFINES": ({"GN_DEFINES": 'only_pak_locales=["en-US","ja"]'}, ["en-US", "ja"]),
    "GN_DEFINES full": ({"GN_DEFINES": "only_pak_locales=[]"}, "all"),
    "other GN_DEFINES": ({"GN_DEFINES": "symbol_level=1"}, DEFAULT),
}


class LocalePacks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.temp = Path(temp.name)
        # The scripts ask uname which platform they are on.
        for system, machine in (("Linux", "x86_64"), ("Darwin", "arm64")):
            fake = cls.temp / system / "uname"
            fake.parent.mkdir()
            fake.write_text(f'#!/bin/sh\n[ "$1" = -m ] && echo {machine} || echo {system}\n')
            fake.chmod(0o755)
        # The cache key hashes the engine tree, so give it a small one.
        repo = cls.temp / "repo"
        (repo / "backend/chromium").mkdir(parents=True)
        (repo / "backend/chromium/source").touch()
        shutil.copytree(ROOT / "scripts", repo / "scripts")
        for command in (["init", "-q"], ["add", "backend"],
                        ["-c", "user.name=test", "-c", "user.email=test@localhost",
                         "-c", "commit.gpgsign=false", "commit", "-qm", "test"]):
            subprocess.run(["git", "-C", repo, *command], check=True)
        cls.scripts = repo / "scripts"
        # A GN project with the real locale list, templates and one string file.
        tree = cls.temp / "gn"
        files = {
            ".gn": 'buildconfig = "//config.gn"\nscript_executable = "python3"\n',
            "config.gn": "declare_args() {\n  is_mac = false\n}\nis_apple = is_mac\n"
                         "is_linux = !is_mac\nis_ios = false\nis_android = false\n"
                         "is_chromeos = false\nis_official_build = false\n"
                         "is_asan = false\nTESTONLY_AND_VISIBILITY = [ \"testonly\", \"visibility\" ]\n"
                         "target_os = current_os\n"
                         'set_defaults("source_set") {\n  configs = []\n}\n'
                         'set_default_toolchain("//tc:t")\n',
            "tc/BUILD.gn": 'toolchain("t") {\n'
                           '  tool("stamp") {\n    command = "touch {{output}}"\n  }\n'
                           '  tool("copy") {\n    command = "cp {{source}} {{output}}"\n  }\n}\n',
            "BUILD.gn": 'import("//build/config/locales.gni")\n' +
                        "".join(f'print("{name}", {name})\n' for name in LISTS) +
                        PROJECT,
            "build/config/chromeos/ui_mode.gni": "",
            "build/config/compiler/BUILD.gn": 'config("wexit_time_destructors") {\n}\n',
            "build/config/compiler/compiler.gni": "",
            "build/config/compute_inputs_for_analyze.gni": "compute_inputs_for_analyze = false\n",
            "build/config/python.gni": 'template("action_with_pydeps") {\n'
                                       "  action(target_name) {\n"
                                       '    forward_variables_from(invoker, "*")\n  }\n}\n',
            "build/config/sanitizers/sanitizers.gni": "",
            "build/toolchain/gcc_toolchain.gni": "enable_resource_allowlist_generation = false\n",
            "tools/grit/grit_args.gni": 'grit_args = [ "-t", "linux" ]\n',
            "build/config/locales.gni":
                (ROOT / "backend/chromium/build/config/locales.gni").read_text(),
        }
        for name, text in files.items():
            (tree / name).parent.mkdir(parents=True, exist_ok=True)
            (tree / name).write_text(text)
        for name in ("tools/grit/grit", "tools/grit/grit.py", "tools/grit/pak_util.py",
                     "tools/grit/grit_rule.gni", "tools/grit/repack.gni",
                     "tools/gritsettings/startup_resources_mac.txt",
                     "ui/strings/app_locale_settings.grd", "ui/strings/translations"):
            (tree / name).parent.mkdir(parents=True, exist_ok=True)
            (tree / name).symlink_to(CHROMIUM / name)
        cls.tree = tree
        cls.everything = cls.gn("all", "enable_pseudolocales=false\n")["supported_platform_locales"]

    @classmethod
    def script(cls, name, *args, system="Linux", **settings):
        env = {key: value for key, value in os.environ.items() if key not in CONTROLS}
        env["PATH"] = f"{cls.temp / system}:{env['PATH']}"
        return subprocess.run([cls.scripts / name, *args], env=env | settings, check=True,
                              text=True, stdout=subprocess.PIPE,
                              stderr=subprocess.DEVNULL).stdout

    @classmethod
    def gn(cls, name, args):
        out = cls.tree / "out" / re.sub(r"\W", "_", name)
        out.mkdir(parents=True)
        (out / "args.gn").write_text(args)
        # depot_tools resolves the pinned GN binary from the current checkout.
        run = subprocess.run([GN, "gen", out, "--root=" + str(cls.tree)], cwd=CHROMIUM, text=True,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if run.returncode:
            raise RuntimeError(run.stdout)
        return {key: re.findall(r'"([^"]+)"', value) for key, value in
                re.findall(r"^(\w+) (\[.*\])$", run.stdout, re.M)}

    def test_build_matches_packaging(self):
        self.assertGreater(len(self.everything), 50)
        for name, (settings, expected) in CASES.items():
            with self.subTest(name):
                got = self.gn(name, self.script("build-chromium-cef.sh", "--print-args", **settings))
                built = got["platform_pak_locales"]
                self.assertEqual(built, self.everything if expected == "all" else expected)
                # What the browser knows about is not narrowed.
                self.assertEqual(got["supported_platform_locales"], self.everything)
                if "GN_DEFINES" in settings:
                    continue
                # Packaging must find every pack it would keep from a full build.
                kept = {}
                for source, locales in (("full", self.everything), ("built", built)):
                    root = self.temp / "packs" / re.sub(r"\W", "_", name) / source
                    (root / "locales").mkdir(parents=True)
                    for locale in locales:
                        for gender in ("", "_FEMININE"):
                            (root / "locales" / f"{locale}{gender}.pak").touch()
                    self.script("slim-cef-runtime.sh", root, **settings)
                    kept[source] = {p.name for p in (root / "locales").iterdir()}
                self.assertEqual(kept["full"], kept["built"])
                # en-US is always built, but kept only if asked for.
                self.assertEqual({name.split(".")[0].split("_")[0] for name in kept["full"]}
                                 | {"en-US"}, set(built) | {"en-US"})

    def test_templates_build_the_same_list(self):
        # The strings end up under lproj directories on macOS.
        for name, args, locales in (
                ("templates default", 'only_pak_locales=["en-US","en-GB"]', DEFAULT),
                ("templates custom", 'only_pak_locales=["en-US","es-419","he"]',
                 ["en-US", "es-419", "he"]),
                ("templates full", "", self.everything),
                ("templates mac", "is_mac=true", self.everything)):
            with self.subTest(name):
                self.gn(name, "enable_pseudolocales=false\n" + args)
                out = self.tree / "out" / name.replace(" ", "_")
                run = subprocess.run([NINJA, "-C", out, "-j8", "default"], text=True,
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
                self.assertEqual(run.returncode, 0, run.stdout[-2000:])
                self.assertEqual({p.name for p in (out / "locales").glob("*.pak")},
                                 {locale + gender + ".pak" for locale in locales
                                  for gender in GENDERS})

    def test_unknown_locale_is_an_error(self):
        args = self.script("build-chromium-cef.sh", "--print-args",
                           VIMBROWSER_KEEP_LOCALES="en-US,xx")
        with self.assertRaisesRegex(RuntimeError, "does not support xx"):
            self.gn("unknown", args)

    def test_macos_builds_every_locale(self):
        for name, (settings, _) in CASES.items():
            if "GN_DEFINES" not in settings:
                args = self.script("build-chromium-cef.sh", "--print-args", system="Darwin",
                                   **settings)
                self.assertNotIn("only_pak_locales", args, name)

    def test_cache_key_follows_the_packs(self):
        keys = {name: self.script("backend-cache.sh", "key", **settings).strip()
                for name, (settings, _) in CASES.items()}
        again = self.script("backend-cache.sh", "key").strip()
        self.assertTrue(all(re.fullmatch("[0-9a-f]{32}", key) for key in keys.values()), keys)
        self.assertEqual(keys["default"], again)
        self.assertEqual(keys["default"], keys["empty"])
        self.assertEqual(keys["default"], keys["same as default"])
        for one, (_, packs) in CASES.items():
            for two, (_, others) in CASES.items():
                if packs != others:
                    self.assertNotEqual(keys[one], keys[two], (one, two))


if __name__ == "__main__":
    unittest.main()
