#!/usr/bin/env python3
"""Restore mixed-context sessions twice, optionally starting on an older binary."""

import argparse
from pathlib import Path
import tempfile

from engine_harness import MAC, launch, release_binary, until
from engine_lifecycle_test import pages


def session(url):
    state = ["folder=7\t0\t1024\tFixture", "folder_pinned=7", "active=222",
             "next_tab_id=700", "shader=off"]
    tabs = []
    for i in range(223):
        context = "fixture-mail" if i >= 200 else None
        folder = 7 if i % 2 else 0
        order = 1000 + i * 1024
        pin = "on" if i % 3 == 0 else "off"
        address = f"{url}/{i}"
        tab = dict(id=400+i, url=address, context=context, folder_id=folder,
                   sidebar_sort_order=order, pinned=(pin == "on"))
        tabs.append(tab)
        if context:
            state.append(f"context_tab={context}\t{400+i}\t{folder}\t{order}\t{pin}\t{address}")
        else:
            state.extend([f"tab={address}", f"tab_id={400+i}", f"tab_folder={folder}",
                          f"tab_order={order}", f"tab_pinned={pin}"])
    return "\n".join(state) + "\n", tabs


def check(b, expected):
    data = b.json("tabs")
    assert data["active_tabid"] == 622, data["active_tabid"]
    assert len(data["tabs"]) == len(expected)
    for i, (got, want) in enumerate(zip(data["tabs"], expected)):
        assert (got["index"], got["tab"], got["active"]) == (i, i + 1, want["id"] == 622)
        for key in ("id", "url", "context", "folder_id", "sidebar_sort_order", "pinned"):
            assert got[key] == want[key], (key, want, got)
    for tab_id in (500, 601):
        # Both default and named dormant tabs must stay dormant after listing.
        inactive = data["tabs"][tab_id - 400]
        for key, value in dict(activity_remaining_ms=0, audible=False, title="",
                               loading=False, can_go_back=False, can_go_forward=False,
                               fps_has_sample=False, fps=None, refresh_rate=0).items():
            assert inactive[key] == value, (key, inactive)
        detail = b.json("diagnose-tab", tab_id)
        assert not detail["browser_present"] and detail["tab"] == inactive, detail
    until(lambda: b.js(622, "document.readyState") == "complete", "named tab loaded")
    status = b.json("status")
    data = b.json("tabs")
    for key, value in data.items():
        if key != "tabs":
            assert status[key] == value, (key, status[key], value)
    assert status["tabs"] == len(data["tabs"])
    active = data["tabs"][status["active_index"]]
    for key in ("title", "url", "context", "audible"):
        assert status[key] == active[key], (key, status[key], active[key])


def seed_upgrade(previous, fixture, state):
    # Exercise a real prior session save and both on-disk profile roots.
    # Both contexts use the same origin, cookie name and storage key.
    with launch(release_binary(previous), state=state, fixture=fixture) as b:
        for tab, label in ((622, "mail"), (400, "default")):
            until(lambda: b.js(tab, "document.title") == "Fixture", "prior page")
            assert b.js(tab, "document.cookie || localStorage.getItem('prior') || '-'") == "-"
            b.js(tab, f"localStorage.setItem('prior', '{label}');"
                      f"document.cookie = 'prior={label}; Max-Age=3600; Path=/'")
        b.close_window()


def check_upgrade(b):
    for tab, label in ((622, "mail"), (400, "default")):
        value = b.js(tab, "localStorage.getItem('prior') + '/' + document.cookie")
        assert value == f"{label}/prior={label}", (tab, value)


def run(binary, previous=None):
    with pages() as server, tempfile.TemporaryDirectory(
            prefix="vb-session-", dir="/tmp" if MAC else None, ignore_cleanup_errors=MAC) as fixture:
        url = f"http://127.0.0.1:{server.server_port}"
        state, expected = session(url)
        if previous:
            seed_upgrade(previous, fixture, state)
            state = ""  # Load the state actually saved by the previous binary.
        with launch(binary, state=state, fixture=fixture) as b:
            check(b, expected)
            if previous:
                check_upgrade(b)
            title = '日本語  "Title"\twith spaces'
            assert b.js(622, f"document.title = '{title}'") == title
            until(lambda: '"Title"' in b.json("status")["title"], "title update")
            assert b.js(622, 'localStorage.setItem("session", "mail"); "ok"') == "ok"
            assert b.js(400, 'localStorage.getItem("session") || "empty"') == "empty"
            assert b.js(400, 'localStorage.setItem("session", "default"); "ok"') == "ok"
            extra = b.json("open-background-context-tab-brief",
                           "fixture-second", url+"/extra")["tab"]
            assert extra["id"] == 700, extra
            assert b.js(700, 'localStorage.getItem("session") || "empty"') == "empty"
            assert b.js(700, 'localStorage.setItem("session", "second"); "ok"') == "ok"
            # A stale alias must never reopen the default storage under a
            # different name. The failed request must not add another tab.
            alias = Path(fixture) / "cef" / "contexts-alias"
            alias.symlink_to("Default", target_is_directory=True)
            try:
                b.ipc("open-background-context-tab-brief", "alias", url+"/alias")
            except RuntimeError as error:
                assert "symlink" in str(error), error
            else:
                raise AssertionError("context alias unexpectedly opened")
            finally:
                alias.unlink()
            expected.append(extra)
            check(b, expected)
            b.close_window()
        for _ in range(2):
            with launch(binary, fixture=fixture) as b:
                check(b, expected)
                if previous:
                    check_upgrade(b)
                for tab_id, label in ((622, "mail"), (400, "default"), (700, "second")):
                    value = b.js(tab_id, 'localStorage.getItem("session")')
                    assert value == label, (tab_id, value)
                check(b, expected)
                b.close_window()
        print("PASS 224 tabs, two restarts, three separate persistent storage contexts")
        if previous:
            print("PASS upgrade from", previous, "with isolated cookies and local storage")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--upgrade-from", type=Path,
                        help="use this older Release directory for the first launch")
    args = parser.parse_args()
    run(args.binary, args.upgrade_from)
