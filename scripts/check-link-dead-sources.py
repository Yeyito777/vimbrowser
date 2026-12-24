#!/usr/bin/env python3
"""Syntax-check the sources that the Linux x64 release build leaves out.

`build/config/vimbrowser_link_dead_sources.gni` drops about 3,000 sources that
nothing in the release links. macOS and ASan builds still compile them, so a
removed header or a changed signature can break those builds while the release
stays green. This runs clang with -fsyntax-only on them, with the headers that
a finished build generated:

  scripts/check-link-dead-sources.py backend/chromium/out/Release_GN_x64

By default it checks the sources that changed, or that include something that
changed, since the merge base with origin/main; --since takes another
revision, --all checks everything. Includes are followed by name, also into
generated headers. A generated header counts as changed when its .mojom,
.proto or .idl changed, or when it names a changed file as its input. Changed
build files and generators that no header names are listed: use --all if they
alter a define or a generated header.

OUTDIR must be built from the current checkout. `gn gen` writes the full
commands to OUTDIR-link-dead, which takes a few seconds and builds nothing.
Exit status is 1 when a source fails.
"""

from __future__ import annotations

import argparse
import collections
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

REPO = Path(__file__).resolve().parents[1]
CHROMIUM = REPO / "backend/chromium"
FILTER = CHROMIUM / "build/config/vimbrowser_link_dead_sources.gni"
OVERRIDDEN = ("vimbrowser_drop_link_dead_sources", "vimbrowser_engine_pch")
INCLUDE_RE = re.compile(rb'^[ \t]*#[ \t]*(?:include|import)[ \t]*["<]([^">\n]+)[">]', re.M)
SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".inc", ".inl", ".ipp", ".def")
# Files that change what is generated or how it is compiled.
BUILD_SUFFIXES = (".gn", ".gni", ".json5", ".json", ".idl", ".mojom", ".proto", ".tmpl",
                  ".jinja", ".py", ".grd", ".grdp", ".pdl", ".tq", ".gperf", ".xml", ".in")


def generate_commands(out: Path) -> list[dict]:
    """compile_commands.json for OUT's arguments, without filter and PCH."""
    full = out.with_name(out.name + "-link-dead")
    full.mkdir(exist_ok=True)
    args = [l for l in (out / "args.gn").read_text().splitlines()
            if l.split("=")[0].strip() not in OVERRIDDEN]
    args += [f"{name}=false" for name in OVERRIDDEN]
    (full / "args.gn").write_text("\n".join(args) + "\n")
    gn = CHROMIUM / "buildtools" / ("mac" if sys.platform == "darwin" else "linux64") / "gn"
    env = dict(os.environ, DEPOT_TOOLS_UPDATE="0",
               PATH=f"{REPO / 'backend/depot_tools'}:{os.environ['PATH']}")
    subprocess.run([str(gn), "gen", str(full), "--root-pattern=//:vimbrowser",
                    "--export-compile-commands", "-q"], cwd=CHROMIUM, env=env, check=True)
    return json.loads((full / "compile_commands.json").read_text())


def link_dead_jobs(out: Path) -> tuple[int, dict[str, list[str]]]:
    """Returns the filter's length and {source: clang arguments}.

    Sources are relative to backend/chromium, generated ones as gen/...
    """
    listed = {p.replace("out/*/gen/", "gen/")
              for p in re.findall(r'^  "//([^"]+)"', FILTER.read_text(), re.M)}
    jobs: dict[str, list[str]] = {}
    for entry in generate_commands(out):
        path = os.path.relpath(os.path.join(entry["directory"], entry["file"]), CHROMIUM)
        path = re.sub(r"^out/[^/]+/gen/", "gen/", path)
        if path not in listed or path in jobs or path.endswith((".S", ".asm")):
            continue
        if path.startswith("gen/") and not (out / path).exists():
            continue  # Its generator isn't part of the build.
        argv = shlex.split(entry["command"])
        first = next(i for i, a in enumerate(argv) if re.search(r"(^|/)clang(\+\+)?$", a))
        args, rest = [], iter(argv[first:])
        for arg in rest:
            if arg in ("-o", "-MF"):
                next(rest)
            elif arg not in ("-c", "-MD", "-MMD"):
                args.append(arg)
        jobs[path] = args
    return len(listed), jobs


def changed_files(since: str) -> set[str]:
    # Run from the repository: backend/chromium can have a .git of its own.
    diff = subprocess.run(
        ["git", "-C", str(REPO), "diff", "--name-only", "--no-renames", since, "--", "backend/chromium"],
        check=True, stdout=subprocess.PIPE, text=True).stdout
    return {line.removeprefix("backend/chromium/") for line in diff.splitlines()}


