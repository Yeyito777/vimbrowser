# vimbrowser IPC

This is the canonical local automation and control interface for vimbrowser.

If a script, test, external agent, or future integration needs to observe or control the application shell, prefer extending this IPC protocol instead of adding ad-hoc diagnostics, scraping logs, driving DevTools/CDP for chrome state, or special-casing one-off command paths.

## Transport

- Protocol name: `vimbrowser-ipc`
- Current protocol version: `1`
- Transport: Unix-domain stream socket (`AF_UNIX`, `SOCK_STREAM`)
- Socket path:
  - with `--profile-dir DIR`: `DIR/ipc.sock`
  - without `--profile-dir`: an instance-local runtime path next to the temporary per-process state file
- Client override: set `VIMBROWSER_IPC=/path/to/ipc.sock`
- Client and browser profile shortcut: set `VIMBROWSER_PROFILE_DIR=DIR` to use
  `DIR` and connect to `DIR/ipc.sock`. An explicit browser `--profile-dir`
  takes precedence. Installed launchers and the macOS app default to their
  configured durable profile, and `scripts/vimbrowser-ipc` auto-detects that
  socket when it exists.
- Socket permissions: `0600`

The socket is local-user app IPC. It is not a remote network API and should stay unavailable to other users by default.

## Framing

Each connection carries exactly one command and one response.

1. The client connects to the socket.
2. The client writes one command line, terminated by `\n` or EOF.
3. The browser runs the command on the CEF UI thread. Commands that need native asynchronous CEF/renderer callbacks hold the connection until the callback replies or the IPC server times out.
4. The browser writes one response, terminated by `\n`, then closes the connection.

The server admits up to 16 normal connections and reserves four more for
health probes. The first line on each connection is the command. The limit
is 1 MiB before the LF terminator. The server rejects an overlong command
without executing its prefix. It closes incomplete requests after two seconds.

The UI runs one command at a time, in the order the server receives complete
lines. If two actions depend on each other, wait for the first response
before sending the next command. The server can read new commands and deliver
health probes while it waits for the UI or for a client to read its reply.

Commands use UTF-8 with whitespace between fields. For `js`, `frame-js` and
`js-file`, the script or path starts at the first non-whitespace character
after the IDs and runs to the end of the line. Spaces and tabs inside it
are preserved. Commands that accept a URL or search query join the remaining
words with single spaces.

Opaque JavaScript is transported by automation clients through `js-base64` and
`frame-js-base64`. Their final argument is standard base64 over the exact UTF-8
source, including leading whitespace and newlines.
Both versions of `vimbrowser-ipc` select these forms automatically when a
`js` or `frame-js` argument spans multiple lines. Other commands must fit
on one line. The 1 MiB limit applies after encoding.

Responses are either:

- JSON objects for structured state-changing/status/debug commands.
- Plain text for scalar values, HTML/text/body dumps, and errors.

Errors start with `ERR `.

## Reference client

Use the installed `vimbrowser-ipc` command or the source-tree `scripts/vimbrowser-ipc` fallback as the canonical CLI wrapper:

```bash
scripts/vimbrowser-ipc status
scripts/vimbrowser-ipc tabs
scripts/vimbrowser-ipc sidebar
scripts/vimbrowser-ipc tab-focus 3
scripts/vimbrowser-ipc sidebar-select tab 3
VIMBROWSER_PROFILE_DIR=/tmp/my-vimbrowser-profile scripts/vimbrowser-ipc tabs
VIMBROWSER_IPC=/tmp/test/ipc.sock scripts/vimbrowser-ipc status
```

The client is intentionally thin. Protocol semantics belong in the browser command dispatcher, not in the wrapper. The built native client is preferred for low-latency automation; the source Perl script remains a portable fallback/reference path.

## Tab IDs versus indexes

`tabid` and tab index are deliberately different:

- `tabid` is a stable monotonically increasing integer assigned when a tab is created.
- For tabs restored from a persistent profile state, `tabid` survives browser
  restarts and remains attached to the same saved tab even after reordering.
- The persistent profile allocator is saved too, so IDs belonging to closed or
  transient tabs are not reused after a restart.
- Legacy state files without saved IDs are migrated automatically on their next
  save; each restored tab receives a fresh unique ID once.
- `tabid` does not change when tabs are reordered.
- `index` is the current zero-based position in the tab vector and can change.
- `tab` is the one-based UI-friendly position.

Named isolated request-context tabs are restored with their exact context names,
IDs, folders/order and pinned flags in the context-aware state format. Older
binaries omitted those tabs; they must not be used for full-session recovery.
An instance-local state path provides persistence only while that state
file remains available; use `--profile-dir` for durable automation identity.

Use ID-based commands for automation. Keep `tab <1-based-index>` only for legacy index-style scripts.

## Commands

### Metadata

#### `version` / `protocol`

Returns protocol metadata:

```json
{"protocol":"vimbrowser-ipc","version":1,"features":["pointer-scheduled-moves"]}
```

`features` lists additive behaviours a client may probe; older builds omit it.
`pointer-scheduled-moves`: `pointer-gesture` sends each `move` after its
`delay_ms` without waiting for the previous move to be acknowledged (see
below), so interpolated drags take their planned time even when frames are slow.

#### `help`

Returns a human-readable list of available commands.

#### `commands`

Returns machine-readable command metadata as JSON:

```json
{"commands":[{"name":"tabs","usage":"tabs","description":"list all tabs with stable tab ids"}]}
```

### Status and tabs

#### `status` / `json`

Returns canonical app/tab state as JSON. Fields include:

```json
{
  "ipc_protocol": "vimbrowser-ipc",
  "ipc_version": 1,
  "active_tabid": 1,
  "visible_tabid": 1,
  "rejected_background_focus_requests": 0,
  "active_index": 0,
  "active_tab": 1,
  "tabs": 1,
  "url": "https://example.com/",
  "title": "Example Domain",
  "context": null,
  "audible": false,
  "crashed": false,
  "showfps": false,
  "shader": true,
  "fps_has_sample": true,
  "fps": 165,
  "refresh_rate": 164.99
}
```

