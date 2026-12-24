#!/usr/bin/env python3
"""Run upstream V8's own tests against this repository's V8.

Two standalone V8 checkouts live in a work directory outside this repository:
  up/v8    unmodified upstream at the revision Chromium pins
  ours/v8  the same files (hard links), with src/, include/, gni/ and BUILD.gn
           from this repository
Both are built with the same toolchain and arguments and run the same tests.
Only tests whose outcome differs are reported, after repeating them on both.

  pack OUT.tar [--commit C]   in this repository: write our V8 to a file
  fetch                       on the build machine: check out upstream
  overlay OUR.tar             create or update ours/v8, keeping mtimes
  build [--config C] [--side S] [--native]
  run [--config C] [--group G] [--fresh] [--suites A,B] [--variants A,B]
  report                      print all confirmed differences again

The shipping build graph is not involved. The changes BUILD.gn needs to build
d8 and the test binaries are made in ours/v8 only.
"""

import argparse
import collections
import concurrent.futures
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import signal
import subprocess
import sys
import tarfile
import time

REVISION = "9b21082faf16a5f029a4316272c9a627d8b33eb4"  # v8_revision in DEPS.
IMPORT_COMMIT = "d2b5bf31b6"  # "Add Chromium backend source".
V8_DIR = "backend/chromium/v8"
OUR_PATHS = ["src", "include", "gni", "BUILD.gn"]
MANIFEST = "import-manifest.txt"
SIDES = ["up", "ours"]

# Arguments that make a standalone build match what ships in libcef.
COMMON_ARGS = """
is_component_build=false
is_debug=false
is_official_build=false
target_cpu="x64"
treat_warnings_as_errors=false
use_remoteexec=false
v8_enable_partition_alloc=false
v8_enable_temporal_support=false
"""
CONFIGS = {
    # The shipping V8.
    "release": """
dcheck_always_on=false
symbol_level=0
v8_enable_maglev_graph_printer=false
v8_enable_regexp_diagnostics=false
""",
    # All DCHECKs, heap verification, disassembler and object printing.
    "dcheck": """
dcheck_always_on=true
symbol_level=1
v8_enable_debugging_features=true
""",
    # The code generators of the macOS build, run in V8's simulator.
    "arm64": """
dcheck_always_on=true
symbol_level=1
v8_enable_debugging_features=true
v8_target_cpu="arm64"
""",
    # The shipping V8 with builtins laid out after a profile, which is expected
    # in tools/builtins-pgo/profiles/x64.profile.
    "pgo": """
dcheck_always_on=false
symbol_level=0
v8_enable_maglev_graph_printer=false
v8_enable_regexp_diagnostics=false
v8_enable_builtins_optimization=true
""",
    # Shipping settings plus counters in each builtin, to make a profile.
    "profiling": """
dcheck_always_on=false
symbol_level=0
v8_enable_maglev_graph_printer=false
v8_enable_regexp_diagnostics=false
v8_enable_builtins_profiling=true
""",
    "asan": """
dcheck_always_on=false
is_asan=true
symbol_level=1
v8_enable_test_features=true
""",
    # The build itself is the test: mksnapshot lays out the builtins after the
    # profile, as in the shipping build, under AddressSanitizer. Upstream's
    # fails, so use --side ours.
    "asan-pgo": """
dcheck_always_on=false
is_asan=true
symbol_level=1
v8_enable_builtins_optimization=true
v8_enable_maglev_graph_printer=false
v8_enable_regexp_diagnostics=false
""",
}
TARGETS = ["//:d8", "//test/inspector:inspector-test"]
NATIVE_TARGETS = ["//test/unittests:v8_unittests", "//test/cctest:cctest"]

ROOT_GROUP = "conformance"

JS_SUITES = ["mjsunit", "message", "debugger", "intl", "webkit"]
MORE_SUITES = ["inspector", "mozilla", "wasm-js", "wasm-spec-tests"]
# name: (suites, variants, extra runner arguments). The fast API tests carry
# --expose-fast-api in the test files.
GROUPS = {
    "default": (JS_SUITES + MORE_SUITES, ["default"], []),
    "jit": (JS_SUITES, [
        "stress",  # --stress-lazy-source-positions, no Liftoff.
        "maglev",
        "stress_maglev",
        "maglev_no_turbofan",
        "always_sparkplug_and_stress_regexp_jit",
        "stress_concurrent_inlining",
        "nooptimization",
        "jitless",
        "no_lfa",
        "instruction_scheduling",
        "interpreted_regexp",
    ], []),
    "always-turbofan": (JS_SUITES, ["default"],
                        ["--extra-flags=--always-turbofan"]),
    "heap": (JS_SUITES, [
        "stress_incremental_marking",
        "stress_concurrent_allocation",
        "stress_js_bg_compile_wasm_code_gc",
        "stress_snapshot",
        "rehash_snapshot",
        "code_serializer",
        "minor_ms",
    ], []),
    "gc-stress": (JS_SUITES, ["default"], ["--gc-stress"]),
    "random-gc": (JS_SUITES, ["default", "stress_maglev"],
                  ["--random-gc-stress"]),
    "wasm": (["mjsunit/wasm/*", "wasm-js", "wasm-spec-tests"], [
        "stress", "no_wasm_traps", "stress_wasm_stack_switching",
        "stress_js_bg_compile_wasm_code_gc"
    ], []),
    "test262": (["test262"], ["default"], []),
    "native": (["unittests", "cctest"], ["default"], []),
}

