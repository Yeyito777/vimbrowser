#!/usr/bin/env python3
"""Build the engine with several compiler settings and measure the builds.

  python3 scripts/measure-engine-builds.py --runtime ~/vimbrowser-shell/Release \
      --output ~/variants base pgo lto pgo+lto pgo+v3

Every build has its own empty output directory and no action cache, one after the other.
"link" is what a change to one source file costs afterwards. The runtime of each build is
put together from the given Release directory of the same source, with the files from that
build, for scripts/measure-engine-variants.py. --profile-match N compiles N random files
again to count the functions that found their profile.

A name is one or more settings joined with "+". "gn:arg=value" adds a GN argument and
"patch:FILE" applies a Git patch for that build only.
"""
import argparse
import concurrent.futures
import json
import os
from pathlib import Path
import random
import re
import resource
import shlex
import shutil
import subprocess
import sys
import threading
import time

REPO = Path(__file__).resolve().parent.parent
CHROMIUM = REPO / "backend/chromium"
CLANG = CHROMIUM / "third_party/llvm-build/Release+Asserts/bin"
SETTINGS = {
    "base": {}, "pgo": {"VIMBROWSER_ENGINE_PGO": "1"}, "lto": {"VIMBROWSER_ENGINE_LTO": "1"},
    "v3": {"VIMBROWSER_X64_V3": "1"},
    # What official Chrome does on Linux: the checks stay.
    "cfi": {"GN_DEFINES": "is_cfi=true use_cfi_icall=true"},
    "align1": {"GN_DEFINES": "vimbrowser_function_alignment=1"},
}
TOUCHED = CHROMIUM / "cef/libcef/browser/vimbrowser_browser_api.cc"


class Patches:
    """Apply patches to the source, and take them out again whatever happens."""

    def __init__(self, files):
        self.files = [str(Path(f).resolve(strict=True)) for f in files]
        self.applied = []

    def git(self, *arguments):
        subprocess.run(["git", "-C", REPO, "apply", *arguments], check=True)

    def __enter__(self):
        try:
            for file in self.files:
                self.git(file)
                self.applied.append(file)
        except subprocess.CalledProcessError:
            self.__exit__()
            raise

    def __exit__(self, *_):
        while self.applied:
            self.git("-R", self.applied.pop())


class LinkMemory:
    """The most memory any lld had. Its own peak, so sampling cannot miss much."""

    def __enter__(self):
        self.peak = 0
        self.done = threading.Event()
        self.thread = threading.Thread(target=self.watch)
        self.thread.start()
        return self

    def watch(self):
        while not self.done.wait(0.25):
            for entry in Path("/proc").glob("[0-9]*/comm"):
                try:
                    if entry.read_text().strip() in ("ld.lld", "lld"):
                        status = (entry.parent / "status").read_text()
                        self.peak = max(self.peak, int(re.search(r"VmHWM:\s+(\d+)", status)[1]))
                except (OSError, TypeError):
                    pass

    def __exit__(self, *_):
        self.done.set()
        self.thread.join()


def build(directory, environment, log):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("VIMBROWSER_", "GN_"))} | environment
    env |= {"CHROMIUM_BUILD_DIR": directory, "VIMBROWSER_BUILD_QUIET": "1"}
    before = resource.getrusage(resource.RUSAGE_CHILDREN)
    start = time.monotonic()
    with open(log, "ab") as output, LinkMemory() as link:
        code = subprocess.run([REPO / "scripts/build-chromium-cef.sh"], env=env, stdout=output,
                              stderr=subprocess.STDOUT).returncode
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    if code:
        raise RuntimeError(f"build failed, see {log}")
    return {"wall_s": round(time.monotonic() - start, 1),
            "cpu_s": round(after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime),
            "link_peak_gib": round(link.peak / 2**20, 2)}


def relink(directory, environment, log):
    """Add a line to one source, build, and put the source back."""
    source = TOUCHED.read_bytes()
    try:
        TOUCHED.write_bytes(source + b"\nextern \"C\" int vimbrowser_measure_relink() { return %d; }\n"
                            % time.time())
        return build(directory, environment, log)
    finally:
        TOUCHED.write_bytes(source)


