# PR 1: shell choice (start order, allow-list, crash fallback)

Draft spec 2026-12-16. Code today: fork branch `exp-0.4/polish` commit 8a547294
(`app/interfaces/ShellChoice.h`, `app/window.cpp`, `src/ShellPrefs.*`,
`tests/shell_choice_test.cpp`); moving to `exp-0.4.2/shell`.

## What it does

At start, the host decides which shell (`main_ui` build) to load:

1. `BASECAMP_SHELL` in the environment, if set (testing, safe mode).
2. Else the choice saved in the profile: `[BasecampShell] shell=`.
3. Else the default shell.

The result is used only if it names a shell **shipped with this Basecamp** and that shell is
present. Anything else (unknown name, a path, a missing build) starts Legacy. A settings
value can never make the host load an arbitrary library. (🛡️ G2 fail closed.)

## Crash fallback

Before loading the chosen shell the host writes a `starting` marker; once the shell is up it
removes it. A marker left behind (crash or kill during start) is a strike.

- A shell the person chose falls back to Legacy after **1** strike.
- The default shell, which nobody chose, after **2** in a row, so one killed run does not
  move a fresh profile off it for good.

On fallback Basecamp starts Legacy and says why once (log now; a notice once PR 3 lands).

## Settings

Settings › Appearance › Shell lists the shipped shells with one line each, marks the
chosen one, and shows "Applies after restart" with a Restart now button when the choice
differs from the running shell. The row is hidden while only Legacy ships, so this PR alone
changes nothing on screen.

## Tests (in the PR)

`tests/shell_choice_test.cpp`: fresh profile → default; no default shipped → Legacy; legacy
values (`""`, `legacy`, `default`) → Legacy; environment wins; unknown names and paths never
load; chosen shell falls back sooner; display names. To add for review: the marker/strike
sequence in `window.cpp` extracted into a testable function, with a test that fails before.

## Open for review

- Restart now: relaunch helper vs asking the person to quit and start again.
- Where the fallback notice shows before PR 3 (notifications) exists.