#### `tabs`

Returns all tabs as JSON:

```json
{
  "ipc_protocol": "vimbrowser-ipc",
  "ipc_version": 1,
  "active_tabid": 3,
  "visible_tabid": 3,
  "rejected_background_focus_requests": 2,
  "active_index": 1,
  "active_tab": 2,
  "tabs": [
    {
      "id": 2,
      "index": 0,
      "tab": 1,
      "active": false,
      "audible": false,
      "context": null,
      "url": "https://example.com/",
      "title": "Example Domain",
      "loading": false,
      "crashed": false,
      "can_go_back": true,
      "can_go_forward": false,
      "fps_has_sample": true,
      "fps": 165,
      "refresh_rate": 164.99
    }
  ]
}
```

Notes:

- `index` is zero-based.
- `tab` is one-based.
- `active_tabid` is the stable runtime tab ID.
- `visible_tabid` is the BrowserView currently mapped in the content pane. It
  converges on `active_tabid` after explicit tab activation and does not change
  for background automation.
- `rejected_background_focus_requests` is a monotonic diagnostic count of CEF
  focus requests rejected because their browser was inactive, hidden, or not
  the shell's current focus area.
- `audible` mirrors Chromium's current per-tab audible state and drives the
  sidebar audio indicator.
- `crashed` is true once the renderer of a tab's page has died, until a new page
  or an error page takes its place. `reload` brings the page back. The same
  field in `status` describes the active tab. A dead cross-site frame does not
  set it.
- `context` is `null` for the default profile or the named isolated request
  context for that tab. The same field in `status` describes the active tab.
- `folder_id` is the tab's durable sidebar folder (`0` is the root).
- `sidebar_sort_order` is its durable order among sidebar siblings, and `pinned`
  reports whether it belongs to that folder's leading pinned section.
- `starred` reports the star a tab was given in the sidebar.
- `current_folder_id`, `sidebar_selected_type`, and `sidebar_selected_id`
  expose the folder that takes the next new tab and the keyboard selection
  independently of the active tab.
- `fps` is `null` when no native compositor sample is available.

### Sidebar folders

Folders are durable, nested, and use stable profile-persistent numeric IDs.
Folder ID `0` denotes the sidebar root and is never returned as a folder object.

#### `folders`

Returns the current folder view and every folder with `id`, `parent_id`,
`sort_order`, `pinned`, `name`, and its slash-separated `path`.

#### `folder-create <parent-folderid|0> <name>`

Creates a folder under the supplied parent. Names may contain spaces but not
`/`; sibling names are case-insensitively unique.

#### `folder-rename <folderid> <name>`

Renames a folder while preserving its ID, children, placement, and tab backends.

#### `folder-delete <folderid> <recursive|unwrap>`

`recursive` destroys every tab backend in the complete descendant tree and then
removes the folders. `unwrap` removes only the folder shell and moves its direct
tabs/subfolders to the parent in their existing order.

#### `folder-move <folderid> <parent-folderid|0>`

Moves a complete folder subtree under another folder or the root. Cycles are
rejected, and contained tab backends are neither reloaded nor recreated.

#### `folder-pin <folderid> [on|off]`

Pins or unpins a folder among its siblings. Omitting `on|off` toggles the current
state. Pinned folders and tabs share one ordered `Pinned` section, and the state
survives profile restarts.

#### `tab-folder <tabid> <folderid|0>`

Moves a tab to a folder without changing its stable runtime tab ID or reloading
its browser backend.

#### `sidebar`

Returns canonical sidebar UI state, including visibility, focus, current folder,
selected item, active search/filter state, and every currently displayed row.
Folder and tab entry rows include stable item IDs and pinned state; tab rows
also include their zero-based tab index and `starred`. `folder_view` is `tree` or
`navigate`. Entry rows carry their `parent_id` and `depth` (always `0` in the
navigate view and in search results), and folder rows whether they are `expanded`.

#### `sidebar-folder <folderid|0>`

Shows a folder in the sidebar without activating or reloading a tab. The tree view
opens it and the folders around it and puts the cursor on it; `0` puts the cursor on
an entry of the root. The navigate view lists its contents. Any active sidebar search
filter is cleared so the requested folder is shown directly.

#### `sidebar-visibility <on|off|toggle>`

Shows, hides, or toggles the sidebar. Hiding a focused sidebar returns focus to
the web view. Showing it does not implicitly steal web focus.

#### `sidebar-focus [sidebar|web]`

Moves keyboard focus to the sidebar or web view. With no argument it focuses the
sidebar and makes it visible. An active command/search prompt is canceled first.

#### `sidebar-select <tab|folder|parent> [id]`

Moves only the sidebar cursor, without activating a tab or entering a folder.
Selecting a tab or folder opens the folders around it, so nested items can be
selected directly by stable ID. `parent` selects the folder around the cursor, or
`..` in the navigate view. Forms are:

```text
sidebar-select tab <tabid>
sidebar-select folder <folderid>
sidebar-select parent
```

#### `sidebar-activate`

Performs the sidebar `Enter` action on the current selection: activates a tab,
opens or closes a folder, or in the navigate view enters a folder or follows `..` to
the parent. Returns updated `sidebar` JSON.

#### `sidebar-search ...`

Controls the same global, case-insensitive folder/tab filter as the sidebar `/`
and `?` bindings without synthesizing keyboard input:

```text
sidebar-search forward <query>
sidebar-search backward <query>
sidebar-search next [same|opposite|forward|backward]
sidebar-search clear
```

Starting a search selects the nearest wrapped match in the requested direction.
`next` repeats the retained query, and `clear` reveals the selected result in its
containing folder just like sidebar `:noh`.

### Tab control

#### `tab-pin <tabid> [on|off]`

Pins or unpins a tab in its current sidebar folder without changing its stable
ID or reloading its browser backend. Omitting `on|off` toggles the current state.
A newly pinned tab is placed at the bottom of the combined pinned tab/folder
section; an unpinned tab is placed at the top of the regular section. The state
survives profile restarts and is exposed as `pinned` by `tabs`.

