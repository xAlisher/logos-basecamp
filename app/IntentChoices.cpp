#include "IntentChoices.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

IntentChoices::IntentChoices(QString filePath)
    : m_path(std::move(filePath))
{
    load();
}

QString IntentChoices::providerFor(const QString& intent, const QString& requester,
                                   const QStringList& offered) const
{
    // The requester's own rule first, then "any app"; each only while its
    // provider is one the chooser would offer. A block ends the search.
    for (const QString& who : {requester, kAnyApp}) {
        for (const Rule& rule : m_rules) {
            if (rule.intent != intent || rule.requester != who) continue;
            if (rule.blocked) return QString();
            if (offered.contains(rule.provider)) return rule.provider;
        }
    }
    return QString();
}

bool IntentChoices::blocks(const QString& intent, const QString& requester) const
{
    return std::any_of(m_rules.cbegin(), m_rules.cend(), [&](const Rule& rule) {
        return rule.blocked && rule.intent == intent && rule.requester == requester;
    });
}

void IntentChoices::remember(const QString& intent, const QString& requester, const QString& provider)
{
    if (intent.isEmpty() || requester.isEmpty() || provider.isEmpty()) return;
    revoke(intent, requester);
    m_rules.prepend({intent, requester, provider, QDateTime::currentDateTimeUtc()});
    save();
}

bool IntentChoices::block(const QString& intent, const QString& requester)
{
    if (intent.isEmpty() || requester.isEmpty() || requester == kAnyApp) return false;
    revoke(intent, requester);
    m_rules.prepend({intent, requester, QString(), QDateTime::currentDateTimeUtc(), true});
    save();
    return true;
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
        return !rule.blocked && !stillProvides(rule.provider, rule.intent);
    });
    if (gone > 0) save();
    return int(gone);
}

bool IntentChoices::firstRefusal(const QString& intent, const QString& requester)
{
    const QString key = intent + QChar(u'\n') + requester;
    if (m_refused.contains(key)) return false;
    m_refused.insert(key);
    return true;
}

void IntentChoices::record(const QString& requester, const QString& intent,
                           const QString& provider, const QString& outcome)
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (outcome == QLatin1String("blocked") && !m_history.isEmpty()) {
        Event& last = m_history.first();
        if (last.outcome == outcome && last.requester == requester && last.intent == intent) {
            last.at = now;
            ++last.count;
            save();
            return;
        }
    }
    m_history.prepend({now, requester, intent, provider, outcome});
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
                  QDateTime::fromString(o.value(QStringLiteral("createdAt")).toString(), Qt::ISODate),
                  o.value(QStringLiteral("blocked")).toBool()};
        // A hand-edited file never yields a rule that matches everything, nor
        // a block on every app or one that names a provider.
        if (rule.intent.isEmpty() || rule.requester.isEmpty()) continue;
        if (rule.blocked ? (rule.requester == kAnyApp || !rule.provider.isEmpty())
                         : rule.provider.isEmpty())
            continue;
        m_rules.append(rule);
    }
    for (const QJsonValue& v : root.value(QStringLiteral("history")).toArray()) {
        if (m_history.size() >= kHistoryCap) break;
        const QJsonObject o = v.toObject();
        m_history.append({QDateTime::fromString(o.value(QStringLiteral("at")).toString(), Qt::ISODate),
                          o.value(QStringLiteral("requester")).toString(),
                          o.value(QStringLiteral("intent")).toString(),
                          o.value(QStringLiteral("provider")).toString(),
                          o.value(QStringLiteral("outcome")).toString(),
                          qMax(1, o.value(QStringLiteral("count")).toInt(1))});
    }
}

void IntentChoices::save() const
{
    if (m_path.isEmpty()) return;
    QJsonArray rules;
    for (const Rule& rule : m_rules) {
        QJsonObject o{{QStringLiteral("intent"), rule.intent},
                      {QStringLiteral("requester"), rule.requester},
                      {QStringLiteral("provider"), rule.provider},
                      {QStringLiteral("createdAt"), rule.createdAt.toString(Qt::ISODate)}};
        if (rule.blocked) o.insert(QStringLiteral("blocked"), true);
        rules.append(o);
    }
    QJsonArray history;
    for (const Event& event : m_history) {
        QJsonObject o{{QStringLiteral("at"), event.at.toString(Qt::ISODate)},
                      {QStringLiteral("requester"), event.requester},
                      {QStringLiteral("intent"), event.intent},
                      {QStringLiteral("provider"), event.provider},
                      {QStringLiteral("outcome"), event.outcome}};
        if (event.count > 1) o.insert(QStringLiteral("count"), event.count);
        history.append(o);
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
