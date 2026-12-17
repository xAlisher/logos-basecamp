# Home widgets that apps provide (spec v0)

Draft 2026-12-16. **Implemented in test build 5** (2026-12-17, commit `32724ceb`):
https://github.com/xAlisher/basecamp-experiments/releases/tag/basecamp-shell-5. Where this spec
left a point open, the build made a choice; they are listed in
[Decisions the implementation made](#decisions-the-implementation-made) and folded into the
sections below.

Replaces the built-in node widgets (Logos Nodes, Mining, Epoch), which read and drive core
modules from the shell (not moved yet, see [the end](#moving-the-node-widgets)). Worked
examples: Receiver's **Now playing** ([below](#example-receiver-now-playing)) and the
**Counter (demo)** app in build 5's starter pack.

## The idea

An app tells Basecamp what its widget should **show**; the shell **draws** it with its own
design-system templates. The app ships no QML into the shell and the shell calls no module of
the app. Same model as iOS widgets and Android's remote views: data in, taps out.

Why this shape:

- **The shell stays thin and safe.** No app code runs in the shell's process, and a widget
  can't look like Basecamp or another app (🛡️ G1, G5).
- **The app owns its actions.** Play, Stop, Claim run in the app, with the app's own checks.
- **Any shell can draw it.** Tabs, Desktop and later shells get the same data.

## 1. Declare (metadata.json)

```json
"uses":     [ { "intent": "basecamp.widgets.update" } ],
"provides": [ { "intent": "home.widget.action" } ],
"widgets":  [ { "id": "now-playing",
                "title": "Now playing",
                "description": "The station you're listening to, with Play and Stop.",
                "size": "third" } ]
```

- `widgets` lists what **Add widget** offers, even before the app has run. `id` 1-32
  chars `[a-z0-9-]`, `title` ≤ 24, `description` ≤ 80, `size` `third` (default) or `twoThirds`.
  At most 4 widgets per app.
- `home.widget.action` only if a widget has buttons.
- Basecamp reads `widgets` from the installed **`metadata.json`**, like `uses` and `provides`.
  Checked: a packaged `.lgx` keeps the top-level `widgets` key in
  `variants/<platform>/metadata.json` (Receiver 0.5.8's widget build); `manifest.json` does
  not carry it, and nothing reads it there.
- A declaration that breaks a rule is skipped and logged, the others stay. A fifth widget and
  beyond are not offered. `widgets` that is not a list offers none.
- Only an app that lists `basecamp.widgets.update` in `uses` has its widgets offered.

## 2. Update: `basecamp.widgets.update` (🛡️ G7)

Request `{ widget, state }` → `ok`. `widget` must be one the app declared, else `bad_request`;
an app that declares no widgets at all gets `not_declared`. `state` is one template,
**glance**; every key optional:

| Key | Type, limit | Drawn as |
|---|---|---|
| `status` | `{ text ≤ 16, tone: neutral \| good \| warning \| bad }` | a chip, top right |
| `headline` | string ≤ 40 | the big line |
| `detail` | string ≤ 80 | one line under it, secondary colour |
| `rows` | ≤ 4 × `{ title ≤ 40, subtitle ≤ 60, trailing ≤ 16 }` | a short list |
| `actions` | ≤ 2 × `{ id ≤ 24, label ≤ 16 }` | buttons at the bottom; a verb each |

- Longer text or more items is `bad_request` (nothing is cut silently). Unknown keys are ignored.
- Required inside the template: a `status` needs both `text` (1-16) and `tone`; a row needs a
  `title`; an action needs `id` and `label`, and two actions may not share an `id`.
- `actions` only from an app that provides `home.widget.action`; otherwise the whole update is
  `bad_request`, so a card never shows a button nobody answers.
- Text is plain and one line: no control characters or line breaks. No links, images, colours
  or markup: tone is the only styling an app picks.
- **Host-only:** the app's tile and installed name on the card, `updated` time. Never from the
  request. The app is the requester the broker attests, never a field of the payload; a link
  (a `basecamp://` URL) is never one, and gets `bad_request`.
- **Rate:** at most one update a second per widget; faster ones are merged (the newest wins,
  still `ok`). 30 a minute per app in all, then `failed`. The 30 count **accepted** updates,
  merged ones included; a refused update does not count.
- **Send only on change.** Compare the new glance with the last one sent and skip it if equal.
  An app that sends on every change of its inputs reaches the cap quickly (Receiver's branch
  did, with a long station list).
- **Memory only.** After a restart, or while the app isn't running, the card says
  "Open <App> to see this" with an **Open** button, not an old state passed off as current (G8).
  So an app sends its glance once at start, then on change.
- Errors: `bad_request`, `failed`, `not_declared`, `unavailable`. A Basecamp without widgets
  answers `not_declared` or `unavailable`: ignore both.

## 3. Taps

- **The card** (outside its buttons) opens the app.
- **A button** sends `home.widget.action { widget, action }` to **that app only** (no chooser,
  no other provider, 🛡️ G1). The card's buttons are disabled with a spinner until the app
  answers (10 s at most); one action per widget at a time. **Any** answer that is not `ok`, or
  no answer in 10 s, shows "Couldn't <label>" on the card for 4 seconds. The app then posts a
  new state.
- The app must be running: a stopped app gets `unavailable` (so "Couldn't <label>") and is
  **not** started for it. Its card shows the placeholder anyway, without buttons.
- Not navigation: the app's tab is not brought to front.
- **Only Basecamp sends it.** The broker refuses `home.widget.action` from any other
  requester, and Basecamp sends it with the requester name `basecamp`, through the same
  in-process broker as any intent (declared `params` are still checked); an app also checks the
  name and answers `not_allowed` to anyone else (a second line, if the first ever slips).
- **Rule for builders:** a button only for something cheap and undoable (Play, Stop, Refresh,
  Mute). Anything that moves value, signs or deletes opens the app instead, where it is confirmed
  (🛡️ G2). Mining's Claim becomes "Open to claim". Review checks this.

## 4. The shell

- **Add widget** (in Edit home) lists Basecamp's own widgets, then every installed app's declared
  widgets as "<widget title> · <app name>", those not on home yet.
- **The card's chrome** belongs to the shell: app tile + widget title + installed name, the
  status chip, a ⋯ menu with text items only (Open <App>, Remove), and "Updated hh:mm". The
  glance template inside uses design-system components only (G5).
- Size: `third` or `twoThirds` of the grid; height from content in quarter rows (the grid's rule).
- An app uninstalled, or a widget no longer declared: the card is **hidden, not deleted**. Its
  place stays in the saved home layout, so it comes back if the app is installed again.

## 5. Host and shell parts

| Host (`app/`) | Shell |
|---|---|
| `WidgetStore`: declared widgets per installed app, validation, rate, memory; the update intent; sending `home.widget.action` | the glance card, the empty state, Add widget's list, busy and failed states |

Tests: store (validation, limits, merge, undeclared, uninstall), the action goes only to the
owning app, QML for the card in each state. In build 5: `tests/widget_store_test.cpp`,
`tests/intent_broker_test.cpp` (the targeted send), `tests/intent_registry_test.cpp`,
`tests/shell_intents_test.cpp`, and `tests/qml/tst_NewTabPage.qml`, `tst_HomeGrid.qml`.

## Decisions the implementation made

Where v0 was open, build 5 took the conservative reading. Each is in the sections above; here
in one list for review.

| Question | Build 5 |
|---|---|
| Update for a widget id the app did not declare | `bad_request` |
| Update from an app that declares no widgets | `not_declared` |
| A `status` with only text, or only tone | refused: a status needs `text` and `tone` |
| Buttons from an app that doesn't provide `home.widget.action` | the update is `bad_request` |
| What the 30-a-minute cap counts | accepted updates (merged ones too), not refused ones |
| When a button shows "Couldn't <label>" | any answer that is not `ok`, or 10 s without one |
| A button for an app that is not running | `unavailable`; the app is not started |
| Who the app sees as requester | `basecamp`, via the in-process broker |
| A card whose app is uninstalled | hidden, not deleted from the home layout |
| The ⋯ menu | text items only, no icons |
| How often an app sends | only when the glance changes (Receiver must adopt this) |

## Example: Receiver "Now playing"

Receiver (receiver_ui, a radio listener over Logos Messaging) publishes one widget.

| Receiver is | status | headline | detail | rows | actions |
|---|---|---|---|---|---|
| node not ready | Offline · bad | Not connected | Messaging node is starting | - | - |
| stopped | Stopped · neutral | Not playing | 6 stations live | up to 3 pinned stations: name, Live/Offline | Play (last station, if any) |
| connecting | Connecting · warning | Lo-fi Lagoon | Can take a minute | - | Stop |
| playing | Live · good | Lo-fi Lagoon | Buffer 8 s | - | Stop |

Code: xAlisher/receiver-basecamp branch `widget-now-playing` (`src/qml/NowPlayingWidget.js`
pure state → glance, `Main.qml` wiring, `tests/qml-js/now_playing_widget.test.mjs`).
Play shows only once a station was played this session (nothing to guess at, G8).

Actions: `play` plays the last station played this session, `stop` stops. Both are what
Receiver's own buttons do. Updates follow `nowPlaying`, `playbackLive`, `buffering`,
`stationsJson` and `nodeReady`, debounced to 500 ms.

Known: the branch sends after every change of those inputs, even when the glance is the same,
and a long, busy station list takes it to the 30-a-minute cap. It should keep the last glance
sent and skip equal ones (§2).

## Example: Counter (demo)

A QML-only test app in build 5's starter pack (`widget_demo`): one widget `counter`, Add one and
Reset as buttons, a switch in the app that makes the next button answer `failed` (to see
"Couldn't Add one"). It sends only on change. Its `metadata.json` is the smallest complete
declaration: `uses` `basecamp.widgets.update`, `provides` `home.widget.action` with
`widget` and `action` params, and one `widgets` entry.

## Moving the node widgets

Not done in build 5: Logos Nodes, Mining and Epoch are still Basecamp's built-in widgets.

| Old built-in widget | Becomes |
|---|---|
| Logos Nodes | one widget per app: Blockchain, Chat (Messaging), Storage each publish their node's state |
| Mining | Blockchain app widget; Start/Stop mining as buttons, Claim as "Open to claim" |
| Epoch | Blockchain app widget, no buttons |
| Resources | stays Basecamp's (it is Basecamp's own data) |

The host code behind them (`NodeStatus`, `NodeStates`) leaves the shell.
