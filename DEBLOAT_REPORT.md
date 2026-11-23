# Debloat report (branch `debloat`, local only, not pushed)

Baseline: `main` at `f75baf57e1`. Measured on this machine (Debian 13,
8 vCPU, ~3–9 GB RAM available, no GPU) unless marked **estimate**.
Scope (Aurelio): keep the vimbrowser shell and all of his Chromium patches,
cut the rest of Chromium.

## TL;DR

| | before (`main`) | after (`debloat`) | change |
|---|---|---|---|
| Tracked files | 598,628 | 371,927 | **−226,701 (−37.9%)** |
| Tracked bytes | 7.92 GB | 4.07 GB | **−3.85 GB (−48.6%)** |
| Lines deleted | | ~45 M | |
| C/C++ compiles for `//cef:libcef` | 44,759 | 43,422 | −1,337 (−3.0%) |
| All build commands for `libcef` | 55,778 | 54,324 | −1,454 (−2.6%) |
| GN targets | 27,166 | 26,932 | −234 |
| `libcef.so` (unstripped) | 485.6 MB (old notes) | 473.7 MB | −2.5% |
| Installed runtime (`build-source/Release`) | 364.6 MB (old notes) | 332 MB | −9% |
| Chromium out dir | 7.81 GB (old notes) | 6.9 GB | −12% |
| Fresh `make bootstrap-chromium` | **broken** | works | fixed |
| Clean build from an empty out dir | **broken** (perfetto) | builds, links, runs | fixed |
| Vimbrowser-layer edit → runnable binary | ~12 s Chromium no-op first | **3–4.5 s** (`make shell`) | measured |
| Fresh checkout, backend unchanged | full Chromium build | **~15 s** (cache restore 0.8 s + shell 13.8 s) | measured |
| Edit one of Aurelio's Blink patches → new `libcef` | | **35–46 s** | measured |
| Clean `libcef` build | 298 min (old notes, other hardware) | **~6.7 h of build time** at `-j4…-j8` on this host | measured, see below |

The debloated browser is **verified working**: built from an empty out dir,
packaged, launched on Xvfb, and `scripts/smoke-test.sh` passes 15/15
(startup, IPC ready in 4.6 s, local and https page loads, JS, screenshots).
The screenshots show native Blink hints (`f` → labels, `HINT` mode),
the native page-colour shader, the tab sidebar and its vim keys. CTest
passes 1/1.

Honest bottom line: deleting files and flipping GN flags cut the checkout
almost in half, but the compile only ~3%. The cost is Blink plus Chrome's
browser layer, which CEF pulls in wholesale (see "Next steps"). The speed
win you'll feel daily is structural: vimbrowser edits rebuild in seconds,
and an unchanged backend never needs compiling again (backend cache).

## Try it

```bash
cd /workspace/vimbrowser/build-source/Release
DISPLAY=:2 ./vimbrowser --disable-gpu --profile-dir="$HOME/.runtime/vimbrowser-debloat" https://example.com
```

## What I removed, and why

1. **Benchmark/conformance corpora** (`9e3a9449af`, 9,357 files, 5.9 M lines,
   ~1 GB): `third_party/{jetstream,speedometer,crossbench-web-tests,webgpu-cts}`,
   their DEPS entries, plus the test-only WebGL conformance suite (~150 MB)
   and WebVR test pages (~185 MB) that bootstrap was cloning.
2. **217,276 files outside the build closure** (`ab39345cf0`, 39.2 M lines,
   ~2.6 GB):
   - 171,536 files under test/doc/example/fuzz/benchmark/corpus/golden dirs,
     including 86k Tint test expectations.
   - 22,844 `*_unittest/_browsertest/_test/_fuzzer` sources.
   - 18,513 files of 121 unused `third_party` libraries: liblouis, grpc,
     nearby, closure-library, Java/Android tooling, …
   - 4,383 top-level docs/infra files.

   **How "safe" was decided:** a file was kept if it is any of:
   - a declared ninja input,
   - in the static `#include` closure of all compiles,
   - a GN file GN loads, or a DEPS-hook script,
   - in a toolchain or generator directory,
   - a generator input by extension.

   The build caught three misses, all undeclared inputs, and each is fixed:
   - grit `flattenhtml` inlining → readability JS restored (`e30735011a`).
   - mojom typemap traits headers → VR mojoms cut from the graph, header
     restored (`904ecd5ef0`).
   - `build_webui`-generated `.grd` → `chrome://webui-gallery` removed
     outright (`6b31afb29b`).

   After each miss I scanned the whole tree for the same class of bug
   (all grit includes, all GN typemaps, all WebUI resource lists). No others.