#### `tab-focus <tabid>`

Focuses a tab by stable ID. Returns `status` JSON.

#### `tab-delete <tabid>`

Deletes a tab by stable ID, using the same backend-destroying close path as the vim `d`/`D` bindings. Returns `status` JSON.

#### `tab-order <tabid> <zero-based-index>`

Moves a tab to a target zero-based index. The target is clamped into the valid range. The tab's ID is preserved and the active tab identity is preserved across the reorder. Returns `tabs` JSON.

#### `open-tab <url-or-query-or-local-path>`

Resolves the text with the same native URL/search/local-file path used by `:open`,
records open history, opens a background tab, and returns `tabs` JSON.
`open-focus-tab` is the explicit foreground variant and returns `status` JSON.
Desktop URL events use that explicit variant; automation defaults do not.

#### `open-background-tab <url-or-query-or-local-path>`

Resolves and records the target like `open-tab`, but creates the tab without
changing the active or visible tab. Returns `tabs` JSON. Native CEF focus
requests from the background browser are rejected by the shell.

#### Explicit folder targeting

The following additive commands create a tab **directly** in an existing
sidebar folder, in a single UI-thread operation:

```text
open-tab-in-folder <folderid|0> <url-or-query-or-local-path>
open-background-tab-in-folder <folderid|0> <url-or-query-or-local-path>
open-focus-tab-in-folder <folderid|0> <url-or-query-or-local-path>
open-context-tab-in-folder <folderid|0> <context-name> <url-or-query-or-local-path>
open-background-context-tab-in-folder <folderid|0> <context-name> <url-or-query-or-local-path>
open-focus-context-tab-in-folder <folderid|0> <context-name> <url-or-query-or-local-path>
```

Use a stable folder ID from `folders`; `0` explicitly means root. Folder IDs
must be unsigned decimal integers. A missing/deleted/invalid folder or invalid
context returns `ERR` without creating a tab or changing open history. Folder
validation precedes request-context creation. The folder is assigned before the
tab backend is created or state is saved; this is not an open-then-move wrapper.

Default/background variants return `tabs` JSON and preserve the active/visible
tab and sidebar folder, focus, selection and scroll. Only the explicit
`open-focus-*` variants select/reveal the new tab and return `status` JSON.
Context storage isolation is independent of folder placement. IDs, folder,
context and normal sidebar ordering persist in the usual tab state.

Legacy open commands use `current_folder_id` while the sidebar is visible;
otherwise they inherit the active tab's folder (or root).
Separate command names prevent older browsers from interpreting an unsupported
folder option as search text. Discover support through `commands`; do not
silently fall back to opening elsewhere.

```bash
scripts/vimbrowser-ipc open-background-tab-in-folder 42 https://example.com
vimbrowser-cli open --folder 42 https://example.com
vimbrowser-cli open-context --folder 0 work https://example.com
```

Isolated macOS regression (never uses the real browser profile):

```bash
python3 tests/folder_open_e2e.py \
  --binary build-mac.noindex/Release/vimbrowser.app/Contents/MacOS/vimbrowser \
  --cli /path/to/vimbrowser-cli/bin/vimbrowser-cli \
  --foreground-monitor build-mac.noindex/foreground-monitor
```

#### `tab-activity <tabid> <milliseconds>`

Grant the requested tab up to 300,000 ms of activity, or pass zero to release
it. The command replies with `OK`. Page operations such as JavaScript, HTML
and screenshots renew the normal 60-second lease. A background tab with a
lease can run animation frames and report focus without selecting its tab or
moving native keyboard focus. A lease follows the tab through navigation and
ends on release, expiry or close. It is not persisted across restarts.

Use `tabs` to read `activity_remaining_ms` without renewing the lease. When
measuring hidden-page behavior, release the lease after a page operation and
observe the page passively. Polling with `js` would keep it awake.

#### `open-context-tab <context-name> <url-or-query-or-local-path>`

Opens a new background tab in a named persistent `CefRequestContext`. A name must be
1-48 characters, start with a lowercase ASCII letter or digit, and contain only
lowercase ASCII letters, digits, `-`, and `_`. Each name maps to
`<CEF-root-cache>/contexts-<context-name>`; cookies (including session cookies),
local storage, IndexedDB, cache storage, and other CEF profile data therefore
persist across process restarts. The `contexts-` prefix keeps these profiles
visibly grouped while satisfying Chrome-runtime CEF's requirement that profile
cache paths be immediate children of the configured root cache. Different names
do not share request-context storage with each other or with the default profile.
Reusing a name shares the same context and storage.

Named-context tabs persist both storage and exact shell identity. Each uses a
single `context_tab=` state record containing context, ID, folder, sort order,
pinned flag and escaped URL. Legacy binaries ignore these records instead of
restoring isolated URLs in the default context. Tabs created from isolated tabs
(new-tab link actions, clones, targeted links and popups) keep their context.
The URL-only undo-close stack still excludes named tabs; that separate behavior
is unchanged. For recovery from a pre-restart `tabs` snapshot see
[session-recovery.md](session-recovery.md).
`open-focus-context-tab` is the explicit foreground variant.

#### `open-background-context-tab <context-name> <url-or-query-or-local-path>`

Creates the same persistent isolated request context without changing the
active or visible tab. Returns `tabs` JSON.

Example:

```sh
scripts/vimbrowser-ipc open-context-tab work https://example.com/
scripts/vimbrowser-ipc open-context-tab personal https://example.com/
```

#### `open <tabid> <url-or-query-or-local-path>`

Resolves the text with the native URL/search/local-file path, records open history, and loads it into an existing tab. The target tab is not implicitly activated. Returns `tabs` JSON.

#### `tab <1-based-index>`

Legacy focus by current one-based index. Returns `status` JSON.

#### `tab-close [tabid]`

With no argument, closes the active tab. With a `tabid`, closes that stable-ID tab. In both forms the backend browser instance is destroyed. Returns `status` JSON.

### Navigation, zoom, and scrolling

