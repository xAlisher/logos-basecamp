#include "ActivityLog.h"

#include <QSettings>
#include <QVariantMap>

namespace {
const char* kKey = "BasecampHome/activity";
const char* kSeenKey = "BasecampHome/activitySeenAt";

QStringList namesOf(const QVariantList& rows, QHash<QString, QString>* display = nullptr)
{
    QStringList out;
    for (const QVariant& v : rows) {
        const QVariantMap m = v.toMap();
        const QString name = m.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            continue;
        out << name;
        if (display) {
            const QString dn = m.value(QStringLiteral("displayName")).toString();
            display->insert(name, dn.isEmpty() ? name : dn);
        }
    }
    return out;
}
} // namespace

ActivityLog::ActivityLog(QObject* backend, QObject* parent)
    : QObject(parent), m_backend(backend)
{
    m_entries = QSettings().value(QLatin1String(kKey)).toList();
    m_seenAt = QSettings().value(QLatin1String(kSeenKey)).toLongLong();
    if (m_backend) {
        m_apps = namesOf(m_backend->property("launcherApps").toList(), &m_names);
        m_stopped = m_backend->property("stoppedApps").toStringList();
        m_online = m_backend->property("online").isValid() ? m_backend->property("online").toBool() : true;
        // String-based: the shell sees the backend only as a QObject.
        connect(m_backend, SIGNAL(launcherAppsChanged()), this, SLOT(onAppsChanged()));
        connect(m_backend, SIGNAL(stoppedAppsChanged()), this, SLOT(onStoppedChanged()));
        connect(m_backend, SIGNAL(loadFailureNoticeRequested(QString,QString)),
                this, SLOT(onLoadFailed(QString,QString)));
        connect(m_backend, SIGNAL(installFailureNoticeRequested(QString,QString)),
                this, SLOT(onInstallFailed(QString,QString)));
        connect(m_backend, SIGNAL(onlineChanged()), this, SLOT(onOnlineChanged()));
    }
    QTimer::singleShot(kSettleMs, this, [this]() { m_settled = true; });
    m_removalTimer.setSingleShot(true);
    connect(&m_removalTimer, &QTimer::timeout, this, &ActivityLog::flushRemovals);
}

QStringList ActivityLog::added(const QStringList& before, const QStringList& after)
{
    QStringList out;
    for (const QString& n : after)
        if (!before.contains(n))
            out << n;
    return out;
}

QStringList ActivityLog::removed(const QStringList& before, const QStringList& after)
{
    return added(after, before);
}

QString ActivityLog::nameOf(const QString& app) const
{
    return m_names.value(app, app);
}

void ActivityLog::add(const QString& kind, const QString& app, const QString& title, const QString& detail)
{
    QVariantMap e;
    e.insert(QStringLiteral("kind"), kind);
    e.insert(QStringLiteral("time"), QDateTime::currentMSecsSinceEpoch());
    e.insert(QStringLiteral("app"), app);
    e.insert(QStringLiteral("title"), title);
    e.insert(QStringLiteral("detail"), detail);
    m_entries.prepend(e);
    while (m_entries.size() > kMax)
        m_entries.removeLast();
    save();
    emit entriesChanged();
    emit unseenChanged();
}

int ActivityLog::unseen() const
{
    int n = 0;
    for (const QVariant& v : m_entries) {
        if (v.toMap().value(QStringLiteral("time")).toLongLong() <= m_seenAt)
            break;   // newest first
        ++n;
    }
    return n;
}

void ActivityLog::markSeen()
{
    if (m_entries.isEmpty())
        return;
    const qint64 newest = m_entries.first().toMap().value(QStringLiteral("time")).toLongLong();
    if (newest <= m_seenAt)
        return;
    m_seenAt = newest;
    QSettings().setValue(QLatin1String(kSeenKey), m_seenAt);
    emit unseenChanged();
}

void ActivityLog::save() const
{
    QSettings().setValue(QLatin1String(kKey), m_entries);
}

void ActivityLog::clear()
{
    if (m_entries.isEmpty())
        return;
    m_entries.clear();
    save();
    emit entriesChanged();
    emit unseenChanged();
}

void ActivityLog::onAppsChanged()
{
    QHash<QString, QString> names;
    const QStringList now = namesOf(m_backend->property("launcherApps").toList(), &names);
    for (auto it = names.cbegin(); it != names.cend(); ++it)
        m_names.insert(it.key(), it.value());
    const QStringList in = added(m_apps, now);
    const QStringList out = removed(m_apps, now);
    m_apps = now;
    if (!m_settled)
        return;
    for (const QString& app : in) {
        if (m_pendingRemoval.remove(app))
            add(QStringLiteral("updated"), app, tr("%1 was updated").arg(nameOf(app)));
        else
            add(QStringLiteral("installed"), app, tr("%1 was installed").arg(nameOf(app)));
    }
    for (const QString& app : out)
        m_pendingRemoval.insert(app, QDateTime::currentMSecsSinceEpoch());
    if (!out.isEmpty())
        m_removalTimer.start(kUpdateWindowMs);
}

void ActivityLog::flushRemovals()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = m_pendingRemoval.begin(); it != m_pendingRemoval.end();) {
        if (now - it.value() >= kUpdateWindowMs - 100) {
            add(QStringLiteral("removed"), it.key(), tr("%1 was removed").arg(nameOf(it.key())));
            it = m_pendingRemoval.erase(it);
        } else {
            ++it;
        }
    }
    if (!m_pendingRemoval.isEmpty())
        m_removalTimer.start(kUpdateWindowMs);
}

void ActivityLog::onStoppedChanged()
{
    const QStringList now = m_backend->property("stoppedApps").toStringList();
    const QStringList newly = added(m_stopped, now);
    m_stopped = now;
    for (const QString& app : newly)
        add(QStringLiteral("stopped"), app, tr("%1 stopped").arg(nameOf(app)),
            tr("Open it again to restart it."));
}

void ActivityLog::onLoadFailed(const QString& name, const QString& message)
{
    add(QStringLiteral("error"), name, tr("%1 couldn't open").arg(nameOf(name)), message);
}

void ActivityLog::onInstallFailed(const QString& name, const QString& message)
{
    add(QStringLiteral("error"), name, tr("Installing %1 failed").arg(nameOf(name)), message);
}

void ActivityLog::onOnlineChanged()
{
    const bool online = m_backend->property("online").toBool();
    if (online == m_online)
        return;
    m_online = online;
    add(online ? QStringLiteral("online") : QStringLiteral("offline"), QString(),
        online ? tr("Back online") : tr("Offline"),
        online ? QString() : tr("Basecamp can't reach the network."));
}