# Native test files that reach into internals we changed, adapted in our copy
# of the tests: (file, pattern, replacement). What the test checks stays the
# same. Files that still don't compile are left out, see drop_uncompilable().
UNITTESTS = "test/unittests/"
TRACE_TURBO = (r"\bv8_flags\.trace_turbo\b", "false")
NODE_ORIGINS = (r",\s*node_origins\(\)", "")
TRACE_GRAPH = (r"    if \(v8_flags\.trace_turbo\) \{.*?\n    \}\n", "")
ORIGIN_RECORDER = """
inline std::map<OpIndex, OpIndex>* recorded_origins = nullptr;

template <class Next>
class OriginRecorder : public Next {
 public:
  TURBOSHAFT_REDUCER_BOILERPLATE(OriginRecorder)
#define RECORD(Name)                                                 \\
  template <class... Args>                                           \\
  OpIndex Reduce##Name(Args... args) {                               \\
    OpIndex result = Next::Reduce##Name(args...);                    \\
    recorded_origins->emplace(result, Asm().current_operation_origin()); \\
    return result;                                                   \\
  }
  TURBOSHAFT_OPERATION_LIST(RECORD)
#undef RECORD
};
"""
OFFICIAL_RELEASE = r"#if !defined\(DEBUG\) && defined\(OFFICIAL_BUILD\)"
ADAPTATIONS = [
    (UNITTESTS + "compiler/graph-unittest.h",
     r'#include "src/compiler/node-origin-table.h"\n', ""),
    (UNITTESTS + "compiler/graph-unittest.h",
     r"  NodeOriginTable\* node_origins\(\) [^\n]*\n", ""),
    (UNITTESTS + "compiler/graph-unittest.h",
     r"    NodeOriginTable node_origins_;\n", ""),
    (UNITTESTS + "compiler/graph-unittest.cc",
     r"      node_origins_\(&graph_\),\n", ""),
    (UNITTESTS + "compiler/loop-peeling-unittest.cc", *NODE_ORIGINS),
    (UNITTESTS + "compiler/simplified-lowering-unittest.cc", *NODE_ORIGINS),
    *((UNITTESTS + f"compiler/{name}-unittest.cc", pattern, "")
      for name in ("scheduler", "control-equivalence")
      for pattern in (r'#include "src/compiler/node-origin-table.h"\n',
                      TRACE_GRAPH[0])),
    (UNITTESTS + "compiler/regalloc/move-optimizer-unittest.cc",
     *TRACE_TURBO),
    (UNITTESTS + "compiler/regalloc/register-allocator-unittest.cc",
     r"    if \(info\.trace_turbo_json\(\)\) \{.*?\n    \}\n", ""),
    (UNITTESTS + "compiler/regalloc/live-range-unittest.cc",
     r"(New<TopLevelLiveRange>\([^;]*?kTagged), (?:zone_|zone\(\))\)",
     r"\1)"),
    (UNITTESTS + "compiler/backend/turboshaft-instruction-selector-unittest.h",
     r"LazyDeoptOnThrow::kNo,\s*", ""),
    (UNITTESTS +
     "compiler/backend/turboshaft-instruction-selector-unittest.cc",
     *TRACE_TURBO),
    (UNITTESTS +
     "compiler/backend/turboshaft-instruction-selector-unittest.cc",
     r"      InstructionSelector::kDisableTraceTurboJson,\n", ""),
    # Our graphs don't keep the origin of each operation, so the tests record
    # it themselves with a reducer that all operations go through.
    (UNITTESTS + "compiler/turboshaft/reducer-test.h",
     r"#include <map>\n", "#include <fstream>\n#include <map>\n"),
    (UNITTESTS + "compiler/turboshaft/reducer-test.h",
     r"(namespace v8::internal::compiler::turboshaft \{\n)",
     lambda match: match[1] + ORIGIN_RECORDER),
    (UNITTESTS + "compiler/turboshaft/reducer-test.h",
     r"    Assembler<GraphVisitor, Reducers\.\.\.> phase\(",
     "    std::map<OpIndex, OpIndex> origins;\n"
     "    recorded_origins = &origins;\n"
     "    Assembler<GraphVisitor, OriginRecorder, Reducers...> phase("),
    (UNITTESTS + "compiler/turboshaft/reducer-test.h",
     r"OpIndex origin = graph_->operation_origins\(\)\[index\];",
     "auto it = origins.find(index);\n"
     "        if (it == origins.end()) continue;\n"
     "        OpIndex origin = it->second;"),
    (UNITTESTS + "compiler/turboshaft/reducer-test.h",
     r"(void PrintGraphForTurbolizer\(const char\* phase_name\) \{\n)"
     r".*?\n  \}\n", r"\1  }\n"),
    # Deoptimization data is added once all safepoints are defined.
    (UNITTESTS + "codegen/safepoint-table-unittest.cc",
     r"    if \(data\.deopt != kNoDeopt\) \{\n"
     r"      last_updated = builder\.UpdateDeoptimizationInfo\(.*?\);\n",
     "  }\n  auto update_deopt = builder.GetDeoptUpdater();\n"
     "  for (const Data& data : test_data) {\n"
     "    if (data.deopt != kNoDeopt) {\n"
     "      update_deopt(data.pc, data.trampoline, data.deopt);\n"),
    (UNITTESTS + "codegen/safepoint-table-unittest.cc",
     r"  int last_updated = 0;\n", ""),
    # Our startup serializer is finished in a step of its own.
    ("test/cctest/test-serialize.cc",
     r"(\w+)\.SerializeWeakReferencesAndDeferred\(\);",
     r"\1.SerializeWeakReferencesAndEmbedderData();\n"
     r"  \1.FinalizeSerialization();"),
    # Release builds of ours drop messages of failed checks, as official ones do.
    *((UNITTESTS + name, pattern, "#ifndef DEBUG") for name, pattern in (
        ("base/logging-unittest.cc", OFFICIAL_RELEASE),
        ("base/utils/random-number-generator-unittest.cc", OFFICIAL_RELEASE),
        ("sandbox/bytecode-verifier-unittest.cc", r"#ifdef OFFICIAL_BUILD"))),
    (UNITTESTS + "flags/flag-definitions-unittest.cc",
     r'"(Check failed: !IsFrozen\\\\\(\\\\\))"', r'DEBUG_BOOL ? "\1" : ""'),
    # Our histograms record nothing, so there is no event to observe.
    ("test/cctest/test-api.cc", r"TEST\(EventLogging\) \{.*?\n\}\n", ""),
]

