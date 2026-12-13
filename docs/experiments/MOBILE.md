# Basecamp at phone width on 0.4.1 (experiment note)

Fork branches `exp-0.4/experiments` and `exp-0.4/polish` (the second adds notifications,
search, the widget grid and typed search on top). Our October shell work, measured against what
0.4.1 already does, and what of it is ported here.

**Source.** The October experiments line in `logos-basecamp-0.3.2` runs linearly
`mobile-onebar` → `mobile-ironfox` (10-22) → `shell-roles` → `shell-objects` →
`basecamp-default` (10-25) → `home-grid` → `keychain` → `onboarding` (521a2830, 11-03, the
newest head). It was released as basecamp-theming's "Basecamp shell test" builds 1 to 3. Where a
later commit replaced something from IronFox, the later commit wins: the bell and the ⋮ menus
are gone there, so they are not ported.

## Already in 0.4.1 (dropped from our side)

- The design system 0.4.1 builds with (`3f21d34`) has width classes (`Theme.windowClass`:
  phone < 600 ≤ tablet < 840 ≤ desktop), `Theme.viewWidth` / `viewClass` kept up to date by the
  host (`ThemeManager::followViewWidth`), `pageMargin`, `tileWidth`, safe areas, the keyboard
  inset, `Theme.touch` with `size.touchTarget`, and Logos.Layouts (`LogosListDetail`,
  `LogosSidebarLayout`, `LogosPageBar`, `LogosSections`, `LogosCardGrid`…) plus
  `LogosSearchToggle`.
