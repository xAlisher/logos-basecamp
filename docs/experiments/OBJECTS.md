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

## Search

Home's search is an address bar (2026-12-11). Wider than a phone, typing opens a dropdown
under the bar and over the page (the page stays as it is): the apps that match first, at most
five, then what apps published, at most 8 rows in all, then "Show all results for '…'", which
opens the full results page described above (objects first, pills, related apps). Each
published row shows its app's tile and the app's name as Basecamp knows it (`Feed.sourceOf`,
the same name the feed shows), never a name the object gives itself (🛡️ G1). Keys: Up / Down
along the dropdown, Enter opens, Esc closes it and keeps the text; Ctrl+T opens a New tab with
the bar focused, Ctrl+L focuses it on a New tab. At phone width the bar's search keeps the
full results page. Code: `NewTabPage.qml` (state, keys), `SearchSuggestions.qml` (the
dropdown), `ResultRow.qml` (one row, both places); tests `tst_NewTabPage`, `tab_area_test`
(the keys).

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

**What it shows.** The feed is Activity's lower tier (the bell was merged into Activity on
2026-12-11, [NOTIFICATIONS.md](NOTIFICATIONS.md)). What apps told Basecamp, newest by `time`, one
row each:

- every object apps published (`basecamp.objects.publish`), and
- every notification apps posted (`basecamp.notifications.post`) **once it is read**, as a
  `notification` row, and
- Basecamp's own events (`src/ActivityLog`), marked as Basecamp's.

A pinned notification (important, not seen, or with an action not done) is not a feed row: it
is the Important tier above the feed; the ones not seen yet are the only thing the Activity
badge counts. Seeing it (a click, its app's tab) or doing it (✕, Clear, the app posting the
outcome under the same tag) brings it down into the feed; activity goes straight there; ✕ on its
feed row removes it ([NOTIFICATIONS.md](NOTIFICATIONS.md)). This is
October's #31 ("every notification the shell receives also appears in the home feed") with #31's
removal of the bell done too, but tiered, so urgency stays meaningful. The feed reads the host's
list rather than copying it. Published objects never toast and never count on the badge.

**Where.**

- **Home: one Activity card**, second on the grid (after Recent apps; the top right corner from
  two columns up), one column at phone width: Important, then the feed with Basecamp's events
  merged in, compact (no search or pills). It replaces home's Feed, Notifications and Activity
  cards. Edit home moves, resizes and hides it like any widget.
- **Saved home layouts** (settings version 1, with the three old cards) migrate on reading
  (`HomeGrid.migrateV1`, saved back as version 2): in each layout the Feed's block becomes the
  Activity card's (else the old Activity's, else Notifications'), the other two are dropped and
  the cards below close up, so the card keeps a place the person chose and is never there twice.
  It is hidden only if all three were. A layout saved before the Feed existed keeps the old
  Activity card's place. Broken saves are cleaned as before, never trusted (`tst_HomeGrid`).
- **Activity panel** (the Activity button: tab bar on desktop and tablet, the one bar at phone
  width where the bell was): Important on top, then October's sidebar in feed mode (no search), one row of
  pills over the feed, with **Basecamp's own events merged in** (installs, updates, apps that
  stopped, offline), newest first. Pills: All, Basecamp, then each type apps used, with counts.
  **Clear** next to Earlier empties the feed: Basecamp's events go, and what apps published or
  posted before that moment is left out from then on (remembered; nothing is deleted, objects
  stay in search). New rows show. (Was *Clear Basecamp events*, which cleared only those.)

**A row** (`FeedRow.qml`): the app's tile and name, the type, how long ago, the title and
subtitle as plain text, a dot when it is new on this visit, ✕ on a notification (Dismiss in needs
you, Remove in the feed). A click opens the app (on home in the same tab, as a search result
does); a notification is read by it. Basecamp's rows carry Basecamp's mark and name and open
nothing.