#### `reload [tabid]`

Reloads the active tab or the specified tab. Returns `tabs` JSON.

#### `reload-ignore-cache [tabid]`

Hard-reloads the active tab or specified tab. Returns `tabs` JSON.

#### `back [tabid]` / `forward [tabid]`

Runs native back/forward navigation when possible. Returns `tabs` JSON.

#### `stop [tabid]`

Stops loading the active tab or specified tab. Returns `tabs` JSON.

#### `zoom [tabid] <in|out|reset|level>`

Runs native CEF zoom on the active tab or specified tab. `level` is CEF's numeric zoom level, not a percentage. Returns `tabs` JSON.

#### `scroll <dy> [count]`

Scrolls the active page by `dy` pixels, repeated `count` times. Returns `status` JSON. `count` is clamped by the browser for safety.

#### `scroll-tab <tabid> <dy> [count]`

Scrolls a specific tab by stable ID. Returns `tabs` JSON.

#### `key <[ctrl+][shift+][alt+][cmd+]key>`

Sends a synthetic key through vimbrowser's normal key handling path for the
active browser surface. This is intended for portable regression
tests and local automation. Examples: `key j`, `key shift+f`, `key ctrl+l`,
`key ctrl+shift+i`, `key escape`, and `key space`. Returns `status` JSON.

A camera, microphone or screen prompt takes `key y`, `key n` and `key escape` at
once, but shows only while the requesting tab is active and neither the command
line nor DevTools has focus.

With a physical keyboard or mouse, pause for half a second after the prompt
appears or the window regains focus. Each key press or button click restarts
that interval. Held keys cannot answer the prompt. Escape still dismisses it
immediately. If the origin is too long to fit, the prompt keeps the end of
the host name and the port visible. Closing the tab or removing the requesting
frame withdraws the prompt.

An answer with `y` or `n`, like one given with the keyboard or mouse, is
remembered. `escape` refuses once. A remembered answer:

- belongs to the origin (scheme, host and port) of the frame that asked. Its
  subdomains and other ports ask for themselves.
- covers microphone, camera, screen audio and screen video separately. A request
  for two of them is only answered from memory when both have the same answer.
- applies in every tab. Isolated contexts share it, and answers given in them are
  saved with the rest.
- applies wherever that origin is embedded, as long as the embedding page
  delegates the device to the frame (`allow="microphone"`). The prompt names the
  frame's origin, not the page around it.
- for screens, allows later captures of the whole screen without asking.
- does not expire. It stays in the profile's `state` file as a
  `media_permission_grant` or `media_permission_deny` line. No command forgets
  it; remove the line while the browser is closed.

### Existing scalar/toggle commands

#### `fps`

Returns the rounded frame submission rate for the active window's compositor.
Tabs on the same compositor share its most recent complete sample, collected
over at least one second. Before the first sample, this returns `--`. A frame
counts once when submitted, including during smooth scrolling.

#### `refresh`

Returns the active browser compositor refresh rate as a decimal number.

#### `url`

Returns the active tab's URL as plain text.

#### `showfps [on|off]`

Toggles or sets the visible FPS overlay and returns `status` JSON.

#### `shader [on|off]`

Toggles or sets the native Blink/native-theme page color shader and returns `status` JSON.

### Native debugging commands

These commands are implemented in the app/backend through CEF frame, renderer-process, cookie-manager, resource-handler, response-filter, URLRequest, and DevTools protocol APIs owned by the embedded browser. They are not wrappers around external tooling.

#### `html <tabid>`

Returns Blink's serialization of the current document in the tab's main frame.

#### `text <tabid>`

Returns Blink's plain text for the current document in the tab's main frame.

#### `screenshot <tabid>`

Captures the tab viewport as a PNG without changing the focused tab. The
browser requests a fresh frame from the tab's compositor surface and encodes
the image on a worker thread. This works for background tabs without attaching
a debugger. If navigation replaces the document before the image arrives, the
request fails. The raw IPC response contains a base64 PNG.

```json
{"tabid":1,"url":"https://example.com/","mime_type":"image/png","encoding":"base64","data":"..."}
```

The native client ships with `vimbrowser-ipc-screenshot` beside it. Keep
the two files together when moving a build. Both the native client and the
source script decode to PNG by default. Pass `--json` for the wire response
or `-o` for a file and a metadata record.

```sh
scripts/vimbrowser-ipc screenshot 1 > tab.png
scripts/vimbrowser-ipc screenshot 1 -o tab.png
scripts/vimbrowser-ipc screenshot 1 --json
```

#### `js <tabid> <javascript>`

Evaluates JavaScript in the main world of the tab's renderer. HTML, text and
JavaScript use the same frame endpoint. The renderer checks the document
identity and deadline before starting work. A navigation can invalidate a
request while it is in flight. Successful evaluation returns JSON like this
example.

```json
{"ok":true,"type":"string","result":"Example Domain"}
```

Exceptions return `{"ok":false,...}`. Promise values are reported synchronously as promises; they are not awaited yet.

#### `js-file <tabid> <path>`

Reads JavaScript from a local regular file in the browser process and evaluates
it with the same renderer bridge as `js`. File I/O runs on CEF's blocking-file
thread instead of the UI thread. The file is limited to 1 MiB; terminals,
devices, FIFOs, and other non-regular paths (including `/dev/stdin`) are rejected
so a malformed automation command cannot hang the browser.

#### Exact frame inspection

`frame-tree <tabid>` returns the current primary frame tree with opaque CEF
frame identifiers, parentage, URL/name, depth, focus, and whether each child is
an out-of-process iframe. It does not activate or focus anything.

`frame-html <tabid> <frameid>`, `frame-text <tabid> <frameid>`, and
`frame-js <tabid> <frameid> <javascript>` are exact-frame counterparts of the
main-document commands. The browser resolves the identifier against that tab;
stale or cross-tab identifiers are rejected. This gives agent tooling explicit
OOPIF addressability rather than pretending every tab has only one document.

