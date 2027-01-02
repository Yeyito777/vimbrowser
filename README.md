# vimbrowser

For read-only transport/UI/target diagnostics, exact control readiness, timeout
ambiguity and staged activation, see [docs/diagnostics.md](docs/diagnostics.md).
`vimbrowser-cli diagnose TAB` never focuses or wakes tabs. Use
`open-context --brief CONTEXT URL` for an opt-in exact-created-tab response.

Fresh, minimal CEF-based vim browser.

Goals:

- lightweight native shell
- Chromium/CEF backend for modern web compatibility
- Chrome DevTools Protocol via CEF remote debugging
- no Qt, no QtWebEngine, no qutebrowser dependency
- minimal C++ source, built directly against CEF headers/wrapper

## Build

The [engine guide](docs/engine.md) covers the desktop architecture, supported
web APIs and tests for Blink, V8 and CEF. See [the measurements](docs/engine-performance.md)
for clean builds, session memory and rendering costs.

```bash
make build
make install
```

Every desktop build uses the patched Chromium/CEF tree under
`backend/chromium/`; stock CEF distributions are unsupported:

```bash
SYNC_DEPS=1 make bootstrap-chromium
make build-chromium-cef
make source-distrib
make build-shell
make install-wrapper
```

After that first full source distribution exists, use the fast backend edit loop:

```bash
make backend-dev
```

`make backend-dev` reuses `backend/chromium/out/Release_GN_x64`. It updates
the selected CEF distribution and lets Ninja rebuild the affected shell
objects. `make shell` uses the existing distribution and checks
the libraries, snapshots and resources even when the executable is already
up to date. Run `make install-wrapper` to point the launcher at that build
and install both IPC client files. `make install` runs the incremental build
and launcher installation together.

Keep the Chromium output directory for incremental builds. Use
`make source-distrib` for a fresh package or major changes to the CEF
distribution layout or API.

`make fast` can reuse a packaged engine after shell or documentation edits.
The cache key includes the Chromium tree, tracked edits, host, generated GN
arguments and package settings. Run `make backend-cache-status` to check for
a matching package or `scripts/build-chromium-cef.sh --print-args` to see
the exact arguments without invoking a build.

The local CEF runtime is slimmed by `scripts/slim-cef-runtime.sh`: final release
ELF binaries are stripped and only `en-US`/`en-GB` locale packs are kept by
default. Set `VIMBROWSER_KEEP_LOCALES="en-US,es,..."` before the build if you
want additional Chromium UI locales in the generated runtime.

For fast visual mockups that do not need a C++/Chromium rebuild, there is also a
small Vite lab under `frontend/`:

```bash
make vite-install
make vite-dev
vimbrowser http://127.0.0.1:5173
```

This is only an iteration aid for chrome layout/colors. The production browser
chrome remains native C++/CEF Views and Chromium backend code.

The running browser exposes the canonical local Unix-socket IPC endpoint for
scripts, tests, automation, and diagnostics. Prefer extending this protocol for
app control instead of adding one-off debug paths:

```bash
scripts/vimbrowser-ipc status
scripts/vimbrowser-ipc version
scripts/vimbrowser-ipc tabs
scripts/vimbrowser-ipc sidebar
scripts/vimbrowser-ipc sidebar-select tab 3
scripts/vimbrowser-ipc tab-focus 3
scripts/vimbrowser-ipc html 3
scripts/vimbrowser-ipc screenshot 3 > tab.png
scripts/vimbrowser-ipc js 3 'document.title'
vimbrowser-cli frame-tree 3 --pretty
vimbrowser-cli inspect-controls 3 --frame FRAME_ID --role button --name-exact Browse --require-one
vimbrowser-cli activate-control 3 eh1_INSPECTED_TARGET
vimbrowser-cli input-region 3 --frame FRAME_ID --at 412,318
vimbrowser-cli pointer 3 ph1_REGION_HANDLE click --at 412,318
printf 'W7KQ' | vimbrowser-cli key-input 3 ph1_FIELD_HANDLE
vimbrowser-cli upload-file 3 '#attachment' /home/me/report.pdf
vimbrowser-cli upload-file 3 'activate:#browse-button' /home/me/resume.pdf
vimbrowser-cli upload-file 3 'handle:eh1_INSPECTED_TARGET' /home/me/resume.pdf
vimbrowser-cli upload-file 3 chooser /home/me/resume.pdf
scripts/vimbrowser-ipc network 3 list
scripts/vimbrowser-ipc fps
scripts/vimbrowser-ipc scroll 280
```

