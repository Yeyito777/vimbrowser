#!/usr/bin/env python3
"""Check Web Locks and IndexedDB version changes between real tabs and workers.

Run python3 tests/engine_storage_locks_test.py build-ci/Release/vimbrowser
Linux needs Xvfb. Uses a private profile and loopback origins only.
Add --require-bfcache for a build with the back-forward cache enabled.
"""
import argparse
import http.server
import json
import threading

from engine_harness import launch, until
from engine_registry_test import result

PAGE = r"""<!doctype html><meta charset=utf-8><title>Storage locks</title><script>
window.restored = null;
addEventListener('pageshow', e => restored = e.persisted);
// A cached page must not show its old value before the next pageshow.
addEventListener('pagehide', () => restored = null);

// Each request is tracked by key, so one tab can make several for one name.
window.held = {};
function take(key, name, options = {}) {
  const r = held[key] = {state: 'waiting'};
  if (options.abortable) {
    r.abort = new AbortController();
    options = {signal: r.abort.signal};
  }
  navigator.locks.request(name, options, lock => {
    r.state = lock ? lock.mode : 'unavailable';
    if (lock) return new Promise(ok => r.release = ok);
  }).then(() => { if (r.state !== 'unavailable') r.state = 'released'; },
          e => { r.state = e.name; });
  return true;
}
// The lock belongs to this page's worker, which is cached along with the page.
async function takeInWorker(name) {
  window.worker = new Worker('/worker.js');
  return tell(worker, {name, hold: true});
}
async function names() {
  const all = await navigator.locks.query();
  return {held: all.held.map(l => l.name + ':' + l.mode).sort(),
          pending: all.pending.map(l => l.name + ':' + l.mode).sort()};
}

window.dbs = {};
function openDb(key, name, version, stubborn = false) {
  const r = dbs[key] = {state: 'opening', events: []};
  const request = indexedDB.open(name, version);
  request.onblocked = () => r.events.push('blocked');
  request.onupgradeneeded = e => {
    r.events.push('upgrade ' + e.oldVersion);
    if (!e.oldVersion) request.result.createObjectStore('s');
  };
  request.onerror = () => { r.state = request.error.name; };
  request.onsuccess = () => {
    r.state = 'open';
    r.db = request.result;
    r.db.onversionchange = () => {
      r.events.push('versionchange');
      if (!stubborn) closeDb(key);
    };
  };
  return true;
}
function closeDb(key) {
  dbs[key].db.close();
  dbs[key].state = 'closed';
  return true;
}
// Keeps one read-write transaction busy until told to write and finish.
function occupy(key) {
  const r = dbs[key];
  const tx = r.db.transaction('s', 'readwrite');
  const store = tx.objectStore('s');
  r.busy = true;
  r.tx = 'running';
  (function spin() {
    store.get('k').onsuccess = () => {
      if (r.busy) return spin();
      store.put('first', 'k');
    };
  })();
  tx.oncomplete = () => r.tx = 'done';
  tx.onabort = () => r.tx = 'aborted';
  return true;
}
function append(key) {
  const r = dbs[key];
  const tx = r.db.transaction('s', 'readwrite');
  const store = tx.objectStore('s');
  r.tx = 'waiting';
  const get = store.get('k');
  get.onsuccess = () => { r.seen = get.result; store.put('second', 'k'); };
  tx.oncomplete = () => r.tx = 'done';
  tx.onabort = () => r.tx = 'aborted';
  return true;
}

function tell(target, message) {
  return new Promise((ok, no) => {
    const channel = new MessageChannel();
    channel.port1.onmessage = e => e.data.error ? no(Error(e.data.error)) : ok(e.data.value);
    target.postMessage(message, [channel.port2]);
  });
}
// The worker holds a lock that the page then cannot have, and frees it again.
async function workerLock(kind) {
  let target;
  if (kind === 'dedicated') target = new Worker('/worker.js');
  if (kind === 'shared') {
    target = new SharedWorker('/worker.js').port;
    target.start();
  }
  if (kind === 'service') {
    await navigator.serviceWorker.register('/worker.js');
    target = (await navigator.serviceWorker.ready).active;
  }
  const available = () => navigator.locks.request(
      kind, {ifAvailable: true}, lock => Boolean(lock));
  const got = await tell(target, {name: kind, hold: true});
  const during = await available();
  await tell(target, {name: kind, hold: false});
  // The page queues behind the release, so this resolves only once it is free.
  const after = await navigator.locks.request(kind, lock => lock.name);
  if (kind === 'dedicated') {
    await tell(target, {name: kind, hold: true});
    target.terminate();
    await navigator.locks.request(kind, () => {});
  }
  return {got, during, after};
}
</script>"""

