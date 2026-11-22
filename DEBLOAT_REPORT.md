# Debloat report (branch `debloat`, local only, not pushed)

Baseline: `main` at `f75baf57e1`. All numbers below are measured on this
machine (Debian 13, 8 vCPU, ~4–9 GB RAM available, no GPU) unless marked
**estimate**.

## TL;DR

| | before (`main`) | after (`debloat`) | change |
|---|---|---|---|
| Tracked files | 598,628 | 371,996 | **−226,632 (−37.9%)** |
| Tracked bytes | 7.92 GB | 4.07 GB | **−3.85 GB (−48.6%)** |
| Lines deleted | | 45.1 M | |
| C/C++ compiles for `//cef:libcef` | 44,759 | 43,604 | −1,155 (−2.6%) |
| GN targets | 27,166 | 27,076 | −90 |
| Fresh `make bootstrap-chromium` | **broken** (depot_tools) | works | fixed |
| Clean build from a fresh out dir | **broken** (perfetto) | fixed | |
| Shell-only rebuild (`make shell`) | n/a (always ran Chromium no-op, ~12 s) | see below | |
| Backend unchanged → full build | hours | restore from cache, seconds | see below |

Full-build timing: see "Build time" below. Short version: GN flags and file
deletion don't shrink the compile much (~3%). That needs the CEF→Chrome graph
replacement, which isn't feasible overnight (see "Next steps"). The big win
tonight is that you rarely need to compile Chromium at all.

## What I removed, and why

1. **Benchmark/conformance corpora** (`9e3a9449af`, 9,357 files, 5.9 M lines,
   ~1 GB): `third_party/{jetstream,speedometer,crossbench-web-tests,webgpu-cts}`,
   plus the DEPS entries that re-fetched them and the test-only WebGL
   conformance suite (~150 MB) and WebVR test pages (~185 MB) that bootstrap
   was cloning.
2. **Compiled-but-dead code via GN args** (`e1e8948c35`, Linux only):
   - `pdf_enable_xfa=false`: XFA forms are behind `kPdfXfaSupport`, which is
     disabled by default, so it was dead code (−633 compiles). Normal PDF
     viewing, AcroForms and PDF JS are kept.
   - `dawn_enable_vulkan_validation_layers=false`,
     `dawn_enable_spirv_validation=false`: debugging aids (−345).
   - Matching official Chrome builds: `angle_enable_wgpu`,
     `angle_has_frame_capture`, `use_viz_debugger`, `v8_wasm_random_fuzzers`,
     `is_unsafe_developer_build`, `enable_pseudolocales`,
     `enable_nocompile_tests` all false.
   - `use_bluez=false`, `use_cups=false`: Web Bluetooth and printing, both
     already approved for removal in the debloat todo (same as Chromium's
     `headless.gn`).
   - Every object whose code these flags change was compiled successfully
     before the flags went in.
   - Aggressive pass (`57b78181d1`), after Aurelio set the scope to "keep
     vimbrowser + its Chromium patches, cut the rest": WebXR/VR, Compose,
     local service discovery, GWP-ASan, the WebUI tab strip, DBSC sign-in
     credentials, click-to-call, paint preview, Chrome Apps, background
     contents, captive-portal detection, WebUI certificate viewer (−140
     compiles). Two flags needed follow-ups:
     `build_with_tflite_lib=false` is unsupported (autofill uses its ML
     handler unconditionally), so I reverted it in `ba290b6b6c`. With
     captive-portal detection off, an Android-only branch got compiled;
     `e844fe0b6e` gives it a desktop fallback.
   - The first `libcef` link then failed with 80 undefined symbols. Several
     flags drop implementations whose Chrome browser-layer callers compile
     regardless, which means upstream doesn't support those configurations on
     desktop. Reverting the flags would have recompiled 4,230 objects
     (buildflag headers), so `8045d0b65a` and `6c34e418d9` fix the link
     instead:
     - app-window/AppView core: always built.
     - certificate viewer: fully kept, because DevTools and page info use it.
     - click-to-call helpers: kept; Aurelio's patched context menu calls them.
     - unexportable-key service: built outside the sign-in DBSC block, since
       net device-bound sessions need it.
     - background contents: the `Browser` caller is guarded.
     - BlueZ/Floss: two no-op entry-point stubs in `device/bluetooth`.

     Lesson recorded: I first reverted `use_bluez`, which changes
     `device/bluetooth`'s public configs and thus about 27k command lines. I
     stopped it within minutes and replaced it with the stub. Net effect of
     these flags on compile work is small; their value is mostly runtime
     (features off).
