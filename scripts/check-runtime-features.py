#!/usr/bin/env python3
"""Compare fixed runtime features with a control revision, without a build.

Features with one value for the life of the browser are generated as constants
(see "Fixed Features" in RuntimeEnabledFeatures.md). For Linux and macOS this
generates both revisions' features and IDL database and checks that:
  * every feature has the same value by default, with experimental features on,
    and after enabling or disabling any other feature by either kind of switch,
  * a switch naming a fixed feature changes nothing,
  * every IDL construct is exposed under exactly the same conditions,
  * stylesheets ask only for features that exist.
A feature that is gone counts as fixed to its old default: what it guarded must
be exposed exactly as before if it was on, and may be gone if it was off.

    python3 scripts/check-runtime-features.py [--control REV] [--list FILE]

--list writes the fixed features and the switches that no longer apply. Needs
clang++ or c++ for one small program.
"""

import argparse
import concurrent.futures
import importlib.util
import itertools
import json
import os
import pathlib
import random
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
CHROMIUM = "backend/chromium"
SRC = ROOT / CHROMIUM
BLINK = "third_party/blink/renderer"
JSON5 = f"{BLINK}/platform/runtime_enabled_features.json5"
# The last revision with entries for the features that are always on.
CONTROL = "6fc79cd5d4"
# Members without a condition of their own that did nothing: they took, or were
# used only by, something behind a feature that was off and is gone.
UNUSED_MEMBERS = {
    "TrustedTypePolicyOptions.createParserOptions": "DocumentPatching",
    "VideoEncoderEncodeOptions.referenceBuffers": "WebCodecsVideoEncoderBuffers",
    "VideoEncoderEncodeOptions.updateBuffer": "WebCodecsVideoEncoderBuffers",
}
# An interface without [Exposed], so on no global scope, that only code behind
# a feature that was off and is gone made objects of.
UNEXPOSED = {"CanvasPaintEvent": "CanvasDrawElement"}
# Global scopes no page could make: V8's harmony_shadow_realm flag was off.
UNUSED_SCOPES = {"ShadowRealmGlobalScope"}
# Interfaces that neither product compiled: enable_compute_pressure was false.
UNBUILT = {"PressureObserver", "PressureRecord"}
PLATFORMS = {"linux": "IS_LINUX", "mac": "IS_MAC"}

STUBS = {
    "build/build_config.h": "",
    "base/notreached.h": "",
    "base/gtest_prod_util.h": "",
    "base/debug/crash_logging.h": "",
    "base/debug/dump_without_crashing.h": "",
    "base/memory/protected_memory.h": """
#pragma once
#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#define BUILDFLAG(x) (x)
#define DECLARE_PROTECTED_DATA
#define DEFINE_PROTECTED_DATA
#define DLOG(x) std::ostringstream()
#define DCHECK(x) std::ostringstream()
#define SCOPED_CRASH_KEY_STRING64(a, b, c)
#define BASE_DECLARE_FEATURE(x) extern const base::Feature x
#define BASE_FEATURE(x, name, state) const base::Feature x{name, state}
namespace base {
template <class T> struct ProtectedMemory {
  T value;
  T operator*() const { return value; }
};
struct ProtectedMemoryInitializer {
  template <class T>
  ProtectedMemoryInitializer(ProtectedMemory<T>& m, T v) { m.value = v; }
};
struct AutoWritableMemory {
  ProtectedMemory<bool>& m;
  explicit AutoWritableMemory(ProtectedMemory<bool>& m) : m(m) {}
  bool& GetProtectedData() { return m.value; }
};
enum State { FEATURE_DISABLED_BY_DEFAULT, FEATURE_ENABLED_BY_DEFAULT };
struct Feature { const char* name; State state; };
struct FeatureList {
  static inline std::map<std::string, bool> overrides;
  static std::optional<bool> GetStateIfOverridden(const Feature& f) {
    auto i = overrides.find(f.name);
    return i == overrides.end() ? std::nullopt : std::optional(i->second);
  }
  static bool IsEnabled(const Feature& f) {
    return GetStateIfOverridden(f).value_or(f.state);
  }
};
namespace debug { inline void DumpWithoutCrashing() {} }
}  // namespace base
""",
    "base/feature_list.h": '#include "base/memory/protected_memory.h"\n',
    "third_party/blink/public/common/common_export.h":
        "#define BLINK_COMMON_EXPORT\n",
    "third_party/blink/public/common/features.h":
        '#include "third_party/blink/public/common/features_generated.h"\n',
    f"{BLINK}/platform/platform_export.h": "#define PLATFORM_EXPORT\n",
    f"{BLINK}/platform/runtime_feature_state/"
    "runtime_feature_state_override_context.h": "",
    "third_party/blink/public/mojom/origin_trials/"
    "origin_trial_feature.mojom-shared.h": "",
    f"{BLINK}/platform/wtf/allocator/allocator.h":
        "#define STATIC_ONLY(x) x() = delete\n",
    f"{BLINK}/platform/wtf/text/wtf_string.h": "",
}