# Top-level targets this repository deleted from BUILD.gn that tests need.
RESTORED_BLOCKS = [
    'v8_executable("d8") {',
    '  group("v8_for_testing") {',
    '  group("v8_heap_base_for_testing") {',
    '  v8_source_set("wasm_test_common") {',
]


def say(*args):
  print(time.strftime("[%H:%M:%S]"), *args, flush=True)


def run(cmd, **kwargs):
  say("$", " ".join(map(str, cmd)))
  return subprocess.run(list(map(str, cmd)), check=True, **kwargs)


def write_if_changed(path, data):
  if path.is_file() and not path.is_symlink() and path.read_bytes() == data:
    return False
  path.parent.mkdir(parents=True, exist_ok=True)
  # The file may be a hard link into the upstream tree: never write in place.
  temporary = path.with_name(path.name + ".tmp")
  temporary.write_bytes(data)
  temporary.replace(path)
  return True


class Work:

  def __init__(self, root):
    self.root = Path(root).expanduser().resolve()
    self.depot_tools = self.root / "depot_tools"
    self.results = self.root / "results"

  def v8(self, side):
    return self.root / side / "v8"

  def env(self):
    env = dict(os.environ)
    env["PATH"] = f"{self.depot_tools}:{env['PATH']}"
    env["DEPOT_TOOLS_UPDATE"] = "0"
    env["DEPOT_TOOLS_METRICS"] = "0"
    return env


# --- pack ------------------------------------------------------------------


