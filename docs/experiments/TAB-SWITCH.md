# Faster tab switching (experiment note)

Fork branch `exp-0.4/tab-switch`, on `exp-0.4/polish` (0.4.1). Switching tabs felt slow. This
note measures it, names the causes in code, ranks fixes, and records the two that are in.

**Short answer.** A switch to a shell page took 7 to 13 ms to the first frame. A switch to an
**app** tab took about **245 ms** once about 40 apps were installed, and all of it ran before the
tab could paint. The cause was one stray signal on every app switch, multiplied by a Qt 6
property behaviour that rebuilt the app list once per field read. Both are fixed here. Fix 1 alone
brings an app tab to 7 to 8 ms with 40 apps installed; fix 2 takes the same 220 ms hitch out of
opening, closing and installing an app, and roughly halves what is left of each switch.

## How it was measured

- **Probe.** `src/TabSwitchProbe.{h,cpp}`, measurement only, off unless `BASECAMP_TAB_TIMING` is
  set. One `TABSWITCH` line a switch on stderr, all times from the press on the tab:
  `stack` (the stack has swapped pages, including the new page's synchronous render on show),
  `sync` (every `currentKeyChanged` handler has returned; nothing can paint before this),
  `frame` (the main window's first composed frame after the switch: the probe delivers the
  window's `UpdateRequest` itself and stamps its end) and `settle` (the last frame in which the
  tab's own QML rendered, before 400 ms with none). `handlers` below is `sync - stack`.
- **Driver.** A real mouse press on the tab strip, posted by the QML inspector
  (`click` on `basecampium.tabs` at the tab's centre); the driver checks the current tab
  changed and reads the matching `TABSWITCH` line.
- **Run.** The headless-basecamp-ui kit: inspector build, private headless sway, isolated profile,
  window 1280×800, rendering on Mesa **llvmpipe** (CPU). Four restored tabs: Settings, Package
  Manager, an in-process `ui_qml` app (Pocket Wallet, `objects_demo`, QML only) and an
  out-of-process one (`docs_logos`, backend in ui-host). A home tab is opened after start.
- **First visit** = the first click on each tab after a start (the tabs were restored, so their
  QML is built; Package Manager's view first renders here). **Revisit** = five more rounds over
  all five tabs. Five starts per build: 5 first visits and 25 revisits per tab and case.
- **Two profiles.** *3 apps* (the two above plus one more) and *40 apps* (a copy of a real
  daily profile's `plugins/`). The second is where the problem is.
- llvmpipe makes every render slower than on a GPU, so the absolute numbers are upper bounds; the
  handler times (JS and C++ on the GUI thread) do not depend on the GPU.

## Results (medians, ms to the first frame)

Quiet machine (load under 2), five starts per column:

| Tab | Visit | 3 apps, before | 40 apps, before | 40 apps, fix 1 |
|---|---|---:|---:|---:|
| Home | first / again | 8 / 8 | 9 / 9 | 8 / 9 |
| Settings | first / again | 8 / 7 | 8 / 7 | 7 / 8 |
| Package Manager | first / again | 33 / 12 | 36 / 13 | 33 / 12 |
| In-process app (`objects_demo`) | first / again | 9 / 9 | **242 / 245** | 7 / 7 |
| ui-host app (`docs_logos`) | first / again | 9 / 9 | **241 / 245** | 8 / 8 |

Fix 1 against both fixes, 40 apps, on a busy machine (a large build running alongside, load 4 to 20):
runs interleaved (fix 1, both, fix 1, both; three starts each, so 6 first visits and 30 revisits
per cell). No quiet window came up for a clean second run; the pairing keeps the comparison fair,
but the absolute numbers are inflated by the load.

| Tab | Visit | fix 1 | both fixes | handlers, fix 1 → both |
|---|---|---:|---:|---:|
| Home | first / again | 26 / 32 | 23 / 14 | 5 → 5 / 9 → 3 |
| Settings | first / again | 27 / 31 | 20 / 16 | 5 → 6 / 12 → 6 |
| Package Manager | first / again | 111 / 42 | 78 / 16 | 15 → 7 / 8 → 4 |
| In-process app | first / again | 29 / 25 | 16 / 10 | 13 → 6 / 9 → 3 |
| ui-host app | first / again | 23 / 24 | 13 / 8 | 13 → 5 / 8 → 3 |

Where the 245 ms went (40 apps, before): `stack` 1 ms, **`handlers` 238 to 240 ms**, then 4 ms to
the frame. Shell pages spent 3 ms in handlers. Spread (min to max) of the app revisits before:
234 to 259 ms; with fix 1: 5 to 67 ms (rare outliers are other work landing on the same turn).

The cost of one `launcherAppsChanged` (the signal behind it), timed from the inspector by emitting
it seven times with an app tab in front, 40 apps: **210 to 230 ms** before, **0 to 2 ms** after
the second fix. That cascade still runs, by design, whenever an app is opened, closed, installed or
removed, so the second fix is what removes the hitch when an app opens from home.

## Causes, in order of weight

1. **Every switch to an app tab re-announced the whole app list.**
   `UIPluginManager::setCurrentVisibleApp` (app/UIPluginManager.cpp:686) emitted
   `launcherAppsChanged` along with `currentVisibleAppChanged`, though no row of
   `launcherApps` depends on the app in front (`buildAppRow`, app/UIPluginManager.cpp:813). It
   has done so at least since the shell moved to `src/` (e7020a15). The shell calls it from
   its `currentKeyChanged` handler for every app tab (src/MainContainer.cpp:955), so every reader
   of the list re-ran before the new tab could paint: home's apps and tiles
   (src/Basecamp/Shell/NewTabPage.qml:71, 81, 318), Settings' home candidates
   (src/Basecamp/Shell/ContentViews.qml:145), the toasts, Activity and Notifications panels
   (NotificationToasts.qml:17, ActivityPanel.qml:30, NotificationsPanel.qml:29), home search
   (src/HomeSearch.cpp:44) and the Activity log (src/ActivityLog.cpp:38). Shell pages don't set
   the visible app, which is why they were fast.
2. **Each field read of a row rebuilt the whole list.** `backend.launcherApps` reaches QML as a
   sequence *reference* to the property (Qt 6): reading `row.name` calls the getter again, and the
   getter builds every row (a `QFile::exists` for each icon). Measured in the home engine with 40
   apps: 0.33 ms a field read, even through `slice()` or a row held in a variable; a JSON copy
   detaches it but costs 115 ms. Home sorts the list by name
   (NewTabPage.qml:73), a few hundred reads per evaluation: about 220 ms. Not the tiles: emptying
   both tile Repeaters, the search results' refresh, the feeds' `apps`, or `localeCompare` left the
   cascade at 210 to 230 ms; only not reading the list removed it (2 ms).
3. **First show of a view renders synchronously.** `QQuickWidget::showEvent` renders the scene
   before returning, inside `QStackedWidget::setCurrentWidget`
   (src/TabArea.cpp:1630). Package Manager's first visit spends 22 to 31 ms there; later visits
   1 to 6 ms. Settings and app views were already rendered during the restore.
4. **Small per-switch work, 3 ms in all:** `saveTabs()` writes the tab list to QSettings on every
   switch though switching doesn't change it (src/MainContainer.cpp:958), plus the notification
   and Activity badges and the shortcut rebind.

Ruled out: views are **not** destroyed on switch (a `QStackedWidget` keeps every tab's
`QQuickWidget`; hidden ones keep their scene graph, `isPersistentSceneGraph` default); no
`Loader` toggles; no QML recompile (QML is compiled once at load,
app/PluginLoader.cpp:677); **ui-host is not on the path**: a ui-host app's QML runs in Basecamp's
own process in the same kind of `QQuickWidget` (app/PluginLoader.cpp:650), only its backend is
remote, and no IPC happens on switch (its timings equal the in-process app's); no transition or
animation on the tab stack.

## Fixes, ranked

| # | Fix | Gain (measured / expected) | Risk | Guards |
|---|---|---|---|---|
| 1 | **Drop the stray `launcherAppsChanged`** from `setCurrentVisibleApp` (in) | app tab 245 → 7 ms at 40 apps; grows with apps installed | Low: no row reads the visible app; the sidebar highlight has its own signal | G6: removes work, no API |
| 2 | **Cache `launcherApps()` until it changes or the next event-loop turn** (in) | one list change 225 → 1 ms at 40 apps: opening an app from home, closing one, installs | Low: invalidated on the signal (first connection) and at the next turn, so a missed emit is stale for one turn at most | G4, G6: host only, no new API |
| 3 | Write the tab list only when it changed (`saveTabs`) | ~1 ms a switch, and a disk write less | Very low | — |
| 4 | Keep home's tiles when the list's content is unchanged (`apps` / `shownApps` by value) | removes the tile rebuild left on real list changes (not measured separately: after #2 the cascade is small) | Low to medium: `isLoaded` drives search rows' state | G5 |
| 5 | Pre-render a view on hover, or on the first idle after restore | Package Manager's first visit 33 → ~10 ms | Medium: renders views nobody may open (memory, battery) | — |
| — | Keep the last N tabs alive / cache remote frames | nothing to gain: views are already kept, and ui-host renders nothing | — | — |
| — | Async loading with a placeholder | nothing on switch (views exist); it belongs to app launch (#115, PR #112) | — | — |

## What is in this branch

- `tabs: a probe that times a tab switch (BASECAMP_TAB_TIMING)`: measurement only. Keep it for
  re-measuring, or drop it before anything goes upstream (G6).
- `apps: showing an app no longer rebuilds the launcher list`: fix 1.
- `apps: build the launcher list once per change, not once per row read`: fix 2.

Unit and QML tests: green on this branch (`nix build .#unit-tests`: 60 of 60, including `tab_area_test`; `nix build .#qml-tests`: passed). Neither fix adds a unit test: `UIPluginManager` has no test
harness (it needs LogosAPI and a core); the probe's numbers are the check.

## Prior art (logos-co/logos-basecamp)

- No issue or PR about tab-switch speed. Closest: #115 "Preload UI plugins in separate thread" and
  PR #112 "async load ui plugins" (load time, not switching); PR #410 (core deps loaded off the GUI
  thread).
- Hosting: PR #249 (QDockWidgets instead of MDI), #574 (QtWebView over the whole window in a
  `QQuickWidget` host), #560 and PR #526 (out-of-process render surfaces), PR #435 (UI plugins
  through logos-view-module-runtime). If views ever render out of process (#526), cause 3 and frame
  caching become relevant again.
- #582 (apps can't tell being left from minimised): an app that refreshes when its window shows
  would add its own cost to a switch; none of the measured apps do.

## Reproduce

```
BASECAMP_TAB_TIMING=1 <LogosBasecamp> --user-dir <profile>   # one TABSWITCH line a switch on stderr
```
The driver presses a tab with the inspector (`click` on `basecampium.tabs` at x = (i + 0.5) ×
width / count) and reads the newest `TABSWITCH` line; the cascade is timed with
`backend.launcherAppsChanged()` from `eval:`. Those scripts stay outside the tree.