With `--profile-dir DIR`, the socket lives at `DIR/ipc.sock`; the installed
wrapper profile is auto-detected by the built `vimbrowser-ipc` client and the
source `scripts/vimbrowser-ipc` fallback. Set
`VIMBROWSER_PROFILE_DIR=DIR` or `VIMBROWSER_IPC=/path/to/ipc.sock` to target a
separate test instance.

See [`docs/ipc.md`](docs/ipc.md) for protocol framing, command semantics, and
compatibility rules. IPC now has profile-persistent stable tab IDs (separate
from reorderable tab indexes), ID-based tab focus/delete/order/open commands,
complete folder/sidebar inspection and control, native HTML/text/JS, backend tab
screenshots, backend
cookie inspection/mutation, region-bound trusted pointer gestures and key input,
secure browser-process local-file input assignment,
and per-tab native network capture/replay.

Performance tracking lives in [`docs/benchmarks.md`](docs/benchmarks.md). Run
`make benchmark` for the deterministic local regression suite,
`make benchmark-live` for YouTube/GitHub/Discord/Reddit page-load tracking, or
`scripts/vimbrowser-benchmark --suite all --output bench.json` for a combined
machine-readable run.

That backend is pinned to Chromium `147.0.7727.118` / CEF
`d58e84d17dd3f646c906ac633156cd0ec46638e9`. Chromium and CEF source now live
directly in the main vimbrowser git repository under `backend/chromium/` with
their nested upstream `.git` history removed. Edit Chromium files directly and
commit them normally; there is no exported Chromium patch file or submodule.

After Chromium/CEF builds, `make source-distrib` creates a minimal CEF binary
distribution from the patched source tree, and `make build-source` points
vimbrowser at the newest generated source distribution automatically. The manual
equivalent is:

```bash
cd backend/chromium
PATH=$PWD/../depot_tools:$PATH autoninja -C out/Release_GN_x64 chrome_sandbox
cd cef/tools
./make_distrib.sh --ninja-build --x64-build --minimal --allow-partial --no-archive --output-dir ../binary_distrib

cd ../../../
CEF_ROOT=$PWD/backend/chromium/cef/binary_distrib/<generated-cef-binary-dir> make build-source install-source
```

The current source-backend build is intentionally native/hardcore: CEF's patch
stack has already been folded into `backend/chromium`, then vimbrowser modifies
Chromium/Blink C++ directly. Shadered page colors are computed before layout/paint in
`StyleResolver::ResolveStyle()`, and native scrollbar painting is hooked in
`ui/native_theme`. Nothing is applied by page JavaScript, injected CSS, or a
post-load browser callback.

Run:

```bash
vimbrowser --disable-gpu https://example.com
```

or directly:

```bash
./build/Release/vimbrowser --disable-gpu https://example.com
```