def pack(options):
  repo = Path(__file__).resolve().parents[1]
  out = Path(options.out).resolve()

  def git(*args):
    return subprocess.run(["git", "-C", repo, *args],
                          check=True,
                          stdout=subprocess.PIPE).stdout

  commit = git("rev-parse", options.commit).decode().strip()
  deps = git("show", f"{commit}:backend/chromium/DEPS").decode()
  if f"'v8_revision': '{REVISION}'" not in deps:
    sys.exit("REVISION does not match v8_revision in backend/chromium/DEPS")
  git("archive", "--format=tar", f"--output={out}", f"{commit}:{V8_DIR}",
      *OUR_PATHS)
  # Blob ids of V8 as it was imported, to compare with upstream.
  manifest = git("ls-tree", "-r", f"{IMPORT_COMMIT}:{V8_DIR}")
  temporary = out.with_suffix(".manifest")
  temporary.write_bytes(f"commit {commit}\n".encode() + manifest)
  with tarfile.open(out, "a") as tar:
    tar.add(temporary, MANIFEST)
  temporary.unlink()
  say("packed", commit, "to", out)


# --- fetch -----------------------------------------------------------------


def fetch(work, options):
  if not work.depot_tools.exists():
    run([
        "git", "clone", "--depth=1",
        "https://chromium.googlesource.com/chromium/tools/depot_tools.git",
        work.depot_tools
    ])
    run([work.depot_tools / "ensure_bootstrap"], env=work.env())
  base = work.root / "up"
  base.mkdir(parents=True, exist_ok=True)
  (base / ".gclient").write_text("""solutions = [{
  'name': 'v8',
  'url': 'https://chromium.googlesource.com/v8/v8.git',
  'deps_file': 'DEPS',
  'managed': False,
  'custom_deps': {},
  'custom_vars': {},
}]
""")
  run([
      work.depot_tools / "gclient", "sync", f"--revision=v8@{REVISION}",
      "--no-history", "--reset", "--force", f"-j{options.jobs}"
  ],
      cwd=base,
      env=work.env())
  head = subprocess.check_output(
      ["git", "-C", work.v8("up"), "rev-parse", "HEAD"], text=True).strip()
  if head != REVISION:
    sys.exit(f"upstream checkout is at {head}, expected {REVISION}")
  say("upstream ready at", head)


# --- overlay ---------------------------------------------------------------


def block(lines, header):
  """The lines of a GN block. gn format puts its end at the same indent."""
  matches = [i for i, line in enumerate(lines) if line == header]
  if len(matches) != 1:
    sys.exit(f"BUILD.gn: {len(matches)} blocks match {header!r}")
  start = matches[0]
  indent = header[:len(header) - len(header.lstrip())]
  end = lines.index(indent + "}", start)
  return lines[start:end + 1]


def overlay_build_file(ours, upstream):
  """Our BUILD.gn with the test targets, without references to our //build."""
  dropped = ('import("//build/config/pch.gni")',
             '"//build/config:vimbrowser_prefix",')
  lines = [line for line in ours.splitlines() if line.strip() not in dropped]
  last_import = max(
      i for i, line in enumerate(lines) if line.startswith("import("))
  lines[last_import + 1:last_import + 1] = [
      "", "vimbrowser_use_engine_pch = false"
  ]
  text = "\n".join(lines)
  if "vimbrowser" in text.replace("vimbrowser_use_engine_pch", ""):
    sys.exit("BUILD.gn has a vimbrowser reference this script does not know")
  upstream_lines = upstream.splitlines()
  restored = []
  for header in RESTORED_BLOCKS:
    if header in lines:
      continue
    restored += ["", *block(upstream_lines, header)]
  # The only target GN has to define: others lost their dependencies.
  labels = "\n".join(f'    "{t}",' for t in TARGETS + NATIVE_TARGETS)
  restored += [
      "", f'group("{ROOT_GROUP}") {{', "  testonly = true", "  deps = [",
      labels, "  ]", "}"
  ]
  return text + "\n" + "\n".join(restored) + "\n"


def compare_import(work, manifest):
  """Prints how the imported V8 differed from upstream before our changes."""
  imported = {}
  for line in manifest.splitlines():
    meta, path = line.split("\t", 1)
    imported[path] = meta.split()[2]
  upstream = {}
  tree = subprocess.check_output(
      ["git", "-C", work.v8("up"), "ls-tree", "-r", "HEAD"], text=True)
  for line in tree.splitlines():
    meta, path = line.split("\t", 1)
    upstream[path] = meta.split()[2]

  # Files under a DEPS directory are in the import but not in V8's own tree.
  relevant = lambda path: path.split("/")[0] in OUR_PATHS
  changed = sorted(p for p in imported
                   if p in upstream and imported[p] != upstream[p])
  added = sorted(p for p in imported if p not in upstream and relevant(p))
  missing = sorted(p for p in upstream if p not in imported and relevant(p))
  say(f"import compared with upstream: {len(changed)} changed, "
      f"{len(added)} added, {len(missing)} missing")
  for kind, paths in (("changed", changed), ("added", added), ("missing",
                                                               missing)):
    for path in paths[:40]:
      print("   ", kind, path)


