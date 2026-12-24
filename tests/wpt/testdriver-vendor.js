// Served in place of WPT's testdriver-vendor.js by tests/wpt_compare.py.
// Sends testdriver commands to the runner, which performs them over DevTools.
// Unsupported commands keep testdriver.js's own "not implemented" error.
(() => {
  const internal = window.test_driver_internal;
  internal.in_automation = true;

  // The binding belongs to the window it is called on, which tells the runner
  // which page or popup to act on. A popup gets its binding a moment after it
  // opens.
  async function call(win, name, params, prepare) {
    for (let i = 0; !win.__vbTest; i++) {
      if (i === 60) throw new Error(`${name}: this window is not automated`);
      await new Promise(done => setTimeout(done, 50));
    }
    const pending = win.__vbPending ||= {next: 1};
    const id = pending.next++;
    prepare?.(pending, id);
    return new Promise((resolve, reject) => {
      pending[id] = (ok, value) => {
        delete pending[id];
        ok ? resolve(value) : reject(new Error(`${name}: ${value}`));
      };
      win.__vbTest(JSON.stringify({type: "action", id, name, params,
                                   origin: win.location.origin}));
    });
  }

  function frameOffset(win) {
    let x = 0, y = 0;
    for (; win !== win.parent; win = win.parent) {
      const frame = win.frameElement;
      if (!frame) throw new Error("input in a cross-origin frame is not supported");
      const box = frame.getBoundingClientRect();
      const style = frame.ownerDocument.defaultView.getComputedStyle(frame);
      x += box.left + frame.clientLeft + parseFloat(style.paddingLeft);
      y += box.top + frame.clientTop + parseFloat(style.paddingTop);
    }
    return {x, y};
  }

  const windowOf = element => element.ownerDocument.defaultView;

  internal.click = async (element, point) => {
    const win = windowOf(element), offset = frameOffset(win);
    return call(win, "click", {x: point.x + offset.x, y: point.y + offset.y});
  };
  internal.send_keys = async (element, keys) => {
    if (element.type === "file") throw new Error("file inputs are not supported");
    element.focus();
    return call(windowOf(element), "send_keys", {keys});
  };
  internal.action_sequence = async (sources, context) => {
    let target = context;
    for (const source of sources) {
      for (const action of source.actions) {
        if (action.origin instanceof Object && "ownerDocument" in action.origin) {
          target ??= windowOf(action.origin);
        }
      }
    }
    target ??= window;
    const resolved = sources.map(source => ({
      ...source,
      actions: source.actions.map(action => {
        if (!("x" in action) || action.origin === "pointer") return action;
        let {x, y} = action;
        let win = target;
        if (action.origin && action.origin !== "viewport") {
          win = windowOf(action.origin);
          const box = action.origin.getClientRects()[0] ??
                      action.origin.getBoundingClientRect();
          // The centre of the visible part, as in WebDriver.
          const left = Math.max(0, box.left), top = Math.max(0, box.top);
          x += (left + Math.min(win.innerWidth, box.right)) / 2;
          y += (top + Math.min(win.innerHeight, box.bottom)) / 2;
        }
        const offset = frameOffset(win);
        return {...action, x: x + offset.x, y: y + offset.y, origin: "viewport"};
      }),
    }));
    return call(target, "action_sequence", {sources: resolved});
  };

  const accessible = property => async element =>
      call(windowOf(element), "accessible", {property}, (pending, id) => {
        pending[`element${id}`] = element;
      });
  internal.get_computed_role = accessible("role");
  internal.get_computed_label = internal.get_computed_name = accessible("name");

  internal.set_permission = (params, context) =>
      call(context ?? window, "set_permission", params);
  internal.bidi.permissions.set_permission = params =>
      call(window, "set_permission", params);

  const forward = (name, ...keys) => {
    internal[name] = (...args) => {
      const context = args[keys.length];
      return call(context ?? window, name,
                  Object.fromEntries(keys.map((key, i) => [key, args[i]])));
    };
  };
  forward("delete_all_cookies");
  forward("get_all_cookies");
  forward("get_named_cookie", "name");
  forward("generate_test_report", "message");
})();