`~/.local/bin/vimbrowser` is a tiny launcher script that `cd`s into the chosen
build directory's `Release/` directory before execing the binary. CEF needs
that runtime directory for `icudtl.dat`, pak files, locales, and shared
libraries. On Linux, keep `vimbrowser-helper` next to `vimbrowser`. CEF uses
the helper for renderers, the GPU and utility processes. MuseScore downloads
load `libvimbrowser-musescore.so` from the same directory. The installed
launcher also passes
`--profile-dir /home/yeyito/.runtime/vimbrowser-yeyito` so the user's main
browser profile has durable tabs/state plus Chromium cookies, IndexedDB,
localStorage, CacheStorage, etc. `make install-wrapper` also installs a
`vimbrowser.desktop` entry plus a detached `vimbrowser-xdg-open` launcher for
XDG/desktop URL and local-file opens; if the profile is already running, URL or
file arguments are forwarded to the existing window over native IPC as new tabs.
If the profile is closed, XDG launch arguments are appended after restored saved
tabs and the last opened argument is focused at the bottom of the tab stack.

Profile semantics:

- without `--profile-dir`, vimbrowser uses per-process instance storage for app
  state and CEF data unless the build supplies a default profile; independent
  ad-hoc instances do not share login/session data by default
- the installed macOS app supplies the same durable profile used by its command
  launcher, so Spotlight/Finder launches retain tabs, command completion
  history, cookies, and site storage
- with `--profile-dir DIR`, vimbrowser stores app state in `DIR/state` and the
  CEF web profile in `DIR/cef/Default`
- `VIMBROWSER_PROFILE_DIR` selects the same durable profile without adding a
  command-line argument; an explicit `--profile-dir` still takes precedence
- `--cache-path PATH` remains an advanced CEF-cache override; use
  `--profile-dir` for normal persistent browser profiles

## DevTools / CDP

Remote debugging defaults to `127.0.0.1:9222`:

```bash
curl http://127.0.0.1:9222/json/version
curl http://127.0.0.1:9222/json/list
```

Use another port:

```bash
vimbrowser --remote-debugging-port=9333 https://example.com
```

Use `--remote-debugging-port=0` to disable remote CDP.

## Two-person IPC browsing

Page-directed IPC (background open, navigation, JS/frame inspection, controls,
uploads, scrolling and screenshots) automatically renews a **60-second activity
lease on that tab only**, without selecting it or moving native keyboard focus.
Leased BrowserViews have a compositor surface behind the user's page. The
frame tree tracks the lease across navigations and renderer swaps. It keeps
animation frames, timers and child frames active and lets the page see focus.
The native keyboard stays with the user. This works without a DevTools session.
Auth popups inherit the opener's remaining lease and stay in background tabs.

Use `vimbrowser-cli activity TAB 300000` before a longer authentication/wait step
(maximum five minutes), renew as needed, and `vimbrowser-cli activity TAB 0` when
finished. Raw IPC is `tab-activity <tabid> <0..300000 milliseconds>`. Expiry/release
restores normal hidden-tab behavior. Tab/status/network/cookie metadata reads do
not renew leases; `tabs` exposes `activity_remaining_ms` for passive observation.
Leases are not saved/restored, and dormant unrelated tabs are not initialized.

`make background-activity-test` runs the local rAF/cross-origin-form/auth-popup,
screenshot, native owner typing and idle-expiry regression in a disposable xenv
and profile only. Requires `xenv`, `vimbrowser-cli`, Python and Pillow.

## Current shell behavior

- one top-level CEF Views window; page-created popups are captured into the tab
  strip instead of being allowed to escape as separate native windows, while
  retaining real CEF popup/opener plumbing for OAuth-style auth flows
- Alloy runtime style, no Chrome toolbar
- URL/search startup argument
- per-process isolated state/cache by default unless the build supplies a
  persistent default; `--profile-dir DIR` always selects an explicit profile
- `Ctrl+Shift+I` opens DevTools
- web view focused by default in website-normal mode

- media autoplay is disabled by default; pages need an explicit user gesture to
  start playback after fresh loads or browser restarts
- the source-built CEF backend enables Chrome-branded FFmpeg proprietary codec
  support, including MP4/H.264/AAC/MP3 media used by sites like X/Twitter and
  Steam
- native content blocking is enabled by default for known ad-auction,
  identity-sync, and analytics hosts; set `VIMBROWSER_CONTENT_BLOCKING=0` or
  pass `--disable-vimbrowser-content-blocking` for a diagnostic run without it
