#!/usr/bin/env python3
"""Check Blink's Web IDL surface and generated-file lists without a build.

Reads the IDL lists straight from the .gni files and builds the IDL database
for the Linux (no WebGPU) and macOS (WebGPU) surfaces. Checks that:
  * each listed .idl file exists and the whole surface resolves,
  * the V8 sources listed for the build are exactly those the generator writes,
  * the groups in binding_groups.gni only name sources that can share a file,
  * the interfaces in SAMPLES generate, without usage counters, logging or
    errors thrown inline instead of by generated_code_helper.h,
  * everything the V8 context snapshot tool would install is in its table of
    external references. A callback missing there crashes the tool.

    python3 scripts/check-blink-bindings.py [--platform linux|mac] [--keep DIR]
"""

import argparse
import concurrent.futures
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "backend/chromium"
BINDINGS = SRC / "third_party/blink/renderer/bindings"
MODULES = "third_party/blink/renderer/modules"
FEATURES = SRC / "third_party/blink/renderer/platform/runtime_enabled_features.json5"
BASE_BINDINGS = "third_party/blink/renderer/bindings"
# The interfaces in type_info_table of v8_context_snapshot_impl.cc.
SNAPSHOT = ("Window", "WindowProperties", "HTMLDocument", "Document", "Node",
            "EventTarget")
SAMPLES = SNAPSHOT + ("HTMLInputElement", "HTMLIFrameElement", "Storage",
                      "Geolocation", "AudioContext")
# The counters left are for access checks that refuse a cross-origin caller.
BANNED = re.compile(r"UseCounter::Count\((?!.*kCrossOrigin).*|"
                    r"CountWebDXFeature\(|ActivityLogger|"
                    r"V8ThrowException::Throw\w+")
# Sources compiled together must not open a callback namespace for each other.
SHARED_NAMESPACE = re.compile(r"using namespace \w+;\s*\}  // namespace *\n")
IDL_KEYS = ("interfaces", "dictionaries", "enumerations", "callback_functions",
            "callback_interfaces", "namespaces", "supplements")


KINDS = {
    "interface": ("interfaces", "extra_interfaces"),
    "dictionary": ("dictionaries", "extra_dictionaries"),
    "enumeration": ("enumerations", "extra_enumerations"),
    "callback_function": ("callback_functions", "extra_callback_functions"),
    "callback_interface": ("callback_interfaces", "extra_callback_interfaces"),
    "namespace": ("namespaces",),
    "async_iterator": ("async_iterators",),
    "sync_iterator": ("sync_iterators",),
    "observable_array": ("observable_arrays",),
    "union": ("unions",),
}


def without_comments(path):
    return re.sub(r"#.*", "", path.read_text())


def core_idls():
    text = without_comments(BINDINGS / "idl_in_core.gni")
    body = re.search(r"static_idl_files_in_core = \[(.*?)\]", text, re.S)[1]
    return re.findall(r'"//([^"]+\.idl)"', body)


def module_scopes(text):
    """Yield (block condition, {key: value}) for each manifest entry."""
    for match in re.finditer(r'\{\s*name = "(\w+)"(.*?)\n\s*\},', text, re.S):
        scope = {"name": match[1]}
        for key, value in re.findall(r"(\w+) = (\[.*?\]|\"[^\"]*\")", match[2], re.S):
            strings = re.findall(r'"([^"]*)"', value)
            scope[key] = strings if value.startswith("[") else strings[0]
        yield scope


def module_surface(mac):
    """Return the module IDL files and the listed (kind, component, name)s."""
    idls, listed = [], set()
    text = without_comments(BINDINGS / "module_manifest.gni")
    shared = without_comments(BINDINGS / "module_bindings.gni")
    for kind, keys in KINDS.items():
        match = re.search(rf"^_{keys[0]} = \[(.*?)\]", shared, re.S | re.M)
        listed |= {(kind, "modules", name)
                   for name in re.findall(r'"([^"]+)"', match[1])}
    for scope in module_scopes(text):
        # Compute Pressure is off in both products and WebGPU is macOS only.
        if scope["name"] == "compute_pressure" or (scope["name"] == "webgpu"
                                                   and not mac):
            continue
        base = scope.get("idl_root", f"//{MODULES}/{scope['name']}")[2:]
        for key in IDL_KEYS:
            idls += [f"{base}/{idl}.idl" for idl in scope.get(key, [])]
        for kind, keys in KINDS.items():
            listed |= {(kind, "modules", name.rsplit("/", 1)[-1])
                       for key in keys for name in scope.get(key, [])}
    if not mac:
        idls.append(f"{MODULES}/canvas/rendering_contexts.idl")
    return idls, listed


