# App roles on Basecamp 0.4.1: the person picks the default app for a role

Experiment note, fork branch `exp-0.4/experiments`. Replaces our October `shell-roles`
branch (IShellHost ABI 4 + ShellApi), which can't be ported: 0.4.1 moved App Manager and
Package Manager out of the shell as apps (#578), made intents always on (#573), and gave
ABI 4 a different meaning.

## The idea

A **role** is a job Basecamp itself needs an app for: the home page, finding apps, managing
packages, Settings. Basecamp ships an app for each. Any app can say it can do that job too;
Basecamp lists the ones that can; **the person** picks the default; the pick can be reset.
Like choosing a default browser.

## Two things a role is, kept apart

0.4.1 already has roles, as **slots** in `app/interfaces/DefaultApps.h` (`Apps` =
`app_manager_ui`, `Packages` = `package_manager_ui`). A slot carries two different things:

| | What | Who may hold it |
|---|---|---|
| **Presentation** | Which app opens for the job (`defaultFor`: `apps.install`, `packages.show`…; the section a sidebar button opens) | Whoever the person picks |
| **Grants** | What the job is allowed to do (`mayAsk`: the confirm-install intents; `callsPackageModules`; `namesLocalFiles`) | Only the app shipped for the slot, or one signed by a publisher the person trusts for it |

Picking a different app for a role moves the **presentation** only. A replacement Package
Manager opens when "show packages" is asked, but it does not get to call `package_manager`
or raise `confirm_install`: those stay with the shipped app, so a one-click "make this my
package manager" can't hand an unknown app the power to install software.
(🛡️ G1 untrusted intents: an app's claim never decides who gets powers.)

## How an app says it can fill a role

By providing the role's intent, in its manifest, like any intent:

```json
"provides": [ { "intent": "home.show" } ]
```

| Role | Intent | Shipped app |
|---|---|---|
| home | `home.show` | Basecamp's home page (the shell's New tab) |
| apps | `apps.search` | App Manager |
| packages | `packages.show` | Package Manager |
| settings | `basecamp.settings.open` | the shell's Settings |

Only these role intents are listed; Basecamp never offers an arbitrary intent as a role.
They sit outside the `basecamp.` namespace on purpose: 0.4.1's intent registry refuses an app
that provides a `basecamp.*` or `logos.*` intent (reserved for the shell and the platform), and
a role is exactly something an app provides. (`settings` is the exception: the shell is its
only provider today.)

## Where the person picks

Settings › Appearance (home) and later Settings › Default apps (all roles): the shipped app
first, then every installed app that provides the role's intent, with its name, icon and
signer (the same facts the intent chooser shows). The pick is stored per profile
(`[BasecampShell] home=<module name>`).

A pick stops applying, and Basecamp falls back to the shipped app, when the app is
uninstalled, no longer provides the intent, or fails to open. Safe mode (`--default-shell`,
Shift at launch) uses the shipped apps.

## Prototype in this branch: the home role

- Host: `MainUIBackend::roleCandidates(role)` returns the installed providers of a role's
  intent (`home` → `home.show` only, for now), from the intent registry.
- Shell: Settings › Appearance › Home lists "Basecamp home" plus the candidates. With an app
  picked, every New tab opens that app instead of the home page.
- Fixture: `tests/fixtures/roles/home_demo` provides `home.show`.

## Not done (next)

- Apps, packages and settings roles (the grant split above must land first, in DefaultApps).
- A role's app being asked to show something specific (`packages.show` with a package name):
  that already works through intents for the shipped apps.
- Search as a role (the October shell-objects work) depends on this.
