#!/usr/bin/env python3
"""The browser notices when the user signs in to or out of Google on the web.

A change of Google's sign-in cookie makes the browser ask Google which accounts
are signed in. The answer is the login status that federated sign-in (FedCM) uses
for Google. A local server plays Google here.

Linux: python3 tests/engine_google_login_test.py build-ci/Release/vimbrowser
macOS: python3 tests/engine_google_login_test.py Release/vimbrowser.app/Contents/MacOS/vimbrowser
"""

import argparse
import base64
from contextlib import contextmanager
import http.server
import json
from pathlib import Path
import tempfile
import threading
from urllib.parse import parse_qs, urlsplit

from engine_harness import MAC, launch, until


def account(signed_out=False):
    """A base64 google_apis/gaia/list_accounts_response.proto with one account."""
    def text(field, value):
        return bytes([field << 3 | 2, len(value)]) + value
    fields = text(3, b"someone@example.com") + text(10, b"12345")
    fields += bytes([9 << 3, 1, 14 << 3, signed_out])
    return base64.b64encode(text(1, fields))


@contextmanager
def google():
    """Account requests get the prepared replies in order, the last one for good."""
    asked, replies = [], []

    class Handler(http.server.BaseHTTPRequestHandler):
        def reply(self, status, body, kind):
            self.send_response(status)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            self.reply(200, b"<title>Google</title>", "text/html")

        def do_POST(self):
            body = self.rfile.read(int(self.headers["Content-Length"]))
            status, reply = replies.pop(0) if len(replies) > 1 else replies[0]
            asked.append((self.path, dict(self.headers), body))
            self.reply(status, reply, "text/plain")

        def log_message(self, *_):
            pass

    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            yield f"http://localhost:{server.server_port}", asked, replies
        finally:
            server.shutdown()


def preferences(profile):
    try:
        return json.loads((profile / "cef/Default/Preferences").read_text())
    except (FileNotFoundError, json.JSONDecodeError):
        return {}


def login_status(profile, origin):
    """What the profile has stored for the origin, or None."""
    stored = preferences(profile).get("profile", {}).get("content_settings", {}).get(
        "exceptions", {}).get("fedcm_idp_signin", {}).get(origin + ",*")
    return stored and stored["setting"]["chosen-objects"][0]["idp-signin-status"]


def check(binary):
    with google() as (origin, asked, replies), \
            tempfile.TemporaryDirectory(ignore_cleanup_errors=MAC) as tmp:
        old = Path(tmp) / "cef/Default/Preferences"
        old.parent.mkdir(parents=True)
        old.write_text(json.dumps({"gaia_cookie": {
            "last_list_accounts_binary_data": account().decode()}}))
        with launch(binary, fixture=tmp, url=origin + "/", switches=(
                f"--google-url={origin}", f"--gaia-url={origin}")) as b:
            run(b, Path(tmp), origin, asked, replies)


def run(b, profile, origin, asked, replies):
    tab = b.json("tabs")["active_tabid"]
    until(lambda: b.js(tab, "document.title") == "Google", "Google's page")

    def set_cookie(name, value, age=3600):
        b.js(tab, f"document.cookie = '{name}={value}; path=/; max-age={age}'")

    def expect(status):
        until(lambda: login_status(profile, origin) is status,
              f"login status {status}", 25)

    set_cookie("other", 1)
    # One request fails and is made again.
    replies[:] = [(503, b""), (200, account())]
    set_cookie("SAPISID", 1)
    expect(True)
    assert len(asked) == 2, asked
    for path, headers, body in asked:
        url = urlsplit(path)
        assert url.path == "/ListAccounts", path
        assert parse_qs(url.query)["source"] == ["ChromiumBrowser"], path
        assert "SAPISID=1" in headers["Cookie"], headers
        assert headers["Origin"] == "https://www.google.com", headers
        assert body == b" ", body
    print("PASS signed in", flush=True)

    # Overwriting a cookie removes and adds it, which may count as two changes.
    replies[:] = [(200, account(signed_out=True))]
    set_cookie("SAPISID", 2)
    expect(False)
    print("PASS signed out, the account is still listed", flush=True)

    replies[:] = [(200, account())]
    set_cookie("SAPISID", 3)
    expect(True)
    # Only the status is stored, not the accounts. This profile starts with a
    # list that an earlier version kept.
    assert "gaia_cookie" not in preferences(profile), "account list on disk"
    print("PASS no account list on disk", flush=True)

    # An answer that makes no sense is asked for once more. Then nobody is
    # signed in.
    asked.clear()
    replies[:] = [(200, b"!")]
    set_cookie("SAPISID", "", 0)
    expect(False)
    assert len(asked) == 2, asked
    print("PASS cookie removed", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    check(parser.parse_args().binary)
    print("PASS all Google login checks", flush=True)