def core_listed(mac):
    text = without_comments(BINDINGS / "generated_in_core.gni")
    listed = set()
    for kind in KINDS:
        for body in re.findall(
                rf"^generated_{kind}_sources_in_core \+?= \[(.*?)\]", text,
                re.S | re.M):
            listed |= {(kind, "core", name)
                       for name in re.findall(r"/v8_(\w+)\.h\"", body)}
    if mac:
        # WebGPU is the only module that adds unions to core.
        manifest = without_comments(BINDINGS / "module_manifest.gni")
        for body in re.findall(r"blink_module_core_unions = \[(.*?)\]",
                               manifest, re.S):
            listed |= {("union", "core", name)
                       for name in re.findall(r'"([^"]+)"', body)}
    return listed


def group_problems(listed):
    """Return why a source in binding_groups.gni cannot be compiled there."""
    text = without_comments(BINDINGS / "binding_groups.gni")
    problems = []
    kinds = {(component, name): kind for kind, component, name in listed}
    for component in ("core", "modules"):
        body = re.search(rf"^{component}_binding_groups = \[\n(.*?)^\]", text,
                         re.S | re.M)[1]
        names = re.findall(r'"(\w+)"', body)
        problems += [f"{component} groups list {name} twice"
                     for name in sorted({x for x in names if names.count(x) > 1})]
        for name in names:
            kind = kinds.get((component, name))
            if kind in (None, "dictionary"):
                problems.append(f"{component} groups list {name}, which is "
                                f"{'not built here' if kind is None else kind}")
    return problems


def generate(database, out):
    """Generate SAMPLES and return every (kind, component, name) output."""
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(BINDINGS / "scripts"))
    import bind_gen
    import web_idl
    from bind_gen import interface as interface_gen
    from bind_gen.path_manager import PathManager

    bind_gen.init(web_idl_database_path=str(database), root_src_dir=str(SRC),
                  root_gen_dir=str(out), component_reldirs={
                      web_idl.Component(name): f"{BASE_BINDINGS}/{name}/v8/"
                      for name in ("core", "modules")})
    db = bind_gen.package_initializer.package_initializer().web_idl_database()
    definitions = {
        "async_iterator": [x.async_iterator for x in db.interfaces],
        "sync_iterator": [x.sync_iterator for x in db.interfaces],
        "callback_function": db.callback_functions,
        "callback_interface": db.callback_interfaces,
        "dictionary": db.dictionaries,
        "enumeration": db.enumerations,
        "interface": db.interfaces,
        "namespace": db.namespaces,
        "observable_array": db.observable_arrays,
        "union": db.union_types,
    }
    outputs = set()
    for kind, items in definitions.items():
        for item in filter(None, items):
            # Both are unified into EventHandlerNonNull.
            if item.identifier in ("OnErrorEventHandlerNonNull",
                                   "OnBeforeUnloadEventHandlerNonNull"):
                continue
            paths = PathManager(item)
            headers = [paths.api_path(ext="h")]
            if paths.is_cross_components:
                headers.append(paths.impl_path(ext="h"))
            for header in headers:
                component = pathlib.Path(header).parent.parent.name
                outputs.add((kind, component, pathlib.Path(header).stem[3:]))
    identifiers = {str(x.identifier): x.identifier for x in db.interfaces}
    for name in SAMPLES:
        interface_gen.generate_interface(identifiers[name])
    return outputs