`inspect-controls <tabid> <base64-v1-json-query>` performs read-only native
inspection of click candidates in one exact frame. The query contains the frame
ID plus optional exact computed role/name and bounded surrounding-text filters.
It returns every match up to a strict limit with role/name/tag/type/id/text and
context metadata, but never form values, DOM node IDs, renderer process IDs, or
coordinates. Each match receives a random `eh1_...` handle valid for 15 seconds.
Inspection never chooses or activates the first match; clients should reject
zero or multiple results when they require one target.

Handles are browser-owned one-shot capabilities bound to the exact browser,
`GlobalRenderFrameHostToken`, `DocumentToken`, and renderer-private DOM node ID.
An identical replacement element cannot inherit a handle. Activation consumes
the capability before validation and rejects expiration, replay, frame/document
navigation, node removal/replacement, disabling, visibility changes, local hit
changes, and OOPIF compositor-target mismatches. The internal activation point
is selected by Blink and never crosses the public IPC boundary.

#### `activate-control <tabid> <exact-node-handle>`

Consumes one `eh1_...` handle returned by `inspect-controls` and performs one
privileged native click. This is the general control-activation path for actions
that require Chromium transient user activation, such as an OAuth button whose
handler calls `window.open()`. It does not accept selectors, indexes, coordinates,
or arbitrary JavaScript.

Before granting activation, Chromium repeats all capability checks and verifies
the exact node is still connected, enabled, strictly visible, and the native hit
target in both its local frame and the browser compositor. Only then does Blink
grant `kInteraction` user activation immediately around the click dispatch. The
handle is consumed before validation, so failures and successful actions are both
one-shot. Ordinary `element.click()`, synthetic key events, and unrelated page
script remain untrusted and subject to Chromium's popup blocker.

```sh
vimbrowser-cli frame-tree @active --pretty
vimbrowser-cli inspect-controls @active --frame FRAME_ID \
  --role button --name-exact 'Log in with Google' --require-one --pretty
vimbrowser-cli activate-control @active eh1_HANDLE_FROM_INSPECTION
```

#### Region-bound pointer and key input

`input-region`, `pointer-gesture` and `key-input` relay trusted mouse clicks,
drags and keys at chosen points, for controls whose meaning depends on *where*
they are pressed (canvas "click on the object" challenges, image grids,
sliders). They are implemented entirely in the shell on the tab's own DevTools
session (`DOM.getNodeForLocation`, `DOM.getBoxModel`, `Page.getFrameTree`,
`Input.dispatchMouseEvent`, `Input.dispatchKeyEvent`), so they work with the
cached CEF distribution and need no libcef rebuild. All payloads are compact
v1 JSON in standard base64; coordinates are CSS px of the tab's main viewport.

`input-region <tabid> {"version":1,"frame_id":"FRAME","x":X,"y":Y}` mints a
`ph1_...` handle: one-shot, 15 s, bound to that tab. The browser hit-tests the
point through DevTools (not page script), requires the hit to belong to the
named frame (same-target frames are matched by URL along the whole parent
chain; identical siblings are refused as `ambiguous_frame`), and records the
element's border box, the frame's visible box (the owner `<iframe>` content
boxes intersected with the viewport), and each frame's document (`loaderId`).
DevTools sees through same-process frames but stops at an out-of-process
iframe: when the point lies in one, the handle binds to that iframe element as
a whole (`"bound":"cross-process-frame"`; a frame nested inside it is reported
as `inside_cross_process_frame`).

```json
{"ok":true,"tabid":3,"handle":"ph1_...","ttl_ms":15000,
 "target":{"tag":"CANVAS","bound":"element"},
 "frame":{"id":"FRAME","depth":0,"verified_depth":0,"inside_cross_process_frame":false},
 "regions":{"element":{"x":20,"y":61,"w":300,"h":200},"frame":{"x":0,"y":0,"w":1726,"h":1022}}}
```

The CLI keeps clicks within the element. A drag can move within the frame
after the press. Use `--element-bound` to keep the whole drag on one element.

`pointer-gesture <tabid> {"version":1,"handle":"ph1_...","bound":"element"|"frame","steps":[...]}`
consumes the handle and sends one left-button gesture. Steps are
`{"type":"move|down|up","x":X,"y":Y,"delay_ms":0..5000}` with the shape
`move* [down move* up]`, at most 256 steps and 15 s of delays. Shape errors are
reported before the handle is spent. Before dispatch the binding is re-proven:
the named frame still exists with the same URL, every same-target frame on the
chain still has the same document, and the bound element has not moved
(`target_moved` after scrolling or layout changes). Before **every** step:

- the point must lie in the element region (`bound: element`, and always for
  the press and anything before it) or in the frame region (later steps of a
  `bound: frame` drag), otherwise `outside_region`;
- a fresh DevTools hit test at the point must return the same element (or,
  for a frame-bound step, a node of that frame which is not a child frame's
  `<iframe>`), otherwise `target_obscured`, e.g. when the page covers it.

Events go through `Input.dispatchMouseEvent`, which Blink receives as ordinary
trusted input (`isTrusted`, pointer events, `buttons`, user activation on
press). For a cross-process iframe they are sent to that iframe's own DevTools
target (a flattened `Target.setAutoAttach` session for the duration of the
gesture, detached afterwards). The tab is not activated and native focus does
not move. Blink acknowledges a mouse move only once a frame is rendered, and a
window that is off-screen (for example on a hidden dwm workspace, which X11
Present then paces with a 1 Hz fake vblank) can render once a second. So moves
are sent on their own schedule and may be in flight together, letting the
renderer coalesce them as it does for a real mouse; presses and releases still
wait for their acknowledgement, and the reply waits for every move. A refused
step stops the gesture without retry; if the button is
down it is released at the last validated point. Replies report
`dispatched_steps`, `button_released` and the `route` used.