- web content runs in Chromium's sandbox on Linux; on macOS set
  `VIMBROWSER_SANDBOX=1` for it, and on either `0` turns it off. The GPU
  process is confined with AMD GPUs, not with every other driver (see
  `docs/engine.md`)
- native network body capture/replay is off by default to keep normal browsing
  and benchmarks on the fast path; set `VIMBROWSER_NETWORK_CAPTURE=1` or pass
  `--enable-vimbrowser-network-capture` when you need IPC `network` diagnostics
- `Ctrl+j` / `Ctrl+k` cycle focus between the tab sidebar and the web view
- `Ctrl+m` / `Ctrl+s` toggle the tab sidebar
- when the tab sidebar is focused, `o` opens the command line to navigate the
  current tab
- when the tab sidebar is focused, `O` opens the command line to open a new tab
- `t` opens the command line prefilled with `:tab-focus ` from either the web
  view or the focused tab sidebar
- the sidebar is a tree of tabs and nested folders. `Enter`, a click or `l` opens
  a folder in place (`l` on an open folder steps into it), `Enter`, `h` and
  `Backspace` close it, and a second `h` goes to the folder around the cursor.
  Guides connect nested rows, and the one below the folder that takes the next new
  tab has the accent color. A closed folder shows its recursive tab count. Folder
  structure, placement, order and which folders are open survive restarts
- `:folders navigate` shows one folder at a time instead, with a heading and `..`
  on top; `:folders tree` goes back. The choice is saved
- when the tab sidebar is focused, `j` / `k` move its selection without changing
  the visible page, and `Enter` activates a selected tab. Outside insert mode,
  `Shift+j` / `Shift+k` in the page focus the sidebar and continue one row from
  that same selection
- in the focused sidebar, `Shift+j` / `Shift+k` move the selection by an eighth of
  the visible list, stop at the ends and open nothing. They extend a visual range
- `H` / `L` in the focused sidebar move the selection to the previous/next tab that
  is playing sound, also inside closed folders. `[` / `]` move it to the previous/next listed
  folder, around the ends. `r` renames the folder under the selection
- `;` or a right click on a row (X11) opens its menu: copy the URL, star, pin, move
  out of the folder and close for a tab; rename, pin, move out, unwrap and delete
  for a folder. Deleting a folder asks once more
- the pointer moves the selection while the sidebar is focused, and does nothing to
  it otherwise
- a new tab opens below the selected folder or tab, first in a selected open
  folder
- sidebar rows use a height-bounded viewport when tabs/folders overflow the
  available space. The mouse wheel scrolls that viewport one row at a time with the
  same sticky-cursor behavior as `Ctrl+E` / `Ctrl+Y`; `Ctrl+D` / `Ctrl+U` and
  `Ctrl+F` / `Ctrl+B` provide half- and full-page scrolling
- tabs and folders can be pinned from their menu or through the IPC `tab-pin` /
  `folder-pin` commands. Pinned items are durable and lead their folder, with a
  separator after them; unpinning returns an item to the top of the regular entries
- sidebar `/` and `?` open forward/backward live search over all folder names and
  tab titles/URLs, including results inside closed folders. `Escape` restores the
  exact pre-search selection, `Enter` confirms the filter, `n` / `N` repeat it in
  the same/opposite direction, a second `Enter` opens the selected result, and
  sidebar `:noh` clears the filter and shows that result in its folder
- sidebar `f` creates a folder around the cursor's place; `F` moves the selected
  tab, folder, or visual range to an autocompleted folder path, nearby folders
  first, to `..` or to the top level (`/` or nothing); `Ctrl+Shift+E` moves the
  selection to the top of its section; `:folder-rename` renames the selected
  folder; `e` / `E` reorder the selected sibling; and `x` unwraps a folder while
  retaining its children. Press `v`/`V` to start or clear a contiguous visual
  selection
