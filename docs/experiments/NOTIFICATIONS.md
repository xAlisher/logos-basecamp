# Notifications on 0.4.1 (experiment spec note)

Fork branch `exp-0.4/polish`. The October `notifications` prototype (NOTIFICATIONS-SPEC,
ADR-042 to ADR-049), ported onto 0.4.1's intents and narrowed to one job.

## The split: bell vs Activity

| | Bell (notifications) | Activity |
|---|---|---|
| Who writes it | **apps**, through `basecamp.notifications.post` | **Basecamp only** (host events the shell already hears) |
| What | "New station", "Sync failed" | installs, updates, removals, an app that stopped, offline |
| Where it lives | host: `app/NotificationCenter` (`backend.notifications`) | shell: `src/ActivityLog` |
| Switch off | per app, Settings › Notifications | no |

October had Basecamp post its own notices to the bell (the crash notice with **Reopen**).
Here those are Activity's, so the bell only ever holds what an app said.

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

- **Bell** in the tab bar (desktop, tablet), left of Activity; in the one bar at phone width,
  between the app pill and the apps count. Unread count as a badge.
- **List**: the bell opens a panel on the right edge under the tab bar (phone: the page above
  the bar), newest first, Clear all, ✕ per item. Opening it marks everything read. A press
  outside, Esc or Back closes it. One panel at a time: opening it closes Activity, and back.
- **Toasts**: top right under the bar, up to 3, newest on top; phone: one, above the bar.
  `info` and `success` go after 6 s (not while pointed at); `warning` and `error` stay until
  closed. Not shown for the app whose tab is in front, unless warning or error.
- **Tab dot** on the icon of a tab whose app has unread notifications. Looking at the tab (current,
  Basecamp in front) reads them.
- **Clicking** a notification (toast, list, desktop) opens its app and removes it.
- **Desktop**: while Basecamp is in the background, also to the desktop's notification centre
  (Linux, `org.freedesktop.Notifications`), "<App>: <title>". Back in Basecamp, or dismissed
  there, the desktop copies are withdrawn. Settings › Notifications › **Show on the desktop**.
- **Feed**: each one is also a row in home's Feed and the Activity panel's feed
  ([OBJECTS.md](OBJECTS.md#feed)), read from this same list (October #31): ✕ there dismisses it
  here, a click there opens its app and dismisses it. The feed never marks them read.
- **Settings › Notifications**: every installed app that declares the intent, with a switch.
  Off removes what it posted and drops what comes next; remembered.

## Where

| Part | File |
|---|---|
| Store, limits, mutes | `app/NotificationCenter.{h,cpp}`, `tests/notification_center_test.cpp` |
| Intent | `app/ShellIntents.h` (`kNotificationsPostIntent`, `kServiceIntents`), `MainUIBackend::postNotification`, `IntentsModuleHost` (no attention wait) |
| Apps for Settings | `IntentRegistry::modulesUsing`, `backend.notificationApps`, `setNotificationsEnabled` |
| Desktop hand-off | `app/DesktopNotifier.{h,cpp}` (Linux, when Qt6::DBus is found) |
| Bell, tab dots | `src/TabArea` (`BellButton`, `setNotificationCount`, `setAttention`) |
| List, toasts | `src/Basecamp/Shell/Notification*.qml`, `MainContainer::setupNotifications` |
| Settings page | `src/Basecamp/Settings/NotificationsView.qml` |

## Open

- A backend (C++) poster: today a backend can request it through intents_module; nothing else.
- macOS and Windows desktop hand-off.
- Owner upstream: a shell intent (`basecamp.*`) or a platform one (`logos.notifications.*`)
  that a mobile frontend would implement too.
