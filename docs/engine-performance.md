# Desktop engine measurements

## Linux release at `38eda64767`

The shipped runtime shrank **22%**, from 223.9 to 174.6 MB. The clean
engine build took **4m 38s**, down from 6m 44s. Both builds ran on the
same 192-vCPU AMD EPYC 9R14 machine with empty output directories and the
action cache disabled. Each revision had one timed build. The timer covers
GN and `libcef`, excluding packaging and the shell. The runtime includes
every shipped file in `Release` and excludes test executables.

| Measure | `78795030d4` | `38eda64767` |
| --- | ---: | ---: |
| Runtime | 223,874,605 B | 174,596,351 B |
| Stripped `libcef.so` | 185,412,496 B | 141,241,304 B |
| Build commands | 31,871 | 30,127 |
| C and C++ compilations in the graph | 24,279 | 23,252 |
| Precompiled headers | 9 | 30 |
| CPU seconds summed over Siso actions | 69,518 | 44,781 |

The largest build gains came from reusing headers and doing less work in
generators. The [earlier measurements](#desktop-engine-follow-up) cover
the relocation and unwind changes. Later work shared Blink collection
growth and tracing code, removed unused imports and language models, and
applied size optimization to selected browser and UI targets. An experiment
applying it across the engine slowed DOM and layout work by 16–25%, so that
configuration was dropped.

### Sessions, layout and workers

The [340-tab fixture](#session-memory) ran in 20 alternating pairs on the
same host with no other browser or build jobs. The updated browser used
less total proportional set size (PSS) at every stage in all 20 pairs.

| Median | `78795030d4` | `38eda64767` |
| --- | ---: | ---: |
| One page loaded | 281.27 MiB | 255.78 MiB |
| 12 pages loaded | 532.17 MiB | 486.96 MiB |
| 12 pages edited | 630.11 MiB | 574.22 MiB |
| Load the other 11 pages | 1,154 ms | 1,127 ms |
| Switch and edit | 88.92 ms | 81.59 ms |
| IPC ready | 223.33 ms | 223.57 ms |

Four alternating runs of the 1,600-card layout probe reduced live Blink
heap after GC from 9.90 to 8.72 MB on first layout and from 36.31 to
22.79 MB after eight widths. Repeating a width took 25.95 → 24.50 ms.
The [text position index](engine.md#layout-memory) accounted for about
1 MB of the saving in a separate comparison with `a30eafb9b8`.

Across 40 pairs with 32 workers, median private memory growth per worker
went from 1,015 to 779 KiB at idle and from 1,433 to 1,309 KiB while
active. Starting the workers took 33.2 → 30.1 ms. The warm JS loop took
15.4 → 15.3 ms and warm Wasm took 13.05 ms in both builds. First-run JS
times clustered around 17 and 20 ms in both builds. The median rose from
19.1 to 20.2 ms, while the mean moved from 18.97 to 19.08 ms. The share
at or above 19 ms was 20 of 40 versus 22 of 40.

To repeat, use the [commands below](#reproduce) with `--pairs 20` for the
session test and `--runs 40 --workers 32` for V8. For layout, alternate
the two binaries in `scripts/measure-engine-resize.py`.

With the shader off, six additional pairs restored 1,000 tabs and loaded
40 inboxes. Median PSS fell from 1,135 to 1,048 MiB after loading and
from 1,465 to 1,381 MiB after editing. Five of the six pairs used less
memory at both stages. Use `--shader off --restore 1000 --tabs 40 --pairs 6`
with the session test to reproduce this larger workload.

### Component update memory

A separate one-page test measured browser-process anonymous memory just
before and after loading the same 8.56 MB certificate revocation list.
Growth fell from 29.2 to 15.2 MiB with short serial numbers stored inline.
The corresponding 12-page run went from 29.9 to 16.0 MiB. This saving is
per browser process. The measurements compare `b539371304` and `a1bd0b87ab`
at 58 and 84 seconds after launch. The update timing and list size can
vary, so these figures are separate from the session comparisons.

### Shell builds and test turnaround

Two build and test changes followed the engine release. On Linux, with
12 compile jobs, the static CEF wrapper went from 147 to 118 translation
units. In a cold build without ccache, wrapper compilation took 7.31 →
3.86 seconds. With ccache, cold builds took 9.07 → 6.91 seconds and the
second builds in new directories took 0.18 → 0.15 seconds. Each timing
is a single sample. Both fresh GCC builds at the same build timestamp
produced byte-identical browser executables.

The [Linux suite](engine.md#test-a-linux-build) ran the same 80 groups in
11m 12s serially and 2m 19s with `VIMBROWSER_TEST_JOBS=8` at `8cb626db4d`.
Both runs used existing build outputs and included upgrade tests, API
exposure comparison, the external CLI and the backend checks. These timings
predate the separate fixed-rate VP8 playback check.

## Desktop engine follow-up

On the same Linux x64 machine, the runtime went from **223.9 MB to
179.1 MB**. This counts every shipped file in `Release`, excluding test
executables. The 192-vCPU AMD EPYC 9R14 machine built the `78795030d4`
reference and `8752d258db` from empty output directories with the action
cache off. Timing covers GN and `libcef` once per revision. Packaging and
the shell build were separate. The native stack test added by
`0d01c7ce2a` left the packaged library byte-for-byte unchanged.

| Measure | Reference | Updated |
| --- | ---: | ---: |
| Clean build | 6m 44s | 5m 19s |
| Build commands | 31,871 | 30,265 |
| C and C++ compilations | 24,279 | 23,346 |
| Stripped `libcef.so` | 185,412,496 B | 145,755,096 B |
| `resources.pak` | 8,997,875 B | 7,083,987 B |
| V8 context snapshot | 696,056 B | 704,288 B |

Two packaging changes account for much of the library reduction. Packed
relative relocations saved about 12.5 MB. Using frame pointers for native
stacks in the stripped build saved another 19.0 MB compared with
`2392ba25dd`. Neither byte count estimates memory savings. See the
[Linux build notes](engine.md#maintain-the-linux-build) for compatibility
and profiler settings.

The following runtime measurements compare `78795030d4` and `2392ba25dd`
on that same machine, before changing the stack walker. Each session
restored 340 tabs, then loaded and edited 12 local inboxes as described
[below](#session-memory). Both stages with 12 pages used less total PSS
in every one of 10 alternating pairs.

| Session median | Reference | Updated |
| --- | ---: | ---: |
| One page loaded | 280.43 MiB | 260.58 MiB |
| 12 pages loaded | 528.69 MiB | 491.09 MiB |
| 12 pages edited | 622.23 MiB | 590.05 MiB |
| Load the other 11 pages | 1,201 ms | 1,176 ms |
| Switch and edit | 99 ms | 91 ms |

In 28 paired runs with 32 workers, median private memory growth per
worker fell from 1,013 to 926 KiB at idle and 1,435 to 1,358 KiB when
active. Starting the workers took 39.45 → 36.40 ms. First and warm JS
loops took 17.5 → 17.4 ms and 15.4 → 15.2 ms. The warm Wasm loop took
13.0 → 13.1 ms. Treat small timing differences as noise.

To measure retained layout data, run `python3 scripts/measure-engine-resize.py
"$after" --control "$before"` with the executable paths from
[Reproduce](#reproduce). Four runs alternated the argument order. For 1,600
grid cards resized through eight widths, median live Blink heap after GC
fell from 36.31 to 23.81 MB. Layout at a repeated width took 26.0 → 24.8 ms.
This is a renderer heap measurement, separate from whole-session PSS.

## Earlier Linux comparison

In a 340-tab Linux session with 12 inboxes loaded, median memory across the
browser and all its children fell from **622 to 476 MiB**. All eight paired
runs used less memory at this point. A clean engine build on a separate
machine took **29m 13s**, down from **39m 07s**.

The session and layout tests compare the previous Linux x64 installation
(`20987a4dc8`) with `9dd1fa0ed5` on a 64-vCPU AMD EPYC 7R13 machine.
Each runtime sample used a fresh, disposable profile. Runs alternated
which build went first. Percentages compare the two medians. These local
workloads do not predict performance on every site or device.
The [engine guide](engine.md#web-compatibility) lists changes to web APIs.

## Session memory

The fixture restores 340 tabs with the page shader on. It verifies that
only the selected page loads, opens 11 more in sequence, then edits each
of the 12 documents. Each inbox has 800 rows of mixed-script text, nested
grids, a sticky header and an editable field. The test checks page heights,
draft contents, selection, scrolling, request counts and shader output.

| Stage | Reference | New | Change |
| --- | ---: | ---: | ---: |
| Restored, one page loaded | 263.24 MiB | 229.20 MiB | −12.9% |
| 12 pages loaded | 622.27 MiB | 475.55 MiB | −23.6% |
| 12 pages edited | 704.35 MiB | 575.15 MiB | −18.3% |
| Time to load the other 11 pages | 1,816 ms | 1,570 ms | −13.5% |
| Time to switch back through the 12 tabs and edit them | 156 ms | 128 ms | −18.4% |

The memory rows sum proportional set size (PSS) from Linux
`/proc/PID/smaps_rollup`. PSS apportions shared pages between processes.
Anonymous PSS also fell, by 19.2%, 25.4% and 25.3% respectively. The harness
uses a browser connection to count processes and targets. After editing,
the reference had a debugger attached to all 12 pages. The new shell did
the same work over per-document interfaces with zero attached page debuggers.

An earlier Linux installation used a 263,592,928-byte `libcef.so`
(SHA-256 prefix `9b8aa919a5ed`). In a separate eight-pair comparison with
`43644455f9`, total PSS went from 320.21 to 227.71 MiB on restore, from
705.47 to 471.22 MiB after loading and from 779.32 to 567.18 MiB after
editing. Loading the other 11 pages went from 1,812 to 1,548 ms. Switching back and
editing them went from 161 to 120 ms. These results include work from
earlier rounds.

## Layout and text

Blink now packs the common layout result, text glyphs and fragment geometry
with their owners. Grids allocate subgrid state only when they need it.
Changing the shader invalidates styles through the renderer's color settings.
Elements can share transparent background styles until one of them changes.

Each of eight fixtures ran six times per build with software rendering.
The two builds agreed on all recorded screenshot hashes, geometry, DOM counts
and renderer counts. The shaded 50,018-node grid used **67.67 → 47.29 MiB**
of live Blink heap after collection, down 30.1%. Building the grid took
817 → 753 ms. Switching the shader off and back on went from eight layouts
and eight root style mutations to zero of each. Both builds ended with the
same pixels. The new build still used 50.43 MiB after the round trip,
3.15 MiB above its initial state.

The following fixtures run with the shader off. The live heap column uses
the embedder heap reported by `Runtime.getHeapUsage` after two collections.
The renderer column sums private pages (USS) across the same two renderer
roles in each run. It includes native storage, allocator slack and private
file mappings as well as live objects.

| Page | Live Blink heap, MiB | Renderer USS, MiB | Page creation |
| --- | ---: | ---: | ---: |
| 5,000 inbox rows | 45.62 → 34.91 | 127.95 → 91.31 | 626 → 581 ms |
| 5,000 multilingual paragraphs | 18.68 → 15.56 | 73.68 → 61.08 | 1,070 → 1,069 ms |
| 1,000 grid cards | 12.79 → 9.43 | 60.23 → 46.16 | 206 → 188 ms |
| 1,000 subgrids | 12.73 → 9.43 | 72.30 → 54.41 | 228 → 200 ms |
| 1,000 twelve-column grids | 16.38 → 13.64 | 61.74 → 51.70 | 169 → 146 ms |

Changing the width and column count of the wide grids took 117 → 96 ms.
After repeated changes renderer USS was 85.83 → 75.64 MiB. For multilingual
text, a full narrow-to-wide resize cycle took 95.0 → 83.8 ms.

### Why the line buffer matters

An intermediate build used less live heap on wide grids but held more
private pages. Heap dumps showed that short-lived line buffers shared pages with
long-lived text fragments. After repeated resizes, the allocator had
31,917 free slots in the 1–2 KiB range on pages it could not return.
Blink now allocates those buffers together in a separate nonmoving space.
Each buffer stores four items inline, down from sixteen. Long lines can
grow the buffer and reuse it for subsequent lines. The same dump then
showed 253 such slots on the original pages.

To isolate the effect of the buffer change, six alternating pairs on the
same AMD machine compared the intermediate build `5a27314fce` with
`fbf47f4813`. The table gives renderer USS in MiB after collection.
All 48 pairs across the eight fixtures matched on pixels, geometry, DOM
and renderer counts.

| Workload | Before | After |
| --- | ---: | ---: |
| 1,000 twelve-column grids | 72.58 | 51.16 |
| Same grids after resizing | 139.28 | 76.56 |
| 1,000 grid cards after resizing | 95.61 | 65.19 |
| 1,000 subgrids after resizing | 124.05 | 83.38 |
| 5,000 multilingual paragraphs after reflow | 103.16 | 80.12 |
| 5,000 inbox rows | 121.49 | 89.80 |

With natural garbage collection, six additional pairs on the wide grids
used 221.47 → 140.43 MiB after resizing. The elapsed time per resize cycle
fell from 234 to 199 ms. In a separate 24-pair test that repeatedly built,
edited and removed visible content, the grid work ran 6.3% faster and the
text work ran 2.9% slower. Total time fell 1.8%, with one major collection
per run instead of three.

## Embedded frames

This earlier comparison used a 64-vCPU Intel Xeon Platinum 8375C machine.
It compared `b27b50b2d5` (the previous release with three clean-build header
fixes) and `cb3d5b31b4` (before the line buffer change).
The test warms up two frames, removes them and then creates 160 hidden
children. It measures **additional private memory in the browser process**
for those frames, separately from the whole-session figures above. Eight
pairs ran for each kind of child. The engine now defers initial document
loader clones and shares the network reset signal across a storage partition.

| Children | Private memory before → after | Creation before → after |
| --- | ---: | ---: |
| Empty initial documents | 21,848 → 8,366 KiB | 394 → 284 ms |
| Inline HTML via `srcdoc` | 45,664 → 26,438 KiB | 514 → 370 ms |
| Local HTTP pages | 59,598 → 35,154 KiB | 581 → 443 ms |

## JavaScript and workers

V8 allocates inline caches and compiler state on demand, stores bytecode
liveness and deoptimization data more compactly, and releases completed
background compiler scratch space before an idle worker next runs JS.
The previous installation and `9dd1fa0ed5` ran 12 pairs each for the
32-worker, 64-worker and first-use tests on the AMD machine.

| Workload | Reference | New |
| --- | ---: | ---: |
| 32 workers, idle growth per worker | 1,281 KiB | 1,014 KiB |
| 32 workers, active growth per worker | 1,843 KiB | 1,449 KiB |
| 64 workers after an event, total idle renderer private memory | 171.9 MiB | 137.0 MiB |
| Resume those 64 workers | 25.9 ms | 23.3 ms |
| Controller bundle first use | 118.05 ms | 112.60 ms |
| Warm JS loop | 19.0 ms | 19.1 ms |
| Warm DOM loop | 13.05 ms | 11.20 ms |
| Warm megamorphic property access | 23.60 ms | 23.75 ms |
| Warm Wasm loop | 13.4 ms | 13.4 ms |

The per-worker figures divide the change in private renderer memory by
the number of workers. The 64-worker total includes the rest of the
renderer. The warm JS, property access and Wasm medians changed by less
than 1%. A mixed allocation and stack walk stress test took 153.9 → 154.0 ms.

## Tab and command latency

These are medians of five pairs with 340 saved tabs on the Intel machine,
using the same builds as the embedded frame test. The restore test
waits for the selected page, then visits a deferred one. The IPC test
issues 60 commands per repeated operation. The direct socket numbers
exclude starting an external client.

| Operation | Reference | New |
| --- | ---: | ---: |
| First page complete after launch | 293 ms | 262 ms |
| First visit to a deferred tab | 91.8 ms | 85.5 ms |
| Switch between neighboring tabs | 2.58 ms | 1.02 ms |
| Focus the already active tab | 1.87 ms | 0.07 ms |
| Open a tab and wait for the page | 97.0 ms | 83.8 ms |
| List all 340 tabs | 0.152 ms | 0.194 ms |
| Evaluate a small JS expression soon after launch | 0.116 ms | 0.396 ms |
| Cycle JS calls across four reordered tabs | 0.638 ms | 1.126 ms |

First paint and completion can move independently. For newly opened tabs
first contentful paint took 24 → 36 ms even as the page completed earlier.

On a separate 8-vCPU AMD machine, a 340-tab session ran 800 direct JavaScript
calls per test after a warmup. Six pairs compared the previously installed
Linux browser to `cb3d5b31b4`. The median across runs went from 279 to
289 µs in the active tab and from 297 to 301 µs rotating across four tabs.

The command parser now retains the original script as a single argument.
The old parser allocated a string per word, changing repeated spaces inside
JavaScript literals. Eight pairs on the AMD machine compared `6ead38bcb1` to
`f6e10d9c20`. For a 900 KB single-line script containing 450,000 short words
in a comment, median round-trip time dropped from 14.85 to 3.87 ms. After
16 calls the browser process's peak RSS had grown by 32.5 versus 3.5 MiB.
Listing the 340 tabs took 292 → 274 µs. A short script took 297 → 311 µs,
with overlapping ranges across the eight runs.

JavaScript replies now go straight from the V8 string into the JSON
response in blocks of up to 1,024 code units. If the escaped string might
exceed the 64 MiB response limit, the renderer measures the result in a
small reusable buffer first. This keeps oversized replies cheap to reject.

Six alternating pairs on the same AMD machine used the `f6e10d9c20` shell
with the `9f2b89abff` engine before and after applying the two C++ changes
from `38a9493989`. Each case started with a fresh profile. Times include
the socket round trip. The memory measurement uses the change in renderer
peak RSS on the first call.

| Reply | Before | After |
| --- | ---: | ---: |
| 4 MiB plain text | 46.3 ms | 16.7 ms |
| 4 MiB UTF-8 from Latin-1 text | 46.0 ms | 38.8 ms |
| Mixed scripts, emoji and escapes | 30.3 ms | 23.2 ms |
| Rejection of 11.2 million NUL characters | 693.4 ms | 163.9 ms |
| Peak growth while rejecting that string | 117.3 MiB | 10.9 MiB |

In a separate correctness check, all 242 replies matched byte for byte.
The cases covered every UTF-16 code unit, isolated surrogates and pairs
straddling block boundaries. Run `tests/engine_eval_test.py` with
`--limit` to check the reply limit and Unicode edge cases.

The combined build, `9dd1fa0ed5`, showed similar results against
`5a27314fce` on the 64-vCPU AMD machine. Across six pairs the
plain 4 MiB reply took 45.0 → 17.9 ms. Peak renderer RSS growth for the
oversized reply fell from 113.9 to 10.8 MiB.

The screenshot client also avoids parsing a large base64 field with a
general JSON decoder. For a synthetic socket response with 4 MiB of
base64 data, the previous installed client and decoder took 2,365 ms to
write 3 MiB of decoded bytes to stdout. The new pair took 53 ms. All six
pairs produced identical bytes. This test includes process startup and
socket reads and excludes the browser's work to capture and encode a frame.

## Clean build

The clean build comparison ran on the Intel machine against `b27b50b2d5`.
Each build began with an absent output directory and the Siso action cache
disabled. Timing includes GN generation and the `libcef` build. Packaging,
dependency downloads and shell compilation are separate. The clean run
used `103d48184a`, before the last shell, Mac compositor, packaging and
warning fixes. The `cb3d5b31b4` build verified the same command counts and
library sizes. These times are one clean run per version. At `9dd1fa0ed5`
the command count remained the same and the packaged library had grown
by 4,096 bytes to 185,412,496 bytes.

| Measure | Reference | New | Change |
| --- | ---: | ---: | ---: |
| Elapsed time | 39m 06.90s | 29m 13.09s | −25.3% |
| User + system CPU hours | 41.23 | 30.71 | −25.5% |
| Build commands | 35,588 | 31,871 | −10.4% |
| C/C++ compilation actions | 27,083 | 24,279 | −10.4% |
| Python actions | 5,352 | 4,619 | −13.7% |
| Packaged `libcef.so` | 203,287,440 B | 185,408,400 B | −8.8% |

Earlier rounds started at [44,759 compilation actions](../DEBLOAT_REPORT.md).
The cumulative reduction is 45.8%. The time comparison here covers only
the latest rewrite.

Fewer files account for part of the build savings. The build also shares
nine precompiled headers within selected targets. Across matching object
paths, aggregate CPU time for 859 Content browser sources fell from 14,064
to 7,367 seconds. For 1,999 Blink core sources it fell from 25,160 to 20,244
seconds. These measurements include the effect of source changes. The
overall build time includes creating the headers.

For a shell-only change, `make fast` can restore the matching engine
package from a local cache. In a fresh checkout of `9dd1fa0ed5` with
only the shell, scripts, assets and tests, `make fast JOBS=26` took **12.4 s**
on the 64-vCPU AMD machine. The package was already cached. This time
includes restoring it and building the shell from scratch. All six CTest
cases and 38 smoke checks passed.

With the shell up to date, four alternating runs took a median of 1.36 s
for `make fast` and 0.66 s for `make shell`. Neither command recompiled
Chromium or relinked the executable. On the 8-vCPU machine, a repeat
`make shell` fell from 14.79 to 0.54 s when CMake stopped regenerating
unchanged package metadata.

## Linux shell follow-up

These changes keep the 185,412,496-byte CEF library from `43644455f9`.
On Linux, CEF launches a 14,376-byte stripped helper for child processes.
It checks the framework ABI and enters CEF directly. This keeps the window,
download and score-rendering libraries out of the renderer and GPU startup
path. The [subprocess test](../tests/engine_subprocess_test.py) checks the
actual child executables and both the default and overridden autoplay policy.

On a shared Linux x64 desktop, copies of the installed `43644455f9` and
`5dfd40be8a` shells ran the same 340-tab fixture in alternating order.
Both used the same backing files for CEF and its assets. The table reports
median whole-process PSS across two batches of six and eight pairs.

| Stage | Previous | New | Pairs using less memory |
| --- | ---: | ---: | ---: |
| Restored, one page loaded | 255.89 MiB | 249.58 MiB | 14 of 14 |
| 12 pages loaded | 486.80 MiB | 473.58 MiB | 14 of 14 |
| 12 pages edited | 588.93 MiB | 576.85 MiB | 13 of 14 |

Both versions had eight processes after restore and 19 after loading the
other pages. In the second batch, cumulative CPU time across live processes
at restore fell from 945 to 845 ms. By the end of editing, each version
used less CPU in four pairs. Elapsed times varied substantially with host
load. Switching and editing took 569 → 419 ms in the first batch and
916 → 1,419 ms in the second. These runs show consistent memory savings
and no clear overall speed change.

The session writer in `5dfd40be8a` streams records through a 16 KiB buffer
into a temporary file beside the saved state. It replaces the previous file
only after writing and closing succeed. An isolated Linux x64 test compared
the old and new session code with 340 tabs, 12 folders, 1,000 history entries
and 334 searches. Each of eight alternating pairs used 150 saves and 150
reads per version on the same CPU. The table gives medians of the per-run
medians. Times measure thread CPU and exclude waiting for disk.

| Operation | Previous | New |
| --- | ---: | ---: |
| Save | 598 µs | 410 µs |
| Read | 657 µs | 432 µs |
| C++ heap allocations per save | 2,107 | 6 |
| C++ heap allocations per read | 5,151 | 2,075 |

The allocation counts exclude stack storage. The saved files matched byte
for byte for 10, 340 and 3,000 tabs and for a single 4 MiB URL. Disposable
profiles also survived switching between the two releases in both directions,
including two restarts, 224 tabs and three separate storage contexts.

## Reproduce

Use the same machine, fonts and Xvfb configuration for both builds. Follow
the [build instructions](../README.md#build) and the [test setup](engine.md#test-a-linux-build).
For each clean build choose a new output directory. The timer uses GNU time.

```sh
out=Measure_release_x64
test ! -e "backend/chromium/out/$out" &&
  CHROMIUM_BUILD_DIR="$out" VIMBROWSER_SISO_CACHE=0 \
  /usr/bin/time -f 'elapsed=%e user=%U system=%S' scripts/build-chromium-cef.sh
python3 scripts/debloat-graph-stats.py "out/$out"
```

Keep the complete runtime directories side by side. Both build directories
below contain a `Release` directory with the browser, IPC client, libraries
and resources. Run the measurements from the newer source checkout.

```sh
old=/path/to/reference-build
new=/path/to/candidate-build
before="$old/Release/vimbrowser"
after="$new/Release/vimbrowser"
python3 tests/engine_workload_test.py "$after" --compare "$before" --pairs 8
for kind in empty srcdoc http; do
  python3 tests/engine_registry_test.py "$after" --compare "$before" \
    --hidden --frames 160 --kind "$kind" --pairs 8
done
xvfb-run -a python3 scripts/test-engine-v8.py "$new" --baseline "$old" --runs 12 --workers 32
xvfb-run -a python3 scripts/test-engine-v8.py "$new" --baseline "$old" --runs 12 --ignition
xvfb-run -a python3 scripts/test-engine-v8.py "$new" --baseline "$old" --runs 12 --workers 64 --jobs
```

For the layout, tab and IPC samples, repeat the following with a fresh
results directory for each pair. Alternate which binary runs first, then
compare the candidate against the reference using the recorded JSON.

```sh
results=$(mktemp -d)
for build in "$old" "$new"; do
  name=reference
  if [ "$build" = "$new" ]; then name=candidate; fi
  for suite in ipc large-restore; do
    scripts/vimbrowser-benchmark --xvfb --binary "$build/Release/vimbrowser" \
      --suite "$suite" --large-restore-tabs 340 --ipc-tabs 340 \
      --ipc-iterations 60 --ipc-shell-iterations 30 --output "$results/$name-$suite.json"
  done
  for fixture in shader dom inbox textflow gridcards widegrid subgrid churn; do
    case "$fixture" in
      shader) set -- --shader-cycle ;;
      dom) set -- --dom ;;
      inbox) set -- --population inbox ;;
      textflow) set -- --population textflow --reflow-cycles 15 ;;
      churn) set -- --layout-churn --rows 500 ;;
      *) set -- --population "$fixture" --rows 1000 ;;
    esac
    xvfb-run -a python3 scripts/test-engine-core.py "$build/Release" "$@" \
      > "$results/$name-$fixture.json"
  done
done
```

Use `--compare "$results/reference-inbox.json"` on the candidate's inbox
run to check DOM counts, pixels and geometry. Use the corresponding reference
file for the other fixtures.