3. **217,276 files outside the build** (`ab39345cf0`, 39.2 M lines, ~2.6 GB):
   - 171,536 under test/doc/example/fuzz/benchmark/corpus/golden dirs, e.g.
     86k Tint shader test expectations in `third_party/dawn`.
   - 22,844 `*_unittest/_browsertest/_test/_fuzzer…` sources.
   - 18,513 files in 121 `third_party` libraries with no file in the build
     closure: liblouis, grpc, nearby, closure-library, Java/Android tooling, …
   - 4,383 top-level `docs/`, `infra/`, `codelabs/`, `agents/`, `styleguide/`.

   How "safe" was decided: kept anything that is a declared ninja input of
   `libcef`/`chrome_sandbox`, anything in the statically scanned `#include`
   closure of all ~43.6k compiles, every GN file GN loads, DEPS-hook scripts,
   the toolchain/generator directories, and all generator inputs by extension
   (`.gn .gni .py .rs .tmpl .xtb .grd .proto .mojom .idl .json5 …`). Verified
   with a fresh `gn gen` plus a check that every declared input exists. The
   running full build is the final check.

   One miss, caught by the build and fixed (`e30735011a`): grit's
   `flattenhtml` inlines files that aren't declared to ninja, so
   `third_party/readability/modded_src/*.js` (inlined into the DOM distiller
   resources) was deleted and `components_resources_grit` failed. After
   restoring it, a scan of all 143 `.grd/.grdp` inputs (following
   `<include src>`, `<script src>`, stylesheet links and CSS `url()`) finds
   no other missing file. A grep of kept build, generator and web sources for
   the deleted third-party roots finds only test, packaging, Fuchsia or
   regenerate-only references.

   A second miss of the same kind (`904ecd5ef0`): mojom typemap
   `traits_headers` are included only from generated code, so
   `device/vr/.../browser_test_interfaces_mojom_traits.h` (in a `test/` dir)
   was deleted. The real fix was in the graph: `content/browser` depended on
   the isolated XR mojoms even with `enable_vr=false`. That dependency now
   lives in the `enable_vr` block, so `libcef` doesn't build any `device/vr`
   mojom. The header is restored for `enable_vr=true` configurations (macOS).
   A scan of all loaded GN files finds no other typemap traits header
   pointing at a deleted file outside mojo's own binding tests.

   Third miss (`6b31afb29b`): `build_webui` generates `.grd` files at build
   time, so `chrome/browser/resources/webui_gallery/demos/*.svg` wasn't a
   declared input and was deleted with the other `demos/` dirs. I removed
   `chrome://webui-gallery` itself, a developer-only gallery of WebUI
   components: its resources, its pak, its WebUI C++ and its registration
   (78 more files). No other loaded WebUI/resources BUILD file references a
   deleted file outside tests.

### Not removed, on purpose

- Kept because vimbrowser uses them: PDF viewing (`.desktop` handles
  `application/pdf`), DevTools and the CDP remote-debugging protocol (core to
  IPC/automation), WebRTC/camera/mic, codecs/Widevine, the macOS paths.
- Flags measured but not applied (decision-gated, tiny, or they break the
  build): `enable_vr` (−79), `build_with_tflite_lib` (−79), DBSC (−49),
  `enable_gwp_asan` (−20), cast/mDNS (−17), `enable_compose` (−12), …
  Together <1%, each with unverified compile risk. `enable_screen_ai_service`,
  `enable_supervised_users`, `enable_speech_service` and the perfetto trace
  processor hit hard asserts in Chrome's own BUILD files. `webnn_use_tflite`
  fails to compile.
- TFLite/XNNPACK (~1,300 compiles) is pulled in by WebNN, the WebRTC neural
  echo estimator (both default-off), language detection (kept on purpose),
  the Safe Browsing classifier and audio. Removing it is a multi-subsystem
  change.

## Bugs found and fixed

- **Bootstrap was broken** for anyone with a fresh depot_tools. depot_tools
  `84a59aa` (Nov 2) and `500126d` (Nov 5) reject gclient paths through a
  symlink, and `backend/src -> chromium` is one. Pinned depot_tools to
  `21f144c2` and set `DEPOT_TOOLS_UPDATE=0`. Also, current gclient reads
  `version_file` of Android orderfile CIPD entries that point at deleted
  files; removed those entries. Trade-off: the pin rolls back two
  symlink-safety checks. That's fine for a repo-owned DEPS, but the real fix
  is to drop the symlink layout.
- **Clean builds were broken.** The Android perfetto purge deleted
  `android_track_event.proto` and its descriptor generator, but
  `track_event_module.cc` still included the generated header. Existing out
  dirs kept the stale header, so only fresh builds failed. Fixed.
  `scripts/check-dangling-includes.py` now finds this class of bug in minutes
  without compiling.
- A fresh Debian host also needs `pkgconf` and `gperf`, which
  install-build-deps would normally provide.
