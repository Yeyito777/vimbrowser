# Desktop engine

Vimbrowser owns the desktop window, tabs, profiles and session. The fork in
`backend/chromium` supplies the renderer, network, GPU, media and process
isolation. The shell and framework must come from compatible builds. New
private CEF calls can change the required exports even if the upstream CEF
version stays the same.

The [performance report](engine-performance.md) gives the reference versions,
paired measurements and commands for repeating the comparisons.

## Which layer owns what

| Area | Where to start | Invariant |
| --- | --- | --- |
| Launch and session | `src/main.cc`, `src/browser_window_tabs.cc`, `cef/libcef/browser/chrome` | Restore shell tab IDs, folder order and named contexts. Open only the selected page until another tab is needed. |
| Subprocess startup | `src/app.cc`, `src/process_helper.cc` | Resolve feature switches in the browser. Children verify the CEF ABI and run without loading the window, session or downloader. |
| Page access | `src/browser_window_ipc.cc`, `cef/libcef/browser/vimbrowser_browser_api.cc`, `cef/libcef/renderer/vimbrowser_eval.cc` | Bind commands to a frame and its document. Never replay an operation on a replacement document. |
| Background tabs | `content/browser/web_contents/web_contents_impl.cc`, `content/browser/renderer_host/frame_tree.h` | A lease belongs to one tab. Its visible state survives renderer changes while native keyboard focus stays with the user. |
| Page colors | `content/browser/theme_helper.cc`, `third_party/blink/renderer/core/css` | Distribute the shader setting when a renderer starts and when it changes. Preserve authored CSS, selection and focus, and [what pages read back](#page-colors). |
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
extension host have been removed, and so has all recording of metrics.
Perfetto and DevTools remain available.

JavaScript's `Temporal` is not built (`v8_enable_temporal_support=false` in
`scripts/build-chromium-cef.sh`); it needs 41 more Rust crates. `chrome://flags`
does not exist; use `--enable-features`, `--disable-features` and
`--enable-blink-features`.

`navigator.registerProtocolHandler` is not supported. The method exists, but
the shell has no place to keep or choose handlers, so the call has no effect.

The PDF viewer still uses its fixed internal origin. It speaks to a
document-specific browser interface. Keeping that origin does not enable
general extensions. An external-PDF preference change updates the current
page's PDF capability and its plugin aliases.