- `d`/`D` immediately closes a focused tab or a tab-only visual range; selections
  containing folders still require `dd`/`DD`, because deleting a folder closes all
  its tabs. The rows turn red between the two keys. Afterwards the cursor stays near
  the removed place
- `u` undoes the last close or delete as one step: the folders and every tab that
  was in them come back where they were. `Ctrl+R` in the sidebar closes them again
- `m` in the sidebar stars a tab. Tabs playing sound have a `◉`, and a closed folder
  shows one with the number of them. Marks sit at the right end of a row; `<` and
  `>` move them next to the name and in front of it
- in website-normal and regular Vim normal web modes, `i` / `a` enter insert
  mode
- in website-normal/normal web modes, `f` starts browser hints and `F`
  (`Shift-f`) opens hinted links in a new tab immediately after the active tab
- in website-normal/normal web modes, `Ctrl+l` starts browser
  right-click hints; selecting a label dispatches a context-menu/right-click on
  that element
- in website-normal/normal web modes, `Ctrl+h` starts browser hover hints;
  selecting a label dispatches a synthetic hover/mouse-move over that element
- in website-normal/normal web modes, `Ctrl+y` starts browser copy-text hints;
  selecting a label copies that visible text block to the clipboard
- in website-normal/normal web modes, `Ctrl+Space` starts browser
  scrollable hints; selecting a label focuses that scroll container and makes
  subsequent `j`/`k`/page-scroll commands target it
- in website-normal/normal web modes, `/` opens a forward in-page search prompt,
  `?` opens a backward in-page search prompt, and `n` / `N` repeat the last page
  search in the same/opposite direction; `:noh` clears the current page search
  highlights while keeping the last search term available for repeat
- in website-normal/normal web modes or with a tab selected in the focused
  sidebar, `r` reloads the active page, `R` reloads it while bypassing cache, `p`
  opens the clipboard in the current tab, and `P` opens the clipboard in a new tab
- from either website or sidebar focus, `Ctrl+1` through `Ctrl+9` focus that tab;
  `yy`, `yt`, and `ym` copy the active page URL, title, and Markdown link, while
  `Ctrl+Shift+Y` copies the active page DOM
- in website-normal/normal web modes, `d` closes the current tab and `D` closes
  it while focusing the previous tab; closed tabs are destroyed in the CEF
  backend, so media and page activity stop
- `u` / `:undo-close-tab` reopens the most recently closed tab at the index it
  was closed from, pushing later tabs right
- `src/shortcuts.c` owns page-specific shortcut overrides; on YouTube in
  website-normal/normal web modes, `Space` toggles playback; in insert mode,
  `h` / `l` seek -/+5s and `j` / `k` adjust volume -/+5% unless a page text
  field is focused, in which case the keys type into the field normally
- `Escape` from insert mode enters regular Vim normal mode when a page text
  control is focused; without a focused editable it returns directly to
  website-normal mode. A second `Escape` leaves regular normal mode.
- on desktop, following a native hint to a text field enters insert mode.
  Mouse, Tab, autofocus and page scripts leave the current mode alone.
  Press `i` to start typing in those cases.
- left qutebrowser-style tab sidebar
- bottom qutebrowser-style command line while command mode is active
- command-line editing is insert-only and `Escape` dismisses the command line in
  one step, restoring its previous focus area
- `:open` / `:open tab` autocomplete includes the last 1000 command-opened
  entries, shortest matching URLs first; long history entries are ellipsized in
  the popup while still completing to the full text. `:open tab` inserts the new
  tab immediately below the currently focused tab. `:open yt <query>`,
  `:open gh <query>`, and `:open ai <query>` search YouTube, GitHub, and
  ChatGPT respectively; the ChatGPT engine fills and submits the prompt on page
  load. Each engine keeps its own shared current-tab/new-tab query history. When
  an open/search history completion is selected with `Tab`, `Ctrl+x` deletes it
  from history; on macOS `Cmd+x` does too while no text is selected, so
  keyboards that remap Ctrl editing shortcuts onto Command keep working.