- **`make source-distrib` needed a system `clang-format`.** `make_distrib`
  shells out to `clang-format`, and the Linux target ran it without
  depot_tools on PATH (the macOS target already had it). The pinned GCS
  `buildtools/linux64/clang-format` also silently failed to download during
  bootstrap (gsutil wants `luci-auth`). Fixed the Makefile. The binary can be
  fetched from the public `chromium-clang-format` bucket and checked against
  the DEPS sha256.

## Build time

**Status: the first full clean `libcef` build on this machine is still
running.** I keep driving it to completion and will update this section with
measured totals.

What I measured so far:
- Clean build size: about 67k Siso steps (43.6k C/C++ compiles + ~7k
  generator actions + links).
- Per-object cost is low thanks to Clang modules: about 0.4 s for
  base/third_party objects, a few seconds for Blink/Chrome objects. Clang
  peak RSS is about 0.1–0.5 GB, so `-j8` fits even in ~4 GB free.
  Siso itself holds about 2.6 GB.
- Throughput while the VM is actually running: about 100–130 steps/min at
  `-j7`/`-j8`.
- **This VM is paused by its host most of the time.** Over one 26-minute
  window `/proc/uptime` advanced only 8 minutes, and over others about 40%.
  Later, a 5-minute foreground command took 36 wall-clock minutes (14% VM
  runtime), so it doesn't depend on whether a tool call is active.
- One OOM kill: Siso reloading its ~2.5 GB graph plus 8 compile jobs while
  other processes spiked. The OOM killer took Siso (by design via
  `oom_score_adj=1000`, so nothing else died). The build resumed at `-j6`
  and has had no further OOM kills.
  So wall-clock time here is roughly 2.5–3× the real compute time, and a
  clean build that needs about 7–8 h of VM time takes most of a day of wall
  time. On an unthrottled 8-core machine, expect a clean build of about 7–8 h
  (**estimate**, extrapolated from measured step rates). The old notes
  recorded 298 min on a larger worker.
- Note: the first ~2 hours were slowed further by my own mistake. A
  217k-pathspec `git rm` matched quadratically and competed for CPU. I redid
  it with `git update-index --force-remove --stdin`.

## How to build

```bash
# one-time: toolchains/deps (now works on current depot_tools)
SYNC_DEPS=1 make bootstrap-chromium
sudo apt-get install pkgconf gperf cmake ninja-build ccache zstd \
  libcurl4-openssl-dev libcairo2-dev librsvg2-dev libxi-dev

# fastest path: reuse a cached backend if this exact backend tree + GN args
# was built before (here or on any machine sharing VIMBROWSER_BACKEND_CACHE)
make fast

# backend from scratch, low-RAM friendly (~4 GB free): JOBS bounds compiles,
# VIMBROWSER_LOW_MEMORY=1 serialises links, KEEP_GOING keeps going on failure,
# SISO_CACHE reuses outputs across out dirs/branch switches
JOBS=6 VIMBROWSER_LOW_MEMORY=1 VIMBROWSER_KEEP_GOING=1 VIMBROWSER_SISO_CACHE=1 \
  make build-chromium-cef
make source-distrib && make backend-cache-save

# day-to-day vimbrowser-layer edits: shell only, never touches Chromium
make shell

# end-to-end check on a headless X server
scripts/smoke-test.sh build-source build-smoke

# graph/compile-cost bookkeeping without compiling
CHROMIUM_BUILD_DIR=Foo_GN_x64 VIMBROWSER_GN_ONLY=1 scripts/build-chromium-cef.sh
scripts/debloat-graph-stats.py out/Foo_GN_x64 --compare old.json
```

## Risky or broken

- Chromium's *test* targets can't be built any more: their sources were
  deleted. The production `libcef`/CEF build is unaffected. Restore any file
  with `git checkout f75baf57e1 -- <path>`.
- The GN args apply to Linux only. macOS keeps its old args because there was
  no Mac to verify on.
- The depot_tools pin (above).

## Next steps (in order of compile-time payoff)

1. **G01 from the todo: cut `//cef:libcef_static → //chrome:dependencies →
   //chrome/browser:browser`.** Remaining compile work is dominated by Blink
   (~8k), `chrome/browser` (~5.7k, of which `chrome/browser/ui` ~2.1k;
   vimbrowser uses Alloy style and its own Views UI) and `content/browser`
   (~1.3k). Only this kind of graph replacement reduces clean-build time
   substantially; GN flags are tapped out.
2. Use the backend cache everywhere (shared `VIMBROWSER_BACKEND_CACHE` or an
   HTTP mirror), so only the machine that changes `backend/` ever compiles
   Chromium.
3. Component build (`is_component_build=true`) for backend hacking: it
   generates fine (561 small links instead of one ~485 MB `libcef.so`), but
   `make_distrib`/runtime sync expect a monolithic `libcef`, so it needs
   wiring before it's usable.
4. Second deletion pass using the real compiler `.d` dependency data from a
   finished build (exact header closure). Keep macOS sources.
