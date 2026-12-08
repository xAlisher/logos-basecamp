# Basecamp at phone width on 0.4.1 (experiment note)

Fork branch `exp-0.4/experiments`. Our October shell work, measured against what 0.4.1
already does, and what of it is ported here.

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
  the button, its ✕, Esc or a press anywhere else. A dot on the button while Activity holds
  something not seen yet. (basecamp-default #44, #31.)
- **Activity** lists what the host already tells the shell: installs, updates, removals, apps
  that stopped or couldn't open, a failed install, offline and back; Clear empties it. Kept on
  this device, the last 100. No app can write to it. It is no longer on the home page.

**Phone width (below 600 px)**
- **One bar at the bottom**, no title bar: `[ current app · search ] [ open apps ]`.
  On home the bar is the search field (browser-like): typing shows the matching apps, Enter
  opens the first. On an app the bar shows its icon and name; tap: home; swipe sideways: the
  previous / next app; swipe up: the app switcher. (mobile-onebar, mobile-ironfox P3,
  basecamp-default #30, #31.)
- **Home is the home page, not a tab:** not counted, not listed, closed when another app is
  shown. It shows Recent apps (with "All apps" → Applications) and Activity.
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

## Not ported

| What | Why |
|---|---|
| App-posted notifications (`basecamp.notifications.post`) | 0.4.1 has no notification intent. Adding one is a new `basecamp.*` contract (G7) and Activity must stay host-only; the later line also turned notifications into shell objects (below). Left out. |
| The bell, the ⋮ bottom sheet, "Reopen closed tab" in menus | Replaced in the later line (#31, #33). Ctrl+Shift+T still reopens. |
| Per-tab unread dots, toasts, desktop notifications | Belong to app notifications (above). |
| Shell objects, the search protocol, type pills, demo apps (`shell-objects`) | Out of scope for this pass; the bar searches apps only ("Search apps…"). |
| Home widget grid (#49 to #54) | Out of scope for this pass. |
| Keychain (#55 to #60) | Out of scope for this pass. |
| Split view, the resizable Basecamp overlay (desktop Legacy layout) | Out of scope for this pass. |
| Onboarding pages (`onboarding`) | Out of scope for this pass; 0.4.1 has its own onboarding. |
| Search results with Running / Open / Install rows (#32), related apps (#36), match highlight (#46), arrow keys through results (#48) | Built on the shell-objects search; out of scope. |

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