def overlay(work, options):
  up, ours = work.v8("up"), work.v8("ours")
  if not ours.exists():
    ours.mkdir(parents=True)
    for entry in sorted(up.iterdir()):
      if entry.name in ("out", ".git", ".cipd"):
        continue
      run(["cp", "-al", entry, ours / entry.name])
    # gn and gclient hooks expect the checkout's parent to look the same.
    shutil.copy(up.parent / ".gclient", ours.parent / ".gclient")

  wanted = {}
  manifest = ""
  with tarfile.open(options.tar) as tar:
    for member in tar:
      if member.isdir():
        continue
      content = tar.extractfile(member) if member.isfile() else None
      if not content:
        sys.exit(f"unexpected entry {member.name} in {options.tar}")
      if member.name == MANIFEST:
        manifest = content.read().decode()
      else:
        wanted[member.name] = content.read()
  commit, _, manifest = manifest.partition("\n")
  compare_import(work, manifest)
  wanted["BUILD.gn"] = overlay_build_file(
      wanted["BUILD.gn"].decode(), (up / "BUILD.gn").read_text()).encode()

  changed = sum(write_if_changed(ours / p, data) for p, data in wanted.items())
  removed = 0
  for top in OUR_PATHS:
    for path in (ours / top).rglob("*") if (ours / top).is_dir() else ():
      if path.is_file() and str(path.relative_to(ours)) not in wanted:
        path.unlink()
        removed += 1
  # drop_uncompilable() edits these.
  for name in ("test/unittests/BUILD.gn", "test/cctest/BUILD.gn"):
    write_if_changed(ours / name, (up / name).read_bytes())
  adapted = {}
  for name, pattern, replacement in ADAPTATIONS:
    text = adapted.get(name) or (up / name).read_text()
    adapted[name], count = re.subn(pattern, replacement, text, flags=re.S)
    if not count:
      sys.exit(f"{name} has no {pattern!r}")
  for name, text in adapted.items():
    write_if_changed(ours / name, text.encode())
  excluded_file(work).unlink(missing_ok=True)
  write_if_changed(ours / "OUR_COMMIT", (commit + "\n").encode())
  say(f"overlay of {commit}: {changed} files written, {removed} removed")


# --- build -----------------------------------------------------------------


def native_sources(work, out, label):
  # The same list as ours, which gn can't describe without the fuzzer targets.
  tree = work.v8("up")
  sources = json.loads(
      subprocess.check_output(
          [gn(work, tree), "desc", out, label, "sources", "--format=json"],
          cwd=tree,
          env=work.env()))
  return next(iter(sources.values()))["sources"]


def gn(work, tree):
  bundled = tree / "buildtools/linux64/gn"
  return bundled if bundled.exists() else work.depot_tools / "gn"


def excluded_file(work):
  return work.results / "native-tests-not-built.txt"


def drop_uncompilable(work, tree, out):
  """Drops native test files that use an internal API our V8 no longer has.

  Returns how many were dropped. They are listed in a file for review.
  """
  dropped = []
  for label, build_file in (
      ("//test/unittests:v8_unittests_sources", "test/unittests/BUILD.gn"),
      ("//test/unittests:cppgc_unittests_sources", "test/unittests/BUILD.gn"),
      ("//test/unittests:inspector_unittests_sources",
       "test/unittests/BUILD.gn"),
      ("//test/cctest:cctest_sources", "test/cctest/BUILD.gn"),
  ):
    name = label.split(":")[1]
    path = tree / build_file
    text = path.read_text()
    for source in native_sources(work, out, label):
      relative = Path(source[2:])
      if relative.suffix != ".cc" or not (tree / relative).is_file():
        continue
      obj = tree / out / "obj" / path.parent.relative_to(tree) / name
      obj /= f"{relative.stem}.o"
      if obj.exists():
        continue
      entry = os.path.relpath(tree / relative, path.parent)
      text, count = re.subn(rf'^ *"{re.escape(entry)}",\n', "", text,
                            flags=re.M)
      if count:
        dropped.append(str(relative))
    write_if_changed(path, text.encode())
  if dropped:
    excluded_file(work).parent.mkdir(parents=True, exist_ok=True)
    with excluded_file(work).open("a") as f:
      f.writelines(f"{path}\n" for path in dropped)
  return len(dropped)


