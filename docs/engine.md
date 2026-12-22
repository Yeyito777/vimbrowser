# Desktop engine

Vimbrowser owns the desktop window, tabs, profiles and session. The fork in
`backend/chromium` supplies the renderer, network, GPU, media and process
isolation. The shell and framework must come from compatible builds. New
private CEF calls can change the required exports even if the upstream CEF
version stays the same.

## Which layer owns what

| Area | Where to start | Invariant |
| --- | --- | --- |
| Launch and session | `src/main.cc`, `src/browser_window_tabs.cc`, `cef/libcef/browser/chrome` | Restore shell tab IDs, folder order and named contexts. Open only the selected page until another tab is needed. |
| Page access | `src/browser_window_ipc.cc`, `cef/libcef/browser/vimbrowser_browser_api.cc`, `cef/libcef/renderer/vimbrowser_eval.cc` | Bind commands to a frame and its document. Never replay an operation on a replacement document. |
| Background tabs | `content/browser/web_contents/web_contents_impl.cc`, `content/browser/renderer_host/frame_tree.h` | A lease belongs to one tab. Its visible state survives renderer changes while native keyboard focus stays with the user. |
| Page colors | `content/browser/theme_helper.cc`, `third_party/blink/renderer/core/css` | Distribute the shader setting when a renderer starts and when it changes. Preserve authored CSS, selection and focus. |
| PDF | `chrome/browser/chrome_content_browser_client_pdf.cc`, `chrome/browser/pdf`, `pdf` | Hand off a response only after its matching navigation commits. Keep the HTML viewer accessible to hints and isolate the PDFium child. |
| Networking | `content/browser/loader`, `cef/libcef/browser/net_service` | Apply tracker and capture settings to existing tabs. Preserve service-worker interception, origins and redirect policy. |
| Rendering | `third_party/blink/renderer/core/{dom,layout,paint}`, `third_party/blink/renderer/platform/fonts/shaping` | Optimize common single-result layouts while retaining fragmented, multi-column, subgrid, RTL and vertical layout. |
| JavaScript and Wasm | `v8/src/{interpreter,maglev,compiler,heap,wasm}` | Preserve bytecode, code generation, deoptimization and GC root lifetimes across foreground and background compilation. |

Paths inside the engine in this table are relative to `backend/chromium`.
The [IPC guide](ipc.md) covers the socket protocol and activity leases.
For a new private export, update `cef/include/internal/vimbrowser_private_api.h`
and regenerate the CEF wrapper with `scripts/refresh-cef-api.py`. Check the
macOS dynamic loader as well as Linux linking.

## Profiles and services

The primary profile uses the existing `Default` leaf inside the CEF cache
root. Each named context has a separate `contexts-NAME` directory. The
configured root may be relocated through a symlink. The browser rejects
linked or invalid profile leaves and stale ephemeral metadata. It ignores
Chrome's pending deletion lists. Old profile data can therefore remain on
disk. These startup checks assume another process is not replacing paths
during use.

Local history, bookmarks, cookies, storage, permission checks, existing
account preference values, managed and recommended OS policies and in-memory
private contexts keep their own lifetimes. Google cloud enrollment, sync,
Finch seed fetching, model delivery, Chrome session restore and the Chrome
extension host have been removed. Local histograms, Perfetto and DevTools
remain available. Child histogram deltas are requested from live processes.

The PDF viewer still uses its fixed internal origin. It speaks to a
document-specific browser interface. Keeping that origin does not enable
general extensions. An external-PDF preference change updates the current
page's PDF capability and its plugin aliases.

## Web compatibility

