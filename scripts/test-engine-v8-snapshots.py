#!/usr/bin/env python3
"""Exercise built V8 objects on Linux x64.

python3 scripts/test-engine-v8-snapshots.py backend/chromium/out/Release_GN_x64
Add --roots for root-index GC and snapshot creation. Use --maglev-jobs for
foreground/background code identity, GC and dependency invalidation. Use
--isolates for state shared between isolates, snapshots read back, deep
optimized stacks, Wasm exceptions and deopts, and CPU profiles. --numbers times
number to string conversions, for comparing two builds.

Query Ninja for the built mksnapshot target and reuse its compile/link rules
with temporary outputs. The jobs, isolates and numbers modes need normal
runtime isolates, so use the generated startup snapshot and embedded builtins in
place of the stubs.
"""

from pathlib import Path
import argparse
import shlex
import subprocess
import tempfile


def run(build, roots, runtime_test):
    main = "obj/v8/mksnapshot/mksnapshot.o"
    commands = subprocess.check_output(
        ["ninja", "-t", "commands", "-s", main, "mksnapshot"],
        cwd=build, text=True).splitlines()
    compile_cmd, wrapper = map(shlex.split, commands)
    link_cmd = wrapper[wrapper.index("--") + 1:]
    rules = (build / "obj/v8/mksnapshot.ninja").read_text().splitlines()
    rule = next(line for line in rules if line.startswith("build ./mksnapshot: link "))
    objects = rule.split(" link ")[1].split(" |")[0].split()
    if (objects.count(main) != 1 or compile_cmd[compile_cmd.index("-o") + 1] != main
            or link_cmd[link_cmd.index("-o") + 1] != "./mksnapshot"):
        raise RuntimeError("Unsupported mksnapshot build rule")

    with tempfile.TemporaryDirectory(prefix="vb-snapshot-") as tmp:
        binary = str(Path(tmp).resolve() / "snapshot-test")
        obj, rsp = binary + ".o", binary + ".rsp"
        compile_cmd[compile_cmd.index("-MF") + 1] = obj + ".d"
        compile_cmd[compile_cmd.index("-o") + 1] = obj
        source = Path(__file__).resolve().with_suffix(".cc")
        args = []
        if roots:
            source = source.with_name("test-engine-v8-roots.cc")
            args = [str(build.resolve() / "icudtl.dat")]
        if runtime_test:
            source = source.with_name(f"test-engine-v8-{runtime_test}.cc")
            args = [str(build.resolve() / name)
                    for name in ("icudtl.dat", "snapshot_blob.bin")]
            replacements = (("mksnapshot/embedded-empty", "embedded"),
                            ("mksnapshot/snapshot-empty", "snapshot-external"),
                            ("v8_init/setup-isolate-full", "setup-isolate-deserialize"))
            for stub, runtime in replacements:
                index = objects.index(f"obj/v8/{stub}.o")
                objects[index] = f"obj/v8/v8_snapshot/{runtime}.o"
        compile_cmd[compile_cmd.index("-c") + 1] = str(source)
        objects[objects.index(main)] = obj
        Path(rsp).write_text(shlex.join(objects))
        link_cmd[link_cmd.index("-o") + 1] = binary
        link_cmd[link_cmd.index("@./mksnapshot.rsp")] = "@" + rsp
        subprocess.run(compile_cmd, cwd=build, check=True)
        subprocess.run(link_cmd, cwd=build, check=True)
        subprocess.run([binary, *args], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--roots", action="store_true")
    mode.add_argument("--maglev-jobs", dest="runtime_test",
                      action="store_const", const="jobs")
    mode.add_argument("--isolates", dest="runtime_test",
                      action="store_const", const="isolates")
    mode.add_argument("--numbers", dest="runtime_test",
                      action="store_const", const="numbers")
    options = parser.parse_args()
    run(options.build, options.roots, options.runtime_test)