DRIVER = """
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstdio>
#include <functional>
#include "third_party/blink/common/features_generated.cc"
#include "third_party/blink/renderer/platform/runtime_enabled_features.cc"
namespace blink {
class WebRuntimeFeatures {
 public:
  using F = RuntimeEnabledFeatures;
  static void Read(char* out) { %(reads)s }
  // Starts from the state content/child/runtime_features.cc would leave.
  static void Run(const char* label, std::function<void()> early,
                  std::function<void()> late) {
    static char* out = static_cast<char*>(
        mmap(nullptr, 65536, PROT_READ | PROT_WRITE,
             MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    fflush(stdout);
    if (!fork()) {
      early();
      F::UpdateStatusFromBaseFeatures();
      late();
      Read(out);
      _exit(0);
    }
    int status;
    wait(&status);
    if (status) _exit(1);
    printf("%%s\\t%%s\\n", label, out);
  }
  static void Main() {
    auto nothing = [] {};
    Run("default", nothing, nothing);
    Run("experimental", [] { F::SetExperimentalFeaturesEnabled(true); },
        nothing);
    Run("test", [] { F::SetExperimentalFeaturesEnabled(true);
                     F::SetTestFeaturesEnabled(true); }, nothing);
    Run("no-trials", [] { F::SetOriginTrialControlledFeaturesEnabled(false); },
        nothing);
    static const char* const names[] = {%(names)s};
    for (const char* name : names) {
      for (bool on : {false, true}) {
        std::string label = std::string(on ? "+" : "-") + name;
        Run(("blink" + label).c_str(), nothing,
            [&] { F::SetFeatureEnabledFromString(name, on); });
        Run(("base" + label).c_str(),
            [&] { base::FeatureList::overrides[name] = on; }, nothing);
      }
    }
  }
};
}  // namespace blink
int main() { blink::WebRuntimeFeatures::Main(); }
"""


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def control_tree(revision, tree):
    """Check out what the generators read from the control revision."""
    archive = subprocess.run(
        ["git", "archive", f"{revision}:{CHROMIUM}", f"{BLINK}/bindings/scripts",
         f"{BLINK}/build/scripts", f":(glob){BLINK}/**/*.idl",
         f":(glob){BLINK}/bindings/*.gni", JSON5,
         JSON5.replace(".json5", ".override.json5")],
        cwd=ROOT, check=True, stdout=subprocess.PIPE).stdout
    subprocess.run(["tar", "x", "-C", tree], input=archive, check=True)
    for path in ("third_party/jinja2", "third_party/markupsafe",
                 "third_party/ply", "third_party/pyjson5", "third_party/mako",
                 "tools/idl_parser"):
        if (SRC / path).exists():
            (tree / path).parent.mkdir(parents=True, exist_ok=True)
            (tree / path).symlink_to(SRC / path)


