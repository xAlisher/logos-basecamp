#include "keycard_membership_stub_backend.h"

#include "logos_sdk.h"

#include <QJsonDocument>
#include <QJsonObject>

QString KeycardMembershipStubBackend::deliver(const QString& dispatch, const QString& intent,
                                              const QString& paramsJson, const QString& requester)
{
    if (intent != QStringLiteral("rln.membership.get")) return QStringLiteral("{\"ok\":false}");
    const QString network = QJsonDocument::fromJson(paramsJson.toUtf8()).object()
                                .value(QStringLiteral("network")).toString();
    setRequest(requester + QStringLiteral(" asked for a membership")
               + (network.isEmpty() ? QString() : QStringLiteral(" on ") + network));
    // Shown: that is the answer. Getting the membership is this app's work from here.
    if (isContextReady())
        modules().bind_intents(QStringLiteral("intents_module"))
            .respondAsync(dispatch, true, QStringLiteral("{\"shown\":true}"), QString(), [](QString) {}, Timeout(10000));
    return QStringLiteral("{\"ok\":true}");
}
