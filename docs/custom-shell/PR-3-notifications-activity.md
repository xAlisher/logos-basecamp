# PR 3: notifications and Activity

Draft spec 2026-12-16. Full rules: fork `docs/experiments/NOTIFICATIONS.md` (contract,
limits, presentation, decisions of 12-11 and 12-13). This page is the review scope.

## What it does

Apps tell the person things through one intent, and Basecamp shows them the same way in any
shell.

- **Contract (🛡️ G7):** `basecamp.notifications.post`
  `{ title ≤60, body? ≤120, level?, tag? ≤64, important?, action? ≤24 }` → `ok { id }`.
  Errors: `bad_request`, `failed` (rate), `not_declared`, `unavailable`. Declared in the app's
  `uses`. Provided by Basecamp only (`basecamp.*` is reserved), no chooser, not reachable from
  a link.
- **Two tiers:** important (toast, desktop notification, badge, pinned until seen or done) and
  activity (a line in the feed, never a badge). The app asks; the person's per-app setting
  (All / Activity only / Off) and the rate decide (🛡️ G1). An app that is switched off still
  gets `ok`.
- **Host-only fields:** sender, icon, id, time, seen, done. Never read from the request. Text
  is plain, no links or markup.
- **Limits:** 5 important and 30 in all per app per minute; newest 50, in memory only.
- **Real events only** (no "come back" pings); review checks it, the per-app switch is the
  backstop.

## Split (what is host, what is shell)

| Host (`app/`, any shell) | Shell (tabs shell draws it) |
|---|---|
| `NotificationCenter` (store, tiers, seen vs done, limits, mutes), `ShellIntents` (the intent), `DesktopNotifier` (Linux D-Bus), `ActivityLog` (Basecamp's own events), `HomeFeed` (one list for the feed) | Activity button + badge, Activity panel, toasts (one stack, also for Basecamp's own notices), tab dots, Settings › Notifications |

Legacy gets the host part for free (apps' posts are accepted and kept); drawing them in
Legacy is a follow-up, not this PR.

## Tests

`notification_center_test` (tiers, rate, tag replace, seen/done, mute), `activity_log_test`,
`home_feed_test`, QML `tst_Notifications`, `tst_Feed`. Refusals tested: over-limit, bad
shape, undeclared, action without important.

## Open for review

- Keep in memory only (gone after restart), or persist the important tier?
- Desktop notifications on macOS and Windows: not built (Linux only today).
