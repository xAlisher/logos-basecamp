# Typed search on 0.4.1 (experiment spec note)

Fork branch `exp-0.4/polish`. What of the October `shell-objects` line (SHELL-OBJECTS-SPEC,
ADR-072, basecamp-experiments#27, #36, #63) runs on 0.4.1's intents path, and what waits for a
host hook.

## What it is

Apps tell Basecamp about the things they hold (a transaction, a message, an account) so home's
search finds them next to apps. Type `ada` on home: the transactions and messages that mention
Ada show first ("In your apps"), with a pill per type and how many; then the apps that match.
Picking a pill narrows to that type and lists the apps that have it ("Apps with transactions",
#36). Enter or a click opens the app that published it.

## Contract (🛡️ G7)

Two `basecamp.*` intents, provided by the shell, serviced in C++ (`app/ObjectStore`), with no
dialog and no chooser. Not navigation, not web-reachable (a link can't publish), and like
`basecamp.notifications.post` they skip intents_module's wait for a click (they ask nobody
anything).

- `basecamp.objects.publish` `{ objects: [envelope, …] }` → `ok { ids }`. All or nothing.
- `basecamp.objects.retract` `{ keys: [ … ] }` or `{ all: true }` → `ok`.
- An envelope: `key` (1 to 128), `type` (a v0 type: account, asset, transaction, message, post,
  community, contact, news, notification; or the app's own `x.<app>.<name>`), `title` (≤ 80),
  `subtitle` (≤ 120), `fields` (per type, ≤ 2 KB serialized), `keywords`, `subjects`, `refs`,
  `actions`, `progress`, `time`, `expires`. Unknown keys are dropped.
- Errors: `bad_request` (shape), `failed` (over a limit), `not_declared` (the broker's gate).

## Host-only fields and limits (🛡️ G1, G3)

- `id`, `app`, `updated`, `seen`, `icon`, `iconFullBleed` are set by the host. The publisher is
  the requester the broker attests, never a payload field; a link requester is refused.
- Rate caps (#63): 20 publish requests per 10 s per app; 500 objects per app (oldest evicted).
- In memory only: nothing is written to disk; apps republish when they start.
- An app that stops declaring `publish`, or is uninstalled, loses its objects at once.

## Feed

October's home feed (SHELL-OBJECTS-SPEC §7, `BasecampHomeFeed.qml`) and the desktop Activity
sidebar in feed mode (basecamp-experiments#44), on 0.4.1.

**What it shows.** What apps told Basecamp, newest by `time`, one row each:

- every object apps published (`basecamp.objects.publish`), and
- every notification apps posted (`basecamp.notifications.post`), as a `notification` row.

The second is October's own rule (#31: "every notification the shell receives also appears in
the home feed as a `notification` object from the app that sent it"). #31 also took the bell
away; here the bell stays (NOTIFICATIONS.md), so **the bell is still only what apps post**, and
the feed reads the same list rather than copying it: dismissing a notification in the bell or
with ✕ on its feed row removes it from both, and reading it in the bell takes its dot off.
Basecamp's own events are never feed rows from an app; they are Activity's (`src/ActivityLog`).

**Where.**

- **Home: a Feed widget**, second card on the grid (after Recent apps; the top right corner from
  two columns up), one column at phone width. A layout saved before the Feed existed gets it near
  the top too (the right column, or under the first card at one column); Edit home moves, resizes
  and hides it like any widget.
- **Activity panel** (tab bar, desktop and tablet): October's sidebar in feed mode, a search and
  pills over the feed, with **Basecamp's own events merged in** (installs, updates, apps that
  stopped, offline), newest first. Pills: All, Basecamp, then each type apps used, with counts.
  *Clear Basecamp events* clears only those (apps' rows are theirs to retract). At phone width
  home has both widgets (Feed, Activity); there is no panel.

**A row** (`FeedRow.qml`): the app's tile and name, the type, how long ago, the title and
subtitle as plain text, a progress bar when the object has one, a dot when it is new on this
visit, ✕ on a notification. A click opens the app (on home in the same tab, as a search result
does); a notification is dismissed by it, as in the bell. Basecamp's rows carry Basecamp's mark
and name and open nothing.

**Provenance (🛡️ G1).** A row's app is the host's `app` field (the requester the broker
attested; a backend's objects show as its app's), its icon the host's, its name the installed
app's display name from Basecamp's list, never the app's text. An app whose display name is
"Basecamp", one of the shell's own apps (Applications, Package Manager, Settings) or another
installed app's is shown with its module name after it ("Basecamp (fake_host)"). Basecamp's own
rows use a mark no app tile can take.

**New and seen.** A row is new while its object is unseen (`seen`) or its notification unread.
Home and the panel mark the objects they show as seen (`backend.markObjectsSeen`) and keep the dot
for the rest of the visit (October's `newIds`); the visit ends when home is left or the panel
closes. Notifications are read by the bell, not by the feed. The Activity button's dot stays
Basecamp-only: an app publishing does not light it.

**Limits.** The host gives at most 200 rows (`HomeFeed::kMaxRows`) and how many there were; the
view draws 30 and adds 30 per *Show more*; past 200 it says "Showing the newest 200 of N. Search
on home finds the rest." What the stores refuse (rate caps: 20 publishes per 10 s, 5 posts per
minute; the 500 per app cap; a switched-off app) is never in the feed.

**Contract (🛡️ G4, G6).** One host call, `backend.homeFeed(max)` → `{ rows, total }`
(`app/HomeFeed`), read again on `objectsRevision` and the notifications' `itemsChanged`; one
write, `backend.markObjectsSeen(ids)`. No new intent, nothing apps can call.

| Part | On 0.4.1 |
|---|---|
| Feed model (`app/HomeFeed`, both stores, newest first, 200 cap with total) | ported, `home_feed_test` (ordering, cap, retract, rate caps, provenance, notifications follow the bell, switch off, seen) |
| Home Feed widget, Show more, "Showing N of M", new dots kept per visit | ported, `tst_Feed`, `tst_HomeGrid` |
| Activity sidebar in feed mode (#44): search, pills, feed | ported into the tab bar's Activity panel, with Basecamp's events merged in and marked |
| Notifications in the feed (#31) | ported as a read of the bell's list (not a copy into the store): not in typed search |
| "N new since 14:48" header | **not ported**: the dots say it per row; a header needs a "last looked" time kept per profile |
| Typed cards per type (transaction amount, status chip, View / Join / Reply buttons) | **not ported**: one row for every type; actions need the host hook below |
| Card actions (`raiseRequested` → the publisher) | **not ported**: needs the same host hook as opening an object; a click opens the app |
| Arrow keys through feed cards (#48) | **not ported**: Tab reaches each row, Enter opens it, Delete dismisses a notification; the search's arrow keys stay on its results |
| Query marking in feed cards (#46) | **not ported**: the panel's search filters; rows stay plain text |

## Where it is

| Part | On 0.4.1 |
|---|---|
| Store, limits, rate caps (`ObjectStore`, from October unchanged but for the host-publish path) | ported, `object_store_test` |
| Host ranking (`ObjectRanker`: word-start match, title > keywords > subtitle > fields, recency, unseen) | ported, `object_ranker_test` |
| Home: objects in results, type pills with counts, related apps (#36), match marked | ported |
| Demo publisher | `tests/fixtures/intents/objects_demo` ("Pocket Wallet") |
| Opening the object itself (its `open` action) in the app | **needs a host hook**: an intent the shell sends the publisher (`basecamp.objects.open` or the app's own action intent). Today a click opens the app. |
| The `search` role (an app ranks for the shell) and `ObjectSearch`'s live results | **not ported**: 0.4.1 has no app roles. The host ranks. |
| Kept results (#27: marking seen keeps the order) | **not ported**: the feed marks objects seen now (`markObjectsSeen`), but search does not keep its order across that yet. |
| Home modules made of saved object filters (Transactions, Messages…) | **not ported**: home's widgets are Recent apps, Feed, Notifications, Activity, All apps. A "saved search" widget is the next step. |
| Settings › Search, a switch per app | **not ported**: the store keeps the switch (`setEnabled`); the page is not built. |
| The 15 typed cards (`Basecamp/Objects`) | **not ported**: one result row (title, subtitle, type) for every type. |
