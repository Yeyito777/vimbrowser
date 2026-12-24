#!/usr/bin/env python3
"""The default sandbox: which process is confined how, as the kernel sees it.

Reads the state of every process and then makes real system calls inside live
processes with ptrace: a compromised renderer can make the same ones. The same
calls must work without the sandbox, or they would prove nothing.

Where the kernel cannot do it, the browser starts without the sandbox and says
so, unless VIMBROWSER_SANDBOX=1 asked for it.
"""
import argparse
import ctypes
import os
from pathlib import Path
import platform
import shlex
import signal
import struct
import subprocess
import tempfile
import time

import psutil

from engine_harness import launch, until

libc = ctypes.CDLL(None, use_errno=True)
libc.ptrace.argtypes = [ctypes.c_long, ctypes.c_long, ctypes.c_void_p, ctypes.c_void_p]
libc.ptrace.restype = ctypes.c_long
CONT, SINGLESTEP, GETREGS, SETREGS, ATTACH, DETACH = 7, 9, 12, 13, 16, 17
GETSIGMASK, SETSIGMASK = 0x420a, 0x420b
OPENAT, SOCKET, KILL = 257, 41, 62
AT_FDCWD = -100

# user_regs_struct of x86-64.
REGS = ("r15 r14 r13 r12 rbp rbx r11 r10 r9 r8 rax rcx rdx rsi rdi orig_rax rip cs "
        "eflags rsp ss fs_base gs_base ds es fs gs").split()


class Inside:
    """Make system calls in a stopped process, as its own code would."""

    def __init__(self, pid):
        self.pid = pid
        self.mask = ctypes.c_uint64()

    def ptrace(self, request, address=0, data=0):
        ctypes.set_errno(0)
        result = libc.ptrace(request, self.pid, address, data)
        if result == -1 and ctypes.get_errno():
            raise OSError(ctypes.get_errno(), os.strerror(ctypes.get_errno()), f"ptrace {request}")

    def wait(self):
        _, status = os.waitpid(self.pid, 0x40000000)  # __WALL
        assert os.WIFSTOPPED(status), f"process {self.pid} ended: {status:#x}"
        return os.WSTOPSIG(status)

    def __enter__(self):
        self.memory = open(f"/proc/{self.pid}/mem", "r+b", buffering=0)
        # An idle main thread waits in a system call, just after the instruction.
        until(self.stop_in_a_call, f"process {self.pid} to be idle")
        return self

    def stop_in_a_call(self):
        self.ptrace(ATTACH)
        while (stop := self.wait()) != signal.SIGSTOP:
            self.ptrace(CONT, 0, stop)
        self.saved = self.regs()
        self.ptrace(GETSIGMASK, 8, ctypes.addressof(self.mask))
        self.memory.seek(self.saved["rip"] - 2)
        if self.memory.read(2) == b"\x0f\x05":
            return True
        self.ptrace(DETACH)
        return False

    def __exit__(self, *error):
        self.memory.close()
        try:
            self.set_regs(self.saved)
            self.ptrace(DETACH)
        except OSError:
            if not error[0]:
                raise

    def regs(self):
        buffer = ctypes.create_string_buffer(8 * len(REGS))
        self.ptrace(GETREGS, 0, ctypes.addressof(buffer))
        return dict(zip(REGS, struct.unpack(f"{len(REGS)}Q", buffer.raw)))

    def set_regs(self, values):
        data = struct.pack(f"{len(REGS)}Q", *(values[r] & (2**64 - 1) for r in REGS))
        self.ptrace(SETREGS, 0, ctypes.addressof(ctypes.create_string_buffer(data, len(data))))

    def call(self, number, *args):
        """The result, or a negative errno, or "crash" if the filter ends the process."""
        stack = (self.saved["rsp"] - 65536) & ~15
        values = []
        for arg in args:
            if isinstance(arg, bytes):
                self.memory.seek(stack + 256)
                self.memory.write(arg + b"\0")
                arg = stack + 256
            values.append(arg)
        values += [0] * (6 - len(values))
        regs = dict(self.saved, rax=number, orig_rax=2**64 - 1, rip=self.saved["rip"] - 2,
                    rsp=stack, **dict(zip("rdi rsi rdx r10 r8 r9".split(), values)))
        self.set_regs(regs)
        # A filter may hand the call to a signal handler in the process, which
        # answers it or stops the process. Follow it to the next instruction.
        deliver = 0
        for _ in range(2000000):
            self.ptrace(SINGLESTEP, 0, deliver)
            stop = self.wait()
            deliver = 0 if stop == signal.SIGTRAP else stop
            if deliver in (signal.SIGSEGV, signal.SIGABRT, signal.SIGILL):
                # Take back the call, for the next one. The handler had SIGSYS blocked.
                self.ptrace(SETSIGMASK, 8, ctypes.addressof(self.mask))
                return "crash"
            now = self.regs()
            if not deliver and now["rip"] == self.saved["rip"] and now["rsp"] == stack:
                return struct.unpack("q", struct.pack("Q", now["rax"]))[0]
        raise AssertionError(f"system call {number} never returned")