WORKER = r"""
const release = {};
async function handle({name, hold}) {
  if (!hold) {
    release[name]();
    return true;
  }
  return new Promise((ok, no) => {
    navigator.locks.request(name, lock => {
      ok(lock.mode);
      return new Promise(free => release[name] = free);
    }).catch(no);
  });
}
function reply(e) {
  const port = e.ports[0];
  handle(e.data).then(value => port.postMessage({value}),
                      error => port.postMessage({error: String(error)}));
}
self.onmessage = reply;
self.onconnect = e => { e.ports[0].onmessage = reply; };
self.oninstall = () => self.skipWaiting && skipWaiting();
"""


class Site(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        script = self.path == "/worker.js"
        body = (WORKER if script else PAGE).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/javascript" if script else "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class Tab:
    def __init__(self, browser, tab, url):
        self.b, self.id, self.url = browser, tab, url
        self.ready(url)

    def js(self, code):
        return self.b.js(self.id, code)

    def ready(self, url):
        def loaded():
            try:
                return self.js(f"location.href === {json.dumps(url)} && restored !== null"
                               " && document.readyState === 'complete'")
            except RuntimeError:
                return None  # Between documents.
        until(loaded, f"tab {self.id} at {url}")

    def open(self, url):
        self.b.ipc("open", self.id, url)
        self.ready(url)

    def back(self):
        """Returns whether the original page came from the back-forward cache."""
        self.b.ipc("back", self.id)
        self.ready(self.url)
        return self.js("restored")

    def close(self):
        self.b.ipc("tab-close", self.id)

    def take(self, key, name, **options):
        self.js(f"take({json.dumps(key)},{json.dumps(name)},{json.dumps(options)})")

    def lock(self, key, state):
        until(lambda: self.js(f"held[{json.dumps(key)}].state") == state,
              f"lock {key} to be {state} in tab {self.id}")

    def free(self, key):
        self.js(f"held[{json.dumps(key)}].release();true")
        self.lock(key, "released")

    def names(self):
        return result(self.b, self.id, "names()")

    def open_db(self, key, name, version, stubborn=False):
        self.js(f"openDb({json.dumps(key)},{json.dumps(name)},{version},{json.dumps(stubborn)})")

    def db(self, key, state):
        until(lambda: self.js(f"dbs[{json.dumps(key)}].state") == state,
              f"database {key} to be {state} in tab {self.id}")

    def events(self, key):
        return json.loads(self.js(f"JSON.stringify(dbs[{json.dumps(key)}].events)"))

    def tx(self, key, state):
        until(lambda: self.js(f"dbs[{json.dumps(key)}].tx") == state,
              f"transaction {key} to be {state} in tab {self.id}")


def check_locks(new_tab, first, second, other_origin, isolated):
    first.take("x", "x")
    first.lock("x", "exclusive")
    second.take("try", "x", ifAvailable=True)
    second.lock("try", "unavailable")
    second.take("x", "x")
    until(lambda: second.names() == {"held": ["x:exclusive"], "pending": ["x:exclusive"]},
          "the second tab to queue")
    assert second.js("held.x.state") == "waiting"
    # Another origin and another browsing context have their own locks.
    for tab in (other_origin, isolated):
        assert tab.names() == {"held": [], "pending": []}, tab.url
        tab.take("x", "x")
        tab.lock("x", "exclusive")
        tab.free("x")
    first.free("x")
    second.lock("x", "exclusive")
    second.free("x")

    for tab in (first, second):
        tab.take("s", "s", mode="shared")
        tab.lock("s", "shared")
    first.take("ex", "s", ifAvailable=True)
    first.lock("ex", "unavailable")
    first.take("ex", "s", abortable=True)
    until(lambda: first.names()["pending"] == ["s:exclusive"], "exclusive request to queue")
    first.js("held.ex.abort.abort();true")
    first.lock("ex", "AbortError")
    until(lambda: not first.names()["pending"], "aborted request to leave the queue")
    for tab in (first, second):
        tab.free("s")

    first.take("steal", "steal")
    first.lock("steal", "exclusive")
    second.take("steal", "steal", steal=True)
    second.lock("steal", "exclusive")
    first.lock("steal", "AbortError")
    second.free("steal")

    def holding(name):
        holder = new_tab()
        holder.take("x", name)
        holder.lock("x", "exclusive")
        return holder

    holder = holding("closed-tab")
    second.take("closed-tab", "closed-tab")
    until(lambda: second.names()["pending"] == ["closed-tab:exclusive"], "request to queue")
    holder.close()
    second.lock("closed-tab", "exclusive")
    second.free("closed-tab")
    # A page can enter the back-forward cache with its lock. A request made after
    # that evicts it.
    holder = holding("left-page")
    holder.open(other_origin.url)
    second.take("left-page", "left-page")
    second.lock("left-page", "exclusive")
    second.free("left-page")
    assert holder.back() is False, "cached page survived losing its lock"
    holder.close()
    until(lambda: first.names() == {"held": [], "pending": []}, "every lock to be released")
    print("PASS locks between tabs, origins and contexts, shared, abort, steal and page exit",
          flush=True)

    for kind in ("dedicated", "shared", "service"):
        assert result(first.b, first.id, f"workerLock('{kind}')") == {
            "got": "exclusive", "during": False, "after": kind}, kind
        print(f"PASS lock held by a {kind} worker", flush=True)


def check_databases(new_tab, away, first, second, require_bfcache):
    first.open_db("polite", "polite", 1)
    first.db("polite", "open")
    second.open_db("polite", "polite", 2)
    second.db("polite", "open")
    assert second.events("polite") == ["upgrade 1"], second.events("polite")
    assert first.events("polite") == ["upgrade 0", "versionchange"]
    first.db("polite", "closed")

    def block(name):
        """A new tab ignores the version change, so the second tab waits."""
        owner = new_tab()
        owner.open_db("db", name, 1, stubborn=True)
        owner.db("db", "open")
        second.open_db(name, name, 2)
        until(lambda: second.events(name) == ["blocked"], f"{name} upgrade to block")
        assert owner.events("db") == ["upgrade 0", "versionchange"], owner.events("db")
        assert second.js(f"dbs.{name}.state") == "opening"
        return owner

    def unblocked(name):
        second.db(name, "open")
        assert second.events(name) == ["blocked", "upgrade 1"], second.events(name)

    owner = block("closes")
    owner.js("closeDb('db')")
    unblocked("closes")
    owner.close()
    owner = block("exits")
    owner.close()
    unblocked("exits")
    # A page that is holding up a version change must not enter the cache.
    owner = block("leaves")
    owner.open(away)
    unblocked("leaves")
    assert owner.back() is False, "page blocking a version change was cached"
    owner.close()
    print("PASS version change: polite, blocked, closed tab and departed page", flush=True)

    for key, tab in (("one", first), ("two", second)):
        tab.open_db(key, "busy", 1)
        tab.db(key, "open")
    first.js("occupy('one')")
    second.js("append('two')")
    # A round trip through another store shows the queue is really held up.
    second.open_db("probe", "probe", 1)
    second.db("probe", "open")
    assert second.js("dbs.two.tx") == "waiting" and first.js("dbs.one.tx") == "running"
    first.js("dbs.one.busy = false;true")
    first.tx("one", "done")
    second.tx("two", "done")
    assert second.js("dbs.two.seen") == "first"
    print("PASS a waiting transaction runs after the one that blocks it", flush=True)

    owner = new_tab()
    owner.open_db("db", "cached", 1, stubborn=True)
    owner.db("db", "open")
    owner.open(away)
    if not owner.back():
        assert not require_bfcache, "page with an idle connection was not cached"
        owner.close()
        print("SKIP cached page: back-forward cache is off", flush=True)
        return
    assert owner.js("dbs.db.state") == "open"
    owner.open(away)
    second.open_db("cached", "cached", 2)
    second.db("cached", "open")
    assert owner.back() is False, "cached page kept an outdated connection"
    owner.close()
    print("PASS a cached page is evicted for a version change", flush=True)


def check_departed_waiters(new_tab, away, first, second, require_bfcache):
    """Nobody may wait for a lock that a page took into the back-forward cache."""
    # Such a page is cached, and keeps its lock, while nobody wants the lock.
    holder = new_tab()
    holder.take("x", "kept")
    holder.lock("x", "exclusive")
    holder.open(away)
    if holder.back():
        second.take("kept", "kept", ifAvailable=True)
        second.lock("kept", "unavailable")
    else:
        assert not require_bfcache, "page with an unwanted lock was not cached"
    holder.close()

    holder = new_tab()
    holder.take("x", "waiting")
    holder.lock("x", "exclusive")
    second.take("waiting", "waiting")
    until(lambda: second.names()["pending"] == ["waiting:exclusive"], "request to queue")
    holder.open(away)
    second.lock("waiting", "exclusive")
    second.free("waiting")
    assert holder.back() is False, "cached page survived losing its lock"
    holder.close()
    print("PASS a waiting tab gets the lock of a page that leaves", flush=True)

    holder = new_tab()
    assert result(holder.b, holder.id, "takeInWorker('worker')") == "exclusive"
    second.take("worker", "worker")
    until(lambda: second.names()["pending"] == ["worker:exclusive"], "request to queue")
    holder.open(away)
    second.lock("worker", "exclusive")
    second.free("worker")
    holder.close()
    print("PASS a waiting tab gets the lock of a departed page's worker", flush=True)

    # The departed page is itself waiting, ahead of the second tab.
    first.take("chain", "chain")
    first.lock("chain", "exclusive")
    middle = new_tab()
    middle.take("x", "chain")
    until(lambda: first.names()["pending"] == ["chain:exclusive"], "first request to queue")
    second.take("chain", "chain")
    until(lambda: first.names()["pending"] == ["chain:exclusive"] * 2, "second request to queue")
    middle.open(away)
    first.free("chain")
    second.lock("chain", "exclusive")
    second.free("chain")
    middle.close()
    print("PASS a departed page in the queue does not block the tab behind it", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--require-bfcache", action="store_true")
    args = parser.parse_args()
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        page = f"http://127.0.0.1:{server.server_port}/page"
        away = f"http://localhost:{server.server_port}/away"
        try:
            with launch(args.binary, url=page) as b:
                first = Tab(b, b.json("tabs")["active_tabid"], page)

                def new_tab(url=page):
                    return Tab(b, b.json("open-background-tab", url)["tabs"][-1]["id"], url)

                second = new_tab()
                other_origin = new_tab(away)
                isolated = Tab(b, b.json("open-background-context-tab-brief", "isolated",
                                         page)["tab"]["id"], page)
                check_locks(new_tab, first, second, other_origin, isolated)
                check_databases(new_tab, away, first, second, args.require_bfcache)
                # A renderer killed for a bad interface request would have lost these.
                for tab in (first, second, other_origin, isolated):
                    assert tab.js("typeof take") == "function", tab.url
                log = (b.profile / "browser.log").read_text(errors="replace")
                assert "Terminating render" not in log, log[-2000:]
                check_departed_waiters(new_tab, away, first, second, args.require_bfcache)
        finally:
            server.shutdown()
    print("PASS Web Locks and IndexedDB")


if __name__ == "__main__":
    main()
