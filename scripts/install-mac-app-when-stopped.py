#!/usr/bin/env python3
"""Install a signed arm64 bundle without quitting or launching the browser.

Keep the previous bundle for rollback. The default consumes a staged bundle.
Use --copy for a build directory that should stay in place.
"""
import argparse
from contextlib import ExitStack
from datetime import datetime
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def require_stopped(parser, destination):
    # comm contains the executable path. A shell command mentioning it is fine.
    processes = subprocess.check_output(["/bin/ps", "-axww", "-o", "pid=,comm="],
                                        text=True)
    roots = tuple(str(root / "Contents") + "/" for root in
                  (destination, destination.resolve()))
    running = []
    for line in processes.splitlines():
        parts = line.strip().split(None, 1)
        if len(parts) == 2 and parts[1].startswith(roots):
            running.append(parts[0])
    if running:
        parser.exit(2, "Installed browser or helpers still running (PIDs " +
                    ", ".join(running) + "). Quit first. Nothing changed.\n")


def verify(parser, app):
    subprocess.run(["/usr/bin/codesign", "--verify", "--deep", "--strict",
                    str(app)], check=True)
    architecture = subprocess.check_output(
        ["/usr/bin/lipo", "-archs", str(app / "Contents/MacOS/vimbrowser")],
        text=True).strip()
    if architecture != "arm64":
        parser.error(f"expected arm64 staged executable, got {architecture}")


def replace(undo, incoming, target, backup):
    if target.exists() or target.is_symlink():
        target.rename(backup)
        undo.callback(backup.rename, target)
    incoming.rename(target)
    undo.callback(target.rename, incoming)


def workspace(stack, parent):
    parent.mkdir(parents=True, exist_ok=True)
    return Path(stack.enter_context(tempfile.TemporaryDirectory(
        dir=parent, prefix=".vimbrowser-install-")))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--staged-app", required=True, type=Path)
    parser.add_argument("--destination", type=Path,
                        default=Path.home() / "Applications/vimbrowser.app")
    parser.add_argument("--copy", action="store_true")
    parser.add_argument("--ipc-binary", type=Path)
    bindir = Path.home() / ".local/bin"
    parser.add_argument("--ipc-destination", type=Path, default=bindir / "vimbrowser-ipc")
    parser.add_argument("--screenshot-destination", type=Path,
                        default=bindir / "vimbrowser-ipc-screenshot")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    staged, destination = args.staged_app.resolve(), args.destination.absolute()
    installed = destination.resolve()
    if (staged == installed or installed in staged.parents or staged in installed.parents
            or not (staged / "Contents/MacOS/vimbrowser").is_file()):
        parser.error("a separate complete staged app is required")
    files = []
    if args.ipc_binary:
        files = [(args.ipc_binary.with_name("vimbrowser-ipc-screenshot"),
                  args.screenshot_destination), (args.ipc_binary, args.ipc_destination)]
        for source, target in files:
            if not source.is_file() or target.is_dir():
                parser.error(f"cannot install {source} at {target}")
        if args.ipc_destination.resolve() == args.screenshot_destination.resolve():
            parser.error("the IPC client and screenshot helper need separate paths")

    # Do the cheap process check before reading the entire signed framework.
    require_stopped(parser, destination)
    if args.check:
        verify(parser, staged)
        print("Ready to install. No changes made.")
        return

    with ExitStack() as work:
        if args.copy:
            copy = workspace(work, destination.parent) / destination.name
            subprocess.run(["/usr/bin/ditto", str(staged), str(copy)], check=True)
            staged = copy
        verify(parser, staged)
        prepared = []
        for source, target in files:
            folder = workspace(work, target.parent)
            incoming = folder / "incoming"
            shutil.copy2(source, incoming)
            incoming.chmod(0o755)
            prepared.append((incoming, target, folder / "previous"))

        # The user can reopen the browser while ditto or codesign is running.
        require_stopped(parser, destination)
        stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
        rollback = destination.parent / f".vimbrowser-rollback-{stamp}-{os.getpid()}"
        previous = rollback / destination.name
        with ExitStack() as undo:
            if destination.exists() or destination.is_symlink():
                rollback.mkdir(mode=0o700)
                undo.callback(rollback.rmdir)
            for entry in prepared:
                replace(undo, *entry)
            replace(undo, staged, destination, previous)
            undo.pop_all()

    register = Path("/System/Library/Frameworks/CoreServices.framework/Frameworks/"
                    "LaunchServices.framework/Support/lsregister")
    if register.exists():
        subprocess.run([str(register), "-f", str(destination)], check=True)
    print(f"Installed {destination}")
    if previous.exists():
        print(f"Previous app saved at {previous}")
    print("No application was launched.")


if __name__ == "__main__":
    main()