def features_worker(tree, platform, out):
    """Generate, compile and run a tree's features; print values as JSON."""
    scripts = tree / BLINK / "build/scripts"
    sys.path[:0] = [str(scripts), str(tree / "third_party/pyjson5/src"),
                    str(tree / "third_party")]
    import make_runtime_features as features
    # Older revisions also write a file here.
    (out / BLINK / "build/scripts").mkdir(parents=True)
    writer = features.RuntimeFeatureWriter([str(tree / JSON5)],
                                           str(out / BLINK / "platform"))
    names = sorted(str(f["name"]) for f in writer._features)
    fixed = {str(f["name"]): f["fixed_value"] for f in writer._features
             if f.get("fixed_value") is not None}

    def generate(script, directory, *extra):
        # The generators find their templates from the working directory.
        subprocess.run([sys.executable, "-B", str(scripts / script),
                        str(tree / JSON5), "--output_dir", str(out / directory),
                        *extra], check=True,
                       env={**os.environ, "PYTHONPATH":
                            str(tree / "third_party/pyjson5/src")})

    generate("make_runtime_features.py", f"{BLINK}/platform")
    generate("make_runtime_features_for_public.py", "third_party/blink/public")
    generate("make_common_features.py", "third_party/blink/common")

    for path, text in STUBS.items():
        (out / path).parent.mkdir(parents=True, exist_ok=True)
        (out / path).write_text(text)
    both = "".join(f"bool Is{n}Force{x}() const {{ return false; }}\n"
                   for n in names for x in ("Enabled", "Disabled"))
    (out / BLINK / "platform/feature_context.h").write_text(
        "#pragma once\nnamespace blink {\n"
        "namespace mojom::blink { enum class OriginTrialFeature {"
        + ",".join(f"k{n}" for n in names) + "}; }\n"
        "struct OverrideContext {\n" + both + "};\n"
        "class FeatureContext { public:\n"
        "OverrideContext* GetRuntimeFeatureStateOverrideContext() const "
        "{ return nullptr; }\n"
        "bool FeatureEnabled(mojom::blink::OriginTrialFeature) const "
        "{ return false; }\n};\n}\n")
    (out / "main.cc").write_text(DRIVER % {
        "reads": "\n".join(f"*out++ = '0' + F::{n}Enabled(nullptr);"
                           for n in names),
        "names": ",".join(f'"{n}"' for n in names)})
    compiler = shutil.which("clang++") or "c++"
    subprocess.run([compiler, "-std=c++20", "-O0", "-w",
                    f"-D{PLATFORMS[platform]}=1", f"-I{out}",
                    str(out / "main.cc"), "-o", str(out / "main")], check=True)
    lines = subprocess.run([str(out / "main")], check=True, text=True,
                           stdout=subprocess.PIPE).stdout.splitlines()
    return {"names": names, "fixed": fixed,
            "states": dict(line.split("\t") for line in lines)}


def exposure_worker(tree, platform, out):
    """Print a tree's exposure condition for every IDL construct as JSON."""
    lists = load(ROOT / "scripts/check-blink-bindings.py", "bindings_check")
    lists.BINDINGS = tree / BLINK / "bindings"
    module_idls, _ = lists.module_surface(platform == "mac")
    scripts = tree / BLINK / "bindings/scripts"
    out.mkdir(parents=True, exist_ok=True)

    def run(script, *args):
        subprocess.run([sys.executable, "-B", str(scripts / script),
                        *map(str, args)], cwd=tree, check=True)

    pickles = []
    for component, idls in (("core", lists.core_idls()),
                            ("modules", module_idls)):
        listing = out / f"{component}.list"
        listing.write_text(" ".join(idls))
        pickles.append(out / f"{component}.pickle")
        run("collect_idl_files.py", "--idl_list_file", listing, "--component",
            component, "--output", pickles[-1])
    database = out / "database.pickle"
    run("build_web_idl_database.py", "--output", database,
        "--runtime_enabled_features", tree / JSON5, "--", *pickles)

    sys.path.insert(0, str(scripts))
    import web_idl
    from bind_gen.codegen_expr import expr_from_exposure, expr_or
    db = web_idl.Database.read_from_file(str(database))
    result = {}

    def add(key, *exposures, global_names=None):
        for selector in (False, True):
            result[f"{key} {selector}"] = str(expr_or([expr_from_exposure(
                exposure, global_names=global_names,
                may_use_feature_selector=selector) for exposure in exposures]))

    for x in itertools.chain(db.interfaces, db.namespaces,
                             db.callback_interfaces):
        name = str(x.identifier)
        add(name, x.exposure)
        scopes = [None]
        if "Global" in x.extended_attributes:
            scopes.append(x.extended_attributes.values_of("Global"))
        for kind in ("attributes", "constants", "constructor_groups",
                     "legacy_factory_function_groups", "operation_groups",
                     "exposed_constructs", "legacy_window_aliases"):
            for member in getattr(x, kind, None) or ():
                key = f"{name}.{member.identifier} {kind}"
                # Any exposed overload exposes the name, as in the installers.
                overloads = (list(member) if hasattr(member, "__iter__")
                             else [member])
                for scope in scopes:
                    add(f"{key} {scope}", *(x.exposure for x in overloads),
                        global_names=scope)
                for i, overload in enumerate(overloads):
                    add(f"{key} #{i}", overload.exposure)
    for x in db.dictionaries:
        result[f"{x.identifier} dictionary"] = "true"
        for member in x.own_members:
            add(f"{x.identifier}.{member.identifier} dictionary",
                member.exposure)
    return result


