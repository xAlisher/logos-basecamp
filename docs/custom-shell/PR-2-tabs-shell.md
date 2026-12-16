# PR 2: Basecamp (tabs) shell as a separate main_ui build

Draft spec 2026-12-16. Code today: fork `exp-0.4/polish`, commit c966bef0 plus the tab
fixes after it; moving to `exp-0.4.2/shell`. Depends on PR 1.

## What it does

Ships a second `main_ui` plugin next to Legacy, built from the same sources with the tab
area switched on. PR 1's start order picks it; Legacy stays byte-for-byte what 0.4.2 ships.

- **Tabs instead of a sidebar.** Every app, Settings, Package Manager and the home page open
  as tabs in one strip (`src/TabArea.{h,cpp}`). Close, reorder, middle-click close, Ctrl+T
  (new tab with the search focused), Ctrl+W, Ctrl+Tab.
- **New tab = home.** A new tab opens the home page (`NewTabPage.qml`); PR 5 fills it.
  Until PR 5 merges, the new tab shows the plain app launcher.
- **Tabs are restored** at the next start (which tabs, which is current), per profile.
- **Activity button** in the strip, right of the tabs (empty until PR 3).

## Packaging

`nix/main-ui.nix` builds both plugins; `flake.nix` puts the tabs shell in
`plugins/basecampium/` and Legacy in `plugins/main_ui/` as today. The host loads exactly one
(PR 1). Shell id `basecampium`, shown to people as "Basecamp".

**Question for review:** one source tree with a build switch (as now: `MainContainer`
chooses `TabArea` or the sidebar), or two shells as two folders? One tree keeps the shared
parts (Settings, dialogs, the backend calls) in one place; the price is `if (tabs)` branches in
`MainContainer`. We count them in the PR description.

## Speed

Measured in fork `docs/experiments/TAB-SWITCH.md`:
an app tab took ~245 ms with 40 apps installed; fix 1 merged upstream as
logos-co/logos-basecamp#649 (7 to 8 ms). Fix 2 (build the launcher list once per change) is
in this PR. The probe (`BASECAMP_TAB_TIMING`) stays out of the PR.

## Tests

`tests/tab_area_test.cpp` (open, close, reorder, restore, keys), QML sandbox for
`NewTabPage`. To add: restore with an app that was uninstalled meanwhile (its tab is dropped,
no crash).

## Not in this PR

Phone width (one bar, tab switcher: fork `docs/experiments/MOBILE.md`), Desktop layout (PR 6),
home content (PR 5).
