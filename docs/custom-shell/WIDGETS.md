# Home widgets that apps provide (spec v0)

Draft 2026-12-16. Replaces the built-in node widgets (Logos Nodes, Mining, Epoch), which read
and drive core modules from the shell. Worked example: Receiver's **Now playing**
([below](#example-receiver-now-playing)).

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
- *To verify (G8):* that the package tools keep a top-level `widgets` key in the installed
  manifest. If not, the same list goes in the `provides` entry's `params`.

## 2. Update: `basecamp.widgets.update` (🛡️ G7)

Request `{ widget, state }` → `ok`. `widget` must be one the app declared, else `bad_request`.
`state` is one template, **glance**; every key optional:

| Key | Type, limit | Drawn as |
|---|---|---|
| `status` | `{ text ≤ 16, tone: neutral \| good \| warning \| bad }` | a chip, top right |
| `headline` | string ≤ 40 | the big line |
| `detail` | string ≤ 80 | one line under it, secondary colour |
| `rows` | ≤ 4 × `{ title ≤ 40, subtitle ≤ 60, trailing ≤ 16 }` | a short list |
| `actions` | ≤ 2 × `{ id ≤ 24, label ≤ 16 }` | buttons at the bottom; a verb each |

- Longer text or more items is `bad_request` (nothing is cut silently). Unknown keys are ignored.
- Text is plain. No links, images, colours or markup: tone is the only styling an app picks.
- **Host-only:** the app's tile and installed name on the card, `updated` time. Never from the
  request.
- **Rate:** at most one update a second per widget; faster ones are merged (the newest wins,
  still `ok`). 30 a minute per app in all, then `failed`.
- **Memory only.** After a restart, or while the app isn't running, the card says
  "Open <App> to see this" with an **Open** button, not an old state passed off as current (G8).
- Errors: `bad_request`, `failed`, `not_declared`, `unavailable`.

## 3. Taps

- **The card** (outside its buttons) opens the app.
- **A button** sends `home.widget.action { widget, action }` to **that app only** (no chooser,
  no other provider, 🛡️ G1). The button shows a busy state until the app answers (10 s at most);
  on `failed` the card shows "Couldn't <label>" for a few seconds. The app then posts a new state.
- Not navigation: the app's tab is not brought to front.
- **Only Basecamp sends it.** The broker refuses `home.widget.action` from any other
  requester, and Basecamp sends it with the requester name `basecamp`; an app also checks the
  name and answers `not_allowed` to anyone else (a second line, if the first ever slips).
- **Rule for builders:** a button only for something cheap and undoable (Play, Stop, Refresh,
  Mute). Anything that moves value, signs or deletes opens the app instead, where it is confirmed
  (🛡️ G2). Mining's Claim becomes "Open to claim". Review checks this.

## 4. The shell

- **Add widget** lists Basecamp's own widgets (Welcome, Recent apps, Activity, All apps,
  Resources), then every installed app's declared widgets with the app's icon and name.
- **The card's chrome** belongs to the shell: app tile + installed name + widget title, a ⋯ menu
  (Open <App>, Remove). The glance template inside uses design-system components only (G5).
- Size: `third` or `twoThirds` of the grid; height from content in quarter rows (the grid's rule).
- An app uninstalled: its cards go. An app that stops declaring a widget: that card goes.

## 5. Host and shell parts

| Host (`app/`) | Shell |
|---|---|
| `WidgetStore`: declared widgets per installed app, validation, rate, memory; the update intent; sending `home.widget.action` | the glance card, the empty state, Add widget's list, busy and failed states |

Tests: store (validation, limits, merge, undeclared, uninstall), the action goes only to the
owning app, QML for the card in each state.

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

## Moving the node widgets

| Old built-in widget | Becomes |
|---|---|
| Logos Nodes | one widget per app: Blockchain, Chat (Messaging), Storage each publish their node's state |
| Mining | Blockchain app widget; Start/Stop mining as buttons, Claim as "Open to claim" |
| Epoch | Blockchain app widget, no buttons |
| Resources | stays Basecamp's (it is Basecamp's own data) |

The host code behind them (`NodeStatus`, `NodeStates`) leaves the shell.
