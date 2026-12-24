# Debloat report for the original `debloat` branch

This report records the first round of work. For the current design and later
results, see the [desktop engine guide](docs/engine.md) and
[performance report](docs/engine-performance.md).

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

Honest bottom line (phase 1; phase 2 below takes compiles to −10.6% vs `main`): deleting files and flipping GN flags cut the checkout
almost in half, but the compile only ~3%. The cost is Blink plus Chrome's
browser layer, which CEF pulls in wholesale (see "Next steps"). The speed
win you'll feel daily is structural: vimbrowser edits rebuild in seconds,
and an unchanged backend never needs compiling again (backend cache).

## Phase 2: tests out, Chromium features out

Starting point: the end of phase 1 (`94092c5f2e`). Rule unchanged: the
vimbrowser shell and all of Aurelio's Chromium patches stay and keep
working; everything else in Chromium is fair game. Verified with a real
`libcef` build, `make source-distrib`, `make build-shell` and
`scripts/smoke-test.sh`: 18/18 pass (IPC ready in 0.5 s) on the `fe0ab2aaf0`
build, including the built-in PDF viewer (see "PDF regression" below).

| | end of phase 1 | after batch 2 (`3298bca2ae`) | after batch 3 (`fe0ab2aaf0`) | after batch 4 (`92ff225ae9`) | after batch 5 (`a206de551c`) | after batch 6 (`b53fb42cd2`) | after batch 7 (`92b717267c`) | after batch 8 (`617d720340`) | after batch 9 (`c0176908aa`) | after batch 10 (`d0b4e77e8b`) | after batch 11 (`9ff8f64ac8`) | after batch 14 (`b627a789f3`) | after batch 15 (`28f0393ae4`) | after batch 16 (`7592f99b24`) | after batch 17 (`c6a79ca4fe`) | change |
|---|---|---|---|---|---|---|---|---|---|---|---| --- | --- | --- | --- | --- |
| C/C++ compiles for `//cef:libcef` | 43,422 | 40,023 | 39,866 | 39,771 | 39,707 | 39,524 | 39,163 | 38,718 | 38,528 | 38,312 | 38,259 | 38,191 | 38,124 | 34,491 | 34,187 | **−9,235 (−21.3%)** |
| All build commands for `libcef` | 54,324 | 50,787 | 50,630 | 50,498 | 50,411 | 50,228 | 49,867 | 49,422 | 49,232 | 49,016 | 48,963 | 48,895 | 48,828 | 45,195 | 44,891 | −9,433 (−17.4%) |
| Rust crates | 200 | 146 | 146 | 120 | 120 | 120 | 120 | 120 | 120 | 120 | 120 | 120 | 120 | 120 | 120 | −80 (−40%) |
| GN targets (whole graph) | 26,932 | 20,195 | 20,154 | 20,102 | 20,102 | 20,102 | 20,102 | 20,102 | 20,102 | 20,102 | 20,102 | 20,102 | 20,102 | 20,102 | 20,102 | −6,830 (−25%) |
| Tracked files | 371,927 | 310,635 | 310,636 | 310,638 | 310,639 | 310,641 | 310,641 | 310,641 | 310,641 | 310,641 | 310,641 | 310,642 | 310,643 | 310,645 | 310,646 | −61,281 (−16.5%) |
| Tracked bytes | 4.07 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | 3.96 GB | −0.11 GB |
| `libcef.so` (unstripped) | 473.7 MB | 436.0 MB | 433.0 MB | 428.3 MB | 427.2 MB | 423.5 MB | 415.9 MB | 415.9 MB | 415.9 MB | 415.9 MB | 415.9 MB | 414.5 MB | 413.5 MB | 412.8 MB | 412.0 MB | −13.0% |
| Installed runtime (`build-source/Release`) | 332 MB | 309 MB | 307 MB | 304 MB | 303 MB | 301 MB | 297 MB | 297 MB | 297 MB | 297 MB | 297 MB | 296 MB | 296 MB | 295 MB | 295 MB | −11.1% |

Counts are from `scripts/debloat-graph-stats.py`, measured after every
commit (no estimates). Compared with `main`, the whole branch is now
44,759 → 34,187 C/C++ compiles (−23.6%) and 200 → 120 Rust crates (−40%).

### What phase 2 removed (one commit each, newest last)

