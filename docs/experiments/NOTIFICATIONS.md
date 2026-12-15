# Notifications on 0.4.1 (experiment spec note)

Fork branch `exp-0.4/polish`. The October `notifications` prototype (NOTIFICATIONS-SPEC,
ADR-042 to ADR-049), ported onto 0.4.1's intents and narrowed to one job.

## Decision (2026-12-11): the bell is merged into Activity

One tab-bar icon, **Activity**, replaces the bell and the old Activity button. Approved by
Alisher on 2026-12-11.

**Why.** One place for "what happened": a person had two icons, two panels and, on home, three
cards (Feed, Notifications, Activity) showing overlapping things, and every notification twice.
**Tiers keep urgency meaningful**: what is important (an app said so, and it is not seen or not
done yet) sits on top and is the only thing the badge counts; everything else (what apps
publish, activity, notifications seen or done, Basecamp's own events) is the feed below it,
which never lights the badge (since 2026-12-13, see the decision below). A
badge that counted feed rows would always be on and would stop meaning anything.

| Tier | What | Written by | Badge | Toast / desktop |
|---|---|---|---|---|
| **Important** | pinned notifications | apps, `basecamp.notifications.post` + `important: true` | counts the ones not seen | yes |
| **Feed** | published objects, activity, notifications seen or done, Basecamp's events | apps (`basecamp.objects.publish`), the host (`src/ActivityLog`) | never | never |

The app contract (🛡️ G7): `post` with `important` is the top tier, `post` without it and
`publish` / `retract` the feed. October had Basecamp post its own notices to the bell (the crash
notice with **Reopen**); here those are feed rows marked as Basecamp's, so the top only ever
holds what an app said.

## Decision (2026-12-13): important or activity, and actions

Asked by Alisher on 2026-12-13 after trying Node (demo): "Needs you" was the wrong word (a
transaction that went through is worth telling, but asks nothing of you), and the dot depended
on which tab was in front rather than on the event.

**How the platforms do it.** iOS and macOS: the app picks an interruption level (passive,
active, time-sensitive, critical) and owns its badge. Android: channels with an importance (min
to high), and the person can lower any channel. Windows: priority and scenario. Linux
(freedesktop): urgency low, normal, critical; critical stays until closed. Inboxes (GitHub,
Slack): read is not done. Three things are common to all of them: **the builder declares how
much it matters and the person can overrule it**; **important and actionable are separate**;
**the app clears what it posted once it is handled**, not the screen the person happens to be on.

**What is ours.** Apps are not reviewed by a store, so an app's "important" is a request
(🛡️ G1): the person, the per-app setting and the rate decide. Our important notifications go
on to the desktop, so a wrong one is loud twice. The events are money and keys (a failed
transfer, a voucher to claim, a node offline), and there is no server to push from: only a
running app can tell or clear anything.

**The rules.**

| The app sends | For | Toast + desktop | Dot + badge | Where | Clears |
|---|---|---|---|---|---|
| `post` (default) | activity: worth a line in the record | no | no | the feed, by time | nothing to clear |
| `post` + `important: true` | worth knowing even when you are elsewhere | yes | yes | **pinned on top** | seen: its tab opened, its row clicked, ✕ |
| `post` + `important: true` + `action: "Claim"` | you can do something about it | yes | yes | pinned, with the button | done: ✕, or the app posts again with the same `tag` (resolved) |

- **Seen is not done.** The dot means *new*: opening the app's tab, clicking the row or the
  toast clears it. A pinned row with an action stays pinned after it is seen, until the person
  dismisses it or the app resolves it (posts the outcome under the same `tag`: "Claimed 2
  vouchers", "Back online"). Info without an action is done once seen and moves into the feed.
- **The action button opens the app** (like a click on the row). The app shows the thing to act
  on; Basecamp does not run the app's action itself.
- `level` (info, success, warning, error) is the tone: colour and icon, and warning or error
  toasts stay until closed. It no longer decides where a notification goes.
- **The person decides** (Settings › Notifications, per app): **Important and activity**
  (default), **Activity only** (its important ones arrive as activity: no toast, no dot, not
  pinned), **Off** (nothing, as today). The app still gets `ok` either way.
- **Over budget**, an important one is kept as activity rather than dropped: 5 important per app
  per minute, 30 in all.
- **Wording.** No "Needs you". Pinned rows sit on top (untinted since 2026-12-13) under
  **Important · N**; an empty top says nothing. Actions read as verbs on a button.

**For builders, in one paragraph.** Post everything worth a line in the record. Add
`important: true` if the person would want to hear it even while in another app or outside
Basecamp: a transfer confirmed or failed, a node going offline, a reward ready, a direct message.
Add `action` only when there is something to do, and say it in one verb ("Claim", "Retry",
"Reply"). Give anything that can change a `tag`, and post the outcome under the same tag when it
is handled. Never important: progress (epoch started, block proposed, syncing), anything the
person just did in your app in front of them, reminders to come back (ADR-047).

| Example | important | action | tag | resolved by |
|---|---|---|---|---|
| Transfer confirmed | yes | — | `tx-<id>` | (done when seen) |
| Transfer failed | yes | Retry | `tx-<id>` | the retry confirming, same tag |
| Leader reward to claim | yes | Claim | `vouchers` | "Claimed N", same tag |
| Node offline | yes (warning) | Open | `node-state` | "Back online", same tag |
| Node back online | yes | — | `node-state` | — |
| New direct message | yes | Reply | `chat-<peer>` | reading it in the app |
| Epoch started, block proposed | no | — | — | — |

Settled forward, not silently: the contract below gains `important` and `action`; until now
every post was important, and after this an app that sends neither is activity. Every demo and
test app moved with it (🛡️ G7: both sides together): Node (demo) (`demos/node_stub`), Station
Finder (`tests/fixtures/intents/notify_demo`), and Stub Wallet and Stub Chat
(basecamp-experiments, `experiments/objects-stubs`, branch `notifications-importance`).
Built and checked 2026-12-13 (unit and QML tests; a headless run with all four apps).

## Contract: `basecamp.notifications.post` (🛡️ G7)

A new `basecamp.*` intent between independently shipped apps and Basecamp. Settle it before
anyone ships against it.

- **Declare** in the app's `metadata.json`: `"uses": [{ "intent": "basecamp.notifications.post" }]`.
  Undeclared → `not_declared` (the broker's own gate).
- **Request** `{ title, body?, level?, tag?, important?, action? }`:
  - `title` string, 1 to 60 chars after trimming (two lines at most in the panel);
  - `body` string, ≤ 120 (three lines at most). The limits are what Activity shows in full at
    its 400 px width, so nothing an app says is cut off; longer is `bad_request` (since
    2026-12-13, was 80 and 300). Write the title as the fact ("Received 0.0150 BTC") and the
    body as the one detail that matters ("In your Savings account"), not a paragraph;
  - `level` one of `info` (default), `success`, `warning`, `error`;
  - `tag` string, ≤ 64. Same app + tag replaces the earlier one (and so resolves it);
  - `important` bool, default `false` (activity);
  - `action` string, ≤ 24, a verb; only with `important: true`, else `bad_request`.
  - Unknown keys are ignored (an older Basecamp stays compatible with a newer app).
- **Answer** `ok` + `{ id }`. Errors in the host vocabulary: `bad_request` (shape or limits),
  `failed` (over the rate), `not_declared`, `unavailable` (no Basecamp to take it).
- **A switched-off app still gets `ok`.** A sender must not learn the person's settings.
- Provided by the shell (`main_ui`), serviced in C++, no chooser, no dialog. **Not navigation**
  (it moves nobody), **not web-reachable** (a `logos://` / `basecamp://` link can't post one).
  Apps can't provide it: `basecamp.*` is reserved.
- With intents_module, a request from an app with a backend goes through at once rather than
  waiting for a click in the app (the module's attention rule): it asks nobody anything.

## Host-only fields (🛡️ G1)

Set by Basecamp, never read from the request: `app` (the requester the broker attests; an
app's backend is shown as its app), `icon` (that app's package icon), `id`, `time`, `read`
(seen), `open` (an action not done), `pinned`. `important` as stored is Basecamp's answer, not
the app's: the person's setting and the rate can turn it into activity.
A request carrying `app`, `icon` or `id` is not an error; those keys are ignored. Text is plain
(`Text.PlainText` in every view, escaped for the desktop), no links, images or markup.

## Limits

Per app per minute: 5 important (more arrive as activity), 30 in all (then `failed`). The newest
50 kept, in memory only (gone after a restart).
Everything stays on this device.

## Real events only (ADR-047)

Notifications say something happened in the app. Not for: re-engagement ("you haven't
opened…"), marketing or rating prompts, made-up urgency, repeating the same thing instead of
using `tag`. Review enforces it for now; the per-app switch is the person's backstop.

## Core modules, module state and intent buttons (prototype, 2026-12-15)

Branch `exp-0.4/rln-notifications`, for the RLN membership proposal (an RLN membership problem
reaches the person through a notification whose button asks for `rln.membership.get`). Prototype:
the poster is a stub (`experiments/rln-notifications/`).

**State is primary; the notification is one view of it.** A core module that declares

```json
"basecamp_state": { "method": "getMembershipState", "event": "membershipStateChanged" }
```

is read by Basecamp once it is loaded (so a state it reached before anyone listened still
shows: a late starter, a missed event, a restart) and heard on every change after
(`app/ModuleStateNotices`). The state is JSON in the module's own words:
`{ status, reason?, notify: important|activity|none, title, body?, intent?, label?, params? }`.
Basecamp keeps one notification per module under one tag: `important` is a toast with a button
asking for `intent` (with `params`), `activity` a quiet row, `none` clears it. The same words twice
show nothing new. Basecamp knows nothing about what the module does; `status` and `reason` are for
the module's other readers (a chat app's backend, which can poll the same method).
The sender is the module that was read (never a field of the state), shown by its own
`display_name`; Settings › Notifications lists it with the same switch as an app.

**Or the module posts itself** (`basecamp.notifications.post` through `intents_module`, declared in
its `uses`): already taken without the click rule (`kServiceIntents` in `IntentsModuleHost`),
since a notification opens nothing. Both are built; the stub's `postOwnNotification()` is this
path. Recommended: derived from state, because a consumer that starts late or misses an event
still shows the truth, the module needs no idea of Basecamp, and clearing is the state changing,
not a second message the module must remember to send.

**A button that asks for an intent.** `action` may be `{ label, intent, params? }` instead of a
label. Clicking it makes Basecamp ask for `intent` itself (`shell_request`, under its own name, the
person's click behind it), so it opens like any request Basecamp makes: one provider opens at once,
several show the chooser with who published each. The notification stays pinned until its sender
clears it (`clear: true` with its `tag`, or a state whose `notify` is `none`). The rule (🛡️ G1, G2),
checked when posted and again on the click: never `basecamp.*` (nor the platform's reserved
names), only an intent something installed or in the catalog provides; otherwise the whole
notification is refused (`bad_request`), nothing shown. Basecamp adds the intent to the `uses` it
declares to `intents_module` the first time a button asks for it.

**Which broker.** The button goes through `intents_module`, so it reaches the apps whose
*backend* provides the intent (`"backend": "module"`, `provides` in the app's metadata, built with
the builder that emits the `deliver()` glue). An app that only declares it for its screen (the
QML path) is not reachable from there, and the other way round (app-to-app-intents.md §9). The
membership apps answer as backend-module apps: rln_ui (`rln-membership-intent` branch of
rln-basecamp) and the stub `keycard_membership_stub`.

| Part | File |
|---|---|
| Module state → notification | `app/ModuleStateNotices.{h,cpp}`, `MainUIBackend::syncModuleStates`; `tests/module_state_notices_test.cpp` |
| Intent button, clear by tag, sender name | `NotificationCenter::post` (`action` map, `clear`, `senderName`), `activateAction`; `tests/notification_center_test.cpp` |
| The rule and the request | `MainUIBackend::notificationActionRule`, `raiseNotificationIntent`; `IntentRegistry::installedProvides`, `isReservedIntent` |
| Shell `uses` for buttons | `ShellIntents::moduleDeclaration(..., extraUses)` |
| Names in the views | `Feed.sourceOf(app, apps, senderName)` (same clash guard as apps), `NotificationCard.qml` |
| Stubs | `experiments/rln-notifications/` (`rln_notify_stub` core module, `keycard_membership_stub` app) |
| Late start, for a test | `BASECAMP_STATE_WATCH_DELAY_MS` delays the first read |

Not done: the desktop hand-off's button still opens the sender (no intent); a pending list for
requests; the state contract is a proposal to agree with the RLN module's owner (payload of
`rln.membership.get`, which module owns the state).

Seen in the headless run (2026-12-15): the chooser says "main_ui wants to rln.membership.get." and
offers "Never allow this app to ask for this" for Basecamp itself, where it should say "Basecamp"
and drop that choice; providers get `main_ui` as the requester. At 390 the toast's button sits on
the bottom bar with its lower edge cut.

## Presentation

- **Activity button** in the tab bar (desktop, tablet), right of the tabs; at phone width in the
  one bar where the bell was, between the app pill and the apps count. Its badge is the number of
  important notifications not seen yet, nothing else; no badge when there are none.
- **Activity panel**: the button opens it on the right edge under the tab bar, 400 px (phone: the
  page above the one bar). A press outside, Esc or Back closes it. On top **Important · N**: the
  pinned notifications, newest first (no tint: tried and dropped 2026-12-13, the heading and the dot are enough), a dot on the ones not seen yet, the action's button
  where there is one (it opens the app), and ✕ (**Dismiss**: done, it moves down into the feed)
  and **Clear** (all of them done). Nothing pinned: no heading. Under it **Earlier**: the feed with one row of
  pills, dragged sideways when they don't fit, the edge with more fading out ([OBJECTS.md](OBJECTS.md#feed)), where a notification has ✕
  (**Remove**: gone). Opening the panel sees nothing: ✕, Clear, a click or the app's own
  tab do.
- **A row and a toast look the same** (2026-12-13): the sender's tile and name (no kind word
  such as "Notification" or "Transaction": the pills say the kind), the title and the body in
  one text size (the title heavier, the body in the secondary colour, never red for an error),
  the action as a small secondary button under the text, and ✕ in the top-right corner with the
  time under it. A toast's time reads "just now".
- **Home**: one Activity card with the same two tiers, compact (no pills).
- **Toasts**: one stack for everything that toasts (decided 2026-12-13): an app's important
  notifications (`posted`; never activity or a published object), with the action's button when
  it has one, and Basecamp's own notices, shown with Basecamp's mark: "Switching to <app>" (an
  intent answered by a remembered choice), "Blocked" (a refused request, once per app and intent
  a session, with **Manage**, which opens the rule in Settings › Intents) and "Link could not be
  opened" (an error). Before, those three were separate toasts at the bottom right. Top
  right under the bar, up to 3, newest on top; phone: one, above the bar. `info` and `success` go
  after 6 s (not while pointed at); `warning` and `error` stay until closed. Not shown for the app
  whose tab is in front, unless warning or error, nor while the panel is open. A toast goes when
  its notification is seen anywhere; ✕ on a toast only closes the toast.
- **Tab dot** on the icon of a tab whose app has important ones not seen yet. Looking at the tab
  (current, Basecamp in front) sees them: info moves into the feed, one with an action stays
  pinned without its dot.
- **Clicking** a notification or its action (toast, panel, home card, desktop) opens its app and
  sees it; an action stays pinned until done.
- **Desktop**: while Basecamp is in the background, also to the desktop's notification centre
  (Linux, `org.freedesktop.Notifications`), "<App>: <title>", important ones only. Back in
  Basecamp, or seen or removed there, the desktop copies are withdrawn. Settings › Notifications ›
  **Show on the desktop**.
- **Settings › Notifications**: every installed app that declares the intent, with **All**,
  **Activity only** or **Off**; remembered. Off removes what it posted and drops what comes next.
- **A switched-off app's notifications do not land in the feed either** (decided 2026-12-11).
  The switch means "this app stops telling me things"; a notification kept quietly in the feed
  would still be the app talking, and the app still gets `ok` (it must not learn the setting).
  What the app *publishes* (`basecamp.objects.publish`) is a separate channel with its own
  switch in the store (`ObjectStore::setEnabled`) and stays in the feed.

## Where

| Part | File |
|---|---|
| Store, weights, seen vs done, limits, mutes, quiet | `app/NotificationCenter.{h,cpp}` (`isPinned`, `markRead`, `done`, `doneAll`, `setQuiet`), `tests/notification_center_test.cpp` |
| Intent | `app/ShellIntents.h` (`kNotificationsPostIntent`, `kServiceIntents`), `MainUIBackend::postNotification`, `IntentsModuleHost` (no attention wait) |
| Apps for Settings | `IntentRegistry::modulesUsing`, `backend.notificationApps` (`mode`), `setNotificationsMode` |
| Desktop hand-off | `app/DesktopNotifier.{h,cpp}` (Linux, when Qt6::DBus is found) |
| Activity button, badge, tab dots | `src/TabArea` (`ActivityButton`, `setActivityCount`, `setAttention`), `tests/tab_area_test.cpp` |
| Toasts (apps' and Basecamp's) | `src/Basecamp/Shell/NotificationToasts.qml` (`add`, `notice`), `NotificationCard.qml` (action, Basecamp's mark); `tests/qml/tst_Notifications.qml` |
| Panel, home card (two tiers) | `src/Basecamp/Shell/ActivityPanel.qml`, `AppFeed.qml`, `FeedRow.qml` (action, ✕ and time), `Feed.js` (`pinned`), `NewTabPage.qml`; `tests/qml/tst_Feed.qml` |
| Toasts | `src/Basecamp/Shell/NotificationToasts.qml`, `NotificationCard.qml`, `MainContainer::setupNotifications`; `tests/qml/tst_Notifications.qml` |
| Seen, done, removed | `NotificationCenter::markRead` / `markAppRead` (seen), `done` / `doneAll` (pinned → feed), `dismiss` (gone), `activate` (open + seen); `app/HomeFeed` skips pinned ones |
| Settings page | `src/Basecamp/Settings/NotificationsView.qml` |

## Open

- Asking the first time an app sends something important ("Allow Node to send important
  notifications?"), as iOS does; today the per-app setting is the only gate.
- The action reaching the app: the button opens the app; telling it which notification (so it
  can jump to the claim) needs a route in the request.
- Snooze ("remind me in an hour") for pinned ones.

- A backend (C++) poster: today a backend can request it through intents_module; nothing else.
- macOS and Windows desktop hand-off.
- Owner upstream: a shell intent (`basecamp.*`) or a platform one (`logos.notifications.*`)
  that a mobile frontend would implement too.
