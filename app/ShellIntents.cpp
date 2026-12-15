#include "ShellIntents.h"

#include "DefaultApps.h"
#include "IntentRegistry.h"

#include <QJsonArray>

namespace ShellIntents {

void registerWith(IntentRegistry* registry,
                  const QString& shellModuleName,
                  const QString& displayName,
                  const QString& iconSource)
{
    if (!registry) return;

    registry->registerShellUses(shellModuleName, kShellUses);

    QStringList provides = kNavigationIntents;
    provides += kPackageConfirmIntents;
    provides += kServiceIntents;

    registry->registerShellProvider(shellModuleName, provides,
                                    kNavigationIntents, displayName, iconSource);

    for (const QString& intent : logos::defaultapps::restrictedIntents())
        registry->restrictIntentToRequesters(intent, logos::defaultapps::requestersFor(intent));
}

QJsonObject moduleDeclaration(const QString& shellModuleName,
                              const QString& displayName,
                              const QString& iconSource,
                              const QString& linkRequesterName,
                              const QStringList& extraUses)
{
    QStringList intents = kPackageConfirmIntents;
    for (const QString& intent : logos::defaultapps::restrictedIntents()) {
        if (!intents.contains(intent)) intents << intent;
    }
    QJsonObject restricted;
    for (const QString& intent : intents) {
        QStringList backends = logos::defaultapps::backendsFor(intent);
        // The module takes no empty list: the shell, which never asks.
        if (backends.isEmpty()) backends << shellModuleName;
        restricted.insert(intent, QJsonArray::fromStringList(backends));
    }
    return QJsonObject{
        {QStringLiteral("name"), shellModuleName},
        {QStringLiteral("reservedPrefix"), QStringLiteral("basecamp.")},
        // Plus what a notification's button asks for: Basecamp asks for it on
        // the person's click (MainUIBackend::raiseNotificationIntent).
        {QStringLiteral("uses"), QJsonArray::fromStringList(kShellUses + extraUses)},
        {QStringLiteral("provides"), QJsonArray::fromStringList(kNavigationIntents + kPackageConfirmIntents + kServiceIntents)},
        {QStringLiteral("handoff"), QJsonArray::fromStringList(kNavigationIntents)},
        {QStringLiteral("displayName"), displayName},
        {QStringLiteral("iconSource"), iconSource},
        {QStringLiteral("restricted"), restricted},
        {QStringLiteral("link"), QJsonObject{
             {QStringLiteral("name"), linkRequesterName},
             {QStringLiteral("webIntents"), QJsonArray::fromStringList(kWebReachableIntents)}}},
    };
}

} // namespace ShellIntents
