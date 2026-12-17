# Deep links that add a repository and install apps, with one confirmation

Status: spec for the experiment on `xAlisher/logos-basecamp` branch `exp-0.4.2/deeplink-install`
(from `exp-0.4.2/shell`, Basecamp 0.4.2 plus our shell), and a local fork of
`logos-app-manager-ui` (branch `deeplink-install`, `/extra/tmp/deeplink-install/app-manager-ui`).
Contract: logos-co/logos-basecamp#626 and its comments. Web side: logos-co/logos-web#421.
What the build does, for link authors and reviewers: [INSTALL-LINKS.md](INSTALL-LINKS.md).

## 1. What it does

A link names a repository (`logos-repo.json`) and zero, one or several apps in it. Basecamp
reads the repository, then shows one dialog:

- **One app:** the repository (name, address, whether it is added, who it says signed it) and
  that app, checked, with one primary button: **Add and install** (or **Install** when the
  repository is added already).
- **Several apps, or the whole repository:** the same dialog listing every app the repository
  has, each with a checkbox. The apps the link names are checked; the person can check or
  uncheck any of them. The button counts what it will do: **Add and install 3 apps**.

Nothing is added, turned on or installed until the person presses the primary button. After
it, the dialog closes, Basecamp shows Applications (App Manager), and the repository's title
row there shows one overall progress line, for example `Installing 2 of 3 · 45%`, ending in
`Installed 3 of 3` or `Installed 2 of 3 · 1 not installed`.

## 2. Link format

Three spellings, one meaning. All are parsed by `LinkUrl::parse()` into one request kind,
`AddAndInstall {repository, apps}`. Today's links keep working unchanged.