TOKEN = re.compile(r"RuntimeEnabledFeatures::(\w+)Enabled\([^()]*\)|"
                   r"\$\{\w+\}(?:(?:->|\.)\w+(?:\([^()]*\))?)?")


def same_condition(control, new, fixed):
    """Whether two C++ conditions agree, given the fixed features."""
    variables = {}

    def to_python(text):
        def name(match):
            if match[1] in fixed:
                return str(fixed[match[1]])
            if match[0] == "${feature_selector}.IsAll()":
                return "True"
            if match[0] == "${execution_context}->IsShadowRealmGlobalScope()":
                return "False"
            return variables.setdefault(match[0], f"v{len(variables)}")
        text = TOKEN.sub(name, text)
        text = text.replace("&&", " and ").replace("||", " or ")
        text = re.sub(r"!(?!=)", " not ", text)
        text = re.sub(r"\btrue\b", "True", re.sub(r"\bfalse\b", "False", text))
        return compile(text.strip(), text, "eval")

    if control == new:
        return True
    pair = [to_python(control), to_python(new)]
    count = len(variables)
    rows = (itertools.product((False, True), repeat=count) if count <= 12 else
            ([random.random() < .5 for _ in range(count)] for _ in range(4096)))
    for row in rows:
        scope = dict(zip(variables.values(), row))
        if bool(eval(pair[0], scope)) != bool(eval(pair[1], scope)):
            return False
    return True


def stylesheet_problems(names):
    """@supports blink-feature(NAME) is false, silently, for an unknown name."""
    return [f"{path.relative_to(SRC)} asks for the unknown feature {name}"
            for path in sorted((SRC / BLINK).rglob("*.css"))
            for name in sorted(set(re.findall(r"blink-feature\((\w+)\)",
                                              path.read_text())))
            if name not in names]


def compare_features(platform, control, new):
    problems = []
    fixed = new["fixed"]
    values = [dict(zip(x["names"], x["states"]["default"]))
              for x in (control, new)]
    problems += stylesheet_problems(values[1])
    names = [n for n in new["names"] if n in values[0]]

    def common(side, state):
        keep = set(names)
        return "".join(x for n, x in zip(side["names"], state) if n in keep)

    def differ(a, b):
        return [n for n, x, y in zip(names, a, b) if x != y]

    default = common(control, control["states"]["default"])
    applied = {}
    for label, state in control["states"].items():
        if label not in new["states"]:
            continue
        before, after = common(control, state), common(new, new["states"][label])
        kind, sign, name = re.fullmatch(r"(\w+?|no-trials)(?:([+-])(\w+))?",
                                        label).groups()
        if name in fixed:
            changed = differ(default, before)
            if changed:
                applied.setdefault(name, {})[kind + sign] = changed
            if new["states"][label] != new["states"]["default"]:
                problems.append(f"{label} still has an effect")
        elif label == "test":
            # Only the test switch turns on features that are fixed off.
            others = set(differ(before, after)) - set(fixed)
            if others:
                applied["(others the test switch changed)"] = {
                    label: sorted(others)}
        elif before != after:
            problems.append(f"{label}: {' '.join(differ(before, after))}")
    for name, value in fixed.items():
        if default[names.index(name)] != str(int(value)):
            problems.append(f"{name} is fixed to {value}, was not")
    return problems, applied