def refused(result):
    return result == "crash" or result < 0


def attempts(pid, secret, browser):
    """What the main thread of `pid` gets for calls it has no business making."""
    with Inside(pid) as process:
        return {
            "read the home directory": process.call(OPENAT, AT_FDCWD, bytes(Path.home()), 0o200000),
            "read a file": process.call(OPENAT, AT_FDCWD, bytes(secret), 0),
            "write a file": process.call(OPENAT, AT_FDCWD, bytes(secret), 1),
            "an internet socket": process.call(SOCKET, 2, 1, 0),
            "a local socket": process.call(SOCKET, 1, 1, 0),
            "see the browser": process.call(KILL, browser, 0),
        }


def all_filtered(pid):
    """Is the system call filter on every thread?"""
    for thread in Path(f"/proc/{pid}/task").iterdir():
        try:
            if "Seccomp:\t2\n" not in (thread / "status").read_text():
                return False
        except (FileNotFoundError, ProcessLookupError):
            pass  # It ended.
    return True


def inspect(b):
    """{role: [what the kernel says about each such process]}"""
    roles = {p["id"]: p["type"] for p in b.browser_cdp("SystemInfo.getProcessInfo")["processInfo"]}
    own = {n: os.readlink(f"/proc/self/ns/{n}") for n in ("user", "pid", "net")}
    found = {}
    for child in psutil.Process(b.process.pid).children(recursive=True):
        try:
            args = child.cmdline()
            status = dict(line.split(":\t", 1) for line in
                          Path(f"/proc/{child.pid}/status").read_text().splitlines()
                          if ":\t" in line)
            spaces = {n: os.readlink(f"/proc/{child.pid}/ns/{n}") != own[n] for n in own}
            root = os.readlink(f"/proc/{child.pid}/root")
        except (psutil.NoSuchProcess, FileNotFoundError):
            continue
        kind = next((a[7:] for a in args if a.startswith("--type=")), "?")
        role = roles.get(child.pid) or kind
        if role == "zygote":
            role = "zygote (plain)" if "--no-zygote-sandbox" in args else "zygote"
        found.setdefault(role, []).append({
            "pid": child.pid, "namespaces": all(spaces.values()), "any namespace": any(spaces.values()),
            "root": root == "/", "filter": status["Seccomp"].strip() == "2" and all_filtered(child.pid),
            "privileges": status["NoNewPrivs"].strip() != "1",
            "capabilities": int(status["CapEff"], 16),
            "switch": "--no-sandbox" in args,
        })
    return found


# Chrome on Linux leaves these two outside as well: they reach the network and
# the sound server for everyone else.
OPEN_SERVICES = {"network.mojom.NetworkService", "audio.mojom.AudioService"}


def check_confined(found):
    for role, processes in found.items():
        for p in processes:
            note = (role, p)
            assert not p["switch"], note
            if role in OPEN_SERVICES or role == "zygote (plain)":
                assert not p["any namespace"], note
            elif role == "zygote":
                # Two processes: the namespace's init and the one that forks.
                assert p["namespaces"] and not p["root"], note
            elif role in ("GPU", "broker"):
                # Needs the real /dev and drivers: a filter and a broker with a
                # list of files instead of namespaces. With other GPUs
                # than AMD's, Chromium goes on without both if threads run already.
                assert not p["privileges"] and not p["capabilities"], note
                assert p["filter"] or (role == "GPU" and "broker" not in found), note
            else:
                assert p["namespaces"] and not p["root"], note
                assert p["filter"] and not p["privileges"] and not p["capabilities"], note
    assert {"renderer", "GPU", "zygote", "zygote (plain)",
            "network.mojom.NetworkService", "storage.mojom.StorageService"} <= set(found), set(found)


PAGE = """<!doctype html><title>loading</title><canvas></canvas><script>
  localStorage.x = 1;
  const audio = new AudioContext(); audio.createOscillator().connect(audio.destination);
  indexedDB.open('x').onsuccess = () => document.title = 'ready';
</script>"""


def ask(value):
    """Set VIMBROWSER_SANDBOX for the browsers started from here on."""
    os.environ.pop("VIMBROWSER_SANDBOX", None)
    if value is not None:
        os.environ["VIMBROWSER_SANDBOX"] = value