def build(work, options):
  for config in options.config:
    for side in options.side:
      tree = work.v8(side)
      out = f"out/{config}"
      args = (COMMON_ARGS + CONFIGS[config]).lstrip()
      write_if_changed(tree / out / "args.gn", args.encode())
      targets = TARGETS + (NATIVE_TARGETS if options.native else [])
      gen = [gn(work, tree), "gen", out]
      if side == "ours":
        gen += [f"--root-pattern=//:{ROOT_GROUP}"]
      run(gen, cwd=tree, env=work.env())

      def ninja(names, keep_going=False):
        command = [
            work.depot_tools / "autoninja", "-C", out, f"-j{options.jobs}"
        ]
        if keep_going:
          command += ["-k", "0"]
        command += [name[2:].lstrip(":") for name in names]
        say("$", *command)
        log = work.results / f"build-{side}-{config}.log"
        log.parent.mkdir(parents=True, exist_ok=True)
        with log.open("ab") as f:
          code = subprocess.run(
              list(map(str, command)),
              cwd=tree,
              env=work.env(),
              stdout=f,
              stderr=subprocess.STDOUT).returncode
        if code and not keep_going:
          tail = log.read_text(errors="replace").splitlines()[-60:]
          print("\n".join(tail))
          sys.exit(f"build failed, see {log}")
        return code

      started = time.time()
      ninja(TARGETS)
      if options.native:
        if ninja(NATIVE_TARGETS, keep_going=True):
          if side == "up":
            sys.exit("upstream's native tests do not build")
          count = drop_uncompilable(work, tree, out)
          say(f"{count} native test files dropped, see {excluded_file(work)}")
          run(gen, cwd=tree, env=work.env())
          ninja(NATIVE_TARGETS)
      say(f"built {side} {config} in {time.time() - started:.0f} s:",
          *targets)


# --- run -------------------------------------------------------------------


def defined_flags(tree):
  text = (tree / "src/flags/flag-definitions.h").read_text()
  return set(
      re.findall(
          r"DEFINE_(?:\w*BOOL\w*|INT|UINT|UINT64|FLOAT|SIZE_T|STRING|"
          r"EXPERIMENTAL_FEATURE)\(\s*(\w+)", text))