`key-input <tabid> {"version":1,"handle":"ph1_...","text":"W7KQ"}` (up to 256
printable characters, one keystroke each, 35 ms apart) or `{"key":"Enter"}`
(`Enter`, `Tab`, `Backspace`, `Delete`, `Escape`, `Space`, `Arrow*`, `Home`,
`End`) sends trusted `Input.dispatchKeyEvent` events. Mint the handle on the
field: its frame must be the tab's focused frame before every key
(`frame_not_focused`; press the field with `pointer-gesture` first) and the
field must still be what is under the minted point. Keys carry no native key
code, so Chromium marks them `skip_if_unhandled`: they reach only the page,
never browser shortcuts or vimbrowser's own bindings.

Compared with `activate-control` (whose handles live inside the customized
libcef), the binding here is weaker in two ways: it is re-checked with
DevTools' document-level hit test rather than the compositor input router plus
Blink's exact-node check, and inside an out-of-process iframe it covers the
whole iframe rather than one element. Known limit: in a tab that is not
currently displayed, each mouse event can take about a second to be
acknowledged, so background drags run at roughly one move per second.
`VIMBROWSER_INPUT_TRACE=1` logs each DevTools call's duration to stderr.

```sh
vimbrowser-cli input-region @active --frame FRAME_ID --at 412,318
vimbrowser-cli pointer @active ph1_HANDLE click --at 412,318 --hold 80
vimbrowser-cli pointer @active ph1_HANDLE drag --from 412,318 --to 590,318 --via 500,322 --frame-bound
printf 'W7KQ' | vimbrowser-cli key-input @active ph1_FIELD_HANDLE
```

End-to-end coverage (own profile, cross-origin OOPIF, scrolling, zoom, drag,
keys, refusals, expiry, background tab) runs only on a nested X11 display:

```sh
dwm start vimbrowser-pointer-test
dwm -e vimbrowser-pointer-test exec -- env VIMBROWSER_E2E_NESTED_X11=1 \
  python3 tests/pointer_input_e2e.py \
  --binary "$PWD/build-pointer-devtools/Release/vimbrowser" \
  --cli /home/yeyito/Workspace/exocortex/external-tools/vimbrowser-cli/bin/vimbrowser-cli
dwm stop vimbrowser-pointer-test
```

Ordinary web popups retain their real Chromium browsing context—including
`window.opener`, the `WindowProxy` returned by `window.open()`, `postMessage()`,
named-window reuse, POST targets, and `window.close()`—but vimbrowser embeds that
BrowserView as a tab adjacent to its opener. CEF is not allowed to fall back to an
unmanaged top-level web window if tab capture fails; the popup is closed instead.
Document Picture-in-Picture remains the sole native floating browsing surface.

#### `upload-file <tabid> <base64-v1-json-payload>`

Securely assigns explicit local files to one `<input type=file>` or atomically
native-activates one custom Browse control and supplies the chooser it opens.
The payload is compact JSON encoded with standard base64 so CSS selectors and
paths are not corrupted by the protocol's whitespace framing:

```json
{
  "version": 1,
  "target": {"kind": "css", "value": "#attachment"},
  "paths": ["/home/me/report.pdf"]
}
```

`target.kind` is either:

- `css`: `value` is a CSS selector which must match exactly one element
- `index`: `value` is the explicit zero-based index among
  `input[type="file"]` elements in the main document
- `activate`: `value` is a CSS selector which must match exactly one visible
  element in the main document. Chromium resolves it in Blink, registers the
  pending upload first, native-activates the element with trusted mouse input,
  and supplies the open-file chooser produced by that activation. The IPC reply
  is held until the chooser is consumed or the short activation deadline
  expires; no platform file-picker window is shown.
- `handle`: `value` is a short-lived exact-node capability returned by
  `inspect-controls`. This is the preferred path for controls inside
  cross-origin/OOPIF documents. Chromium revalidates the stored frame,
  document, node, local hit target, and compositor hit target before dispatch.
  A handle is one-shot even if activation fails.
- `chooser`: arms the next browser-native open-file chooser request from the
  specified tab for 60 seconds; this target has no `value`

CSS targets with zero or multiple matches fail; there is no fallback to another
input. An index is only appropriate when the caller controls or otherwise knows
the page's input ordering. In either mode, the resolved node is described again
and rejected unless it is actually an `<input type=file>`.

The browser decodes the payload, requires 1–32 absolute paths, canonicalizes each
path on its blocking-file thread, opens it nonblocking, and verifies it is a
readable regular file. It rejects multiple paths when the input lacks
`multiple`, and checks `accept` extension/MIME constraints when the MIME type can
be inferred from a filename extension. It then assigns the canonical paths using
CEF's trusted browser-process DevTools connection and
`DOM.setFileInputFiles`. Local file contents are never read by injected page
JavaScript or included in IPC responses.

Successful and command-specific error responses are structured JSON. Responses
report file counts and input constraints but never include local paths, names, or
file contents:

```json
{"ok":true,"tabid":3,"file_count":1,"target":{"kind":"css","match_count":1},"input":{"multiple":false,"accept":"application/pdf"}}
```

Clients should normally use `vimbrowser-cli upload-file`, which performs an
additional path check and creates the versioned payload. Dynamic-site callers
should wait for the intended input to exist and use a site-specific unique CSS
selector rather than retrying with broader selectors.

For a custom Browse button that creates an ephemeral input or calls the File
System Access API from its click handler, use atomic native activation:

```sh
vimbrowser-cli upload-file @active \
  'activate:#browse-resume' /absolute/path/resume.pdf
```

For a cross-origin picker, inspect rather than guessing:

```sh
vimbrowser-cli frame-tree @active --pretty
vimbrowser-cli inspect-controls @active --frame FRAME_ID \
  --role button --name-exact Browse \
  --context-contains 'Upload files' --require-one --pretty
vimbrowser-cli upload-file @active \
  'handle:eh1_HANDLE_FROM_INSPECTION' /absolute/path/resume.pdf
```

The handle upload arms the chooser before activating the exact stored node and
uses the same causal nonce as main-document atomic activation. An unrelated
chooser cannot consume the files. Same-process child-frame activation fails
closed when Chromium cannot independently prove the ancestor compositor target;
OOPIFs use Chromium's input-event router for that proof.

