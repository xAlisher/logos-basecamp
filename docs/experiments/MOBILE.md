# Basecamp at phone width on 0.4.1 (experiment note)

Fork branch `exp-0.4/experiments`. Our October mobile work (`mobile-layout`, `mobile-settings`,
`mobile-apps`, `mobile-onebar`, design-system fork PRs #1 and #2) measured against what 0.4.1
already does.

## Already in 0.4.1 (dropped from our side)

- The design system 0.4.1 builds with (logos-design-system-src `nfsizh9…`) has width classes
  (`Theme.windowClass`: phone < 600 ≤ tablet < 840 ≤ desktop), `Theme.viewWidth` /
  `viewClass` kept up to date by the host (`ThemeManager::followViewWidth`), `pageMargin`,
  `tileWidth`, safe areas, the keyboard inset, `Theme.touch` (touch density **or** a phone-wide
  view) with `size.touchTarget`, and Logos.Layouts (`LogosListDetail`, `LogosSidebarLayout`,
  `LogosPageBar`, `LogosSections`, `LogosCardGrid`…) plus `LogosSearchToggle`.
- Settings and App Manager already switch to their compact layouts at 390 (#567). Our
  `mobile-settings` and `mobile-apps` are obsolete.
- Our `Theme.compactWindow` is upstream's `viewClass === "phone"`; our `minTouchTarget` is
  `size.touchTarget`. Nothing to propose there any more.

## Ported here

- **Compact Basecamp (one-bar)**, from `mobile-onebar`, on the tabs shell: below 600 px the
  tab strip gives way to the current tab's title, a bottom bar (New tab · Tabs, with the count)
  and a tab switcher of cards (open, close). The window buttons stay: on a desktop a narrow
  window still needs Close. Notifications are not part of it (0.4.1 has no notification
  intent; see the audit).

## Still only in our design-system fork

| Component | What it did | Status |
|---|---|---|
| `LogosAppScaffold` | sidebar → rail → ☰ drawer frame for an app | Upstream's `LogosSidebarLayout` + `LogosPageBar` cover most of it; not proposed again |
| `LogosSurface` | a raised panel with the theme's radius | Not needed: `LogosFrame` |
| `LogosGlow` | decorative glow | Dropped (theming-era) |

## Not done

- The browser-style layout (`mobile-ironfox`).
- Search in the compact bar (the old home searched from the bar).
