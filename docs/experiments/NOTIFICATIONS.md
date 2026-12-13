# Notifications on 0.4.1 (experiment spec note)

Fork branch `exp-0.4/polish`. The October `notifications` prototype (NOTIFICATIONS-SPEC,
ADR-042 to ADR-049), ported onto 0.4.1's intents and narrowed to one job.

## Decision (2026-12-11): the bell is merged into Activity

One tab-bar icon, **Activity**, replaces the bell and the old Activity button. Approved by
Alisher on 2026-12-11.

**Why.** One place for "what happened": a person had two icons, two panels and, on home, three
cards (Feed, Notifications, Activity) showing overlapping things, and every notification twice.
**Tiers keep urgency meaningful**: what needs the person (an unread notification) sits on top
and is the only thing the badge counts; everything else (what apps publish, notifications
already read, Basecamp's own events) is the feed below it, which never lights the badge. A
badge that counted feed rows would always be on and would stop meaning anything.

| Tier | What | Written by | Badge | Toast / desktop |
|---|---|---|---|---|
| **Needs you** | unread notifications | apps, `basecamp.notifications.post` | counts them | yes |
| **Feed** | published objects, read notifications, Basecamp's events | apps (`basecamp.objects.publish`), the host (`src/ActivityLog`) | never | never |

The app contract is unchanged (🛡️ G7): `post` is the needs-you tier, `publish` / `retract`
the feed. October had Basecamp post its own notices to the bell (the crash notice with
**Reopen**); here those are feed rows marked as Basecamp's, so "needs you" only ever holds
what an app said.

## Contract: `basecamp.notifications.post` (🛡️ G7)

A new `basecamp.*` intent between independently shipped apps and Basecamp. Settle it before
anyone ships against it.

- **Declare** in the app's `metadata.json`: `"uses": [{ "intent": "basecamp.notifications.post" }]`.
  Undeclared → `not_declared` (the broker's own gate).
- **Request** `{ title, body?, level?, tag? }`:
  - `title` string, 1 to 80 chars after trimming;
  - `body` string, ≤ 300;
  - `level` one of `info` (default), `success`, `warning`, `error`;
  - `tag` string, ≤ 64. Same app + tag replaces the earlier one.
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
app's backend is shown as its app), `icon` (that app's package icon), `id`, `time`, `read`.
A request carrying `app`, `icon` or `id` is not an error; those keys are ignored. Text is plain
(`Text.PlainText` in every view, escaped for the desktop), no links, images or markup.

## Limits

5 per app per minute (then `failed`), the newest 50 kept, in memory only (gone after a restart).
Everything stays on this device.

## Real events only (ADR-047)

Notifications say something happened in the app. Not for: re-engagement ("you haven't
opened…"), marketing or rating prompts, made-up urgency, repeating the same thing instead of
using `tag`. Review enforces it for now; the per-app switch is the person's backstop.

## Presentation

- **Activity button** in the tab bar (desktop, tablet), right of the tabs; at phone width in the
  one bar where the bell was, between the app pill and the apps count. Its badge is the number of
  unread notifications ("needs you"), nothing else; no badge when nothing needs you.
- **Activity panel**: the button opens it on the right edge under the tab bar, 400 px (phone: the
  page above the one bar). A press outside, Esc or Back closes it. On top **Needs you · N**: the
  unread notifications, newest first, each with ✕ (**Dismiss**: it is read and moves down into
  the feed as a normal row) and **Dismiss all**; "Nothing needs you right now." when empty. Under
  it **Earlier**: the feed with one row of pills, the rest under **More** ([OBJECTS.md](OBJECTS.md#feed)), where a
  read notification has ✕ (**Remove**: gone). Opening the panel reads nothing: only ✕, Dismiss
  all, a click or the app's own tab do.
- **Home**: one Activity card with the same two tiers, compact (no search or pills; the "needs
  you" heading only shows while something does).
- **Toasts**: only for the needs-you tier (`posted`), never for a published object. Top right
  under the bar, up to 3, newest on top; phone: one, above the bar. `info` and `success` go after
  6 s (not while pointed at); `warning` and `error` stay until closed. Not shown for the app whose
  tab is in front, unless warning or error, nor while the panel is open. A toast goes when its
  notification is read anywhere; ✕ on a toast only closes the toast (it still needs you).
- **Tab dot** on the icon of a tab whose app has unread notifications. Looking at the tab (current,
  Basecamp in front) reads them: they move into the feed.
- **Clicking** a notification (toast, panel, home card, desktop) opens its app and reads it: it
  stays in the feed as what happened (it used to be removed).
- **Desktop**: while Basecamp is in the background, also to the desktop's notification centre
  (Linux, `org.freedesktop.Notifications`), "<App>: <title>", for the needs-you tier only. Back in
  Basecamp, or read or removed there, the desktop copies are withdrawn. Settings › Notifications ›
  **Show on the desktop**.
- **Settings › Notifications**: every installed app that declares the intent, with a switch.
  Off removes what it posted and drops what comes next; remembered.
- **A switched-off app's notifications do not land in the feed either** (decided 2026-12-11).
  The switch means "this app stops telling me things"; a notification kept quietly in the feed
  would still be the app talking, and the app still gets `ok` (it must not learn the setting).
  What the app *publishes* (`basecamp.objects.publish`) is a separate channel with its own
  switch in the store (`ObjectStore::setEnabled`) and stays in the feed.

## Where

| Part | File |
|---|---|
| Store, limits, mutes | `app/NotificationCenter.{h,cpp}`, `tests/notification_center_test.cpp` |
| Intent | `app/ShellIntents.h` (`kNotificationsPostIntent`, `kServiceIntents`), `MainUIBackend::postNotification`, `IntentsModuleHost` (no attention wait) |
| Apps for Settings | `IntentRegistry::modulesUsing`, `backend.notificationApps`, `setNotificationsEnabled` |
| Desktop hand-off | `app/DesktopNotifier.{h,cpp}` (Linux, when Qt6::DBus is found) |
| Activity button, badge, tab dots | `src/TabArea` (`ActivityButton`, `setActivityCount`, `setAttention`), `tests/tab_area_test.cpp` |
| Panel, home card (two tiers) | `src/Basecamp/Shell/ActivityPanel.qml`, `AppFeed.qml`, `Feed.js` (`needsYou`), `NewTabPage.qml`; `tests/qml/tst_Feed.qml` |
| Toasts | `src/Basecamp/Shell/NotificationToasts.qml`, `NotificationCard.qml`, `MainContainer::setupNotifications`; `tests/qml/tst_Notifications.qml` |
| Read vs removed | `NotificationCenter::markRead` / `markAllRead` (needs you → feed), `dismiss` (gone), `activate` (open + read); `app/HomeFeed` skips unread ones |
| Settings page | `src/Basecamp/Settings/NotificationsView.qml` |

## Open

- A backend (C++) poster: today a backend can request it through intents_module; nothing else.
- macOS and Windows desktop hand-off.
- Owner upstream: a shell intent (`basecamp.*`) or a platform one (`logos.notifications.*`)
  that a mobile frontend would implement too.
