# PR 6: Desktop layout of the Basecamp shell

Draft spec 2026-12-16. Source: October prototype (branch `basecamp-os-theme` on the 0.3.2
line, commits 494dcfab..3eb8cb2f), being ported to 0.4.2 now. Depends on PR 2. Details below
marked *(port)* get confirmed once the port builds and Alisher has tried it.

## What it does

Settings › Appearance › Layout, shown while the Basecamp shell runs: **Tabs** (default) or
**Desktop**. A change applies after a restart.

In Desktop, Basecamp fullscreen looks like a small OS:

- **Wallpaper** (default Glowing Tents; the person can pick an image in Appearance; fill,
  fit or stretch).
- **Top bar:** the λ and "Logos Basecamp" on the left, a search hint and the clock on the right.
- **Apps open as windows** on it, each with a Basecamp title bar (icon, name, minimise,
  maximise, close). Maximised fills the desktop above the dock. Settings, Package Manager and
  Applications open as windows too.
- **Tiling** (a toggle): visible windows as equal-width columns with gaps, re-laid out when
  a window opens, closes or the desktop resizes.
- **Dock** floating at the bottom; a click raises or restores.
- **Spotlight** (Ctrl+K, also from text fields) opens search; on 0.4.2 it should be PR 4's
  search. *(port)*
- **Frosted glass** on the top bar, title bars and window frames (a blurred copy of the
  wallpaper under a tint), near-opaque so text stays readable.
- Home, Activity, toasts and Settings work as in Tabs. *(port)*

## How it fits

The window area (`DesktopArea`) takes the tab strip's place (`TabArea`) in the same
`MainContainer`; everything else in the shell is shared. *(port: confirm)*

## Restart

Restart now relaunches Basecamp. October's helper survives a crash on quit and force-stops a
quit that hangs; it gives the new copy no inherited stdio (a freeze fix). *(port: confirm on
0.4.2)*

## Tests

To write with the port: layout choice read/saved; a fresh profile starts in Tabs; window
geometry kept per app across restarts; tiling targets; the dock lists running apps. QML or
widget tests where the October code had none.

## Open for review

- Wallpaper as an Appearance setting here, or with theming later?
- Keep window positions per profile, or start clean each time?
- Below what window width does Desktop fall back to Tabs?
