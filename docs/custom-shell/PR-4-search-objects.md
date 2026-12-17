# PR 4: search over what apps publish (shell objects)

Draft spec 2026-12-16. Full note: fork `docs/experiments/OBJECTS.md`.

## What it does

Apps tell Basecamp about the things they hold (a transaction, a message, an account), so
search finds them next to apps. Typing `ada` shows the transactions and messages that mention
Ada, a pill per type with counts, then the apps that match. Enter or a click opens the app.

- **Contract (🛡️ G7):** `basecamp.objects.publish { objects: [...] }` → `ok { ids }`
  (all or nothing) and `basecamp.objects.retract { keys } | { all: true }`.
  Envelope: `key`, `type` (account, asset, transaction, message, post, community, contact,
  news, notification, or `x.<app>.<name>`), `title ≤80`, `subtitle ≤120`, `fields ≤2 KB`,
  `keywords`, `subjects`, `refs`, `actions`, `progress`, `time`, `expires`. Unknown keys dropped.
- **Host-only (🛡️ G1, G3):** id, publisher (the requester the broker attests), icon,
  updated, seen. A row shows the app's installed name, never a name the object gives itself.
- **Limits:** 20 publishes per 10 s, 500 objects per app (oldest go), memory only; an app that
  stops declaring or is uninstalled loses its objects.
- **Ranking in the host** (`ObjectRanker`): word start, title > keywords > subtitle > fields,
  recency, unseen.

## Split

| Host | Shell |
|---|---|
| `ObjectStore`, `ObjectRanker`, `HomeSearch` (apps + objects in one call) | search bar dropdown (`SearchSuggestions`), full results page, `ResultRow` |

## Tests

`object_store_test`, `object_ranker_test`, `home_search_test`, QML `tst_NewTabPage`.
Demo publisher `tests/fixtures/intents/objects_demo` stays in the fork.

## Not in this PR

Opening the object itself in its app (needs an `objects.open` hook; today a click opens the
app), typed cards per type, Settings › Search per-app switch, search as an app role.