| Form | Example | Notes |
|---|---|---|
| One app (extends today's `app/` form) | `basecamp://app/chat_ui?repository=https%3A%2F%2Fexample.org%2Flogos-repo.json` | Without `repository` it is today's `basecamp.apps.launch` link, unchanged. |
| Readable, several apps | `basecamp://install?repository=https%3A%2F%2Fexample.org%2Flogos-repo.json&app=a_ui&app=b_ui` | `app` repeats. No `app` at all = the whole repository. |
| #626's form: parameters on an intent | `basecamp://intent/basecamp.apps.install?p=<base64url of {"repository":"https://…","apps":["a_ui","b_ui"]}>` | `apps` omitted or `[]` = the whole repository. |

Decisions:

- #626 proposed "parameters on existing intents, no new URL form". The intent form is
  supported as proposed. The two query forms exist because link authors (the website's 15
  "Load app" cards, game-jam guides, starter packs) write links by hand, and base64 is not
  hand-writable. `basecamp://app/<name>` is what logos.co already uses, so adding
  `?repository=` to it is the smallest step for the site.
- `basecamp.apps.install` is handled by the shell for links only. It is not registered as a
  provided intent, so apps cannot request it (out of scope; an app that wants this can ask
  later).
- `basecamp.repositories.manage {add}` from #626 is not implemented separately: a
  whole-repository link with every box unchecked offers **Add repository** alone, which is
  the same outcome through the same dialog.

## 3. Validation (G1 untrusted input, G3 meaning not shape)

Every part of the link is attacker-controlled. It may suggest; it never decides.

At parse time (`LinkUrl`, pure, unit-tested), refused with a reason in the log and the
existing "A link could not be opened" toast, no dialog:

| Check | Rule |
|---|---|
| Whole URL | existing rules: at most 8192 characters, no control characters, no fragment, no user info |
| Repository URL | present; `https` only; a host; no user info, no fragment; at most 2048 characters |
| App names | each `^[A-Za-z0-9][A-Za-z0-9_.-]{0,127}$`; no duplicates |
| Count | at most 20 apps named in one link |
| Query keys | `app/` form: only `repository`. `install` form: only `repository` and `app`. Unknown keys are refused, as today. `repository` given twice is refused. |
| Intent form | `p` must decode to an object with `repository` (string) and optional `apps` (list of strings); any other key is refused. |

When reading the repository (backend `LinkInstallFlow`, unit-tested with a fake fetcher):

| Check | Rule |
|---|---|
| Descriptor | at most 64 KiB, JSON object, `indexUrl` present and `https` |
| Index | at most 8 MiB, JSON object with a `packages` list |
| Redirects | followed only to https (Qt's NoLessSafeRedirectPolicy) |
| Time | 20 s per request; a timeout is "unreachable" |
| App rows | only packages whose newest version's manifest has `type` `ui_qml` (an app) are listed |

On the button (backend, again, G3 enforce where it acts): the chosen names must be a subset of
the apps the dialog listed as installable, 1 to 20 of them (or none, for "Add repository"
alone). After the repository is added, each name must be in Basecamp's own catalog **from
that repository URL**; one that is not is dropped and reported, never looked up elsewhere.

## 4. The dialog

Built on `IntentDialog` like `IntentChooserDialog` (Alisher's style reference): same title
style, `preferredWidth: 480`, escape-only close, `LogosListView` of card rows with
`LogosFrame`, `LogosItemDelegate`, `LogosTile` (32 px) and name over package name, the same
"From" address row with `LogosSelectableText` and `LogosCopyButton`, and the buttons in
`rightActions`: Cancel, then the primary. The multi-app case adds a `LogosCheckbox` at the
end of each row. Nothing is restyled (G5).

Header, top to bottom:

1. "Opened from a link. Basecamp can't tell who made it." (G1: the source is a web page with no
   identity Basecamp can vouch for; this is the only provenance there is.)
2. The repository card: its display name, its address with copy, and a state line.
3. The apps list.

States (the backend's `phase`, one at a time):

| Phase | Shown | Buttons |
|---|---|---|
| `loading` | "Reading the repository…" with a spinner, the address | Cancel |
| `ready` | repository card and apps | Cancel, primary |
| `unreachable` | "Basecamp couldn't reach this repository." plus the reason (timeout, HTTP status, TLS) | Cancel, Try again |
| `invalid` | "This address isn't a Basecamp repository." plus the reason | Close |

Repository state line (in `ready`):

| Case | Line |
|---|---|
| not added | "New repository. It will be added to your repositories." |
| added and on | "Already in your repositories." |
| added but turned off | "In your repositories but turned off. It will be turned on." |
| another added repository uses the same `name` | warning notice: "Another repository you added is also called <name>." |
| index has no signatures | "Unsigned. Nobody vouches for these apps." |
| index has signatures | "Says it is signed by <signer names>. Basecamp checks each signature before it installs." (G8: what the index claims, not a verified fact) |

App rows:

| Status | Row |
|---|---|
| `available` | checkbox; checked if the link named it (all, for a whole-repository link of up to 20 apps) |
| `installed` | "Installed" in place of the checkbox (links never upgrade or reinstall) |
| `no_build` | "No build for this system", no checkbox |
| `not_found` | named by the link but not in this repository: the name as plain text, "Not in this repository", no checkbox. The rest can still install (#626 test). |
| `not_app` | named by the link but the package is not an app: "Not an app", no checkbox |

One-app link: only that app's row is shown (Alisher: "app checked + one button"). Several apps
or the whole repository: the apps the link names first, in its order (also the ones the
repository doesn't have, so they are seen without scrolling), then every other app the
repository lists, by name. The list shows four and a half rows, so a cut row says there is more.

Primary button: "Add and install" / "Install" / "Add and install N apps" / "Install N apps" /
"Add repository" (nothing checked, repository not added). Disabled when it would do nothing
or more than 20 are checked ("Up to 20 apps at a time.").

One link at a time (as built in dlb8): a second link replaces the open one while nothing has
started (loading, the confirm screen, a problem screen, the results); while an add or install
runs it waits, and the dialog (or, when hidden, a notification) says to open it again when the
install is done. See [INSTALL-LINKS.md](INSTALL-LINKS.md) for every case.

## 5. After the button

(v1. In v2 the dialog stays up and shows progress and results, and a failure to add is said there: see "v2 as built".)

1. The dialog closes; Basecamp shows Applications.
2. Not added: `addRepository(url)`; turned off: `setRepositoryEnabled(url, true)`. Failure:
   a notice "Couldn't add the repository" with the downloader's reason; nothing installs.
3. Wait for Basecamp's catalog to list the repository (catalog refresh after the change, 60 s
   deadline). Each chosen app must be in it from that URL (G3).
4. Basecamp approves those apps for this one batch: `PackageCoordinator::approveFromLink(url,
   names)`, valid 10 minutes, for requester `app_manager_ui` only, each name once.
5. Basecamp asks App Manager `apps.install {name, repositoryUrl, names}` (new optional `names`,
   type `array`; G7: both sides change in this pair of branches).
6. App Manager installs them one after another (one install request at a time, so Basecamp's
   gate is never asked twice at once). For each, Basecamp's install gate runs as always:
   plan, dependencies, trust. If the gate's request matches the approval (same name, same
   repository, requester App Manager), the plan resolved, nothing comes from another
   repository, and the trust check finished without a block, Basecamp answers it as the
   dialog's Continue would. Otherwise it shows its normal install dialog for that app (G2:
   anything unexpected asks; it never installs silently). The person can cancel that one; the
   batch goes on.

The person's one click is the consent for exactly: this repository, these apps, from this
URL, their plans as resolved, within 10 minutes. Nothing remembers it beyond that (#626:
"an always choice can never be remembered for something a link started"); publishers are not
added to Trusted Publishers by it.

## 6. Progress model (App Manager)

App Manager keeps one batch per repository URL: `total`, `done`, `failed`, `current` (the app
installing now) and its download fraction from `InstallProgress`. It is published as the
`batches` property: `{ <repositoryUrl>: {state, total, done, failed, current, percent} }`.

- `percent = floor(100 * (done + failed + fraction(current)) / total)`, where fraction is the
  current plan's bytes received over total (0 when unknown, 0.95 once it is installing).
  Monotonic within a batch.
- `state`: `installing`, `done` (all installed), `failed` (any not installed).
- Text, on the section's title row, between the title and the count:
  `Installing 2 of 3 · 45%` with a small `LogosProgressBar`; `Installed 3 of 3`;
  `Installed 2 of 3 · 1 not installed`.
- A finished batch's line stays 10 s when everything installed, and until the next batch for
  that repository when something did not.
- A second batch for a repository whose batch is running is refused (`failed`), which Basecamp
  reports; one at a time keeps the count honest.

## 7. Cancel and failure

(v1. In v2 these show on the results screen, or in a notification if the dialog was hidden.)

| When | What happens |
|---|---|
| Cancel or Escape in the dialog | nothing added, enabled or installed (tested) |
| Repository unreachable / invalid | the dialog says so; no button can add or install (G2) |
| Adding fails | notice; nothing installs |
| An app missing from the catalog after adding | dropped, notice names it; the rest install |
| An app's gate falls back to the dialog and the person cancels | that app is not installed; the batch goes on |
| An install fails | the batch goes on; the end state says how many were not installed; the app's tile shows its own error as today |
| Approval expires (10 min) | any gate after that shows the normal dialog |
| App Manager can't take the batch | notice "App Manager couldn't start the installs" |

## 8. Where the code goes (G4, G6)

- `app/links/LinkUrl.*`: new request kind and the three forms.
- `app/links/LinkInstallFlow.*`: the flow and its state (`phase`, `repository`, `apps`),
  fetch and checks, confirm/cancel/retry; host actions injected as callables so it is tested
  without modules.
- `app/links/LinkRequestCoordinator.*`: hands `AddAndInstall` to the flow.
- `app/MainUIBackend.*`: `linkInstall` property, `confirmLinkInstall(names)`,
  `cancelLinkInstall()`, `retryLinkInstall()`; wiring to `PackageCoordinator`.
- `app/PackageCoordinator.*`: `approveFromLink()` and the matching auto-answer, with the
  fallback to the dialog.
- `src/Basecamp/Shell/LinkInstallDialog.qml`, hosted in `OverlayDialogs.qml`: data in,
  signals out.
- App Manager fork: `names` on `apps.install`, the batch runner, `batches`, the section title
  line.

## 9. Tests

- `tests/link_url_test.cpp`: the three forms; refusals: non-https, `http://`, `file:`, missing
  repository, user info, fragment, bad app name, duplicate, 21 apps, unknown key, repeated
  `repository`, bad intent payload; today's forms unchanged.
- `tests/link_install_flow_test.cpp`: loading to ready; unreachable (fetch error, timeout) and
  retry; invalid descriptor, non-https `indexUrl`, oversize; app statuses (installed,
  not_found, not_app, no_build); one-app vs several; confirm with a name not offered is refused;
  confirm with more than 20 refused; cancel does nothing; add failure installs nothing; a name
  missing from the catalog after adding is dropped.
- `tests/qml/tst_LinkInstallDialog.qml`: each phase renders; checkbox toggles; button label and
  enabled state; cancel emits only cancel.
- App Manager `tests/cpp`: a batch installs in order, one at a time; a failure goes on; the
  progress numbers; a second batch for the same repository is refused; `names` only from
  Basecamp.

## v2 dialog structure (Alisher, 2026-12-17, after the first hand test): built in dlb5

Why: the repository card mixes identity, consequence, raw URL and the trust verdict in one grey block; the dialog lacks the detail level of the one-by-one install and of "add repository only".

1. **Two layers.** Always visible: what you get, who signed it, what blocks, what the click does. Behind a drill: the same content as the app's Details panel (full repository address + copy, description, homepage, required packages with Will install / Already have, platforms, sizes).
2. **Source row:** repository name, NEW badge, host only, trust chip (same words as Applications); › drills in. A same-name warning is a banner under the row, never hidden.
3. **App rows:** name, version, own trust chip only when it differs from the source's; blocked rows show the reason instead of a checkbox (Installed, No build for this system, Not in this repository); › drills in.
4. **Summary line** above the buttons: "Adds 1 repository · installs N apps + M packages · size".
5. **"Add repository only" stays visible** as a secondary button whenever the repository is new (decided: visible for now, not in a ⋯ menu).
6. **Drill opens in place** inside the dialog (slide, ‹ back), checkbox state kept (decided).
7. **Results screen (decided):** after the click the dialog stays and shows progress, then a results screen: what was added and what was installed. Every installed app row has an **Open** button; a failed row says why (one line) with Details; skipped rows say skipped. Primary button Done. App Manager's row progress stays as is.
8. Titles: "Install Address Book?" / "Install 3 apps from <repo>?" / "Add <repo>?" (nothing ticked).

### v2 as built (dlb5)

**Trust is Basecamp's own check (G1, G2).** Once the index is read, the flow asks
`PackageCoordinator::judgeLinkApps({app: plan})` for every installable app: the app plus what it
would download from this repository, judged with the same `judgePlan` and keyring as the install
dialog, against the link repository's own index entries (the repository may not be added yet). The
answer is `trustSummary()` per app. Until it comes, every app's `trust` is `{pending: true}`, the
source row says "Checking who signed it…", and neither Add and install nor Add repository only can
be clicked. An app whose verdict is unknown or invalid, or that brings a package whose verdict is,
or whose summary says blocked, becomes status `blocked` with `blockedBy`, unticked and not offered.

**One verdict, said once.** The verdict most of the apps share is the repository's (`repository.trust`),
shown on the source row; an app whose verdict differs carries `ownTrust: true` and shows its own.
Words are Trust.js's (as Applications), except an untrusted signer with a name: "Signed by X, not
verified" (G8).

**State the dialog reads** (`LinkInstallFlow::state()`):
- `repository`: url, host, name, displayName, description, homepage (https only), added, enabled,
  sameNameAs, trust, appCount.
- `apps[]`: name, displayName, version, size, downloadSize (app + what it installs), description,
  homepage, releasedAt, platforms (manifest `main` keys; none = any system), status (available,
  installed, no_build, not_found, not_app, blocked), checked, trust, ownTrust, blockedBy,
  packages[] {name, version, size, state install | have | outside} (dependencies resolved
  through the index, newest version; installed ones are "have"; ones the index lacks "outside").
- `judging`.
- `progress` (after the click): step (adding, listing, installing, ""), hidden, repositoryOnly,
  added, enabled, repositoryError, items[] {name, displayName, version, state waiting | installing
  | installed | failed | skipped, reason, error, fraction}.

**After the click the dialog stays.** Phase `working` shows each chosen app (Waiting, Downloading ·
N%, Installed) from package_downloader's `downloadProgress` (through
`PackageCoordinator::packageDownloadProgress`, summed over the app and the packages it installs, 90 %
of the bar) and from what is on disk after each install. Phase `results` says what was added and
what became of each app: Installed with Open (opens it as a tab; the dialog stays), "Not installed:
<first sentence>" with Details (the whole message), "Skipped: <why>" for what the link named but
the dialog couldn't offer. Done closes it. Hide (or Escape) while working closes the dialog, shows
Applications, and the installs go on; when they end, a notification from App Manager says how it
went ("Installed 2 apps from X" / "Installed 1 of 2 apps from X"), tap opens Applications.
Add repository only ends on "<repo> added. N apps available in Applications." with Open
Applications.

**apps.install answers at the end (G7).** With `names`, App Manager now answers Basecamp's request
when the batch ends, with data `{results: [{name, outcome, error}]}` in the order tried; outcome is
installed, failed, cancelled (its own dialog was cancelled), not_listed, unavailable (can't install
here) or installed_already. A refusal (malformed, not Basecamp, a batch already running, nothing
listed at the deadline) still answers at once, without results. App Manager's metadata.json
declares `"result": [{"name": "results", "type": "array", "required": false}]`. The flow maps:
installed → installed; cancelled → skipped; installed_already → skipped (installed); failed,
not_listed, unavailable → failed with the reason; no word about an app → installed if it is on
disk, else failed. If the request is refused, or the broker gives up (10 minutes after App Manager
accepted it), each app is installed if on disk, else failed ("Applications didn't take it").

**Footer by state:** loading Cancel · unreachable Cancel, Try again · invalid Close · ready, new
repository, ticked: Cancel, Add repository only, Add and install (N) · nothing ticked: Cancel, Add
repository · added: Cancel, Install (N) · added but turned off: Turn on and install (N) · everything
installed: Open <App>, Done · working: Hide · results: Done (repository only: Open Applications, Done).

**The drill** is a page pushed on a StackView inside the dialog (slides in, ‹ Back). Source: name,
NEW, Basecamp's verdict, description, the full address with copy, homepage, whether it is in your
repositories, how many apps, the same-name warning. App: name, package name, verdict, its tick
(the same state as the list's), description, version · released · download size, Runs on, Will
install / Already have / From another repository, homepage, the repository's address with copy.
App Manager's Details panel runs in its own engine and can't be imported by the shell, so the
drill mirrors its sections with the design system's components rather than sharing its file.

**Removed (G6):** `linkInstallNotice` and its ConfirmationDialog path; `cancelLinkInstall` became
`dismissLinkInstall` (Cancel, Hide or Done by phase); new `openLinkInstallApp(name)` (only an app the
dialog shows as installed) and `showApplicationsFromLink()`.