3. **Dead or developer-only code via GN args** (Linux):
   - `pdf_enable_xfa=false`: `kPdfXfaSupport` is off by default, so XFA was
     dead code (−633 compiles). PDF viewing, AcroForms and PDF JS are kept.
   - Dawn Vulkan validation layers and SPIR-V validation: debugging aids
     (−345).
   - Official-Chrome parity: no ANGLE WebGPU backend, no frame capture, no
     viz debugger, no wasm fuzzers, no unsafe-developer code, no
     pseudolocales.
   - Printing/CUPS and Web Bluetooth (BlueZ) off. Two BlueZ/Floss entry
     points that Chrome links are no-op stubs (`6c34e418d9`).
4. **Aggressive pass** (`57b78181d1`): WebXR/VR, Compose, local service
   discovery, GWP-ASan, the WebUI tab strip, Google sign-in DBSC,
   click-to-call, paint preview, Chrome Apps, background contents,
   captive-portal detection, WebUI certificate viewer.

   Upstream doesn't really support several of these on desktop: Chrome's
   browser layer still calls the dropped code. The first `libcef` link
   failed with 80 undefined symbols. Reverting the flags would have
   recompiled 4,230 objects, so the link is fixed directly (`8045d0b65a`,
   `6c34e418d9`, `4b2a6efe10`):
   - App-window/AppView core: always built.
   - Certificate viewer: kept, because DevTools and page info use it.
   - Click-to-call: a "never offer" variant, so Aurelio's patched context
     menu links unchanged.
   - Unexportable-key service: kept, because web-standard device-bound
     sessions need it.
   - `Browser` background-contents path: guarded.
   - Captive-portal "Connect" button: desktop fallback (`e844fe0b6e`).
   - `build_with_tflite_lib=false`: reverted (`ba290b6b6c`); autofill
     requires it.

   Compile savings from this pass are small; the value is mostly features
   being off at runtime.

### Kept on purpose

- **Aurelio's patches.** 67 files plus the `yeyito_hints` module, spanning
  Blink (hints, shader, caret, theme, file input), the CEF vimbrowser API and
  delegates, the PDF viewer, Content input and the file chooser, and the
  Views textfield and focus code. Since these touch Blink, Content, CEF,
  PDF and Views, all of those stay.
- **Features vimbrowser uses:** DevTools and CDP remote debugging (core to
  IPC and automation), PDF viewing, WebRTC, codecs/Widevine, the macOS paths.
- **TFLite/XNNPACK** (~1,300 compiles): needed by language detection, the
  Safe Browsing classifier, audio, and autofill (see above). Removing it is a
  multi-subsystem change.
- **Flags that hit hard asserts in Chrome's BUILD files:**
  `enable_screen_ai_service`, `enable_supervised_users`,
  `enable_speech_service`, the perfetto trace processor and
  `chrome_root_store_cert_management_ui`.
- **Flags not used because they would rebuild nearly everything:** media
  remoting, mDNS, Kerberos and device-bound sessions. Their flags live in
  `media`/`net` buildflag headers included almost everywhere.

## Bugs found and fixed

- **Bootstrap was broken** on current depot_tools.
  - depot_tools `84a59aa`/`500126d` (Nov 2026) reject the `backend/src`
    symlink layout. Fixed by pinning depot_tools to `21f144c2` with
    `DEPOT_TOOLS_UPDATE=0`.
  - Current gclient reads the `version_file` of Android orderfile DEPS
    entries pointing at deleted files. Those entries are removed.
  - Trade-off: the pin rolls back two symlink-safety checks. Fine for a
    repo-owned DEPS, but the real fix is to drop the symlink layout.
- **Clean builds were broken.** The Android perfetto purge left an include of
  a header nothing generates; only stale out dirs hid it. Fixed.
  `scripts/check-dangling-includes.py` finds this class of bug without
  compiling.
- **`make source-distrib` needed a system `clang-format`.** Fixed: it now
  runs with depot_tools on PATH. The pinned GCS clang-format also silently
  failed to download during bootstrap (gsutil wants `luci-auth`); fetch it
  from the public bucket and verify it against the DEPS sha256.
- **Fresh hosts also need `pkgconf` and `gperf`.**

## Build time

