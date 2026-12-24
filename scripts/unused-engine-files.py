#!/usr/bin/env python3
"""List or delete the files of backend/chromium that no build, test or script uses.

After a Chromium update, in a checkout that nothing else uses:

  mark                     reset the access time of every file
  (gn gen, build from an empty out directory, make source-distrib, build the
   shell)
  reads TRACE              save the tracked files read since then
  inputs OUT TARGET TRACE  save what the ninja files and header lists of OUT
                           name. This covers inputs that are declared but never
                           opened, which ninja still wants to exist. Generate
                           OUT with //:vimbrowser_checks as a root too.

Do both for the release and for the ASan build, and `inputs` for a build with
VIMBROWSER_X64_V3=1 (it includes other headers) and for the Mac build
on the Mac. Then, with all the traces:

  unused TRACE...                 files that can go, per area
  unused TRACE... --paths FILE    also write the paths
  unused TRACE... --delete AREA   take them out of the git index (and disk)

An area is a directory such as `chrome` or `third_party/icu`; `.` is all.
scripts/engine-files-keep.txt names what traces cannot show, with the reason.
Licences, credits, OWNERS and READMEs of kept directories always stay.

Then, in the reduced tree: build from an empty out directory, run
scripts/test-engine-linux.sh BUILD --backend, SYNC_DEPS=1 make
bootstrap-chromium, and on the Mac make mac-source-distrib.

Do not run `git status`, `git grep` or a backup between `mark` and `reads`:
they open every file, and check-mojo-endpoints.py opens every source. The file
system must keep access times (relatime does).
"""

import argparse
import collections
import os
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
ENGINE = "backend/chromium/"
KEEP = REPO / "scripts/engine-files-keep.txt"
LONG_AGO = 946684800  # 2000-01-01
# A licence tool or the notices page wants these next to the code they cover.
LICENCE = re.compile(
    r"(licen[cs]e|copying|copyright|notice|patents|authors|unlicense|credits"
    r"|readme\.chromium|readme\.vimbrowser|third.?party.?notices?)", re.I)
CODE = (".py", ".h", ".cc", ".js", ".ts", ".html")


def git(*args, **kwargs):
  return subprocess.run(["git", "-C", REPO, *args], check=True,
                        stdout=subprocess.PIPE, **kwargs).stdout


def index():
  """{path: target of the symlink, or None} of the tracked engine files."""
  entries = [e.split("\t", 1)
             for e in git("ls-files", "-s", "-z", ENGINE).decode().split("\0")[:-1]]
  files = dict.fromkeys(path for _, path in entries)
  for info, path in entries:
    if info.startswith("120000"):
      target = git("cat-file", "blob", info.split()[1]).decode()
      files[path] = os.path.normpath(os.path.join(os.path.dirname(path), target))
  return files


def tracked_files():
  for path, link in index().items():
    full = REPO / path
    if not link and full.is_file():
      yield path, full


def save(trace, paths):
  Path(trace).write_text("".join(f"{p}\n" for p in sorted(paths)))
  print(f"{len(paths)} files in {trace}")


def mark(_):
  count = 0
  for _, full in tracked_files():
    os.utime(full, ns=(LONG_AGO * 10**9, full.stat().st_mtime_ns))
    count += 1
  print(f"marked {count} files")


def reads(options):
  save(options.trace,
       {p for p, full in tracked_files() if full.stat().st_atime > LONG_AGO + 1})


def inputs(options):
  out = Path(options.out).resolve()
  engine = REPO / ENGINE
  up = os.path.relpath(engine, out) + "/"
  pattern = re.compile(re.escape(up) + r"([A-Za-z0-9_][^ :|$\n\"'=,;)]*)")
  # Follow build.ninja: an old out directory holds files of targets long gone.
  pending = ["build.ninja"]
  loaded = set(pending)
  rules = []
  while pending:
    rules.append((out / pending.pop()).read_text(errors="replace"))
    more = set(re.findall(r"^(?:subninja|include) (\S+)", rules[-1], re.M))
    pending += more - loaded
    loaded |= more
  outputs = {o for text in rules
             for line in re.findall(r"^build ([^:|]+)", text, re.M)
             for o in line.split()}
  # Scripts write dependency files: grit lists translations that it never opens.
  depfiles = {d for text in rules for d in re.findall(r"depfile = (\S+)", text)}
  for path in out.rglob("*.d"):
    name = str(path.relative_to(out))
    if name in depfiles or name == "build.ninja.d" or name[:-2] in outputs:
      rules.append(path.read_text(errors="replace"))
  # Headers of every object built here, unless the object is no longer in the graph.
  siso = (out / ".siso_deps").exists()
  ninja = engine / "third_party/ninja/ninja"
  log = subprocess.run(
      [engine / "third_party/siso/cipd/siso", "query", "deps", "-C", out]
      if siso else [ninja, "-C", out, "-t", "deps"],
      check=True, stdout=subprocess.PIPE).stdout.decode(errors="replace")
  rules += [entry for entry in log.split("\n\n")
            if entry.strip().split(": #deps")[0] in outputs]
  rules.append(subprocess.run([ninja, "-C", out, "-t", "inputs", options.target],
                              check=True, stdout=subprocess.PIPE).stdout.decode(errors="replace"))
  named = {name for text in rules for name in pattern.findall(text)}
  save(options.trace, {ENGINE + os.path.normpath(p) for p in named} & index().keys())