This is a single IPC transaction. The customized Chromium backend resolves one
visible selector match in the current main document, verifies that the native
hit test reaches that element or one of its flat-tree descendants, and activates
that verified point through Blink's native mouse event path. This establishes the
transient user activation required by file pickers without using page JavaScript.
Covered, pointer-inert, transparent, and stale-document targets are rejected
before dispatch.

The browser generates an unguessable nonce for the operation and scopes it to the
synchronous native activation. Blink copies that nonce into either a regular
`<input type=file>` request or File System Access picker metadata, carries it
through Chromium's chooser pipeline, and exposes it to CEF only during the
corresponding `OnFileDialog` callback. Vimbrowser supplies paths only when the
nonce and stable browser instance match; an unrelated same-tab chooser cannot
consume the arm, and additional chooser requests from the activation are
canceled instead of opening native UI. The chooser is intercepted before native
UI is created and completed with `CefFileDialogCallback::Continue` after path
revalidation.

Zero or multiple selector matches, invisible or obscured targets, navigation,
wrong dialog modes, constraint failures, deadline expiry, and controls that do
not open a chooser all return structured errors. There is deliberately no
fallback from a failed direct-input assignment to element activation because
activation can have arbitrary page side effects.

For upload controls that do not expose a persistent file input, use the explicit
manual chooser target when a human should choose the control:

```sh
vimbrowser-cli upload-file @active chooser /absolute/path/resume.pdf
# Within 60 seconds, the user clicks the intended "Browse" button in that tab.
vimbrowser-cli upload-file-status @active --pretty
```

The arm is one-shot and tied to the stable tab ID and browser instance. Only one
chooser upload can be armed in a window at once. It is canceled by main-frame
navigation, tab closure, explicit `upload-file-cancel`, or expiration. It accepts
only open/open-multiple requests—folder and save dialogs are never supplied with
the armed paths. At chooser time the browser checks the actual CEF dialog mode,
`accept` filters, and single/multiple constraint, then repeats regular-file path
validation on the blocking-file thread before calling
`CefFileDialogCallback::Continue`. A mismatch cancels that chooser rather than
falling through to a different target.

This path is implemented by `CefDialogHandler::OnFileDialog`, so it covers both
ephemeral inputs created only during a trusted click and Chromium File System
Access pickers such as `showOpenFilePicker`. It does not synthesize the click:
arming paths and choosing the intended page control remain separate explicit
actions. Status responses expose only state/count/mode and structured error
codes, never paths or file contents.

#### `upload-file-status <tabid>`

Returns `none`, `armed`, `validating`, `consumed`, `failed`, `expired`, or
`canceled` state for the chooser target, plus the non-sensitive file count,
remaining arm lifetime, and observed dialog mode.

#### `upload-file-cancel <tabid>`

Explicitly cancels an `armed` or `validating` chooser upload. Any chooser
callback already being validated is canceled instead of receiving files.

Focused end-to-end coverage uses a controlled local form and its own temporary
profile. It must only be launched on a nested X11 display:

```sh
xenv start vimbrowser-upload-test
xenv exec -e vimbrowser-upload-test env VIMBROWSER_E2E_NESTED_X11=1 \
  python3 tests/upload_file_e2e.py \
  --binary "$PWD/build-source/Release/vimbrowser" \
  --cli /home/yeyito/Workspace/exocortex/external-tools/vimbrowser-cli/bin/vimbrowser-cli \
  --xenv-instance vimbrowser-upload-test
xenv stop vimbrowser-upload-test
```

The test does not use host-display input automation, does not connect to the
normal profile, and terminates only the isolated process group it creates.

#### `cookies-url <url>`

Atomically lists cookies visible for an explicit URL using the profile's global
backend `CefCookieManager`, including HttpOnly cookies. This form does not
require, focus, load, or mutate any tab and is preferred for external tools that
only need site cookies:

```json
{"cookies":[{"name":"sid","value":"...","domain":"example.com","path":"/","secure":true,"httponly":true,"same_site":"lax","creation":0,"last_access":0,"has_expires":false,"expires":0}]}
```

#### `cookies <tabid> [url]`

Lists cookies visible for the tab URL, or for an explicit URL when `url` is
provided, using the tab's backend `CefCookieManager`, including HttpOnly
cookies. This form is kept for tab-scoped inspection and for compatibility:

```json
{"cookies":[{"name":"sid","value":"...","domain":"example.com","path":"/","secure":true,"httponly":true,"same_site":"lax","creation":0,"last_access":0,"has_expires":false,"expires":0}]}
```

#### `cookie-delete <tabid> <name>`

Deletes a cookie by name for the tab URL. Returns `{"deleted": N}`.

#### `cookie-set <tabid> <name> <value> [domain] [path]`

Sets a cookie for the tab URL. If `domain` is omitted CEF creates a host cookie. If `path` is omitted it defaults to `/`. Returns `{"success": true|false}`.

### Network debugging commands

Network capture is exact-tab and backend-owned. `BrowserClient` implements CEF
request/resource hooks, assigns a per-tab monotonic request ID, stores a bounded
ring of recent requests, captures headers/timing/status, and captures response
bodies through a native `CefResponseFilter` up to a size limit. Runtime capture
defaults off independently for every tab. The legacy startup-wide
`VIMBROWSER_NETWORK_CAPTURE`/`--enable-vimbrowser-network-capture` switch still
enables capture for all tabs and is reported as `global_enabled`.

Enable capture **before** starting the operation you want to record. The
setting applies to new requests from the page, its subframes and its
dedicated workers, including frames already loaded when the command runs.
An in-flight request keeps its existing route through redirects. Enabling
capture partway through cannot recover earlier traffic. A shared worker
or service worker may serve several tabs. Its own requests are outside
per-tab capture.

Closing a tab ends its recording. A beacon or keepalive fetch can still
complete after the tab closes. The browser continues to block matching
tracker URLs through redirects even when the tab is gone. Browser shutdown
can end any remaining requests.

#### `network <tabid> capture status`

Returns the exact tab's runtime capture state and current request-ID cursor:

```json
{"enabled":false,"global_enabled":false,"url_prefix":"","latest_request_id":0}
```

