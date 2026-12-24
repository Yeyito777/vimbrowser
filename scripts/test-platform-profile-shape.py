#!/usr/bin/env python3
"""Check how the compiler takes a CFI-shaped profile, with small programs.

  python3 scripts/test-platform-profile-shape.py

build/config/compiler/pgo/BUILD.gn compiles with CFI checks so that Google's profile fits,
and relies on LLVM to drop them again. Run this after changing the compiler. It needs only
the Clang from the Chromium dependencies and a few seconds, not an engine build.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent / "backend/chromium"
CONFIG = ROOT / "build/config/compiler/pgo/BUILD.gn"

HEADER = r"""
extern "C" int printf(const char*, ...);
struct I { virtual ~I() {} virtual int id() const = 0; virtual bool is() const { return false; }
           virtual int only(int) = 0; };
struct J { virtual int j(int) = 0; int q = 4; };
struct V { virtual int v(int x) { return x + 1; } int w = 2; };
struct Wrong { virtual int other(int x); };
typedef int (*Function)(int);
typedef int (I::*Member)(int);
I* MakeI(int); J* MakeJ(int); V* MakeV(int); Function Pick(int);
int Run(I*, J*, V*, int); int CallMember(I*, Member, int); int CallWrong(int);
"""
MAKE = r"""
#include "h.h"
int Wrong::other(int x) { return x - 7; }
namespace {
struct A : I, J { int id() const override { return 1; } int only(int x) override { return x * 2; }
                  int j(int x) override { return x + q; } };
struct C : A { int id() const override { return 7; } bool is() const override { return true; } };
struct E : virtual V { int v(int x) override { return x * w; } };
struct F : E, virtual V {};
struct G : J { int j(int x) override { return x - q; } };
int First(int x) { return x ^ 5; }
int Second(int x) { return x + 9; }
int Third(long a, long) { return int(a); }
}
I* MakeI(int k) { return k ? (I*)new A : (I*)new C; }
J* MakeJ(int k) { return k ? (J*)new C : (J*)new G; }
V* MakeV(int k) { return k ? new V : (V*)new F; }
Function Pick(int k) { return k == 0 ? First : k == 1 ? Second : (Function)(void*)Third; }
"""
CALL = r"""
#include "h.h"
int Run(I* i, J* j, V* v, int n) {
  int s = 0;
  for (int k = 0; k < n; k++) {
    s += i->id() + i->is() * 3 + i->only(k) + j->j(k) + v->v(k) + Pick(k & 1)(k);
    s &= 0xffff;
  }
  return s;
}
int CallMember(I* i, Member m, int x) { return (i->*m)(x); }
// CFI would stop both calls. We do not ship CFI, so they have to run.
int CallWrong(int x) { static Wrong w; return ((J*)(void*)&w)->j(x) + Pick(2)(x); }
"""
MAIN = r"""
#include "h.h"
int main() {
  for (int a = 0; a < 8; a++) {
    I* i = MakeI(a & 1);
    printf("%d,%d ", Run(i, MakeJ(a & 2), MakeV(a & 4), 999), CallMember(i, &I::only, a));
    delete i;
  }
  printf("%d\n", CallWrong(3));
}
"""


def main():
    clang = Path(os.environ.get("CLANG", ROOT / "third_party/llvm-build/Release+Asserts/bin/clang++"))
    # Test the flags of the real build, not a copy of them.
    config = CONFIG.read_text()
    block = config[config.index("VIMBROWSER_CFI_SHAPE"):]
    checks = re.findall(r'"(-fsanitize(?:-trap)?=cfi[^"]*)"', block)
    drop = re.findall(r'"(-Wl,-mllvm,-(?:lowertypetests|wholeprogramdevirt)[^"]*)"', block)
    fat = re.findall(r'"(-flto=thin|-ffat-lto-objects)"', block)
    assert len(checks) == 2 and len(drop) == 2 and len(fat) == 2, (checks, drop, fat)
    shape = [x for flag in checks for x in ("-Xclang", flag)]

    lto = ["-flto=thin", "-fsplit-lto-unit", "-fwhole-program-vtables"]
    link = ["-flto=thin", "-fwhole-program-vtables", "-Wl,--lto-O2",
            "-Wl,-mllvm,-import-instr-limit=30", "-Wl,-mllvm,-enable-ext-tsp-block-placement=1"]
    common = [clang, "--target=x86_64-unknown-linux-gnu", "-fuse-ld=lld", "-fPIC",
              "-fvisibility=hidden", "-ffunction-sections", "-Wno-everything"]
    forms = {"plain": ([], []), "fat": (fat + shape, []), "thinlto": (lto, link),
             "thinlto with a shape": (lto + shape, link + drop)}
    answers = set()
    with tempfile.TemporaryDirectory(prefix="vb-shape-") as tmp:
        for name, text in {"h.h": HEADER, "a.cc": MAKE, "b.cc": CALL, "c.cc": MAIN}.items():
            Path(tmp, name).write_text(text)

        def run(*command):
            return subprocess.run([str(c) for c in command], cwd=tmp, check=True, text=True,
                                  capture_output=True).stdout
        for level in ("-O2", "-O3"):
            for name, (compile_flags, link_flags) in forms.items():
                for source in "abc":
                    run(*common, level, *compile_flags, "-c", f"{source}.cc", "-o", f"{source}.o")
                run(*common, level, *link_flags, "-Wl,--icf=all", "-Wl,--gc-sections",
                    "a.o", "b.o", "c.o", "-o", "program")
                answers.add(run("./program"))
                code = run(clang.parent / "llvm-objdump", "-d", "--no-show-raw-insn", "program")
                assert "ud1" not in code, f"{name} {level}: a check is left in the program"
    assert len(answers) == 1, answers
    print("profile shape: checks are dropped and results stay the same in", len(forms) * 2, "forms")


if __name__ == "__main__":
    if sys.platform != "linux":
        raise SystemExit("only the Linux profile has checks")
    main()
