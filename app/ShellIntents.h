#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

class IntentRegistry;

namespace ShellIntents {

inline const QStringList kPackageConfirmIntents = {
    QStringLiteral("basecamp.packages.confirm_install"),
    QStringLiteral("basecamp.packages.confirm_uninstall"),
    QStringLiteral("basecamp.packages.confirm_upgrade"),
};

// PURE NAVIGATION, and hand-offs to a one. `ok` means "you are there", not "we
// are done", so the broker must not bounce the user back out of a destination
// it was asked to take them to.
inline const QStringList kNavigationIntents = {
    QStringLiteral("basecamp.repositories.manage"),
    QStringLiteral("basecamp.settings.open"),
    QStringLiteral("basecamp.apps.open"),
    QStringLiteral("basecamp.apps.launch"),
    QStringLiteral("basecamp.packages.open"),
};

// Bring a named app forward: `{ "app": "wallet_ui" }`.
inline const QString kAppLaunchIntent = QStringLiteral("basecamp.apps.launch");
inline const QString kPackagesOpenIntent =
    QStringLiteral("basecamp.packages.open");
inline const QString kAppLaunchParam  = QStringLiteral("app");

// An app tells the person something happened: `{ title, body?, level?, tag? }`,
// answered `{ id }` (docs/experiments/NOTIFICATIONS.md). Provided by the shell,
// serviced in C++ (NotificationCenter). NOT navigation (it takes nobody
// anywhere) and NOT web-reachable: a link must never be able to post one.
inline const QString kNotificationsPostIntent = QStringLiteral("basecamp.notifications.post");

// An app offers things for home's search to find: `{ objects: [envelope…] }`,
// answered `{ ids }`; and takes them back: `{ keys: [...] }` or
// `{ all: true }` (docs/experiments/OBJECTS.md). Serviced in C++
// (ObjectStore); the publisher is the attested requester. NOT navigation and
// NOT web-reachable.
inline const QString kObjectsPublishIntent = QStringLiteral("basecamp.objects.publish");
inline const QString kObjectsRetractIntent = QStringLiteral("basecamp.objects.retract");

// Home widgets that apps provide (docs/custom-shell/WIDGETS.md). An app says
// what its card shows: `{ widget, state }`, serviced in C++ (WidgetStore);
// the app is the attested requester. NOT navigation and NOT web-reachable.
inline const QString kWidgetsUpdateIntent = QStringLiteral("basecamp.widgets.update");
// A card's button, back to the app that owns the card: `{ widget, action }`.
// Only the shell may send it (restricted below), under this requester name.
inline const QString kWidgetActionIntent = QStringLiteral("home.widget.action");
inline const QString kWidgetActionRequester = QStringLiteral("basecamp");

// Everything the shell provides that is serviced without a dialog or a move:
// in its provides, in neither list above.
inline const QStringList kServiceIntents = {
    kNotificationsPostIntent,
    kObjectsPublishIntent,
    kObjectsRetractIntent,
    kWidgetsUpdateIntent,
};

// Which of the shell's own capabilities a URL clicked outside Basecamp may
// reach. A SUBSET of what the shell provides, and deliberately not all of it:
// every entry here is something a web page can cause, so the confirm intents —
// which gate installing and removing packages — are absent and must stay so.
//
// SPELLED OUT, NOT `= kNavigationIntents`. The alias was the bug: because the
// broker skips the chooser when the shell is the provider (IntentBroker's
// `isShellProvider(only)` branch), this list is the entire boundary between a
// web page and a shell capability — there is no consent step behind it. As an
// alias, adding a navigation intent for an internal reason silently published
// it to every browser, in one line, with nothing at the edit site saying so.
//
// Adding an entry here is a decision to let any web page cause it, unprompted.
inline const QStringList kWebReachableIntents = {
    QStringLiteral("basecamp.repositories.manage"),
    QStringLiteral("basecamp.settings.open"),
    QStringLiteral("basecamp.apps.open"),
    QStringLiteral("basecamp.apps.launch"),
    QStringLiteral("basecamp.packages.open"),
};

// What the shell itself asks for.
inline const QStringList kShellUses = {
    QStringLiteral("packages.show"),
    QStringLiteral("packages.install"),
    QStringLiteral("apps.install"),
    QStringLiteral("apps.search"),
    kWidgetActionIntent,
};

// Declare the shell's provides, hand-offs, uses and requester restrictions:
// each intent a default-app slot may raise (DefaultApps.h), only that slot's
// app and backend may.
void registerWith(IntentRegistry* registry,
                  const QString& shellModuleName,
                  const QString& displayName,
                  const QString& iconSource);

// The same, for intents_module's declare_shell, with the link requester. Each
// confirm intent only from the backends of the slots that may raise it (the
// module knows modules, and an app asks through its backend): the module lets
// any package that declares a shell intent ask for it otherwise.
QJsonObject moduleDeclaration(const QString& shellModuleName,
                              const QString& displayName,
                              const QString& iconSource,
                              const QString& linkRequesterName);

} // namespace ShellIntents
