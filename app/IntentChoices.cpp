#include "IntentChoices.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

IntentChoices::IntentChoices(QString filePath)
    : m_path(std::move(filePath))
{
    load();
}

QString IntentChoices::providerFor(const QString& intent, const QString& requester,
                                   const QStringList& offered) const
{
    // The requester's own rule first, then "any app"; each only while its
    // provider is one the chooser would offer.
    for (const QString& who : {requester, kAnyApp}) {
        for (const Rule& rule : m_rules) {
            if (rule.intent != intent || rule.requester != who) continue;
            if (offered.contains(rule.provider)) return rule.provider;
        }
    }
    return QString();
}

void IntentChoices::remember(const QString& intent, const QString& requester, const QString& provider)
{
    if (intent.isEmpty() || requester.isEmpty() || provider.isEmpty()) return;
    revoke(intent, requester);
    m_rules.prepend({intent, requester, provider, QDateTime::currentDateTimeUtc()});
    save();
}

bool IntentChoices::revoke(const QString& intent, const QString& requester)
{
    const qsizetype before = m_rules.size();
    m_rules.removeIf([&](const Rule& rule) {
        return rule.intent == intent && rule.requester == requester;
    });
    if (m_rules.size() == before) return false;
    save();
    return true;
}

int IntentChoices::revokeAll()
{
    const int count = int(m_rules.size());
    if (count == 0) return 0;
    m_rules.clear();
    save();
    return count;
}

int IntentChoices::prune(const std::function<bool(const QString&, const QString&)>& stillProvides)
{
    const qsizetype gone = m_rules.removeIf([&](const Rule& rule) {
        return !stillProvides(rule.provider, rule.intent);
    });
    if (gone > 0) save();
    return int(gone);
}

void IntentChoices::record(const QString& requester, const QString& intent,
                           const QString& provider, const QString& outcome)
{
    m_history.prepend({QDateTime::currentDateTimeUtc(), requester, intent, provider, outcome});
    while (m_history.size() > kHistoryCap) m_history.removeLast();
    save();
}

void IntentChoices::clearHistory()
{
    if (m_history.isEmpty()) return;
    m_history.clear();
    save();
}

void IntentChoices::load()
{
    if (m_path.isEmpty()) return;
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();

    for (const QJsonValue& v : root.value(QStringLiteral("rules")).toArray()) {
        const QJsonObject o = v.toObject();
        Rule rule{o.value(QStringLiteral("intent")).toString(),
                  o.value(QStringLiteral("requester")).toString(),
                  o.value(QStringLiteral("provider")).toString(),
                  QDateTime::fromString(o.value(QStringLiteral("createdAt")).toString(), Qt::ISODate)};
        // A hand-edited file never yields a rule that matches everything.
        if (rule.intent.isEmpty() || rule.requester.isEmpty() || rule.provider.isEmpty()) continue;
        m_rules.append(rule);
    }
    for (const QJsonValue& v : root.value(QStringLiteral("history")).toArray()) {
        if (m_history.size() >= kHistoryCap) break;
        const QJsonObject o = v.toObject();
        m_history.append({QDateTime::fromString(o.value(QStringLiteral("at")).toString(), Qt::ISODate),
                          o.value(QStringLiteral("requester")).toString(),
                          o.value(QStringLiteral("intent")).toString(),
                          o.value(QStringLiteral("provider")).toString(),
                          o.value(QStringLiteral("outcome")).toString()});
    }
}

void IntentChoices::save() const
{
    if (m_path.isEmpty()) return;
    QJsonArray rules;
    for (const Rule& rule : m_rules) {
        rules.append(QJsonObject{{QStringLiteral("intent"), rule.intent},
                                 {QStringLiteral("requester"), rule.requester},
                                 {QStringLiteral("provider"), rule.provider},
                                 {QStringLiteral("createdAt"), rule.createdAt.toString(Qt::ISODate)}});
    }
    QJsonArray history;
    for (const Event& event : m_history) {
        history.append(QJsonObject{{QStringLiteral("at"), event.at.toString(Qt::ISODate)},
                                   {QStringLiteral("requester"), event.requester},
                                   {QStringLiteral("intent"), event.intent},
                                   {QStringLiteral("provider"), event.provider},
                                   {QStringLiteral("outcome"), event.outcome}});
    }
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(QJsonObject{{QStringLiteral("rules"), rules},
                                                {QStringLiteral("history"), history}})
                          .toJson(QJsonDocument::Compact)) < 0
        || !file.commit())
        qWarning() << "IntentChoices: failed to write" << m_path;
}