def runner(work, side, config, suites, variants, extra, out, jobs, rerun):
  """Runs one test run as parallel shards and returns the merged records."""
  tree = work.v8(side)
  # One runner process cannot feed 192 workers with short tests.
  shards = max(1, jobs // 32)
  out.mkdir(parents=True, exist_ok=True)

  def shard(index):
    result = out / f"{index}.json"
    result.unlink(missing_ok=True)
    command = [
        sys.executable, "tools/run-tests.py", f"--outdir=out/{config}",
        f"--variants={','.join(variants)}", f"-j{max(1, jobs // shards)}",
        "--progress=dots", f"--json-test-results={result}",
        "--random-seed=314159265", "--exit-after-n-failures=0", *extra
    ]
    if shards > 1:
      command += [f"--shard-count={shards}", f"--shard-run={index + 1}"]
    if rerun:
      command += [
          f"--rerun-failures-count={rerun}", "--rerun-failures-max=2000"
      ]
    with (out / f"{index}.log").open("wb") as log:
      code = subprocess.run(
          command + suites,
          cwd=tree,
          env=work.env(),
          stdout=log,
          stderr=subprocess.STDOUT).returncode
    # 0: as expected, 1: failures. No result file: the runner itself broke, or
    # this shard had no test.
    if not result.exists():
      text = (out / f"{index}.log").read_text(errors="replace")
      if "No tests ran" in text or code == 2:
        return 0, []
      sys.exit(f"runner failed ({code}): {out}/{index}.log")
    data = json.loads(result.read_text())
    return data["test_total"], data["results"]

  with concurrent.futures.ThreadPoolExecutor(shards) as pool:
    parts = list(pool.map(shard, range(shards)))
  records = [record for part in parts for record in part[1]]
  # The runner counts repeated runs too.
  total = sum(part[0] for part in parts)
  total -= sum(record["run"] > 1 for record in records)
  return {"total": total, "results": records}


def outcomes(data):
  """{(test, variant): Counter(outcome)}, for tests that failed at first."""
  result = collections.defaultdict(collections.Counter)
  for record in data["results"]:
    outcome = record["result"]
    if outcome == "PASS" and record["run"] == 1:
      # Only reported when unexpected: this test has to fail.
      outcome = "UNEXPECTED_PASS"
    result[(record["name"], record.get("variant") or "default")][outcome] += 1
  return result


def suspicious(ours, up):
  """Tests with an outcome in our V8 that upstream did not have."""
  result = []
  for key, seen in ours.items():
    before = up.get(key, {})
    if any(outcome != "PASS" and outcome not in before for outcome in seen):
      result.append(key)
  return sorted(result)


def describe(counter):
  bad = {k: v for k, v in counter.items() if k != "PASS"}
  return "+".join(f"{v} {k}" for k, v in sorted(bad.items())) or "ok"


def first_error(record):
  text = (record.get("stderr") or "") + "\n" + (record.get("stdout") or "")
  for pattern in (r"^# (?:Fatal error|Check failed|Debug check failed).*",
                  r"^.*(?:SUMMARY|ERROR): \w*Sanitizer.*", r"^Received signal.*",
                  r"^.*(?:Error|Failure)\b.*"):
    match = re.search(pattern, text, re.M)
    if match:
      extra = re.search(r"^# (?:Debug check|Check) failed.*", text, re.M)
      return (extra or match).group(0).strip()[:180]
  lines = [line for line in text.splitlines() if line.strip()]
  return lines[0].strip()[:180] if lines else ""


def run_tests(work, options):
  gone = defined_flags(work.v8("up")) - defined_flags(work.v8("ours"))
  for config in options.config:
    for name in options.group:
      suites, variants, extra = GROUPS[name]
      suites = options.suites or suites
      variants = options.variants or variants
      custom = bool(options.suites or options.variants)
      base = work.results / config / (name + ("-custom" if custom else ""))
      data = {}
      for side in SIDES:
        merged = base / side / "merged.json"
        # Upstream does not change, so one good run of it is enough.
        if side == "up" and merged.exists() and not (options.fresh or custom):
          data[side] = json.loads(merged.read_text())
          continue
        started = time.time()
        data[side] = runner(work, side, config, suites, variants, extra,
                            base / side, options.jobs, rerun=1)
        merged.write_text(json.dumps(data[side]))
        say(f"{config}/{name} {side}: {data[side]['total']} runs, "
            f"{len(outcomes(data[side]))} unexpected, "
            f"{time.time() - started:.0f} s")
      report_group(work, options, config, name, base, data, extra, gone)


def fails_without(work, command, flags):
  """Whether a test fails in each V8 when run without the removed flags.

  Our V8 ignores them, so a fair comparison is upstream without them. Suites
  that compare output (message and others) are not judged here.
  """
  words = shlex.split(command)
  keep = [
      w for w in words
      if re.sub("^no_?", "", w.split("=")[0].lstrip("-").replace("-", "_"))
      not in flags
  ]
  result = {}
  for side in SIDES:
    try:
      code = subprocess.run(keep, cwd=work.v8(side), timeout=300,
                            stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL).returncode
      if code in (-signal.SIGABRT, -signal.SIGTRAP):
        # A failed check aborts in upstream's release build and traps in ours.
        code = "check failed"
    except subprocess.TimeoutExpired:
      code = "timeout"
    result[side] = code
  return result


def report_group(work, options, config, name, base, data, extra, gone):
  if data["up"]["total"] != data["ours"]["total"]:
    say(f"{config}/{name}: different number of runs, upstream "
        f"{data['up']['total']}, ours {data['ours']['total']}")
  suspects = suspicious(outcomes(data["ours"]), outcomes(data["up"]))
  if not suspects:
    say(f"{config}/{name}: no difference")
    (base / "differences.json").write_text("[]")
    return

  # Repeat the suspects on both sides to tell a difference from a flake, and
  # to see races that fail only sometimes.
  repeats = options.repeats
  say(f"{config}/{name}: repeating {len(suspects)} tests {repeats} times")
  by_variant = collections.defaultdict(list)
  for test, variant in suspects:
    by_variant[variant].append(test)
  repeated = {side: collections.defaultdict(collections.Counter)
              for side in SIDES}
  records = {}
  for variant, tests in by_variant.items():
    for side in SIDES:
      for start in range(0, len(tests), 500):
        again = runner(
            work, side, config, tests[start:start + 500], [variant],
            extra + [f"--random-seed-stress-count={repeats}"],
            base / "repeat" / f"{side}-{variant}-{start}", options.jobs,
            rerun=0)
        for key, seen in outcomes(again).items():
          repeated[side][key] += seen
        if side == "ours":
          for record in again["results"]:
            records.setdefault((record["name"], variant), record)
  for record in data["ours"]["results"]:
    records.setdefault((record["name"], record.get("variant") or "default"),
                       record)

  differences = []
  for test, variant in suspects:
    key = (test, variant)
    ours, up = repeated["ours"][key], repeated["up"][key]
    record = records.get(key, {})
    command = record.get("command", "")
    used = set()
    for flag in re.findall(r"--([\w-]+)", command):
      flag = flag.replace("-", "_")
      used |= {flag, re.sub("^no_?", "", flag)}
    # Some flags exist in upstream's release build but only in our DCHECK one.
    text = (record.get("stderr") or "") + (record.get("stdout") or "")
    unknown = re.findall(r"unknown flag --(?:no-?)?([\w-]+)", text)
    removed = used & (gone | {flag.replace("-", "_") for flag in unknown})
    ours_bad = sum(v for k, v in ours.items() if k != "PASS")
    up_bad = sum(v for k, v in up.items() if k != "PASS")
    if not ours_bad:
      kind = "once"  # Failed in the main run only.
    elif removed:
      kind = "removed-flag"
    elif ours_bad >= repeats and not up_bad:
      kind = "always"
    elif set(ours) - set(up) - {"PASS"} or ours_bad > 2 * up_bad:
      kind = "sometimes"
    else:
      kind = "both"
    exit_codes = {}
    if kind == "removed-flag":
      exit_codes = fails_without(work, command, removed)
      if exit_codes["ours"] != exit_codes["up"]:
        kind = "always"
    differences.append({
        "exit_codes_without_removed_flags": exit_codes,
        "config": config, "group": name, "kind": kind, "test": test,
        "variant": variant, "ours": describe(ours), "up": describe(up),
        "removed_flags": sorted(removed), "error": first_error(record),
        "command": command, "stderr": (record.get("stderr") or "")[-6000:],
        "stdout": (record.get("stdout") or "")[-3000:],
    })
  (base / "differences.json").write_text(json.dumps(differences, indent=1))
  print_differences(differences)


def print_differences(differences):
  order = ["always", "sometimes", "removed-flag", "once", "both"]
  for kind in order:
    group = [d for d in differences if d["kind"] == kind]
    if not group:
      continue
    print(f"--- {kind}: {len(group)}")
    if kind == "both":
      continue
    for d in group:
      flags = f" [{' '.join(d['removed_flags'])}]" if d["removed_flags"] else ""
      print(f"{d['config']}/{d['group']} {d['variant']} {d['test']}: "
            f"ours {d['ours']}, upstream {d['up']}{flags}")
      if d["error"]:
        print(f"    {d['error']}")
  sys.stdout.flush()


def report(work, _):
  differences = []
  for path in sorted(work.results.glob("*/*/differences.json")):
    differences += json.loads(path.read_text())
  print_differences(differences)
  if excluded_file(work).exists():
    print(f"--- native test files not built: {excluded_file(work)}")


# --- main ------------------------------------------------------------------


def main():
  parser = argparse.ArgumentParser(
      description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
  parser.add_argument("--work", default="~/v8-conformance")
  parser.add_argument("--jobs", type=int, default=os.cpu_count())
  commands = parser.add_subparsers(dest="command", required=True)

  def names(known):

    def parse(value):
      items = list(known) if value == "all" else value.split(",")
      for item in items:
        if item not in known:
          raise argparse.ArgumentTypeError(f"{item}: not one of {list(known)}")
      return items

    return parse

  listed = lambda value: value.split(",")
  command = commands.add_parser("pack")
  command.add_argument("out")
  command.add_argument("--commit", default="HEAD")
  commands.add_parser("fetch")
  command = commands.add_parser("overlay")
  command.add_argument("tar")
  command = commands.add_parser("build")
  command.add_argument("--config", type=names(CONFIGS), default=["dcheck"])
  command.add_argument("--side", type=names(SIDES), default=SIDES)
  command.add_argument("--native", action="store_true",
                       help="also unittests and cctest")
  command = commands.add_parser("run")
  command.add_argument("--config", type=names(CONFIGS), default=["dcheck"])
  command.add_argument("--group", type=names(GROUPS), default=["default"])
  command.add_argument("--suites", type=listed)
  command.add_argument("--variants", type=listed)
  command.add_argument("--repeats", type=int, default=20)
  command.add_argument("--fresh", action="store_true",
                       help="run upstream again too")
  commands.add_parser("report")
  options = parser.parse_args()

  if options.command == "pack":
    return pack(options)
  work = Work(options.work)
  repo = Path(__file__).resolve().parents[1]
  if (repo / V8_DIR).exists() and repo in [work.root, *work.root.parents]:
    sys.exit("the work directory must be outside this repository")
  {
      "fetch": fetch,
      "overlay": overlay,
      "build": build,
      "run": run_tests,
      "report": report,
  }[options.command](work, options)


if __name__ == "__main__":
  main()