def snapshot_problems(source, always_on):
    """Return callbacks that a snapshot would hold without a reference.

    The tool runs with every switchable feature off, so it installs what is
    unconditional or only depends on features that are always on.
    """
    table = re.search(r"kReferenceTable\[\] = \{(.*?)\};", source, re.S)
    if not table:
        return ["no reference table"]
    references = set(re.findall(r"intptr_t>\((?:\w+::)*(\w+)\)", table[1]))
    problems = {f"{name} is always on but still a condition"
                for name in re.findall(r"RuntimeEnabledFeatures::(\w+?)Enabled\(",
                                       source) if name in always_on}
    body = re.search(r"::InstallUnconditionalProperties\(.*?\n\}\n", source,
                     re.S)
    if body:
        installed = set(re.findall(r"\b\w+(?:Callback|Overload\d+)\b", body[0]))
        problems |= {f"{name} has no external reference"
                     for name in installed - references}
    return sorted(problems)


def always_on_features():
    sys.dont_write_bytecode = True
    sys.path[:0] = [str(SRC / "third_party/pyjson5/src"),
                    str(SRC / "third_party/blink/renderer/build/scripts")]
    import json5
    import make_runtime_features_utilities
    with open(FEATURES, encoding="utf-8") as file:
        features = json5.load(file)["data"]
    fixed = make_runtime_features_utilities.fixed_features(features)
    return {name for name, value in fixed.items() if value}


def run(script, *args):
    subprocess.run([sys.executable, "-B", str(BINDINGS / "scripts" / script),
                    *map(str, args)], cwd=SRC, check=True)


def check(platform, out):
    module_idls, listed = module_surface(platform == "mac")
    out.mkdir(parents=True, exist_ok=True)
    pickles = []
    for component, idls in (("core", core_idls()), ("modules", module_idls)):
        missing = [idl for idl in idls if not (SRC / idl).is_file()]
        if missing:
            raise SystemExit(f"{platform}: listed but missing: {missing}")
        listing = out / f"{component}.list"
        listing.write_text(" ".join(idls))
        pickles.append(out / f"{component}.pickle")
        run("collect_idl_files.py", "--idl_list_file", listing, "--component",
            component, "--output", pickles[-1])
    database = out / "web_idl_database.pickle"
    run("build_web_idl_database.py", "--output", database,
        "--runtime_enabled_features", FEATURES, "--", *pickles)

    outputs = generate(database, out)
    listed |= core_listed(platform == "mac")
    problems = [f"generated but not listed: {' '.join(x)}"
                for x in sorted(outputs - listed)]
    problems += [f"listed but not generated: {' '.join(x)}"
                 for x in sorted(listed - outputs)]
    problems += group_problems(listed)
    sources = list(out.glob(f"{BASE_BINDINGS}/*/v8/*.cc"))
    problems += [f"{path.name} opens its callback namespace for the whole file"
                 for path in sources
                 if SHARED_NAMESPACE.search(path.read_text())]
    for path in sources:
        problems += [f"{path.name} has {found}"
                     for found in BANNED.findall(path.read_text())]
    always_on = always_on_features()
    snapshots = {f"v8_{re.sub('(?<=[a-z])(?=[A-Z])', '_', x).lower()}.cc"
                 for x in SNAPSHOT} - {"v8_htmldocument.cc"}
    snapshots.add("v8_html_document.cc")
    for name in sorted(snapshots):
        source = "".join(x.read_text() for x in sources if x.name == name)
        problems += [f"{name}: {x}" for x in snapshot_problems(source, always_on)]
    if problems:
        raise SystemExit("\n".join(f"{platform}: {x}" for x in problems))
    return (f"{platform}: {len(outputs)} generated bindings match the lists, "
            f"{len(sources)} sampled sources clean")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--platform", choices=("linux", "mac"))
    parser.add_argument("--keep", type=pathlib.Path,
                        help="write the generated files here and keep them")
    args = parser.parse_args()
    platforms = [args.platform] if args.platform else ["linux", "mac"]
    with tempfile.TemporaryDirectory(prefix="blink-bindings-") as temporary:
        base = args.keep.resolve() if args.keep else pathlib.Path(temporary)
        with concurrent.futures.ProcessPoolExecutor() as pool:
            jobs = [pool.submit(check, name, base / name) for name in platforms]
            failures = 0
            for job in jobs:
                try:
                    print(job.result(), flush=True)
                except (SystemExit, subprocess.CalledProcessError) as error:
                    print(error, file=sys.stderr)
                    failures += 1
    sys.exit(failures != 0)


if __name__ == "__main__":
    main()
