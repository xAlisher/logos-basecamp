# Custom shell for Basecamp: overview for review

Status: draft 2026-12-16, for review. Code: this branch, `exp-0.4.2/shell` (the shell line rebased
on Basecamp 0.4.2). Test build: https://github.com/xAlisher/basecamp-experiments/releases/tag/basecamp-shell-4
Proposed cut line: PRs 1, 2, 5 (without app widgets) and 6 first; 3 and 4 next; app-provided
widgets and shells from disk come after.

## What the feature is

The person picks how Basecamp looks and works in **Settings › Appearance › Shell**:

| Shell | What it is | State |
|---|---|---|
| **Basecamp** (default) | tabs, a home page with search, Activity and widgets | built, demoed |
| ↳ Layout: **Desktop** | a layout of the Basecamp shell (Tabs / Desktop): apps open as windows on a wallpaper with a dock; home, search and Activity stay | October prototype, being ported to 0.4.2 |
| **Basecamp Legacy** | today's sidebar shell, unchanged | upstream |

A change applies after a restart. A shell that crashes at start falls back to Legacy.

**Out of scope for this round:** installing a shell from disk or the catalog. A shell sees
every app, so third-party shells need signing, a trust prompt and their own review. Today
only shells shipped with Basecamp start; any other value means Legacy.

## The split: what Basecamp owns, what a shell draws

A shell is a view. Everything that must survive a switch of shell lives in Basecamp itself,
so Legacy keeps working and a new shell does not rewrite Basecamp's logic.

| Piece | Basecamp (same for every shell) | The shell (each draws its own) |
|---|---|---|
| Shell choice | start order, allow-list, crash fallback | the Appearance row |
| Notifications, Activity | store of what apps posted; important vs activity; seen vs done; mute | toasts, Activity panel, the dot |
| Search | the list of what apps publish (shell objects) | search bar, result rows |
| Home | the home role: Basecamp's page or an app the person picks | the default home page |
| Widgets | apps say what their card shows ([WIDGETS.md](WIDGETS.md)); Basecamp checks and keeps it | the card and the grid |
| Windows | Basecamp's window and app hosting | tabs, desktop windows, or sidebar |

## Review plan: a stack of small draft PRs on 0.4.2

Each PR has its own spec section, tests (a fix starts with a failing test), and a short clip.
Each can merge alone; earlier ones change nothing visible until a later one ships a shell.

| # | PR | Depends on | Visible change |
|---|---|---|---|
| 1 | [Shell choice](PR-1-shell-choice.md): start order, allow-list, crash fallback | none | none while only Legacy ships |
| 2 | [Basecamp (tabs) shell](PR-2-tabs-shell.md) as a separate main_ui build | 1 | the Shell row appears; tabs shell selectable |
| 3 | [Notifications and Activity](PR-3-notifications-activity.md) (host store + `basecamp.notifications.post`) | none | Activity in the tabs shell |
| 4 | [Search over shell objects](PR-4-search-objects.md) | none | search bar results |
| 5 | [Home](PR-5-home.md): home role, Recent apps, Activity card | 2, 3, 4 | the home page |
| 6 | [Desktop layout](PR-6-desktop-layout.md) of the Basecamp shell | 2 | Layout row: Tabs / Desktop |

Not in this stack: Settings › Intents (#612 line, reviewed separately), phone-width layout,
demo fixture apps (Node demo, Station Finder) which stay in the fork for testing.

## Decisions we need from you

1. Is a shell a separate `main_ui` build (a plugin the host picks at start), as in PR 2?
2. Default for a fresh profile once merged: Basecamp (tabs), or Legacy until people have tried it?
3. Desktop is a layout of the Basecamp shell (its window area replaces the tab strip), not a
   third shell. Any objection?
4. Crash fallback: one strike for a shell the person chose, two for the default. OK?
5. Widgets come from apps as data the shell draws ([WIDGETS.md](WIDGETS.md)); the built-in node
   widgets move into their apps. Example: Receiver's Now playing. Does the glance template cover enough?
6. Notifications, objects and widget data in memory only (gone after a restart): OK for now?
7. Which PR do you want first, and what size is reviewable for you?

## Links

- Specs per PR: this folder. Experiment notes in the fork: `docs/experiments/`
  (APP-ROLES, NOTIFICATIONS, OBJECTS, TAB-SWITCH, MOBILE).
- Demo: re-recorded on 0.4.2 after the rebase (link to follow).
