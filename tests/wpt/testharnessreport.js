// Served in place of WPT's empty testharnessreport.js by tests/wpt_compare.py.
// `__vbTest` is a DevTools binding in every page of the test browser.
setup({output: false, timeout_multiplier: window.__vbTimeoutMultiplier || 1});
if (window.top === window) {
  add_completion_callback((tests, status) => {
    const short = text => text == null ? "" : String(text).slice(0, 300);
    const send = window.__vbTest;
    if (send) {
      send(JSON.stringify({
        type: "done", status: status.status, message: short(status.message),
        tests: tests.map(t => [t.name, t.status, short(t.message)]),
      }));
    }
  });
}