def read_keep_list():
  for line in KEEP.read_text().splitlines():
    path = line.split("#")[0].strip()
    if path:
      yield ENGINE + path


def split(traces):
  """The tracked files, and those of them that something uses."""
  files = index()
  used = set()
  for trace in traces:
    used |= set(Path(trace).read_text().splitlines())
  for path in read_keep_list():
    if path.endswith("/"):
      found = {p for p in files if p.startswith(path)}
    else:
      found = files.keys() & {path}
    if not found:
      sys.exit(f"{KEEP.name}: {path} matches nothing")
    used |= found
  used &= files.keys()

  holds_code = {os.path.dirname(p) for p in used}
  above_code = set()
  for folder in holds_code:
    while folder and folder not in above_code:
      above_code.add(folder)
      folder = os.path.dirname(folder)
  # A .gitignore above a dependency hides what gclient puts there.
  fetched = {os.path.dirname(ENGINE + name) for name in dependencies()}
  while up := {os.path.dirname(p) for p in fetched} - fetched - {""}:
    fetched |= up
  for path, target in files.items():
    folder, name = os.path.split(path)
    if target:
      keep = target in used or target in above_code
    elif name.startswith(".git"):
      keep = folder in above_code or folder in fetched
    elif LICENCE.match(name) and not name.endswith(CODE):
      keep = folder in above_code
    elif "/licenses/" in path.lower():
      keep = os.path.dirname(folder) in above_code
    else:
      keep = folder in holds_code and (name == "OWNERS" or (
          name in ("README", "README.md") and "/third_party/" not in path))
    if keep:
      used.add(path)
  return files, used


def area(path):
  parts = path.removeprefix(ENGINE).split("/")
  return "/".join(parts[:2 if parts[0] == "third_party" else 1])


def dependencies():
  deps = git("show", f":{ENGINE}DEPS").decode()
  return set(re.findall(r"^  'src/([^']+)':", deps, re.M))


def fetched_again(kept, gone):
  """Dependencies with no file left. sync-chromium-git-deps.py fetches a
  dependency whose directory is missing."""
  parents = {os.path.dirname(p) for p in gone}
  while up := {os.path.dirname(p) for p in parents} - parents:
    parents |= up
  left = {os.path.dirname(p) for p in kept}
  while up := {os.path.dirname(p) for p in left} - left:
    left |= up
  return sorted(n for n in dependencies() if ENGINE + n in parents - left)


def unused(options):
  files, used = split(options.trace)
  gone = sorted(files.keys() - used)
  if options.delete:
    prefix = ENGINE if options.delete == "." else f"{ENGINE}{options.delete.rstrip('/')}"
    gone = [p for p in gone if options.delete == "." or p == prefix or
            p.startswith(prefix + "/")]
    git("update-index", "--force-remove", "-z", "--stdin",
        input="".join(f"{p}\0" for p in gone).encode())
    for path in gone:
      (REPO / path).unlink(missing_ok=True)
    print(f"{options.delete}: deleted {len(gone)} files")
  else:
    count = collections.Counter(map(area, gone))
    total = collections.Counter(map(area, files))
    for name, number in count.most_common():
      print(f"{number:7} of {total[name]:6}  {name}")
    print(f"{len(gone):7} of {len(files):6}  all")
    for name in fetched_again(files.keys() - set(gone), gone):
      print(f"{name} goes whole: take it out of DEPS, or bootstrap fetches it")
  if options.paths:
    Path(options.paths).write_text("".join(f"{p}\n" for p in gone))


def main():
  parser = argparse.ArgumentParser(
      description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
  commands = parser.add_subparsers(required=True)
  commands.add_parser("mark").set_defaults(run=mark)
  command = commands.add_parser("reads")
  command.set_defaults(run=reads)
  command.add_argument("trace")
  command = commands.add_parser("inputs")
  command.set_defaults(run=inputs)
  for name in ("out", "target", "trace"):
    command.add_argument(name)
  command = commands.add_parser("unused")
  command.set_defaults(run=unused)
  command.add_argument("trace", nargs="+")
  command.add_argument("--paths")
  command.add_argument("--delete", metavar="AREA")
  options = parser.parse_args()
  options.run(options)


if __name__ == "__main__":
  main()
