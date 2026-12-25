"""Check Linux source filtering with the checkout's actual Ninja, Clang and LLVM."""

from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[1]
SRC = REPO / "backend/chromium"
ANALYZE = REPO / "scripts/debloat-whole-link-reachability.py"


def run(root):
    out = root / "out/Small"
    (out / "gen").mkdir(parents=True)
    (root / "third_party").symlink_to(SRC / "third_party")
    (root / "build").symlink_to(SRC / "build")
    (root / "entry.c").write_text("""
        int helper(void);
        __attribute__((visibility("default"))) int entry(void) {return helper();}
    """)
    (root / "helper.c").write_text("int helper(void) {return 1;}")
    (root / "unused.c").write_text("int unused(void) {return 2;}")
    (root / "checked.c").write_text("int checked(void) {return 5;}")
    (root / "check.c").write_text("int checked(void); int main(void) {return checked();}")
    (root / "init.c").write_text("__attribute__((constructor)) static void init(void) {}")
    (root / "main.c").write_text("int shared(void); int main(void) {return shared();}")
    (root / "shared.c").write_text("int shared(void) {return 3;}")
    (out / "gen/names.c").write_text("int names(void) {return 4;}")
    (out / "gcc_link_wrapper.py").write_text(
        "import subprocess, sys\nsubprocess.check_call(sys.argv[2:])\n")
    (out / "build.ninja").write_text("""
bin = ../../third_party/llvm-build/Release+Asserts/bin
rule cc
  command = $bin/clang -fvisibility=hidden -c $in -o $out
rule thin
  command = $bin/llvm-ar rcsT $out $in
rule link
  command = python3 gcc_link_wrapper.py -- $bin/clang -fuse-ld=lld -nostdlib $flags -o $out @$out.rsp
  rspfile = $out.rsp
  rspfile_content = $in
build entry.o: cc ../../entry.c
build helper.o: cc ../../helper.c
build init.o: cc ../../init.c
build main.o: cc ../../main.c
build unused.o: cc ../../unused.c
build checked.o: cc ../../checked.c
build check.o: cc ../../check.c
build names.o: cc gen/names.c
build app.o: cc ../../shared.c
build tool.o: cc ../../shared.c
build thin.a: thin helper.o unused.o checked.o
build libcef.so: link entry.o thin.a init.o names.o app.o
  flags = -shared -Wl,--no-undefined
build mksnapshot: link main.o tool.o
  flags = -Wl,-e,main
build chrome_sandbox: link main.o tool.o
  flags = -Wl,-e,main
build some_check: link check.o thin.a
  flags = -Wl,-e,main
build vimbrowser: phony libcef.so chrome_sandbox mksnapshot
build vimbrowser_checks: phony some_check
""")
    ninja = SRC / "third_party/ninja/ninja"
    subprocess.run([ninja, "-j2", "vimbrowser", "vimbrowser_checks"], cwd=out, check=True,
                   stdout=subprocess.DEVNULL)
    # Ignore stale contents and prefer the real graph, even after an aborted build.
    (out / "libcef.so.rsp").write_text("unused.o")
    flags = out / "args.gn"
    flags.write_text("vimbrowser_drop_link_dead_sources=false\n")
    dest = root / "filter.gni"
    command = [sys.executable, ANALYZE, out, "vimbrowser,vimbrowser_checks",
               "--dump-dead", root / "dead.tsv", "--write-filter", dest]
    subprocess.run(command, check=True)
    entries = [line.strip() for line in dest.read_text().splitlines()
               if line.startswith('  "//')]
    assert entries == ['"//out/*/gen/names.c",', '"//unused.c",'], entries
    dead = {line.split("\t")[0] for line in (root / "dead.tsv").read_text().splitlines()}
    assert dead == {"app.o", "names.o", "unused.o"}, dead

    # A filtered build or a missing object must never silently shrink the graph.
    dest.unlink()
    flags.write_text("# vimbrowser_drop_link_dead_sources=false\n")
    assert subprocess.run(command, capture_output=True).returncode
    assert not dest.exists()
    flags.write_text("vimbrowser_drop_link_dead_sources=false\n")
    # checked.c is unused only for a scan that leaves out the check programs.
    assert subprocess.run([*command[:3], "vimbrowser", *command[4:]],
                          capture_output=True).returncode
    assert not dest.exists()
    (out / "helper.o").unlink()
    assert subprocess.run(command, capture_output=True).returncode
    assert not dest.exists()
    print("PASS shared sources, thin archives, constructors, generated files and build guards")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        run(Path(directory))