**No progress bar** (Alisher, 2026-12-11: the orange lines add noise, a done transfer showed a
full bar under "Done"; the status text is enough). A row draws only its status line ("Sending,
2 of 5 confirmations"). An object's `progress` (0..100) stays in the contract and the store
(validated as before, G7), but the feed row no longer carries it and nothing draws it.

**Provenance (🛡️ G1).** A row's app is the host's `app` field (the requester the broker
attested; a backend's objects show as its app's), its icon the host's, its name the installed
app's display name from Basecamp's list, never the app's text. An app whose display name is
"Basecamp", one of the shell's own apps (Applications, Package Manager, Settings) or another
installed app's is shown with its module name after it ("Basecamp (fake_host)"). Basecamp's own
rows use a mark no app tile can take.

**New and seen.** An object's row is new while it is unseen (`seen`). Home and the panel mark the
objects they show as seen (`backend.markObjectsSeen`) and keep the dot for the rest of the visit
(October's `newIds`); the visit ends when home is left or the panel closes. Every pinned row not
seen yet carries the dot. The Activity badge counts only those: an app publishing, or a Basecamp
event, never lights it (Basecamp's events no longer have a dot of their own).

**Limits.** The host gives at most 200 rows (`HomeFeed::kMaxRows`) and how many there were; the
view draws 30 and adds 30 per *Show more*; past 200 it says "Showing the newest 200 of N. Search
on home finds the rest." What the stores refuse (rate caps: 20 publishes per 10 s, 5 posts per
minute; the 500 per app cap; a switched-off app) is never in the feed.

**Contract (🛡️ G4, G6).** One host call, `backend.homeFeed(max)` → `{ rows, total }`
(`app/HomeFeed`), read again on `objectsRevision` and the notifications' `itemsChanged`; one
write, `backend.markObjectsSeen(ids)`. No new intent, nothing apps can call.

| Part | On 0.4.1 |
|---|---|
| Feed model (`app/HomeFeed`, both stores, newest first, 200 cap with total) | ported, `home_feed_test` (ordering, cap, retract, rate caps, provenance, read notifications come down, switch off, seen, no progress) |
| Home Activity card (two tiers), Show more, "Showing N of M", new dots kept per visit | ported, `tst_Feed`, `tst_HomeGrid` (incl. the version 1 layout migration) |
| Activity sidebar in feed mode (#44): search, pills, feed | search dropped (12-13), pills in one row that scrolls sideways, fading at the edge with more (no More menu, 12-13); ported into the Activity panel under Important, with Basecamp's events merged in and marked |
| Notifications in the feed (#31) | ported, tiered: important on top until seen or done, the rest in the feed, a read of the host's list (not a copy into the store): not in typed search |
| "N new since 14:48" header | **not ported**: the dots say it per row; a header needs a "last looked" time kept per profile |
| Typed cards per type (transaction amount, status chip, View / Join / Reply buttons) | **not ported**: one row for every type; actions need the host hook below |
| Card actions (`raiseRequested` → the publisher) | **not ported**: needs the same host hook as opening an object; a click opens the app |
| Arrow keys through feed cards (#48) | **not ported**: Tab reaches each row, Enter opens it, Delete dismisses a notification; the search's arrow keys stay on its results |
| Query marking in feed cards (#46) | **not ported**: the panel has no search (12-13); rows stay plain text |

## Where it is

| Part | On 0.4.1 |
|---|---|
| Store, limits, rate caps (`ObjectStore`, from October unchanged but for the host-publish path) | ported, `object_store_test` |
| Host ranking (`ObjectRanker`: word-start match, title > keywords > subtitle > fields, recency, unseen) | ported, `object_ranker_test` |
| Home: objects in results, type pills with counts, related apps (#36), match marked | ported: a few in the search dropdown, all on "Show all results" |
| Demo publisher | `tests/fixtures/intents/objects_demo` ("Pocket Wallet") |
| Opening the object itself (its `open` action) in the app | **needs a host hook**: an intent the shell sends the publisher (`basecamp.objects.open` or the app's own action intent). Today a click opens the app. |
| The `search` role (an app ranks for the shell) and `ObjectSearch`'s live results | **not ported**: 0.4.1 has no app roles. The host ranks. |
| Kept results (#27: marking seen keeps the order) | **not ported**: the feed marks objects seen now (`markObjectsSeen`), but search does not keep its order across that yet. |
| Home modules made of saved object filters (Transactions, Messages…) | **not ported**: home's widgets are Welcome, Recent apps, Activity, All apps. A "saved search" widget is the next step. |
| Settings › Search, a switch per app | **not ported**: the store keeps the switch (`setEnabled`); the page is not built. |
| The 15 typed cards (`Basecamp/Objects`) | **not ported**: one result row (title, subtitle, type) for every type. |
