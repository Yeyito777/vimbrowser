#!/usr/bin/env python3
"""Check the records of child list observers, and DevTools heap sampling.

python3 tests/engine_mutation_test.py build-source/Release/vimbrowser [--control OLD_BINARY]

Nested changes of one node must end in one record, nodes nobody observes in
none. Observers are also added while a change is under way, from the unload
handler of a frame being removed. With --control the exact records must equal
those of another build.
"""
import argparse
import json
import time
import urllib.request

from engine_harness import launch

RECORDS = r"""(async () => {
  const name = n => n ? (n.id || n.nodeName + (n.data ?? '')) : null;
  const show = r => [name(r.target), [...r.addedNodes].map(name).join(), [...r.removedNodes].map(name).join(),
                     name(r.previousSibling), name(r.nextSibling)].join('|');
  const out = {};
  const run = async (key, setup, change) => {
    document.body.innerHTML = '<div id=seen><p id=a></p><p id=b></p></div><div id=other><p id=c></p></div>';
    const got = [], mo = new MutationObserver(l => got.push(...l.map(show)));
    setup(mo); mo.takeRecords();
    await change(mo); got.push(...mo.takeRecords().map(show)); mo.disconnect(); out[key] = got;
  };
  const el = id => document.getElementById(id), child = {childList: true}, deep = {childList: true, subtree: true};
  const make = id => Object.assign(document.createElement('p'), {id});
  const on = (id, options = child) => mo => mo.observe(el(id), options);
  await run('append', on('seen'), () => { el('seen').append(make('n'), 'text'); el('other').append(make('m')); });
  await run('insertBefore', on('seen'), () => el('seen').insertBefore(make('n'), el('b')));
  await run('move', on('seen'), () => el('seen').insertBefore(el('b'), el('a')));
  await run('moveAcross', on('seen'), () => el('seen').append(el('c')));
  await run('moveOut', on('seen'), () => el('other').append(el('a')));
  await run('replaceChild', on('seen'), () => el('seen').replaceChild(make('n'), el('a')));
  await run('replaceSelf', on('seen'), () => el('seen').replaceChild(el('b'), el('a')));
  await run('replaceChildren', on('seen'), () => el('seen').replaceChildren(make('n'), make('o')));
  await run('innerHTML', on('seen'), () => { el('seen').innerHTML = '<p id=x></p>y<p id=z></p>'; });
  await run('innerHTMLone', on('a'), () => { el('a').innerHTML = 'x'; el('a').innerHTML = '<b id=q></b>'; });
  await run('textContent', on('seen'), () => { el('seen').textContent = 't'; el('seen').textContent = 'u'; });
  await run('unseen', on('seen'), () => { el('other').innerHTML = '<p></p>'; el('c')?.remove(); el('a').append('deep'); });
  await run('subtree', on('seen', deep), () => { el('a').innerHTML = '<i id=i></i>'; el('i').append(make('n')); el('a').remove(); });
  await run('detachedSubtree', on('seen', deep), () => { const a = el('a'); a.remove(); a.append(make('n')); });
  await run('parser', mo => mo.observe(document.body, deep), async () => {
    const f = document.createElement('iframe'); f.id = 'frame'; document.body.append(f);
    const d = f.contentDocument; d.open(); d.write('<body><div id=w>'); const got = new MutationObserver(() => {});
    got.observe(d.body, child); d.write('<p id=p1></p>x<table><tr><td id=t></td></tr></table></div><p id=p2>'); d.close();
    out.written = got.takeRecords().map(show); });
  // The outer change starts with nobody looking, the inner one is the same node.
  await run('duringUnload', () => {}, async mo => {
    const f = document.createElement('iframe'); el('seen').prepend(f);
    f.contentWindow.addEventListener('unload', () => { mo.observe(el('seen'), child); el('seen').append(make('late')); });
    el('seen').innerHTML = '<p id=fresh></p>'; el('seen').append(make('after')); });
  await run('duringUnloadSeen', on('seen'), async mo => {
    const f = document.createElement('iframe'); el('seen').prepend(f); mo.takeRecords();
    f.contentWindow.addEventListener('unload', () => { el('seen').append(make('late')); el('other').append(make('far')); });
    el('seen').innerHTML = '<p id=fresh></p>'; });
  await run('attributesOnly', mo => mo.observe(el('seen'), {attributes: true}), () => el('seen').append(make('n')));
  document.title = 'x'; const t = [], mo = new MutationObserver(l => 0); mo.observe(document.querySelector('title'), child);
  document.title = 'y'; out.title = mo.takeRecords().map(show);
  return out; })()"""

EXPECTED = {
    "append": ["seen|n,#texttext||b|"],
    "insertBefore": ["seen|n||a|b"],
    "unseen": [],
    "attributesOnly": [],
    "replaceChild": ["seen|n|a||b"],
    "innerHTML": ["seen|x,#texty,z|a,b||"],
}


def cdp(sock, method, **params):
    sock.send(json.dumps({"id": 1, "method": method, "params": params}))
    while True:
        reply = json.loads(sock.recv())
        if reply.get("id") == 1:
            if "error" in reply:
                raise RuntimeError((method, reply["error"]))
            return reply["result"]


def sampling(sock):
    """Native heap samples: none before the start, many after it, twice."""
    def profile(which):
        return cdp(sock, f"Memory.{which}")["profile"]["samples"]

    def allocate():
        cdp(sock, "Runtime.evaluate", expression=(
            "for (let i = 0; i < 300; i++) { const c = document.createElement('div');"
            "c.innerHTML = `<p title='${'t'.repeat(3000) + i}'>` + 'word '.repeat(500);"
            "document.body.append(c); }"
            "(window.kept ??= []).push(...Array.from({length: 40}, () => new ArrayBuffer(100000))); 1"))

    allocate()
    # Without a session there's only the JavaScript heap, a made-up entry.
    before = profile("getAllTimeSamplingProfile")
    assert all("V8" in "".join(s["stack"]) for s in before), before[:3]
    for _ in range(2):
        cdp(sock, "Memory.startSampling", samplingInterval=4096, suppressRandomness=True)
        allocate()
        samples = profile("getSamplingProfile")
        cdp(sock, "Memory.stopSampling")
        total = sum(s["total"] for s in samples)
        assert len(samples) > 20 and total > 3_000_000, (len(samples), total)
        assert max(len(s["stack"]) for s in samples) > 4
        time.sleep(.2)


def run(binary):
    import websocket
    with launch(binary, url="about:blank") as browser:
        with urllib.request.urlopen(f"http://127.0.0.1:{browser.port}/json/list", timeout=5) as r:
            page = next(t for t in json.load(r) if t["type"] == "page")
        sock = websocket.create_connection(page["webSocketDebuggerUrl"], timeout=30,
                                           suppress_origin=True)
        try:
            reply = cdp(sock, "Runtime.evaluate", expression=RECORDS, awaitPromise=True,
                        returnByValue=True)
            assert "exceptionDetails" not in reply, reply
            sampling(sock)
        finally:
            sock.close()
        browser.close_window()
        return reply["result"]["value"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--control")
    args = parser.parse_args()
    records = run(args.binary)
    for key, value in EXPECTED.items():
        assert records[key] == value, (key, records[key])
    assert records["written"] and records["duringUnloadSeen"], records
    if args.control:
        control = run(args.control)
        for key in control:
            assert records[key] == control[key], (key, records[key], control[key])
    print(f"PASS {len(records)} kinds of child list changes, native heap sampling")


if __name__ == "__main__":
    main()