def session(binary, scratch, sandbox):
    ask(None if sandbox else "0")
    secret = scratch / "secret"
    secret.write_text("secret")
    page = scratch / "page.html"
    page.write_text(PAGE)
    with launch(binary, url=page.as_uri(),
                switches=("--alsa-output-device=null", "--enable-logging=stderr",
                          "--autoplay-policy=no-user-gesture-required")) as b:
        until(lambda: b.json("status").get("title") == "ready", "page")
        until(lambda: "audio.mojom.AudioService" in inspect(b), "audio service")
        found = inspect(b)
        if sandbox:
            # The GPU process confines itself a moment after its start, or says
            # why not. With an AMD GPU or software rendering (vendor 0) it has to.
            warned = "called with multiple threads in process gpu-process"
            log = b.profile / "browser.log"
            until(lambda: inspect(b)["GPU"][0]["filter"] or
                  warned in log.read_text(errors="replace"), "GPU process filter")
            found = inspect(b)
            check_confined(found)
            gpu_confined = found["GPU"][0]["filter"]
            vendors = {d["vendorId"] for d in b.browser_cdp("SystemInfo.getInfo")["gpu"]["devices"]}
            assert gpu_confined or vendors - {0, 0x1002}, "GPU process without its filter"
            if not gpu_confined:
                print("NOTE the GPU process has threads already and runs without its filter",
                      flush=True)
        else:
            assert all(p["switch"] and not p["filter"] and not p["any namespace"]
                       for processes in found.values() for p in processes), found
        for role in ("GPU", "storage.mojom.StorageService", "renderer"):
            result = attempts(found[role][0]["pid"], secret, b.process.pid)
            print(f"{'sandboxed' if sandbox else 'plain'} {role}: {result}", flush=True)
            if sandbox and (role != "GPU" or gpu_confined):
                assert all(map(refused, result.values())), (role, result)
            else:
                assert len(result) == 6 and not any(map(refused, result.values())), (role, result)


def without(limit):
    """A command that runs another where the kernel refuses one kind of namespace.

    Limits hold in all inner namespaces, and the user namespace of a normal user
    takes the single one left.
    """
    script = (f"echo {int('user' in limit)} > /proc/sys/user/{limit} && "
              'exec unshare --user --map-user=1000 --map-group=1000 "$@"')
    return ("unshare", "--user", "--map-root-user", "sh", "-c", script, "sh")


def check_fallback(binary, scratch):
    """The default gives way to a kernel without support, and says why."""
    launcher = scratch / "vimbrowser"
    launcher.write_text(f'#!/bin/sh\nexec {shlex.join(without("max_user_namespaces"))} '
                        f'{shlex.quote(str(binary))} "$@"\n')
    launcher.chmod(0o755)
    ask(None)
    with launch(launcher, url="data:text/html,<title>ready</title>") as b:
        until(lambda: b.json("status").get("title") == "ready", "page without a sandbox")
        assert all(p["switch"] and not p["filter"]
                   for processes in inspect(b).values() for p in processes)
        log = (b.profile / "browser.log").read_text(errors="replace")
        assert "running without the sandbox: this kernel refuses unprivileged user" in log, log


def check_refusals(binary, scratch):
    """Asked for and not possible is an error, before a profile is touched."""
    def start(value, *args, wrapper=()):
        ask(value)
        profile = scratch / "unused"
        env = dict(os.environ, HOME=str(scratch), VIMBROWSER_PROFILE_DIR=str(profile),
                   VIMBROWSER_DWM_SAVE_ARGV="off")
        env.pop("DISPLAY", None)
        result = subprocess.run([*wrapper, binary, *args], env=env, capture_output=True,
                                text=True, timeout=10)
        assert result.returncode == 1 and not profile.exists(), result
        return result.stderr

    assert "must be 0 or 1" in start("yes")
    for switch in ("--no-sandbox", "-no-sandbox", "--no-zygote", "--disable-gpu-sandbox",
                   "--disable-namespace-sandbox", "--disable-seccomp-filter-sandbox=1"):
        for value in ("1", None):
            assert "contradicts" in start(value, switch), (value, switch)
    assert "root" in start("1", wrapper=("unshare", "--user", "--map-root-user"))
    for limit, message in (("max_user_namespaces", "refuses unprivileged user namespaces"),
                           ("max_pid_namespaces", "refuses process and network namespaces")):
        assert message in start("1", wrapper=without(limit)), limit


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    binary = parser.parse_args().binary.resolve(strict=True)
    if platform.machine() != "x86_64":
        raise SystemExit("this test knows the registers of x86-64 only")
    with tempfile.TemporaryDirectory(prefix="vb-sandbox-") as tmp:
        check_refusals(binary, Path(tmp))
        check_fallback(binary, Path(tmp))
        for sandbox in (False, True):
            session(binary, Path(tmp), sandbox)
    print("PASS sandbox: namespaces, filters, privileges, files, sockets, refusals, fallback")


if __name__ == "__main__":
    main()