- **Clean `libcef` build: ~6.7 h of build time on this 8-vCPU host**, at
  `-j4`…`-j8` (`-j6` most of the time). This is the sum of Siso's own elapsed
  totals over the 9 runs it took: 12m24 + 35m10 + 1h24m20 + 1h47m49 + 6m24 +
  2h5m35 + 3m00 + 23m18 + ~0.5 min ≈ 398 min, plus an OOM-killed run that
  printed no summary. A few percent of that is rework from my fixes.
  - **Expect ~6.5 h for an uninterrupted clean build here** (**estimate**).
  - It's ≈ the same as before the debloat (−3% compiles); there's no
    same-hardware "before" measurement.
  - It took about 2.5 days of wall time, because the host paused this VM
    most of the time: `/proc/uptime` advanced only 14–40% of wall time.
    Siso's elapsed totals track VM run time, not wall time.
- **Per-object cost is low thanks to Clang modules.** Clang peaks at about
  0.1–1.3 GB per job; Siso itself holds about 2.5 GB. `-j6` with
  `concurrent_links=1` fit in about 4 GB free; one OOM kill happened at `-j8`
  during a Siso reload.
- **Incremental, measured:**

  | Action | Time |
  |---|---|
  | Chromium no-op | 11.5 s |
  | Edit one of Aurelio's Blink patch files → new `libcef.so` | 35–46 s |
  | `make source-distrib` | 33 s |
  | Shell one-file edit (`make shell`) | 3–4.5 s |
  | Shell clean build, warm ccache | 13.8 s |
  | Shell clean build, cold ccache | 4 min CPU |
  | Backend cache save | 2 s |
  | Backend cache restore | 0.8 s (140 MB `.tar.zst`) |

## How to build

```bash
# one-time: toolchains/deps (works on current depot_tools)
SYNC_DEPS=1 make bootstrap-chromium
sudo apt-get install pkgconf gperf cmake ninja-build ccache zstd \
  libcurl4-openssl-dev libcairo2-dev librsvg2-dev libxi-dev

# fastest: restore a cached backend for this exact backend tree + GN args
# (or build and cache it once), then build the shell
make fast

# backend from scratch on a small host (~4 GB free)
JOBS=6 VIMBROWSER_LOW_MEMORY=1 VIMBROWSER_KEEP_GOING=1 make build-chromium-cef
make source-distrib && make backend-cache-save   # share via VIMBROWSER_BACKEND_CACHE

# day-to-day vimbrowser edits: shell only, never touches Chromium (seconds)
make shell

# end-to-end check on a private Xvfb (15 checks, screenshots in build-smoke/)
scripts/smoke-test.sh build-source build-smoke

# compile-cost bookkeeping without compiling
CHROMIUM_BUILD_DIR=Foo_GN_x64 VIMBROWSER_GN_ONLY=1 scripts/build-chromium-cef.sh
scripts/debloat-graph-stats.py out/Foo_GN_x64 --compare old.json
```

Optional: `VIMBROWSER_SISO_CACHE=1` enables Siso's local action cache, for
new or wiped out dirs and branch switches. It's wired in but I haven't
timed it.

## Risky or broken

- **Chromium test targets no longer build.** Their sources were deleted; the
  production `libcef`/CEF build is unaffected. Restore any file with
  `git checkout f75baf57e1 -- <path>`.
- **Linux-only args.** macOS keeps its old args; nothing here has been built
  on a Mac.
- **Disabled-feature shims.** Some flags are off while their core code stays
  linked or stubbed (platform apps, certificate viewer, click-to-call,
  unexportable keys, BlueZ). Each is commented `vimbrowser:` in the code.
- **The depot_tools pin.**
- **Smoke-tested only.** Most of the broader retained-feature suite (PDF,
  DevTools window, WebRTC, downloads, media) wasn't run here; there's no GPU
  and audio is headless.

## Next steps (by compile-time payoff)

1. **Graph replacement (todo G01).** Replace `//cef:libcef_static →
   //chrome:dependencies → //chrome/browser:browser` with an explicit
   vimbrowser/CEF aggregation. That's where the remaining cost is: Blink
   ~12k compiles (including generated bindings) and `chrome/browser` ~5.7k
   (`chrome/browser/ui` ~2.1k; vimbrowser uses its own Views UI). GN flags
   are tapped out.
2. **Share the backend cache** (`VIMBROWSER_BACKEND_CACHE` on shared storage,
   or `VIMBROWSER_BACKEND_CACHE_URL`), so only machines that change
   `backend/` ever compile Chromium.
3. **Component build for backend hacking.** It generates fine (561 small
   links instead of one 474 MB link), but needs `make_distrib`/runtime-sync
   wiring.
4. **Exact second deletion pass** from Siso's deps log of this finished
   build (`siso query deps`), keeping macOS sources.
