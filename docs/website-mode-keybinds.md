# Website mode keybind implementation checklist

Approved website-mode keybinds to port from the user's qutebrowser config/defaults.

## Scrolling / page movement

- [x] `j` — scroll down 280px
- [x] `k` — scroll up 280px
- [x] `Ctrl-e` — scroll down 140px
- [x] `Ctrl-y` — scroll up 140px
- [x] `Ctrl-d` — scroll down 560px
- [x] `Ctrl-u` — scroll up 560px
- [x] `Ctrl-f` — scroll down 1120px
- [x] `Ctrl-b` — scroll up 1120px
- [x] `gg` — scroll to top
- [x] `G` — scroll to bottom

## History / reload

- [x] `H` — history back
- [x] `L` — history forward
- [x] `r` — reload from website or sidebar focus
- [x] `R` — hard reload / bypass cache from website or sidebar focus

## Open / clipboard

- [x] `p` — open clipboard in current tab from website or sidebar focus
- [x] `P` — open clipboard in new tab from website or sidebar focus

## Hints

- [x] `f` — native backend link/control hints; activate in current tab
- [x] `F` / `Shift-f` — native backend link/control hints; open links in a new tab immediately after the active tab
- [x] `Ctrl-Space` — native backend scrollable-container hints; focus selected
  scroll target for subsequent scroll commands

## Tab selection / tab control

- [x] `Ctrl-1` — focus tab 1
- [x] `Ctrl-2` — focus tab 2
- [x] `Ctrl-3` — focus tab 3
- [x] `Ctrl-4` — focus tab 4
- [x] `Ctrl-5` — focus tab 5
- [x] `Ctrl-6` — focus tab 6
- [x] `Ctrl-7` — focus tab 7
- [x] `Ctrl-8` — focus tab 8
- [x] `Ctrl-9` — focus tab 9
- `Ctrl-1` through `Ctrl-9` work from either website or sidebar focus.
- [x] `J` — next tab
- [x] `K` — previous tab
- [x] `d` — close tab
- [x] `u` — undo closed tab
- [x] `g0` — first tab
- [x] `g$` — last tab
- [x] `e` — move tab up / previous position
- [x] `E` — move tab down / next position
- [x] `c` — clone current tab
- [x] `t` — command line prefilled with `:tab-focus ` from either website or
  sidebar focus
- [x] `[` / `]` while sidebar-focused — focus previous/next audible tab with
  wraparound; audible tabs are marked `◉` in the accent color

Only while the sidebar is focused (see README for the details):

- [x] `j` / `k`, `gg` / `G`, `Ctrl-D` / `Ctrl-U`, `Ctrl-F` / `Ctrl-B` — move the
  cursor; `J` / `K` move it an eighth of the visible list
- [x] `l` / `h` — open / close a folder
- [x] `H` / `L` — cursor to the previous/next audible tab
- [x] `;` — menu of the row; `m` — star a tab; `<` / `>` — where marks sit
- [x] `f` / `F` / `x` — create a folder / move / unwrap; `Ctrl-Shift-E` — to the
  top; `v` — visual range
- [x] `u` / `Ctrl-R` — undo / redo closing tabs and deleting folders

## Zoom

- [x] `=` — zoom in
- [x] `-` — zoom out
- [x] `)` — zoom reset

## Yank / copy

- [x] `yy` — copy current URL from website or sidebar focus
- [x] `yt` — copy title from website or sidebar focus
- [x] `ym` — copy markdown link from website or sidebar focus: `[title](url)`
- [x] `Ctrl-Shift-Y` — yank DOM from website or sidebar focus

## Find in page

- [x] `/` — search forward in the current page
- [x] `?` — search backward in the current page
- [x] `n` / `N` — repeat current page search in same / opposite direction
- [x] `:noh` — clear current page search highlights

## Already implemented / keep

- [x] `:` — command line prefilled with `:`
- [x] `o` — command line prefilled with `:open `
- [x] `O` — command line prefilled with `:open tab `
- [x] `:open yt <query>` / `:open tab yt <query>` — search YouTube with a
  shared per-engine query history
- [x] `:open gh <query>` / `:open tab gh <query>` — search GitHub with a shared
  per-engine query history
- [x] `:open ai <query>` / `:open tab ai <query>` — ask ChatGPT through a
  vimbrowser-only autosubmit parameter, scrub it before ChatGPT sees the URL,
  and auto-submit the composer with a shared per-engine query history

## Explicitly not part of this batch

- [ ] shader toggle
- [ ] advanced hint modes beyond basic click/open-in-new-tab hints
- [ ] `Ctrl-M`
- [ ] `Ctrl-N`
- [ ] `ac`