Both desktop builds retain ordinary JavaScript and Wasm, WebGL, canvas,
service workers, one-shot background sync, media playback, WebRTC, PiP and
PDF viewing. The Apple build uses Dawn and Metal. The Linux build uses
Ganesh and GL and omits WebGPU. The reduced engine also omits WebNN, WebXR,
Cast and Presentation, remote playback, Web Push, Background Fetch, periodic
background sync, Content Index, Web Share, app installation and badging,
payment handlers and Web Speech. Pages that rely on those interfaces need
their own fallback. Old periodic registrations are discarded independently
of one-shot registrations, even if the tags match.

## Test a Linux build

Use a disposable build directory. The standard release checks start private
displays, profiles and loopback servers. Install Xvfb, xauth, DejaVu fonts,
Python 3 with Pillow, python-xlib, psutil and websocket-client, and the normal
build dependencies. Run from the repository root.

```sh
scripts/test-engine-linux.sh build-source
VIMBROWSER_CLI="$(command -v vimbrowser-cli)" \
  scripts/test-engine-linux.sh build-source --backend
```

The second command needs the matching Chromium output and CEF distribution.
It builds temporary shells to exercise policy and font updates, checks the
generated Blink graph, runs native V8, Mojo and preference tests and restores
the production GN root. Run it with exclusive access to that output. Set
`CHROMIUM_BUILD_DIR` if using a directory other than `Release_GN_x64`.
Set `VIMBROWSER_SYNC_REFERENCE` to an older release directory containing
`vimbrowser` with periodic sync support to include the on-disk migration test.
Setting `VIMBROWSER_CLI` runs the file chooser and trusted pointer tests on
private X displays. Use a CLI with `pointer --element-bound` support.
With the desktop `xenv` tool available, also run
`scripts/vimbrowser-key-regression --binary build-source/Release/vimbrowser`
to exercise native window focus, the sidebar, hints and shortcuts.

For end-to-end measurements, keep the machine idle and use the same display,
binary packaging, locale and hardware for both builds. The workload alternates
the order of the two binaries, restores 340 tabs, loads 12 local inboxes, then
changes their contents. Each run uses a new temporary profile.

```sh
python3 tests/engine_workload_test.py build-source/Release/vimbrowser \
  --compare /path/to/previous/Release/vimbrowser --pairs 7
scripts/vimbrowser-benchmark --xvfb --suite local --check \
  --binary build-source/Release/vimbrowser
```

PSS apportions shared resident memory between processes. USS counts pages
private to a process. The Blink tests also report the live managed heap after
collection, which excludes native allocations and most browser memory.
Interpret measurements for their specific workloads and avoid adding
percentages across stages. See [benchmarks](benchmarks.md) for local latency
tests and optional live-site checks.

## Maintain the Linux build

The GN root `//:vimbrowser` builds the desktop runtime and its required tools.
Linux x64 uses precompiled headers for selected large targets. For edits to
one of those headers, a separate output with
`GN_DEFINES=vimbrowser_engine_pch=false` can reduce the cost of repeated
small changes. Keep a build without the prefixes in the test rotation to
catch missing direct includes.

The Linux source filter is derived from a full **unfiltered** build. Regenerate
it after changing dependencies. A source file can supply a symbol to a build
tool or to a separately shipped library even when the main framework never
uses it. The scanner checks all of those links, including archives and
static constructors. The resulting list applies only to this Linux target.

```sh
out=Release_Sweep_x64
CHROMIUM_BUILD_DIR="$out" CEF_TARGET=vimbrowser \
  GN_DEFINES="vimbrowser_drop_link_dead_sources=false vimbrowser_engine_pch=false" \
  scripts/build-chromium-cef.sh
python3 scripts/debloat-whole-link-reachability.py \
  "backend/chromium/out/$out" vimbrowser --dump-dead /tmp/vb-unused.tsv \
  --write-filter backend/chromium/build/config/vimbrowser_link_dead_sources.gni
git diff -- backend/chromium/build/config/vimbrowser_link_dead_sources.gni
```

Review the changes, build again with the normal flags, package it and rerun
the engine checks. A source that is unused in this graph can still be
required on macOS.
