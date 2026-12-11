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

## Where it is

| Part | On 0.4.1 |
|---|---|
| Store, limits, rate caps (`ObjectStore`, from October unchanged but for the host-publish path) | ported, `object_store_test` |
| Host ranking (`ObjectRanker`: word-start match, title > keywords > subtitle > fields, recency, unseen) | ported, `object_ranker_test` |
| Home: objects in results, type pills with counts, related apps (#36), match marked | ported |
| Demo publisher | `tests/fixtures/intents/objects_demo` ("Pocket Wallet") |
| Opening the object itself (its `open` action) in the app | **needs a host hook**: an intent the shell sends the publisher (`basecamp.objects.open` or the app's own action intent). Today a click opens the app. |
| The `search` role (an app ranks for the shell) and `ObjectSearch`'s live results | **not ported**: 0.4.1 has no app roles. The host ranks. |
| Kept results (#27: marking seen keeps the order) | **not ported**: home doesn't mark objects seen yet; it needs a shell call per shown row. |
| Home modules made of saved object filters (Transactions, Messages…) | **not ported**: home's widgets are Recent apps, Notifications, Activity, All apps. A "saved search" widget is the next step. |
| Settings › Search, a switch per app | **not ported**: the store keeps the switch (`setEnabled`); the page is not built. |
| The 15 typed cards (`Basecamp/Objects`) | **not ported**: one result row (title, subtitle, type) for every type. |
