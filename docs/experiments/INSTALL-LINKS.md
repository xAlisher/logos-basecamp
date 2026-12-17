# Install links: apps from a web page, in a few clicks

Why:

1. **One link for developers.** Promote an app with one link instead of install instructions.
2. **A simpler path for one app or many.** The person clicks, reads one dialog, and installs.
3. **Every security check is kept.** Basecamp checks who signed each app, whether it is trusted,
   whether there is a build for this system, the version and the size, and shows the same
   information App Manager shows.
4. **Community packs.** Anyone can put several apps behind one link and share it on the web or in
   a messenger.

Status: experiment on `xAlisher/logos-basecamp`, branch `exp-0.4.2/deeplink-install`. The
design spec is [DEEPLINK-INSTALL.md](DEEPLINK-INSTALL.md); this page says what the build does.
A mock page with links of every kind is in
[`tests/demo/community-apps/index.html`](../../tests/demo/community-apps/index.html).

## The link

A link names a repository (the address of its `logos-repo.json`, https only) and the apps to
install from it. Values are URL-encoded.

| What | Link |
|---|---|
| One app | `basecamp://app/<app>?repository=<repository URL>` |
| Several apps | `basecamp://install?repository=<repository URL>&app=<app>&app=<app>` |
| The repository only | `basecamp://install?repository=<repository URL>` (every app it lists is offered, all ticked when there are 20 or fewer) |
| Intent form | `basecamp://intent/basecamp.apps.install?p=<base64url of {"repository": "<URL>", "apps": ["<app>", "<app>"]}>` (`apps` left out or empty: the whole repository) |

Rules: `https` repository with a host, no user name or fragment, at most 2048 characters; app
names are letters, digits, `_`, `.` and `-` (starting with a letter or digit), each named once,
at most 20 in one link. Any other parameter, or `repository` given twice, refuses the link.
`basecamp://app/<app>` without `repository` keeps its old meaning: open an installed app.

The intent form goes through the same dialog as the other two. Basecamp handles
`basecamp.apps.install` for links only: no app provides it, so an app inside Basecamp can't
use it to install anything.

## What the person sees

One dialog, titled with what it will do ("Install Address book?", "Install 2 apps from
<repository>?"):

- **"Opened from a link. Basecamp can't tell who made it, so it checks each app itself."**
- **Repository**: the repository's name, a **New** badge if it isn't added yet, its host, and
  one trust line when its apps share one ("Not signed: nobody vouches for it", "Signed by
  <publisher>, not verified", "Signed by <publisher>"). The card opens the details: the full
  address (selectable, with copy), its homepage, whether it is added, and how many apps it has.
- **App** or **Apps** (by how many the link offers): one card per app with its name, version and
  package name, a tick box for apps that can be installed, or the installed app's icon and a
  status for those that can't. An app whose signer differs from the repository's line shows its
  own line. The arrow opens the app's details: version, release date and download size, the
  systems it runs on, what it brings with it, and who signed it.
- A summary of what the click does ("Adds 1 repository · installs 2 apps · 6.2 KB") and the
  buttons: **Cancel**, **Add repository only** (when the repository is new) and **Add and
  install (N)** or **Install (N)**.

After the click the dialog shows each app's progress (**Hide** lets it go on in the
background), then the results: one line per app, **Open** for an installed app, **Details** for
one that didn't install.

## Every case

| Case | What happens | Why |
|---|---|---|
| New repository | **New** badge; the button reads "Add and install"; "Add repository only" is offered | adding a repository is a choice of its own |
| Repository already added | no badge; the button reads "Install"; a turned-off repository is turned on by the click | nothing to add |
| Another added repository has the same name | a warning above the apps: "Another repository you added is also called <name>. Check the address before you add this one." | a look-alike is easy to mistake |
| Not signed | "Not signed: nobody vouches for it", on the repository or the app | the person decides with the facts in front of them |
| Blocked | red "Blocked", no tick box | Basecamp's own trust check refused it, or the signature is damaged or couldn't be checked, for the app or any package it brings |
| Not in the repository | the name as written, a monogram, red "Not in this repository", no tick box; the rest can still install | the link asked for something the repository doesn't have |
| Not an app | red "Not an app", no tick box | links install apps, not modules on their own |
| No build for this system | red "No build for this system", no tick box | there is nothing to install here |
| Already installed | the installed app's icon and "Installed", no tick box | links never reinstall or upgrade |
| `http://` repository, or a malformed link | no dialog; a notification "Link could not be opened" with the reason | refused before anything is read |
| The address isn't a repository | "Not a repository" with the reason; only **Close** | nothing to install from |
| Repository can't be reached | "Couldn't reach the repository" with the reason; **Try again** | a network problem may pass |
| Slow repository | "Reading <host>…" until it answers (20 s at most per request, then "can't be reached") | the person sees it is working |
| A second link while nothing has started (reading, confirming, a problem screen, the results) | the new link replaces the open one, as Cancel would: nothing added or installed | the person's latest click is what they want |
| A second link while adding or installing | the install goes on; a notice says "Another link was opened. Open it again once this install is done." (on the results: "...while this was installing. Open it again now.") | an install is never swapped mid-way |
| A second link while installing with the dialog hidden | a notification: "Apps from another link are still installing. Open this link again when they're done." | there is no dialog to say it in |
| Hidden install ends | a notification says how many installed | the person isn't left guessing |
| Results: download failed | "Download failed"; **Details** shows the full error, selectable | a short line fits; the detail is one click away |
| Results: any other failure | "Couldn't install" (or "Repository not added", "Repository didn't list it", "Can't install on this system"); **Details** as above | plain words first |
| The intent form (`basecamp.apps.install`) | the same dialog and rules as the other link forms | one path, one set of checks |

## Security

The link is untrusted input. It may suggest; it never decides.

- **Nothing happens without the person's click.** Opening a link only reads the repository.
  Cancel, Escape or closing the dialog adds and installs nothing.
- **The link can't skip or answer the dialog**, choose which signers or publishers to trust, or
  mark anything trusted. Basecamp's trust check runs on every app, and any app it isn't sure of
  can't be ticked.
- **The link can't supply icons, names or descriptions that look official.** Icons come only from
  apps already installed; others show a monogram. Names come from the repository and are shown
  next to the package name.
- **The click covers exactly what was shown:** this repository, these apps, from this address,
  for this one install. Each install still goes through Basecamp's install gate (plan,
  dependencies, trust); anything unexpected shows Basecamp's normal install dialog for that app.
  Nothing is remembered: publishers are not added to your trusted list.
- **Limits:** https only, 20 apps per link, 64 KiB descriptor and 8 MiB index, 20 s per
  request, redirects only to https.

## For developers

1. Publish a repository (a `logos-repo.json` with an `indexUrl`, both over https).
2. URL-encode its address and write the link.

One app:

```
basecamp://app/address_book_ui?repository=https%3A%2F%2Fapps.example.org%2Flogos-repo.json
```

A pack (any apps from one repository, up to 20):

```
basecamp://install?repository=https%3A%2F%2Fapps.example.org%2Flogos-repo.json&app=contacts_ui&app=address_book_ui&app=notes_ui
```

On a web page:

```html
<a href="basecamp://install?repository=https%3A%2F%2Fapps.example.org%2Flogos-repo.json&app=contacts_ui&app=address_book_ui">Install the starter pack</a>
```

The same link works pasted into a messenger that opens `basecamp://` links. A pack can name an
app the repository no longer has: that row shows "Not in this repository" and the rest install.
Test a link before you share it: open it, check the dialog, and press Cancel.