| Commit | Cut | C/C++ compiles |
|---|---|---|
| `ba6059b12c`, `585ac328bf` | Every test-only GN target, unreachable dev executables, and the test infrastructure nothing references (vimbrowser's smoke test and CTest kept) | 0 for `libcef`; −6,077 GN targets |
| `14185beca2` | Task manager: a redundant hidden-visibility copy of ICU | −456 |
| `db7c4aaa69` | On-device AI model runtime (local Gemini service, llguidance) and Dawn's native backend. **WebGPU is unavailable** (no adapter); Skia uses GL | −673, −13 crates |
| `1cff53af5d` | TFLite without its XNNPACK delegate (language detection, autofill etc. still run on TFLite's own CPU kernels) | −1,088 |
| `db113380e9`, `ed9a2420b7`, `74f6ec775c`, `136cf652a5` | PDF Ink annotation editing (viewing, forms, PDF JS and vimbrowser's PDF hints stay) | −111 |
| `62e90384be` | V8 without the JS `Temporal` API | −41 crates |
| `a8b6dc79ac` | Safe Browsing no longer unpacks RAR archives | −50 |
| `5c85e0399b` | Blink: Web Bluetooth, WebUSB, WebHID, Web Serial, Web NFC, Web MIDI, WebNN, handwriting and shape detection, smart cards, direct sockets | −337 |
| `d6cbf8a240` | Blink: WebXR | −181 |
| `ba76d05110` | Link-dead feed protos and cloud-device code | −66 |
| `703ba30829` | Blink: Privacy Sandbox Shared Storage, Protected Audience, Topics | −71 |
| `4c13e58377` | Blink: built-in AI APIs (Prompt/Writer/Summarizer etc.) | −81 |
| `e1deec7739` | WebUI: only 19 chrome:// pages are built (version, flags, net-internals/net-export, inspect, crashes, credits, license, interstitials, certificate viewer/manager, sandbox, webrtc-logs and a few internal dialogs) | −92 |
| `6a3e057166` | 36 per-profile Chrome services that nothing but their registration used | −80 |
| `e2652a518e` | 17 per-tab helpers for unused Chrome features (HaTS, commerce, search-engine choice, zero-suggest prefetch…) | −21 |
| `b85c97c54e` | Extension APIs: only what the built-in PDF viewer calls | −58 |
| `5594f7fcb7`, `3298bca2ae` | Extension toolbar, extensions menu, popups, context menus, keyboard shortcuts, install and MV2 dialogs | −30 |
| **Batch 3** `5955eddd38`, `361a5cfba4`, `5c75e08652`, `fe0ab2aaf0` | Extensions core: the //extensions API registry keeps only fileSystem, metricsPrivate and mimeHandlerPrivate; 36 extension services nothing else uses are unregistered (sockets, Bluetooth, alarms, idle, offscreen documents, system info, history/bookmarks/cookies/sessions APIs, developer page, settings overrides, GCM, identity…); the ~150 sources and ~40 API targets this leaves link-dead are not built | −157 net |
| **Batch 4** `a3525a277f`, `e5e35dda27`, `259a4164f2`, `92ff225ae9` | GN flags: no Symphonia audio decoder and no JPEG XL decoder (both off by default at runtime), no PDF Save-to-Drive, no enterprise content analysis / data controls / Telomere reporting, no archive extractors, no Compute Pressure web API. Data controls needed allow-all clipboard/find-bar policy stubs to link | −95, −26 crates |
| **Batch 5** `a1aed24ed6`, `17420e6c98`, `a206de551c` | Segmentation platform replaced by the upstream placeholder service (no on-device ML ranking); `chrome://safe-browsing` debug page removed, its event collector stubbed | −45, −18 |
| **Batch 6** `90492358dd`, `b53fb42cd2` | Gemini in Chrome (glic) and the actor agent: services never created (no Google sign-in, profiles were never eligible), 182 sources out, `glic_stubs.cc` for what the rest of Chrome still names; creation removed from tab/window/global feature hubs, tab underlines, contents container, metrics; selection-overlay and actor-internals WebUI gone | −183 |
| **Batch 7** `7f0884fe36`, `db03d7a821`, `ab612c1fb9`, `92b717267c` | Lens, contextual search and contextual tasks (AI-mode composebox) not built, `lens_cluster_stubs.cc`; web apps / PWAs not built (no provider, app windows, app-service publishers, install banners, intent picker, link capturing, isolated web apps, CDP `PWA` domain), `web_apps_stubs.cc`; factories that DependsOn() the removed factories no longer do | −75, −286 |
| **Batch 8** `75f2d9f2da`, `c95311752d`, `617d720340` | Link-dead sweep: a reachability pass over all of `//chrome:dependencies` found 455 hand-written sources nothing links any more (leftovers of the feature cuts, offline-pages internals, assist ranker, updater client, browser switcher, touch-to-search…); removed except the build-tool executables (`proto_extras_plugin`, colour/top-domain generators) and the crashpad handler, which libcef does not link but the build needs | −445 |
| **Batch 9** `4ae025b4cf`, `c0176908aa` | Same sweep over the 123 component/extension/PDF subtrees CEF links directly: 190 link-dead sources out (optimization-guide on-device code, unused TFLite builtin-op registrations, pdfium/fpdfsdk leftovers, metrics, policy, gcm, …); Bluetooth, viz and openscreen sources restored because Blink/device code references them | −190 |
| **Batch 10** `a13f2e59f0`, `d0b4e77e8b` | Sweep of the lower layers (content, ui, services, media, gpu, mojo, cc) with the symbol index widened to device/media/gpu/cc/net/storage/mojo/pdf/Blink; third_party excluded (ANGLE/Vulkan ship as separate libraries); openscreen and a mojo typemap source restored for third-party/generated callers | −216 |
| **Batch 11** `5b6b2dae31`, `9ff8f64ac8` | Blink sweep: 53 link-dead sources (leftovers of the removed modules); the code-cache and V8-snapshot generator entry points stay because build-time generators link them. Last sweep: further passes yield too little | −53 |
| **Batch 12** `f2d5f8e032`, `aaeb405753`, `9ebf6843b6` | Fix, no cut: DevTools windows and an `https://` start URL create Chrome-style `Browser` windows, and the Gemini cut had left the actor-overlay view null there (segfault on the first tab), and the Lens cut left the Lens entry-point controller null for menus that call it unchecked. Both fixed; the smoke test now also covers the native file chooser and opening DevTools (21 checks) | 0 |
| **Batch 13** `7d284043d5`…`4239e5cc58` (net zero) | First browser-UI cut attempt, reverted: Safety Hub, vertical tabs and the saved-tab-groups UI each cascade into objects that the tab/browser-window feature hubs or `BrowserView` construct for Chrome-style windows (DevTools), so removing them means stubbing live view/controller classes for 10–26 sources each. Smoke test now 22 checks (https start URL added) | 0 |
| **Batch 14** `b627a789f3` | Sync: the sync service factory returns no service (vimbrowser already ran with `--disable-sync`), so the sync engine and service layers (68 sources: `SyncServiceImpl`, Chrome's sync client and controller builder, the data-type manager and extension data-type controllers, the engine's scheduler, commit and get-updates code, the HTTP bridge and loopback server) are not built. The model/protocol layers stay because per-feature sync bridges (bookmarks, passwords, prefs…) subclass them. Prefs registration unchanged | −68 |
| **Batch 15** `28f0393ae4` | Sign-in: the Dice/Mirror sign-in header throttle and URL-loader proxy, the Google-accounts private API host (its interface stays registered so renderers are not killed), the OIDC/profile-token enterprise sign-in interceptors and profile-management throttles, about-signin-internals and the sign-in metrics provider are not created; `SigninViewController` keeps its lifetime (Chrome-style windows own one) but its show/sign-out entry points are no-ops; the profile picker window is replaced by no-op static stubs. The sign-in dialogs and WebUIs (profile picker, customization, history-sync opt-in, sign-out confirmation, email confirmation, sign-in error, managed-user notice) and the profile management flow controllers go with them. IdentityManager, the sign-in client, the reconcilor and all pref registration stay, because much live Chrome code (app menu, password manager, bookmarks, profile attributes) still asks them | −67 |
| **Batch 16** `ecb1b838a8`, `7592f99b24` | Whole-build link-dead filter. A new tool (`scripts/debloat-whole-link-reachability.py`) walks every link step of the libcef build: `libcef.so`, `chrome_sandbox`, the separately shipped GL/Vulkan libraries and all 27 build-time tools (mksnapshot, torque, protoc, code-cache generator…). Each walk starts from that binary's exported symbols, its static initializers and its Rust rlibs. A source is dropped only when every object compiled from it is unreachable in every link. The resulting 3,644 sources (mostly generated mojom/proto/protozero/torque files, plus `third_party` code such as libzip, spirv-tools, ICU, QUIC, Skia, Dawn and other-platform BoringSSL assembly) are listed in `build/config/vimbrowser_link_dead_sources.gni`. The `source_set`/`static_library` wrappers in `BUILDCONFIG.gn` filter them out of every target (`vimbrowser_drop_link_dead_sources = false` turns it off). The omnibox now builds only the search, history-URL, zero-suggest and contextual-search providers; their dropped sources leave at the next re-sweep | −3,633 |
| **Batch 17** `c6a79ca4fe` | Enterprise: `ChromeBrowserCloudManagementController` replaced by a stub that behaves like the real one with cloud management disabled (it already was in a non-Google-branded build). There is no machine-level cloud policy, enrollment, cloud reporting, device-trust key manager or client-certificate provisioning; the DM-token storage delegate stays because policy UI code reads (empty) tokens. Profile cloud reporting, legacy-tech and SaaS-usage reporting, the device-trust navigation throttle, `chrome://policy` report upload and the connectors-internals binder are gone, and their factories unregistered after the sweep confirmed nothing else reaches them. Platform (file) policy still works. A re-sweep drops 304 sources (about 90 enterprise, the 26 omnibox providers from batch 16, sync-engine leftovers and the generated code only they used). Tried and dropped: the `enterprise_client_certificates`, `enterprise_watermark` and `enterprise_cache_encryption` GN flags, which are not wired off on desktop (GN asserts or a missing WebUI constant) | −304 |
| Side panel / reading list (not cut) | Measured, not cut: 75 side-panel and reading-list objects are still live, all reached from the Chrome-style window hubs (`BrowserWindowFeatures`, `TabFeatures`, `BrowserView`, browser actions) that DevTools windows build. Guarding the per-feature registrations (bookmarks, comments, customize-Chrome, history/journeys, reading list, shopping insights, reading mode, about-this-site, merchant trust, extension panels) at 8 sites frees only 31 objects (simulated), with the same risk as batch 13. The feed was already gone | 0 |

How the code cuts (rather than flag flips) were made safe: each candidate
was checked by symbol-level link reachability over the built objects
(`scripts/debloat-link-reachability.py`, with edited files compiled in
`/tmp` and swapped in), by `gn check` against a baseline (no new errors),
and by recompiling every edited file before it touched the tree.

Tried and rejected, because they hit vimbrowser or core web features:
Graphite (GPU service uses it unguarded), removing WebGPU from Blink
(canvas context unions), Payment Request (WebAuthn depends on it),
Presentation API (media controls' cast button), dropping per-frame Mojo
binders (the renderer is killed for unregistered interfaces), trimming
pref registration (unregistered-pref CHECKs), offline pages (CEF uses it).

### Phase 2 build times (measured, VM time)

- Batch 1 (test removal + all flag and Blink cuts) rebuilt ~19.7k of 20.1k
  steps: 4 h 13 min in its final Siso run at `-j6` (plus earlier partial
  runs). No same-host clean build was redone; with 7.8% fewer compiles,
  expect a clean build of **~6.1 h** here (**estimate**).
- Batch 2 (items 8-12, five commits, ~290 sources out): **~90 s** from
  `gn` regeneration to a relinked `libcef.so`.
- Batch 3 (extensions core): each incremental rebuild + relink was 20–30
  min of VM time at `-j6` (the host was busy; several bisect builds ran).
- Shell, smoke test and backend-cache timings are unchanged from phase 1.

- Batch 4 (flags): the Compute Pressure flag lives in headers that much of
  `content/browser` and Blink include, so this was a large rebuild (about 3 h
  of VM time at `-j6`, plus two link fixes). Smoke test 18/18.

- Batch 16 (link-dead filter): turning the filter on relinks protoc and the
  other build tools, so every generated proto/mojom header counts as dirty
  and the build is close to a full rebuild: about 5.5 h at `-j8` (it was then
  OOM-killed, siso itself at 3.6 GB RSS), then about 22 h of wall time at
  `-j4` on a busy host. Toggling `vimbrowser_drop_link_dead_sources` costs
  the same again, so the out dir keeps it on. A clean build now has 20.6%
  fewer compiles than at the end of phase 1.
- Release folder "296 → 548 MB": not growth. For about a second during
  `make build-shell` CMake copies the new (already stripped, 252 MB)
  `libcef.so` next to the old one before replacing it, so `du` taken at that
  moment reads 296 + 252 MB. Before and after the copy it is 295–296 MB
  (watched with `du` once a second through a whole `make build-shell` and a
  whole smoke run).

### PDF regression (found and fixed in batch 3)

The 15-check smoke test never opened a PDF, so a batch-2 break went
unnoticed until batch 3. It now opens a generated PDF and checks that the
viewer takes it and paints a page (18 checks). Bisecting with incremental
builds found two causes:

- `b85c97c54e` dropped `contentSettings` from the extension function
  registry. `pdf/main.ts` waits for `contentSettings.javascript.get()`
  before it starts the viewer, so every PDF tab hung blank. Restored
  (`5c75e08652`, +1 source).
- `5955eddd38` unregistered `PluginManager`, which registers the viewer's
  `application/pdf` handler; PDFs were then downloaded. Restored
  (`fe0ab2aaf0`).

The link-reachability check can't see this kind of dependency (a call that
only happens at runtime from JS, or a registration with a side effect), so
the PDF checks now guard it. The smoke test also runs the browser in its
own process group and time-limits every IPC call, so a hung page can't
block a run.

### Phase 2 runtime differences you could notice

- No WebGPU, Web Bluetooth/USB/HID/Serial/NFC/MIDI, WebXR, WebNN, built-in
  AI, Shared Storage/Protected Audience/Topics, or `Temporal`. Sites
  feature-detect all of these.
- Most chrome:// pages are gone (the 19 above stay).
- No extension UI, and extension APIs only as far as the PDF viewer needs
  them. There is no way to install extensions (vimbrowser never offered
  one).
- PDF: no Ink annotation/highlighting and no Save to Drive; viewing is
  unchanged.
- No JPEG XL images (off by default in Chrome too), no Compute Pressure API.
- No Lens, no AI-mode composebox, no Gemini in Chrome; no web-app install,
  app windows or `navigator.getInstalledRelatedApps()` results (always
  empty); the CDP `PWA.*` domain is gone (other CDP domains unchanged).
- Enterprise clipboard/data-loss-prevention policies are not enforced (there
  is no management). Copy and paste go through the allow-all hooks; the smoke
  test does not exercise the clipboard.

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
   - XFA forms: `kPdfXfaSupport` is off by default, so XFA was dead code
     (−633 compiles). PDFium has no build switch for it any more. PDF
     viewing, AcroForms and PDF JS are kept.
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

# end-to-end check on a private Xvfb (18 checks incl. the PDF viewer, screenshots in build-smoke/)
scripts/smoke-test.sh build-source build-smoke

# compile-cost bookkeeping without compiling
CHROMIUM_BUILD_DIR=Foo_GN_x64 VIMBROWSER_GN_ONLY=1 scripts/build-chromium-cef.sh
scripts/debloat-graph-stats.py out/Foo_GN_x64 --compare old.json
```

Optional: `VIMBROWSER_SISO_CACHE=1` enables Siso's local action cache, for
new or wiped out dirs and branch switches. It's wired in but I haven't
timed it.

## Risky or broken

- **Chrome-style windows are in use.** vimbrowser's page views are Alloy-style,
  but DevTools popups (and a browser started with an `https://` URL argument)
  run in Chrome-style windows with Chrome's real `Browser`/`BrowserView`.
  Earlier notes that "vimbrowser never creates Chrome browser windows" were
  wrong; every cut since is checked by opening DevTools in the smoke test.
  For the same reason Chrome's browser-window UI (`chrome/browser/ui`) cannot
  be removed wholesale.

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

1. **Whole Chrome feature systems (Aurelio: "remove extensions and other
   shit I don't use").** Next in line, sized by dominator analysis
   (exclusive C/C++ compiles; what really goes is less, since CEF and the
   PDF viewer share parts):
   - Extensions core (~1,100 in total; ~500–700 removable): slim
     `chrome/browser/extensions` and `extensions/` down to what loads
     the PDF viewer's component extension.
   - Web apps / PWA install (~340), the sync stack (~300), Safe
     Browsing extras (~170), Gemini-in-Chrome + actor (~144), omnibox
     (~106), Lens (~95), policy/enterprise UI, side panel/reading
     list/feed, sign-in.
   Done the same way as phase 2 (link reachability + call-site guards).
   G01 (replacing `//cef:libcef_static → //chrome:dependencies →
   //chrome/browser:browser` outright) turned out not to pay by itself: CEF
   needs ~980 symbols from it, and 93% of its objects are link-reachable,
   so the savings come from cutting these systems one by one.
2. **Share the backend cache** (`VIMBROWSER_BACKEND_CACHE` on shared storage,
   or `VIMBROWSER_BACKEND_CACHE_URL`), so only machines that change
   `backend/` ever compile Chromium.
3. **Component build for backend hacking.** It generates fine (561 small
   links instead of one 474 MB link), but needs `make_distrib`/runtime-sync
   wiring.
4. **Exact second deletion pass** from Siso's deps log of this finished
   build (`siso query deps`), keeping macOS sources.