def package(runtime, out, destination):
    shutil.rmtree(destination, ignore_errors=True)
    shutil.copytree(runtime, destination, symlinks=True)
    replaced = []
    for path in destination.rglob("*"):
        name = path.relative_to(destination)
        built = out / {"chrome-sandbox": "chrome_sandbox"}.get(str(name), name)
        if path.is_symlink() or not path.is_file() or not built.is_file():
            continue
        shutil.copy2(built, path)
        replaced.append(str(name))
    assert "libcef.so" in replaced, replaced
    subprocess.run([REPO / "scripts/slim-cef-runtime.sh", destination], check=True,
                   stdout=subprocess.DEVNULL)
    sections = subprocess.check_output([CLANG / "llvm-readelf", "-SW", destination / "libcef.so"],
                                       text=True)
    sizes = {name: int(size, 16) for name, size in re.findall(
        r"\]\s+(\.[\w.]+)\s+\w+\s+\w+\s+\w+\s+(\w+)", sections)}
    return {"libcef": (destination / "libcef.so").stat().st_size,
            "runtime": sum(p.stat().st_size for p in destination.rglob("*") if p.is_file()),
            "sections": {k: v for k, v in sizes.items() if v > 100_000}, "replaced": replaced}


def profile_match(out, count):
    ninja = CHROMIUM / "third_party/ninja/ninja"
    commands = [c for c in json.loads(subprocess.check_output(
        [ninja, "-C", out, "-t", "compdb", "cxx"])) if "-fprofile-use=" in c["command"]]
    chosen = random.Random(147).sample(commands, min(count, len(commands)))

    def one(command):
        parts = [p for p in shlex.split(command["command"]) if p != "-Wno-backend-plugin"]
        cut = parts.index("-o")
        del parts[cut:cut + 2]
        parts += ["-S", "-emit-llvm", "-o", "-", "-Wbackend-plugin", "-mllvm",
                  "-pgo-warn-missing-function", "-mllvm",
                  "-no-pgo-warn-mismatch-comdat-weak=false", "-Wno-error"]
        # Do not write the build's dependency file again.
        for flag in ("-MMD", "-MD"):
            if flag in parts:
                parts.remove(flag)
        if "-MF" in parts:
            cut = parts.index("-MF")
            del parts[cut:cut + 2]
        done = subprocess.run(parts, cwd=out, capture_output=True, text=True, errors="replace")
        if done.returncode:
            return None
        errors = re.sub(r"\x1b\[[0-9;]*m", "", done.stderr)
        functions = re.findall(r"^define .*$", done.stdout, re.M)
        return (len(functions), sum("!prof" in f for f in functions),
                len(set(re.findall(r"hash mismatch\) (\S+)", errors))),
                len(set(re.findall(r"(?i)no profile data available for function (\S+)", errors))))

    with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
        results = [r for r in pool.map(one, chosen) if r]
    keys = ("functions", "with_profile", "different", "not_in_profile")
    return {"files": len(results), **{k: sum(r[i] for r in results) for i, k in enumerate(keys)}}


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("variants", nargs="+")
    parser.add_argument("--runtime", type=Path, required=True,
                        help="a complete Release directory built from this source")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--profile-match", type=int, default=0, metavar="N")
    parser.add_argument("--keep", action="store_true", help="keep outputs that exist already")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    results_path = args.output / "builds.json"
    results = json.loads(results_path.read_text()) if results_path.exists() else {}
    failed = []
    for name in args.variants:
        environment, patches = {}, []
        for part in name.split("+"):
            if part.startswith("patch:"):
                patches.append(part[6:])
                continue
            extra = {"GN_DEFINES": part[3:]} if part.startswith("gn:") else SETTINGS[part]
            for key, value in extra.items():
                environment[key] = f"{environment.get(key, '')} {value}".strip()
        label = re.sub(r"[^\w+.-]", "_", re.sub(r"patch:\S*?([^/+]+)\.patch", r"\1", name))
        directory = "Measure_" + label.replace("+", "_")
        out = CHROMIUM / "out" / directory
        log = args.output / f"{label}.log"
        try:
            if out.exists() and not args.keep:
                raise RuntimeError(f"{out} exists: remove it for a clean build, or pass --keep")
            with Patches(patches):
                row = {"build": build(directory, environment, log)}
                row |= {"link": relink(directory, environment, log)}
                build(directory, environment, log)  # The original source again.
                row |= package(args.runtime, out, args.output / label)
                if args.profile_match and "pgo" in name.split("+"):
                    row["profile"] = profile_match(out, args.profile_match)
        except (RuntimeError, OSError, ValueError, subprocess.CalledProcessError) as error:
            failed.append(name)
            print(f"{name}: {error}", file=sys.stderr, flush=True)
            continue
        results[label] = row
        results_path.write_text(json.dumps(results, indent=1))
        print(label, json.dumps({k: v for k, v in row.items()
                                 if k not in ("sections", "replaced")}), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
