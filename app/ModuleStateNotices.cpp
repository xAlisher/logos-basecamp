#include "ModuleStateNotices.h"

#include "NotificationCenter.h"

#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QVariantMap>

namespace {

bool isName(const QString& s)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]{0,63}$"));
    return re.match(s).hasMatch();
}

} // namespace

ModuleStateNotices::ModuleStateNotices(NotificationCenter* center, Reader reader, Subscriber subscriber,
                                       QObject* parent)
    : QObject(parent)
    , m_center(center)
    , m_reader(std::move(reader))
    , m_subscriber(std::move(subscriber))
{
}

bool ModuleStateNotices::parseSpec(const QVariantMap& metadata, QString* method, QString* event)
{
    const QVariantMap spec = metadata.value(QStringLiteral("basecamp_state")).toMap();
    const QString m = spec.value(QStringLiteral("method")).toString();
    const QString e = spec.value(QStringLiteral("event")).toString();
    if (!isName(m) || !isName(e)) return false;
    if (method) *method = m;
    if (event) *event = e;
    return true;
}

void ModuleStateNotices::setModules(const QHash<QString, QPair<QString, QString>>& modules)
{
    for (auto it = m_specs.begin(); it != m_specs.end();) {
        if (!modules.contains(it.key())) {
            m_last.remove(it.key());
            it = m_specs.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = modules.cbegin(); it != modules.cend(); ++it) {
        if (m_specs.contains(it.key())) continue;
        m_specs.insert(it.key(), it.value());
        const QString module = it.key();
        // Subscribe first, then read: a change between the two is heard, and
        // what it was before anyone listened is read.
        QPointer<ModuleStateNotices> self(this);
        const bool heard = m_subscriber && m_subscriber(module, it.value().second, [self, module](const QString& json) {
            if (self && self->m_specs.contains(module)) self->apply(module, json);
        });
        if (!heard)
            qWarning().noquote() << "Module state:" << module << "has no" << it.value().second
                                 << "event to hear; reading it once";
        if (m_reader)
            m_reader(module, it.value().first, [self, module](const QString& json) {
                if (self && self->m_specs.contains(module)) self->apply(module, json);
            });
    }
}

void ModuleStateNotices::apply(const QString& module, const QString& json)
{
    if (!m_center || json.isEmpty()) return;
    const QJsonObject state = QJsonDocument::fromJson(json.toUtf8()).object();
    if (state.isEmpty()) {
        qWarning().noquote() << "Module state from" << module << "is not a JSON object; ignored";
        return;
    }
    const QString notify = state.value(QStringLiteral("notify")).toString();
    const QString title = state.value(QStringLiteral("title")).toString();
    const QString body = state.value(QStringLiteral("body")).toString();
    const QString intent = state.value(QStringLiteral("intent")).toString();
    const QString label = state.value(QStringLiteral("label")).toString();
    const QVariantMap params = state.value(QStringLiteral("params")).toObject().toVariantMap();

    // The same words again (an event and a read that cross, a repeat) show
    // nothing new: one notification per state, no reminders.
    const QString key = notify + QChar(0x1f) + title + QChar(0x1f) + body + QChar(0x1f) + intent
        + QChar(0x1f) + label + QChar(0x1f)
        + QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(params)).toJson(QJsonDocument::Compact));
    if (m_last.value(module) == key) return;
    m_last.insert(module, key);

    QString error;
    if (notify != QLatin1String("important") && notify != QLatin1String("activity")) {
        m_center->post(module, { { QStringLiteral("clear"), true }, { QStringLiteral("tag"), kTag } }, &error);
        qInfo().noquote() << "Module state:" << module << state.value(QStringLiteral("status")).toString()
                          << "-> cleared";
        return;
    }
    const bool important = notify == QLatin1String("important");
    QVariantMap post{
        { QStringLiteral("title"), title },
        { QStringLiteral("body"), body },
        { QStringLiteral("level"), important ? QStringLiteral("warning") : QStringLiteral("info") },
        { QStringLiteral("important"), important },
        { QStringLiteral("tag"), kTag },
    };
    if (important && !intent.isEmpty())
        post.insert(QStringLiteral("action"), QVariantMap{ { QStringLiteral("label"), label },
                                                           { QStringLiteral("intent"), intent },
                                                           { QStringLiteral("params"), params } });
    const QString id = m_center->post(module, post, &error);
    if (id.isEmpty()) {
        // Refused (a button asking for what it may not, text past the limits,
        // the rate): nothing is shown, and the old one stays cleared.
        m_center->post(module, { { QStringLiteral("clear"), true }, { QStringLiteral("tag"), kTag } });
        qWarning().noquote() << "Module state:" << module << state.value(QStringLiteral("status")).toString()
                             << "not shown:" << error;
        return;
    }
    qInfo().noquote() << "Module state:" << module << state.value(QStringLiteral("status")).toString()
                      << "->" << notify << id;
}