- `:tab-focus` is a first-class command; command autocomplete lists it and its
  argument autocomplete offers open tabs by number/title/URL
- `:shader [on|off]` toggles the patched native Blink page color shader; on
  every desktop platform, YouTube's decorative `#cinematics` ambient-mode
  canvas glow is hidden natively so it cannot leave an unshadered dark square
  around videos
- `:mspdf` downloads every page of the current MuseScore score and assembles a
  native PDF in `~/Desktop/musescore-sheets` (override with
  `MUSESCORE_DOWNLOAD_DIR`). The network transfer and SVG/PNG-to-PDF conversion
  are implemented in C/C++ with libcurl, librsvg, and Cairo on both desktops
- A separate, vimbrowser-independent Python alternative lives in
  [`Yeyito777/musescore-download-script`](https://github.com/Yeyito777/musescore-download-script)

Next work: broader qutebrowser command compatibility on top of this CEF/CDP
core.

## Design

The visual source of truth is `docs/design.md`. vimbrowser follows the
Exocortex TUI whale theme: terminal-esque, square corners, explicit dark chrome
backgrounds, and `#ffffff` for normal non-dimmed text.

## License

MIT. See `LICENSE`.

## macOS build

macOS uses the same repository-owned patched Chromium/CEF backend as Linux.
There is no stock-CEF feature fallback layer: native Blink hints, shadered page
colors, browser-command input, audible-tab state, command chrome, scrolling,
content blocking, network capture, and MuseScore export all use the same source
paths and backend API contract. The build targets Apple silicon and macOS 13.3
or newer.

The macOS browser window has no title bar or traffic-light buttons; its sidebar
and page content fill the window. Resizing and window-manager controls remain
available, and the system menu bar is unchanged.

Chromium 147 requires Xcode 26.0.1 and its separately installed Metal
Toolchain. Point `DEVELOPER_DIR` at that Xcode without changing the machine-wide
selection if desired:

```bash
export DEVELOPER_DIR=/path/to/Xcode-26.0.1.app/Contents/Developer
xcodebuild -runFirstLaunch
xcodebuild -downloadComponent MetalToolchain
```

```bash
SYNC_DEPS=1 make bootstrap-chromium
make build-chromium-cef
make mac-source-distrib
brew install librsvg
make mac-build
python3 scripts/test-engine-mac.py --bundle-only
make mac-install
vimbrowser https://example.com
```

The first Chromium checkout/build is large; later builds reuse
`backend/chromium/out/Release_GN_arm64`. `mac-source-distrib` packages that
patched backend for the small shell build. `mac-build` then produces a signed
app bundle in
`build-mac.noindex/Release/vimbrowser.app`. The `.noindex` build directory and
hidden helper staging directory keep Chromium's GPU/Renderer helper apps out of
Spotlight results. Once the installed browser and its helpers have exited,
`mac-install` verifies a copy of the signed app, moves the previous bundle
to a hidden rollback directory, installs the copy at
`~/Applications/vimbrowser.app` and registers it with LaunchServices.
The launcher, IPC client and screenshot helper go in `~/.local/bin`.
The installer never quits or launches the browser.
For hidden-window and upgrade checks on a staged app, see the
[macOS test guide](docs/engine.md#test-a-macos-build).

If the login keychain contains an Apple Development identity, `mac-build`
automatically uses it for a stable real bundle signature; otherwise it falls
back to an ad-hoc signature. Override with `MAC_CODESIGN_IDENTITY=...`.

Subprocesses run through the `vimbrowser Helper*.app` bundles in
`vimbrowser.app/Contents/Frameworks/`. All five bundles share one compiled
entry point with the Linux helper. The browser resolves the command-line
policy and CEF passes it to the child processes.
Window management and profiles live in the main app. MuseScore downloads load
`libvimbrowser-musescore.dylib` from the same directory.