- Settings and App Manager already switch to their compact layouts at 390 (#567). Our
  `mobile-settings` and `mobile-apps` (and the IronFox branch's Settings / Applications / Add
  Application commits) are obsolete.
- Our `Theme.compactWindow` is upstream's `viewClass === "phone"`; our `minTouchTarget` is
  `size.touchTarget`.

## Ported here

**Desktop and tablet (600 px and wider)**
- **Activity button in the tab bar**, right of the tabs, before the window buttons. It opens
  Activity in a panel on the window's right edge under the tab bar (400 px). The panel closes on
  the button, its ✕, Esc or a press anywhere else. (basecamp-default #44, #31.)
- **Activity** lists what the host already tells the shell: installs, updates, removals, apps
  that stopped or couldn't open, a failed install, offline and back. Kept on this device, the
  last 100. No app can write to it. On `exp-0.4/polish` the panel also holds what apps posted
  and published, in two tiers (see Notifications below), each row marked with who it came from.

**Phone width (below 600 px)**
- **One bar at the bottom**, no title bar: `[ current app · search ] [ Activity ] [ open apps ]`.
  Activity (with its badge) opens the Activity panel as the page above the bar.
  On home the bar is the search field (browser-like): typing shows the matching apps, Enter
  opens the first. On an app the bar shows its icon and name; tap: home; swipe sideways: the
  previous / next app; swipe up: the app switcher. (mobile-onebar, mobile-ironfox P3,
  basecamp-default #30, #31.)
- **Home is the home page, not a tab:** not counted, not listed, closed when another app is
  shown. Its widget grid has one column there (below).
- **Apps switcher** (the count): "N open apps", a search with more than 8, a card per app with
  ✕, "Close all apps" pinned under the cards; closing an app keeps the switcher open until the
  last one. Long-press the count: Open Basecamp, Close app, Close all apps, only what applies.
  (mobile-ironfox P4, basecamp-default #33, #35.)
- **Esc / phone Back** leaves the switcher, or home for the last app.
- The window buttons go with the title bar, as on the October builds: at this width the window
  is moved by the bar's gaps and closed by the window manager.

**Home (all widths)**
- The home tab is called **Basecamp**; "+" reads "Open Basecamp". Applications, Package Manager
  and Settings are listed like any app: Recent apps ends with those not already in it (a fresh
  profile shows the three), and search finds them. The round buttons at the foot of home are
  gone. (basecamp-default #29, #30.)

**Added on `exp-0.4/polish`**
- **Notifications, merged into Activity (2026-12-11).** Apps post through
  `basecamp.notifications.post`. There is no bell: the Activity button (tab bar; the phone bar,
  where the bell was) has a badge counting the important notifications not seen yet, and its panel
  pins the important ones on top as **Important** (tinted, with the app's action; ✕ or Dismiss all
  is done and they move down into the feed), over the feed of what apps published, activity,
  notifications seen or done and Basecamp's own events. Toasts and desktop notifications only for
  important ones, a dot on an app's tab, Settings › Notifications with All, Activity only or Off
  per app ([NOTIFICATIONS.md](NOTIFICATIONS.md), decision of 2026-12-13). Why: one place for "what happened", and tiers keep urgency meaningful (the
  badge never counts feed rows). This finishes October #31 ("no bell") without losing what the
  bell was for. Spec: [NOTIFICATIONS.md](NOTIFICATIONS.md).
- **Search, as an address bar (2026-12-11).** Wider than a phone (600 px and up) the search
  sits in one row with icon buttons for Applications, Package Manager and Settings, then Edit
  home (no row of its own any more). Placeholder: "Search apps and your items". Typing opens a
  dropdown under it, over the page, which is not redrawn: the apps that match first (Running,
  Open or Install, #32; matched words marked, #46), then a few things apps published (their
  app's tile and name), at most 8 rows, then "Show all results for '…'", the full results page
  with type pills and related apps. Up / Down move through the dropdown, Enter opens, Esc
  closes it and keeps the text (again: clears it), a click outside closes it; on the full page
  Down moves into its rows (#48). The dropdown never runs past the window's bottom (it scrolls).
  Keys: **Ctrl+T** opens a New tab with the search focused (the search shortcut); **Ctrl+L**
  focuses the search on a New tab. Ctrl+K is gone from the tab frame (one shortcut, not two);
  the sidebar build's welcome page and Settings keep upstream's own Ctrl+K for their searches.
  At phone width nothing changes: the search is the one bar's and results take the page; Edit
  home stays on home.
- **Welcome (2026-12-11).** A "Welcome to Basecamp" card at the top of home, the whole width,
  in the words of logos.co/basecamp (no live numbers): Run a node (Blockchain), Chat privately
  (Chat), Browse apps (Applications), each button saying Open for an installed app, Install
  (the normal install dialog) for one in the catalog, and "Not available", disabled, for one
  that is neither (G8, G2). It is a home card: its ✕ hides it for this profile, Edit home's
  "Add Welcome" shows it again; no setting of its own. Saved layouts get it on top once; hidden,
  it is never added back. It cannot be resized; it can be moved down. On a phone its steps stack
  with full-width buttons. The search dropdown opens over it. Not built: hiding it on its own
  once all three steps are done (an option for later).
- **Home widget grid (#49 to #54).** Welcome, Recent apps, Activity and All apps as cards on a grid:
  columns by width (one below 600 px), Edit home to move (drag or arrows), resize (corner or
  Shift+arrows) and hide them, one layout saved per column count. The Feed, Notifications and
  Activity cards of earlier builds are one Activity card now; saved layouts migrate to it.
- **Feed.** What apps published, notifications already read and Basecamp's own events, newest
  first: Activity's lower tier on home and in the panel (October's sidebar in feed mode, #44).
  Spec: [OBJECTS.md](OBJECTS.md#feed).
- **Typed search (shell objects).** Apps publish objects (`basecamp.objects.publish` /
  `retract`); home's search shows them first with type pills and counts, and a pill lists the
  apps with that type (#36). Rate caps (#63). Spec and what is left: [OBJECTS.md](OBJECTS.md).

## Not ported

| What | Why |
|---|---|
| The ⋮ bottom sheet, "Reopen closed tab" in menus | Replaced in the later line (#33). Ctrl+Shift+T still reopens. |
| Basecamp's own notices as notifications (the crash notice with Reopen) | Feed rows marked as Basecamp's: the Important tier is only what apps post. |
| Do not disturb, actions on notifications | Not in the brief; one more contract each (G7). Clicking a notification opens its app. |
| The `search` role, ObjectSearch's live results, kept results (#27), saved-search modules, Settings › Search, the 15 typed cards | Need app roles or a host hook 0.4.1 doesn't have, or are follow-ups; see [OBJECTS.md](OBJECTS.md). |
| Opening an object inside its app | Needs a host hook (an intent to the publisher); a click opens the app. |
| Keychain (#55 to #60) | Out of scope for this pass. |
| Split view, the resizable Basecamp overlay (desktop Legacy layout) | Out of scope for this pass. |
| Onboarding pages (`onboarding`) | Out of scope for this pass; 0.4.1 has its own onboarding. |
| Home tiles Customise / Share, theming bundles | Out of scope for this pass; October's theming APIs don't exist on 0.4.1 (G5). |
| App roles (`shell-roles`: home / launcher / settings as swappable apps) | 0.4.1 has no role API; home, search and Settings are the shell's own. |

## Still only in our design-system fork

| Component | What it did | Status |
|---|---|---|
| `LogosAppScaffold` | sidebar → rail → ☰ drawer frame for an app | Upstream's `LogosSidebarLayout` + `LogosPageBar` cover most of it; not proposed again |
| `LogosSurface` | a raised panel with the theme's radius | Not needed: `LogosFrame` |
| `LogosGlow` | decorative glow | Dropped (theming-era) |

## Needs a touchscreen

The swipes on the bar, the long-press on the count and the soft keyboard over the bar can't be
checked headlessly; the menu is a popup the headless compositor doesn't map
(`BASECAMP_SHELL_MENU_SHOT=<png>` saves what it showed).