def compare_exposure(control, new, fixed, defaults):
    # Only constructs that no page could see may go. A member's own condition
    # leaves out its interface's, and a dictionary that is gone as a whole was
    # seen only through the constructs that took it, which are checked here too.
    def unseen(key):
        owner, member, _ = re.fullmatch(r"(\w+)(\.\w*)?( .*)", key).groups()
        if owner in UNUSED_SCOPES | UNBUILT or (
                "exposed_constructs" in key and (member or "")[1:] in UNBUILT):
            return True
        if defaults.get(UNEXPOSED.get(owner)) is False:
            return True
        if f"{owner} dictionary" in control:
            return f"{owner} dictionary" not in new or bool(member) and (
                defaults.get(UNUSED_MEMBERS.get(owner + member)) is False or
                same_condition(control[key], "false", defaults))
        # An interface's name on a global scope counts by that scope's own
        # condition, the key with the scope's names, which is checked as well.
        if re.search(r" exposed_constructs (None|#\d+) ", key) and any(
                x.startswith(f"{owner}{member} exposed_constructs [")
                or x.startswith(f"{owner}{member} exposed_constructs (")
                for x in control):
            return True
        selector = key.rsplit(" ", 1)[1]
        return any(same_condition(control[x], "false", defaults)
                   for x in (key, f"{owner} {selector}"))

    problems = [f"construct added: {x}" for x in sorted(set(new) - set(control))]
    problems += [f"removed construct was exposed: {x}"
                 for x in sorted(set(control) - set(new))
                 if not unseen(x)]
    simpler = 0
    for key in sorted(set(control) & set(new)):
        simpler += control[key] != new[key]
        if not same_condition(control[key], new[key], fixed):
            problems.append(f"{key}:\n  control {control[key]}\n"
                            f"  new     {new[key]}")
    return problems, simpler


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--control", default=CONTROL)
    parser.add_argument("--list", type=pathlib.Path)
    parser.add_argument("--worker", nargs=4, help=argparse.SUPPRESS)
    args = parser.parse_args()
    sys.dont_write_bytecode = True
    if args.worker:
        kind, tree, platform, out = args.worker
        worker = {"features": features_worker, "exposure": exposure_worker}
        out = pathlib.Path(out)
        result = worker[kind](pathlib.Path(tree), platform, out / "gen")
        (out / "result.json").write_text(json.dumps(result))
        return

    with tempfile.TemporaryDirectory() as temp:
        temp = pathlib.Path(temp)
        trees = {"control": temp / "tree", "new": SRC}
        trees["control"].mkdir()
        control_tree(args.control, trees["control"])

        def work(job):
            out = temp / "-".join(job)
            out.mkdir()
            kind, side, platform = job
            subprocess.run([sys.executable, "-B", __file__, "--worker", kind,
                            str(trees[side]), platform, str(out)], check=True)
            return json.loads((out / "result.json").read_text())

        jobs = list(itertools.product(("features", "exposure"), trees,
                                      PLATFORMS))
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            running = [pool.submit(work, job) for job in jobs]
            try:
                results = {job: x.result() for job, x in zip(jobs, running)}
            except subprocess.CalledProcessError:
                pool.shutdown(cancel_futures=True)
                raise SystemExit("a generator failed, see above")

    failed = False
    for platform in PLATFORMS:
        new = results["features", "new", platform]
        fixed = new["fixed"]
        problems, applied = compare_features(
            platform, results["features", "control", platform], new)
        before = results["features", "control", platform]
        defaults = {name: value == "1" for name, value in
                    zip(before["names"], before["states"]["default"])}
        gone = {name: value for name, value in defaults.items()
                if name not in new["names"]}
        more, simpler = compare_exposure(
            results["exposure", "control", platform],
            results["exposure", "new", platform], fixed | gone, defaults)
        problems += more
        constructs = len(results["exposure", "new", platform]) // 2
        print(f"{platform}: {len(fixed)} fixed features "
              f"({sum(fixed.values())} on), {len(gone)} gone "
              f"({sum(gone.values())} were on), {len(new['states'])} switch "
              f"settings, {constructs} exposure conditions "
              f"({simpler // 2} simpler): {len(problems)} problems")
        for problem in problems[:40]:
            print(" ", problem)
        failed |= bool(problems)
        if platform == "linux":
            linux = fixed, applied
        elif fixed != linux[0]:
            print("  fixed features differ between Linux and macOS")
            failed = True
    if args.list:
        write_list(args.list, *linux)
    sys.exit(failed)


def write_list(path, fixed, applied):
    lines = ["# feature  value  switches that applied before: blink = "
             "--enable/disable-blink-features,",
             "# base = --enable/disable-features. In brackets: other features "
             "the switch changed."]
    extra = applied.pop("(others the test switch changed)", {}).get("test")
    if extra:
        lines.append("# --enable-blink-test-features also no longer turns on: "
                     + " ".join(extra))
    for name, value in sorted(fixed.items()):
        effects = []
        for switch, changed in applied.get(name, {}).items():
            others = [n for n in changed if n != name]
            effects.append(switch + (f" [{' '.join(others)}]" if others else ""))
        lines.append(f"{name}  {'on' if value else 'off'}  "
                     f"{', '.join(effects) or 'none'}")
    path.write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
