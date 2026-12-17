# PR 5: home (home role, layout, widgets)

Draft spec 2026-12-16. Depends on PR 2 (tabs), PR 3 (Activity), PR 4 (search).
Notes: fork `docs/experiments/APP-ROLES.md`, `OBJECTS.md` (Feed).

## What it does

The new tab page:

- **Search Basecamp** bar at the top (PR 4).
- **Welcome** tiles (Discover apps, Manage, Appearance, Feedback) with a small ALPHA mark.
- **Recent apps** (recently opened or installed, one row) and **All apps** (no scrolling).
- **Activity** card: the same two tiers as the panel, compact (PR 3).
- **Edit home:** move, resize, hide cards; **Add widget** for optional ones. Layout saved per
  profile; old saves migrate (`HomeGrid.migrateV1`), broken ones are cleaned, never trusted.

## The home role

The person can pick an app to open on every new tab instead of Basecamp's home (Settings ›
Appearance › Home). An app offers itself by providing `home.show`. Picking moves only what
opens; it grants nothing (🛡️ G1). A pick that is uninstalled or fails to open falls back to
Basecamp's home. Stored as `[BasecampShell] home=`.

## Widgets

Basecamp's own: Welcome, Recent apps, Activity, All apps, Resources. Apps add theirs through
[WIDGETS.md](WIDGETS.md) (spec v0, example: Receiver's Now playing). The built-in Logos Nodes,
Mining and Epoch widgets leave the shell; they return as Blockchain, Chat and Storage app
widgets, with Claim as "Open to claim" (🛡️ G2, G4).

## Tests

`tst_HomeGrid` (layout, migration, broken saves), `tst_NewTabPage`, `tst_Feed`;
role fixture `tests/fixtures/roles/home_demo`.

## Open for review

- Welcome tiles: keep after the first week, or let the person hide them (Edit home can now)?
- App-provided widgets: intent shape and size rules, as its own spec.