#### `network <tabid> capture on [url-prefix]`

Enables capture for this tab only. When a prefix is supplied, only requests
whose complete URL begins with that exact, case-sensitive prefix are recorded.
Returns the same state object as `capture status`. Capture filtering does not
disable the browser's normal content-blocking request handler.

#### `network <tabid> capture off`

Disables runtime capture for this tab and clears its prefix. Existing records
remain available until `clear`. A startup-wide capture switch, when present,
continues to capture and is visible as `global_enabled:true`.

#### `network <tabid> wait <url-prefix> [timeout-ms] [after-request-id]`

The wait checks the newest matching captured request with an ID greater than
the cursor, then subscribes to the first new match if needed. Checking and
subscribing happen under the same lock, so requests arriving between the page
action and the wait are included. The cursor defaults to zero. Use
`latest_request_id` from `capture status` to restrict results to later requests.

The default timeout is 10 seconds and the maximum is 30 seconds. Trigger the
page action before sending the wait command. Other commands stay in the serial
queue while the renderer and network continue running. A request can match
before it completes. Closing the tab ends the wait with an error.

Matched response:

```json
{"matched":true,"timed_out":false,"request":{"id":42,"url":"https://example.test/sync","method":"POST","complete":false}}
```

Timeout response:

```json
{"matched":false,"timed_out":true,"after_request_id":41}
```

#### `network <tabid> list`

Returns a list of captured requests:

```json
{"requests":[{"id":2,"url":"http://127.0.0.1/data.txt","method":"GET","resource_type":"xhr","status":200,"complete":true,"body_size":15,"body_truncated":false,"duration_ms":1.2}]}
```

#### `network <tabid> detail <requestid>`

Returns full metadata for a captured request, including request/response headers and request body preview.

#### `network <tabid> body <requestid>`

Returns the captured response body bytes/text directly. Bodies are capped by the browser; check `body_truncated` in `list`/`detail`.

#### `network <tabid> replay <requestid>`

Replays a captured request using native `CefURLRequest` in the tab's request
context and returns JSON with status, headers, and body. Requests with truncated
request bodies are refused instead of replaying partial data. Captured `Cookie`,
`Host`, and `Content-Length` are discarded; CEF supplies current context cookies,
the destination host, and the computed body length.

#### `network-execute-base64 <tabid> <base64-json-payload>`

Executes a mutable request derived from a captured template using the exact
tab's current `CefRequestContext`. The payload is base64 only to keep the IPC
transport one-line and binary-safe. Callers must send the underlying JSON over
stdin or directly over the Unix socket; sensitive URL/body/header values must
not be placed in OS arguments or logs. The reference CLI provides this as:

```sh
printf '%s' "$payload_json" | vimbrowser-cli network-execute TABID
```

Version-1 payload:

```json
{
  "version": 1,
  "templateRequestId": 42,
  "url": "https://example.test/sync/next",
  "method": "POST",
  "bodyUtf8": "request body",
  "headerOverrides": {
    "Content-Type": "application/x-www-form-urlencoded",
    "X-Request-Token": "current-template-value"
  },
  "removeHeaders": ["X-Unwanted-Template-Header"],
  "timeoutMs": 30000
}
```

All fields after `templateRequestId` are optional:

- Omitted URL, method, body, and headers inherit from the captured request.
- `bodyUtf8` and `bodyBase64` are mutually exclusive. An explicitly empty body
  clears a captured body. The request-body limit is 512 KiB and the complete
  decoded payload limit is 700 KiB.
- `headerOverrides` is an object of case-insensitive replacements;
  `removeHeaders` is an array of case-insensitive names removed before overrides.
- `Cookie`, `Host`, and `Content-Length` are always removed from the template and
  forbidden in overrides. `UR_FLAG_ALLOW_STORED_CREDENTIALS` lets CEF attach the
  context's current cookies and persist response `Set-Cookie` values.
- A URL override must retain the captured template's exact HTTP(S) origin.
  Redirect following is disabled so template credentials cannot cross an origin;
  an HTTP redirect is returned to the caller for explicit handling.
- A truncated template request body may only be used when a complete body
  override is supplied.
- `timeoutMs` defaults to 30000 and is constrained to 1–30000.

Structured result:

```json
{
  "ok": true,
  "template_request_id": 42,
  "request_status": 2,
  "request_status_text": "success",
  "error": 0,
  "status": 200,
  "status_text": "OK",
  "mime_type": "application/json",
  "final_url": "https://example.test/sync/next",
  "headers": [{"name":"Content-Type","value":"application/json"}],
  "body_utf8": "{}",
  "body_base64": "e30=",
  "body_size": 2,
  "body_truncated": false
}
```

`body_utf8` is `null` when the response is not valid UTF-8. `body_base64` is
always present, including for UTF-8 responses. Broker response bodies are capped
at 8 MiB and report truncation explicitly. HTTP error status codes remain
structured responses; `ok` describes CEF transport completion, not HTTP success.

#### `network <tabid> clear`

Clears the tab's in-memory captured network request ring. Returns `{"cleared":true}`.

## Compatibility rules

This protocol is allowed to grow, but it should remain script-friendly and stable.

- Keep the Unix socket path and one-command-per-connection framing stable unless there is a deliberate version bump.
- Add commands rather than changing existing command semantics.
- Add JSON fields rather than removing or renaming existing fields.
- Keep `status` as the primary machine-readable state snapshot.
- Keep `version` available for feature detection.
- Document every user-facing command here when adding it.

## Implementation map

- Server transport and async response waiting: `src/ipc_server.{h,cc}`
- Command dispatcher and tab/debug orchestration: `BrowserWindow::HandleIpcCommand` / `HandleIpcCommandAsync` in `src/browser_window.cc`
- Stable tab ID storage: `src/tab.h`
- Network capture/replay request construction: `src/browser_client.{h,cc}`
- Renderer-side JS bridge: `src/app.{h,cc}`
- Reference CLI: `scripts/vimbrowser-ipc`

Future IPC work should start from those files and this document.