The network service checks tracker URLs on requests and redirects.
When capture is off, ordinary page resources and dedicated workers can
go directly to the network service. Enabling capture refreshes the page's
request factories so new requests go through the browser's CEF hooks.
See [network debugging](ipc.md#network-debugging-commands) for the lifetime
of each recording.

The component updater requests full packages. This saves the delta patcher
and its utility service, at the cost of larger update downloads. The
download and signature checks still run. The Linux and Mac HTTP cache
uses the simple backend by default. A cache written with the former
experimental SQL backend may be rebuilt on first use.

The certificate verifier keeps a copy of each revoked serial number.
It stores the exact bytes and length in a binary string so short serials
fit inside the string object. Embedded zeros are significant. The native
`vimbrowser_crl_storage_check` test covers lengths from 0 through 255,
truncation, issuer replacement and lookups after the input buffer is gone.

## The sandbox

Linux runs the engine in Chromium's sandbox by default. macOS does with
`VIMBROWSER_SANDBOX=1`. With `0` every process has the user's full rights. The
browser does not start if a switch such as `--no-sandbox` contradicts the
sandbox; set `0` to use one. Chromium's fallback to a network process without a
sandbox is off with it.

If the system lacks a part of the sandbox, the Linux default gives way: the
browser starts without it and says why in the status bar and on standard error.
With `VIMBROWSER_SANDBOX=1` it does not start then.

### Linux

The sandbox needs unprivileged user namespaces, not the setuid
`chrome-sandbox`, and does not work as root.

| Process | With the sandbox |
| --- | --- |
| Renderer, storage, Widevine and other services | own user, process and network namespaces, empty root, system call filter |
| GPU | system call filter, and a broker that opens a fixed list of files; not with every driver, see below. The drivers need the real `/dev` and `/sys` |
| Zygote | namespaces and an empty root, no filter: it forks the processes above |
| Plain zygote | none. It forks the GPU process, which confines itself after it has loaded its drivers |
| Network, audio, video capture | none, as in Chrome on Linux. They reach the network, the sound server and cameras for the others |
| Browser | none |

The GPU process confines itself after it has loaded its driver. Mesa's drivers
have started threads by then. Chromium leaves a GPU process with threads without
a filter and only logs `InitializeSandbox() called with multiple threads`. Here
the filter goes on all threads with AMD GPUs and with software rendering
(`StartSandboxLinux` in `content/gpu/gpu_main.cc`). With other vendors' GPUs,
Apple's on Linux among them, it is as in Chromium, because nobody has tried
their drivers behind the filter. Mesa then can't use its shader cache in
`~/.cache`, which all programs share. `--gpu-sandbox-start-early` confines it
first, but then it cannot load the driver and the browser draws in software.

`--enable-features=NetworkServiceSandbox,AudioServiceSandbox` also puts a filter
and a broker around the network and audio services. Chrome has both off on
Linux.

`tests/engine_sandbox_test.py` reads the state of each process from `/proc` and
makes system calls inside a live renderer, GPU process and storage service.
The A26 phone runs as root and without a zygote, so its launch script turns the
sandbox off.

### macOS

The browser sends each helper its policy through a pipe. The helper applies it
with `libcef_sandbox.dylib` before it loads the framework, and ends if that
fails. The policies are `backend/chromium/sandbox/policy/mac/*.sb`. All helpers
get one, the network and audio services too, except the video capture service,
which reaches the cameras as in Chrome. The browser process has none.

This needs no entitlements while the app is signed without the hardened runtime.
With it, the renderers would need `allow-jit`, and the framework's libraries a
signature of the app's team.

`tests/engine_sandbox_mac_test.py` asks the kernel what each process may do.

## Page colors

`ApplyElementShader()` in `style_resolver.cc` recolors a style after the
resolver finished it. The element holds the shaded `ComputedStyle`, so layout
and paint need no special cases. That style keeps the one from before as
`ComputedStyle::Unshaded()`.

- What a page can read must come from `Unshaded()`: `getComputedStyle`,
  `computedStyleMap`, `checkVisibility` and style container queries.
- So must everything that further styles are computed from.
  `StyleResolverState` hands out the unshaded parent, old and originating
  styles. Inherited colors, `currentcolor`, animations and the start of a
  transition are then the page's own.
- `ShadedParentStyle()` is for the shader itself. An inherited background or
  text color starts from the shaded one, so that both elements look the same.

Code that forgets `Unshaded()` paints correctly and shows the page our colors.
`python3 tests/engine_page_colors_test.py "$after" --control "$before" --reference chrome`
compares some 140,000 values with the shader on and off and with a stock
Chromium of the same version, and screenshots with an earlier build.

A 2D canvas still resolves `currentcolor` to the shaded text color, as do SMIL
animations and paint worklets, because that is what they draw with.

## Layout memory

The first layout result stays on its box. Fragmented layout can allocate
storage for additional results. Each physical fragment owns its fixed-size
child, text and geometry payloads. Glyph runs and immutable text views also
keep their common payloads in one allocation.

Line layout uses a separate nonmoving Oilpan space for temporary
`LogicalLineItems`. A buffer holds four items inline and can grow and be
reused for a longer line. Keeping these buffers off the pages that hold
the retained fragments lets the collector reclaim whole pages after a
resize. When changing these types, check the process footprint as well
as the live heap. The [wide-grid measurements](engine-performance.md#why-the-line-buffer-matters)
show why those numbers can move in opposite directions.

A flex or grid item can cache measured sizes for up to eight constraints.
After a later layout supersedes a measurement, its fragment can release
child links and inline items. It must retain the baselines and whether
the cell had content. A cached size can serve another measurement, but
the live layout must have valid children.

Repeated elements can also share a finished style within a document.
The comparison includes the page shader's background inputs. Adding the
first `::first-line` rule invalidates shared styles because line layout
can depend on the ancestor's first line. Pass
`--disable-features=VimbrowserStyleSharing` to isolate the effect.

For a single eligible left-to-right text run, Blink indexes glyph
positions in blocks of eight characters. Other runs, including right-to-left
and mixed-font text, keep the full position table. Compare line breaks
and the bounds of individual characters using
`python3 tests/engine_text_breaking_test.py "$after" --control "$before"`
with two browser executables.

Optimized JavaScript calls some DOM methods, such as `performance.now()`,
directly. `tests/engine_fast_call_test.py` compiles such calls inside `try`
blocks, in the page and in workers, with and without exceptions.

Workers skip the window and document templates when reading the V8
snapshot. Main frames, iframes and isolated worlds still need them.
`tests/engine_v8_test.py` exercises these contexts and reloads a page
while its workers are busy. In release heap profiles, Blink's container
allocator omits the C++ type names previously attached to allocations.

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

The shell owns windows and tabs. A CEF page has one host and one
platform delegate. Document picture-in-picture uses a native window.
Closing the opener or navigating it to another document closes that
window. Switching tabs or navigating within the document keeps it open.

The PDF viewer consumes a sequential response and opens it once the body
has arrived. The old experimental range-loading switches are gone.
The viewer reuses link targets while scrolling within the same pages and
recomputes them after a layout change. Keep PDF page coordinates and
viewer CSS pixels distinct when testing rotation and HiDPI displays.

The suggestions of an `<input list>` come from Blink itself
(`core/html/forms/data_list_popup.*`), as the autofill component that drew
them in Chrome is gone. They use the `<select>` popup window in a passive
mode: the field keeps the focus and the keyboard, and the renderer offers
its key presses to the list before the page. `WebContentsImpl` does the same
before the shell, and closes the list on Escape. The page cannot see the
list or its selection, only the events of an entry being taken.

Blink compiles a set of stable or test-only features at their desktop
defaults. The `--enable-features`, `--disable-features`, `--enable-blink-features`
and `--disable-blink-features` switches ignore those names. Enabling Blink
test features leaves the fixed-off ones disabled. To list the fixed
features, run `python3 scripts/check-runtime-features.py --list features.txt`
in a checkout with the control revision available. To switch one for
debugging, add `switchable: true` to its entry in
`runtime_enabled_features.json5` and rebuild. Origin trials, experimental
features and the WebGPU and WebGL developer switches remain configurable.

Assistive technology still receives the language declared by the page.
The experimental accessibility language detection switches, including
dynamic detection, are gone.

## Test a macOS build

Run the checks from the repository root after `make mac-build`. Use the
staged build directory and a Python 3 environment with Pillow, psutil and
websocket-client. No X server is needed.

```sh
python3 scripts/test-engine-mac.py build-mac.noindex
```

The test verifies the arm64 signature, five helper bundles, names and
library dependencies, then runs CTest, installer checks and hidden browser
sessions with temporary profiles. It checks repainting during activity
leases, screenshot capture, renderer changes, session restore, local network
requests and worker feature settings. The offscreen test also checks that
drawing stops after the last lease ends.

The PDF check uses the staged tab's own pixels at the display's backing
scale. It compares each direction of scrolling with a full repaint and
checks the links after zoom, rotation and a change to two-page view. To run
it alone, use `python3 scripts/test-engine-pdf.py build-mac.noindex --viewer-only`.
On Linux the same option runs at both 1× and 2× on a private display.

Use `--bundle-only` to inspect the package without starting the browser.
For a full run, `--upgrade-from /path/to/older/Release` seeds a disposable
session with an older staged build. `--cli "$(command -v vimbrowser-cli)"`
adds foreground focus checks for background commands and folder opening.
`--crash` exercises recovery from a deliberate crash of a test renderer.
`--graphics` requires a hardware adapter. It checks WebGPU readback in
the page and a worker, then WebGL, video and canvas across a restart of
the test browser's GPU process. Run this on an idle Mac.
`--v8` adds JS and Wasm exceptions, number conversions, deep stacks, garbage
collection, CPU profiles and repeated worker groups. To run only those on
either system, pass the staged executable to `tests/engine_v8_test.py`.
The launcher refuses installed apps in system and user Applications
directories. It uses a separate socket for every profile.

To compare two staged apps, set `old` to the earlier Release directory and
run the same session workload on both.

```sh
app=vimbrowser.app/Contents/MacOS/vimbrowser
python3 tests/engine_workload_test.py "build-mac.noindex/Release/$app" \
  --compare "$old/$app" --pairs 6
```

This requires both builds to support `tab-activity`. The test keeps the
selected page drawing without activating a native window. Its Mac timings
include the extra commands used to grant and release activity. Compare
`all_footprint_kib` between builds on that Mac. It sums the physical
footprint macOS charges to each process. The separate RSS sum can count
shared pages more than once. The Linux results below use PSS.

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

The default runs one check at a time. On a large machine, set
`VIMBROWSER_TEST_JOBS=8` to run independent checks in parallel. The smoke
test produces the PDF fixture first. All checks finish before the backend
suite changes the build graph. `JOBS` separately controls Ninja.

The `--backend` suite needs the matching Chromium output and CEF distribution.
It builds temporary shells to exercise policy and font updates, checks CEF
header dependencies and the generated Blink graph, runs native V8, Mojo,
certificate storage and preference tests and restores the production GN
root. Run it with exclusive access to that output. Set
`CHROMIUM_BUILD_DIR` if using a directory other than `Release_GN_x64`.
Set `VIMBROWSER_SYNC_REFERENCE` to an older `Release` directory containing
`vimbrowser` and `vimbrowser-ipc` with periodic sync support to test upgrades.
The older binary saves a session and creates disposable profiles. The new
one reopens them and checks tabs, site data, preferences, history and
background sync. To check sessions alone, pass `--upgrade-from "$old/Release"`
to `tests/engine_session_test.py` after the new executable path.
Setting `VIMBROWSER_CLI` runs the file chooser and trusted pointer tests on
private X displays. Use a CLI with `pointer --element-bound` support.

To check keyboard focus, the sidebar, hints and shortcuts on a private
display, install xdotool, xclip, OpenSSL and FFmpeg. Omit `--xvfb` to
exercise the window manager through the desktop `xenv` tool.

```sh
scripts/vimbrowser-key-regression --xvfb --binary build-source/Release/vimbrowser
```

To compare web API exposure, set `VIMBROWSER_EXPOSURE_REFERENCE` to the
previous executable in the Linux test run, or run the comparison alone
as shown below. It lists the JavaScript globals and prototype members in
secure and insecure documents and workers, plus CSS properties, HTML
elements and permissions policy features in documents.

```sh
xvfb-run -a python3 scripts/test-engine-exposure.py --software-gl \
  --control /path/to/previous/Release/vimbrowser \
  --browser build-source/Release/vimbrowser
```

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

`backend/chromium` holds only the files that our Linux, ASan and macOS builds,
our tests and our scripts use. After an update of Chromium, or if a build asks
for a file that is missing, see `scripts/unused-engine-files.py`. A file that
is needed but that no build reads goes in `scripts/engine-files-keep.txt`.

For a package change, `cmake --build build-source --target vimbrowser-runtime`
updates the runtime on its own. The same check runs when building the shell.
The distribution supplies the library and resource lists. The direct
Chromium build path compares ELF build IDs so stripping a library does not
trigger a copy on every run. Changed files are replaced by rename, keeping
old mappings valid until the processes using them exit. Run
`python3 tests/runtime_sync_test.py` to check a relink-free graphics update,
a missing library, changed resources and an older build with newer timestamps.
`make fast` uses the exact package returned by the cache. It stages the
archive before replacing the distribution. Unchanged files keep their
timestamps so Ninja can skip them, while changed headers trigger a rebuild
even if the archive predates the object files. Run
`python3 tests/backend_build_test.py` to check these cases, a truncated
archive and the screenshot decoder next to the IPC client.

The Linux release shell omits unused members of its static CEF wrapper.
The distribution still includes their source. If a new shell feature
needs one of these bindings, remove the matching entry from the
`wrapper_sources` exclusion list in `CMakeLists.txt`. Without a C++ compiler
launcher the wrapper precompiles the CEF browser headers. With ccache it
compiles each file normally so the cache can reuse individual objects.
To check direct includes, configure a separate shell build with
`-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON`.

The GN root `//:vimbrowser` builds the desktop runtime and its required tools.
Linux x64 uses precompiled headers for selected large targets. For edits to
one of those headers, a separate output with
`GN_DEFINES=vimbrowser_engine_pch=false` can reduce the cost of repeated
small changes. Keep a build without the prefixes in the test rotation to
catch missing direct includes.

The release build uses `-Os` for selected Chrome, component and Views
targets. The compositor, input, services, Blink and V8 keep their own
optimization settings. Use `GN_DEFINES=vimbrowser_compact_ui=false` to
compare against the ordinary compiler settings.

`VIMBROWSER_ENGINE_RELEASE=1` builds the engine with two settings of
official Chrome. It is off by default because a full build takes about a
quarter longer, the link after a small change takes three times as long, and
the link needs 8 GB of memory.

- Google's profile for this Chromium version. `scripts/fetch-pgo-profile.py`
  downloads it and checks its SHA-256. Add the new sum there after moving to
  another version. A function that differs from Google's is compiled as if
  there were no profile. Google records the Linux profile with CFI, so
  `build/config/compiler/pgo/BUILD.gn` compiles with the same checks and
  drops them before native code is made.
- ThinLTO, which optimizes C and C++ across files in the link of `libcef`.

`VIMBROWSER_X64_V3=1` compiles Linux x64 for CPUs with AVX2. The shell
checks the CPU before the engine loads and stops with a message on an older
one. With the profile it makes `libcef` 1 MB smaller and Speedometer no
faster, so it is not part of a release.

`VIMBROWSER_TARGET_CPU=arm64` cross-compiles for a Linux arm64 desktop, on an
x64 host. Set it for `make build-chromium-cef` and `make source-distrib`, and
build the shell on the arm64 machine with the resulting `CEF_ROOT`. The engine
reads the page size at run time, so it works with 4, 16 and 64 KiB pages. It
has no SwiftShader: without a GPU driver it draws on the CPU, without WebGL.
Google has no Widevine for Linux arm64.

`scripts/measure-engine-builds.py` builds such settings side by side and
`scripts/measure-engine-variants.py` times them.

For Linux x64, the build script uses packed relative relocations on
hosts with [glibc 2.36 or later](https://sourceware.org/pipermail/glibc-cvs/2022q2/078146.html).
Set `GN_DEFINES=vimbrowser_linux_relr=false` when targeting a loader without
RELR support. This only changes the loader requirement for packed relocations.
Check the versions needed by the shell and its other libraries separately.

V8's embedded builtins are laid out after a profile, on Linux and macOS.
`scripts/fetch-builtins-profile.py` downloads the one Google publishes for
our V8 version and checks its SHA-256. It replaces the entries of builtins
that we changed with those in
`v8/tools/builtins-pgo/changed-builtins.profile`. After a change to a builtin
the build still works, but mksnapshot prints `Rejected profile data for` its
name, builds it without a profile and keeps the default order of all builtins.
Record the entries again with a checkout of
[JetStream](https://github.com/WebKit/JetStream) and a working directory `W`
of `scripts/v8-conformance.py`:

```sh
python3 scripts/record-builtins-profile.py --work W --jetstream JetStream
```

Our V8 is upstream's without the experiments that were off in every product
build: other compiler tiers and collectors, WebAssembly and JavaScript
proposals that never shipped, the shared heap, live edit and the metrics
recorder. `git log --grep '^V8'` names each. These look unused and are not:

- The instruction scheduler (`--turbo_instruction_scheduling`) is off in the
  browser, but mksnapshot turns it on to compile the builtins.
- asm.js, legacy exception handling and secondary stacks (JSPI) are open to
  every page. Custom descriptors have an origin trial.
- The flags for tracing, debugging, fuzzing and tests stay, for `--js-flags`
  and for V8's own tests.
- The interpreter for WebAssembly, `Temporal`, the GDB server and the ports to
  CPUs other than x64 and arm64 are not compiled, so removing them gains
  nothing.

`additive_safe_int_feedback` is off, unlike in V8 14.7: with it TurboFan could
compute `(x + 0.5) | 0` and `(x + NaN) | 0` wrongly in hot code. Upstream
fixed several of these cases from March 2026 on and turned the feature off for
TurboFan in d1c79e04a41. `tests/engine_integer_sums_test.py` has the cases.

`scripts/v8-conformance.py` runs upstream's V8 tests on both versions and
lists what differs. Tests of a removed flag fail or pass by design; everything
else on the list needs a reason. Run it for `release`, `dcheck` and `arm64`.
Two files depend on the code and need care after a change:

- `src/roots/static-roots-intl-wasm.h` has the addresses of the read-only
  objects. mksnapshot stops when it no longer fits, for example after a map or
  a constant string is added or removed. `tools/dev/gen-static-roots.py`
  writes it. It also depends on the order of instance types. The other three
  `static-roots-*.h` belong to configurations we don't build and are out of
  date.
- The profile of the builtins, described above. Adding or removing an instance
  type or a root changes the code of builtins that nobody touched: removing
  Turboshaft's types made mksnapshot reject 773 entries. The build only warns,
  so record the profile again before such a change is merged.

Stripped Linux x64 and arm64 releases use frame pointers for native stack
collection. For a profiler that needs unwind tables, pass
`GN_DEFINES=exclude_unwind_tables=false`. Debug, sanitizer and profiling
builds keep their normal defaults. The Linux backend suite checks native
stack frames on both the main thread and a worker.

The Linux source filter is derived from a full **unfiltered** build. Regenerate
it after changing dependencies. A source file can supply a symbol to a build
tool or to a separately shipped library even when the main framework never
uses it, and so can the engine's check programs. The scanner checks all of
those links, including archives and static constructors. The file has a shared
list and one for each CPU, and the script updates those of the CPU that `$out`
was built for. The arm64 list comes from a build without the check programs.

```sh
out=Release_Sweep_x64
CHROMIUM_BUILD_DIR="$out" CEF_TARGET=vimbrowser \
  GN_DEFINES="vimbrowser_drop_link_dead_sources=false vimbrowser_engine_pch=false" \
  GN_ARGUMENTS=--root-pattern=//:vimbrowser_checks \
  scripts/build-chromium-cef.sh
backend/depot_tools/autoninja -C "backend/chromium/out/$out" vimbrowser_checks
python3 scripts/debloat-whole-link-reachability.py \
  "backend/chromium/out/$out" vimbrowser,vimbrowser_checks --dump-dead /tmp/vb-unused.tsv \
  --write-filter backend/chromium/build/config/vimbrowser_link_dead_sources.gni
git diff -- backend/chromium/build/config/vimbrowser_link_dead_sources.gni
```

Review the changes, build again with the normal flags, package it and rerun
the engine checks. A source that is unused in this graph can still be
required on macOS.

macOS and ASan builds compile the filtered sources, so a removed header can
break them while the Linux release stays green. After a release build,
`scripts/check-link-dead-sources.py backend/chromium/out/Release_GN_x64`
syntax-checks those that the changes since `origin/main` affect (`--since REV`
for another base, `--all` for every one).