class Includes:
    """Which files reach a changed one through #include."""

    def __init__(self, out: Path, changed: set[str], jobs: dict[str, list[str]]):
        self.out, self.changed = out, changed
        self.used: set[str] = set()  # Changed files that a source or header led to.
        self.stems: dict[str, str] = {}
        for path in changed:
            if path.endswith(".mojom"):
                self.stems["gen/" + path] = path
            elif path.endswith(".proto"):
                self.stems["gen/" + path[:-len(".proto")]] = path
            elif path.endswith(".idl"):
                self.stems["v8_" + Path(path).stem.replace("_", "")] = path
        dirs = set()
        for args in jobs.values():
            for arg in args:
                if m := re.match(r"(?:-I|-isystem)(.+)", arg):
                    dirs.add(self.name(os.path.normpath(out / m[1])))
        # A directory is only looked into for an include whose first component it
        # has. The source root and gen/ always are: a file there may be gone.
        self.roots = ("", "gen/")
        self.dirs: dict[str, list[str]] = collections.defaultdict(list)
        for d in dirs - {"", "gen"}:
            gone = {p[len(d) + 1:].split("/")[0] for p in changed if p.startswith(d + "/")}
            try:
                gone.update(os.listdir(self.disk(d)))
            except OSError:
                pass
            for entry in gone:
                self.dirs[entry].append(d + "/")
        self.resolved: dict[str, list[str]] = {}
        self.exists: dict[str, bool] = {}

    def name(self, path: str) -> str:
        """gen/... for generated files, else relative to backend/chromium."""
        rel = os.path.relpath(path, self.out)
        if rel == "gen" or rel.startswith("gen/"):
            return rel
        rel = os.path.relpath(path, CHROMIUM)
        return "" if rel == "." else rel

    def disk(self, name: str) -> Path:
        return (self.out if name.startswith("gen/") else CHROMIUM) / name

    def input_of(self, name: str) -> str | None:
        """The changed .mojom, .proto or .idl a generated header's name gives."""
        head, _, base = name.rpartition("/")
        if (stem := base.split(".")[0]).startswith("v8_"):
            return self.stems.get("v8_" + stem[3:].replace("_", ""))
        for m in re.finditer(r"\.mojom|\.pb", base):
            end = m.end() if m[0] == ".mojom" else m.start()
            if path := self.stems.get(f"{head}/{base[:end]}"):
                return path
        return None

    def is_file(self, name: str) -> bool:
        if name not in self.exists:
            self.exists[name] = (name in self.changed or self.disk(name).is_file() or
                                 (name.startswith("gen/") and self.input_of(name) is not None))
        return self.exists[name]

    def resolve(self, include: str, from_dir: str) -> list[str]:
        if include not in self.resolved:
            dirs = [*self.roots, *self.dirs.get(include.split("/")[0], ())]
            self.resolved[include] = [d + include for d in dirs if self.is_file(d + include)]
        near = f"{from_dir}/{include}"
        if "./" in near:
            near = os.path.normpath(near)
        return self.resolved[include] + ([near] if self.is_file(near) else [])

    def is_changed(self, name: str, data: bytes) -> bool:
        if name in self.changed:
            self.used.add(name)
            return True
        if not name.startswith("gen/"):
            return False
        if path := self.input_of(name):
            self.used.add(path)
            return True
        # "Generated from ... input files: ../../third_party/blink/...json5".
        named = {p for p in re.findall(r"[\w./-]+\.\w+", data[:4000].decode(errors="replace"))}
        hits = {re.sub(r"^(\.\./)+|^//", "", p) for p in named} & self.changed
        self.used |= hits
        return bool(hits)

    def affected(self, sources: list[str]) -> set[str]:
        users: dict[str, list[str]] = collections.defaultdict(list)
        dirty, seen, stack = [], set(sources), list(sources)
        while stack:
            name = stack.pop()
            try:
                data = self.disk(name).read_bytes()
            except OSError:
                data = b""
            if self.is_changed(name, data):
                dirty.append(name)
            for include in {m.decode(errors="replace") for m in INCLUDE_RE.findall(data)}:
                for target in self.resolve(include, os.path.dirname(name)):
                    users[target].append(name)
                    if target not in seen:
                        seen.add(target)
                        stack.append(target)
        reached, stack = set(dirty), dirty
        while stack:
            for user in users[stack.pop()]:
                if user not in reached:
                    reached.add(user)
                    stack.append(user)
        return reached.intersection(sources)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out_dir", type=Path, metavar="OUTDIR")
    which = ap.add_mutually_exclusive_group()
    which.add_argument("--since", metavar="REV", help="default: merge base with origin/main")
    which.add_argument("--all", action="store_true", help="check every link-dead source")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count())
    ap.add_argument("--list", action="store_true", help="only print the sources it would check")
    a = ap.parse_args()
    out = a.out_dir.resolve()
    if not (out / "args.gn").is_file() or out.parents[1] != CHROMIUM:
        ap.error(f"{out} is not an output directory of this checkout")

    listed, jobs = link_dead_jobs(out)
    picked = sorted(jobs)
    if not a.all:
        since = a.since or subprocess.run(
            ["git", "-C", str(REPO), "merge-base", "HEAD", "origin/main"],
            check=True, capture_output=True, text=True).stdout.strip()
        changed = changed_files(since)
        includes = Includes(out, changed, jobs)
        picked = sorted(includes.affected(picked))
        if other := sorted(p for p in changed - includes.used if p.endswith(BUILD_SUFFIXES)):
            print(f"not followed: {len(other)} changed build files or generators, such as",
                  ", ".join(other[:5]))
    print(f"{len(picked)} of {len(jobs)} link-dead sources to check ({listed} listed)", flush=True)
    if a.list:
        print("\n".join(picked))
        return 0

    def check(path: str) -> tuple[str, list[str]]:
        p = subprocess.run(["nice", "-n19", *jobs[path], "-fsyntax-only", "-w",
                            "-fno-color-diagnostics"],
                           cwd=out, capture_output=True, text=True, errors="replace")
        lines = p.stderr.splitlines()
        return path, ([l for l in lines if "error:" in l] or lines or ["failed"]) if p.returncode else []

    failed = 0
    with ThreadPoolExecutor(max(1, a.jobs)) as pool:
        for path, errors in pool.map(check, picked):
            if errors:
                failed += 1
                print(f"FAIL {path}\n    " + "\n    ".join(errors[:3]), flush=True)
    print(f"{failed} failed" if failed else "ok")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
