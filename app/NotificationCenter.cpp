#include "NotificationCenter.h"

#include <QMetaType>
#include <QSettings>

namespace {

// The person's per-app choice outlives the session, like the shell's other
// preferences.
constexpr const char* kMutedKey = "Notifications/muted";
constexpr const char* kDesktopKey = "Notifications/desktop";

const QStringList kLevels = { QStringLiteral("info"), QStringLiteral("success"),
                              QStringLiteral("warning"), QStringLiteral("error") };

bool isString(const QVariant& v)
{
    return v.metaType().id() == QMetaType::QString;
}

} // namespace

NotificationCenter::NotificationCenter(QObject* parent)
    : QObject(parent)
{
    const QStringList muted = QSettings().value(QLatin1String(kMutedKey)).toStringList();
    m_muted = QSet<QString>(muted.begin(), muted.end());
    m_desktop = QSettings().value(QLatin1String(kDesktopKey), true).toBool();
}

qint64 NotificationCenter::now() const
{
    return m_now ? m_now() : QDateTime::currentMSecsSinceEpoch();
}

int NotificationCenter::unreadCount() const
{
    int n = 0;
    for (const QVariant& v : m_items)
        if (!v.toMap().value(QStringLiteral("read")).toBool())
            ++n;
    return n;
}

QStringList NotificationCenter::unreadApps() const
{
    QStringList apps;
    for (const QVariant& v : m_items) {
        const QVariantMap n = v.toMap();
        const QString app = n.value(QStringLiteral("app")).toString();
        if (!n.value(QStringLiteral("read")).toBool() && !apps.contains(app))
            apps.append(app);
    }
    return apps;
}

QStringList NotificationCenter::mutedApps() const
{
    QStringList out(m_muted.begin(), m_muted.end());
    out.sort();
    return out;
}

void NotificationCenter::setDesktop(bool on)
{
    if (m_desktop == on)
        return;
    m_desktop = on;
    QSettings().setValue(QLatin1String(kDesktopKey), on);
    emit desktopChanged();
}

bool NotificationCenter::allow(const QString& app)
{
    const qint64 t = now();
    auto& times = m_recent[app];
    while (!times.empty() && t - times.front() >= kRateWindowMs)
        times.pop_front();
    if (int(times.size()) >= kRatePerMinute)
        return false;
    times.push_back(t);
    return true;
}

QString NotificationCenter::post(const QString& app, const QVariantMap& params, QString* error)
{
    auto fail = [error](const char* code) {
        if (error) *error = QString::fromLatin1(code);
        return QString();
    };
    if (app.isEmpty())
        return fail("bad_request");

    // Plain strings only, within limits. Unknown keys are ignored so a newer
    // app can still post to an older Basecamp; anything that could claim to be
    // someone else (app, icon, id, time) is set here, never read from params.
    const QVariant title = params.value(QStringLiteral("title"));
    const QVariant body = params.value(QStringLiteral("body"), QString());
    const QVariant level = params.value(QStringLiteral("level"), QStringLiteral("info"));
    const QVariant tag = params.value(QStringLiteral("tag"), QString());
    if (!isString(title) || !isString(body) || !isString(level) || !isString(tag))
        return fail("bad_request");
    const QString t = title.toString().trimmed();
    const QString b = body.toString().trimmed();
    const QString l = level.toString();
    if (t.isEmpty() || t.size() > kMaxTitle || b.size() > kMaxBody
        || tag.toString().size() > kMaxTag || !kLevels.contains(l))
        return fail("bad_request");

    if (!allow(app))
        return fail("failed");

    const QString id = QStringLiteral("n%1").arg(++m_next);
    if (m_muted.contains(app))
        return id;   // answered, not shown

    QVariantMap n;
    n[QStringLiteral("id")] = id;
    n[QStringLiteral("app")] = app;
    n[QStringLiteral("title")] = t;
    n[QStringLiteral("body")] = b;
    n[QStringLiteral("level")] = l;
    n[QStringLiteral("tag")] = tag.toString();
    n[QStringLiteral("icon")] = m_iconFor ? m_iconFor(app) : QString();
    n[QStringLiteral("time")] = now();
    n[QStringLiteral("read")] = false;

    // Same app + tag replaces the earlier one ("3 new stations", not 3 toasts).
    if (!tag.toString().isEmpty()) {
        for (int i = 0; i < m_items.size(); ++i) {
            const QVariantMap old = m_items.at(i).toMap();
            if (old.value(QStringLiteral("app")).toString() == app
                && old.value(QStringLiteral("tag")).toString() == tag.toString()) {
                m_items.removeAt(i);
                break;
            }
        }
    }
    m_items.prepend(n);
    while (m_items.size() > kMaxItems)
        m_items.removeLast();
    emit itemsChanged();
    emit posted(n);
    return id;
}

void NotificationCenter::dismiss(const QString& id)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).toMap().value(QStringLiteral("id")).toString() == id) {
            m_items.removeAt(i);
            emit itemsChanged();
            return;
        }
    }
}

void NotificationCenter::markRead(const QString& id)
{
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id)
            continue;
        if (m.value(QStringLiteral("read")).toBool())
            return;
        m[QStringLiteral("read")] = true;
        v = m;
        emit itemsChanged();
        return;
    }
}

void NotificationCenter::markAllRead()
{
    bool changed = false;
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("read")).toBool()) {
            m[QStringLiteral("read")] = true;
            v = m;
            changed = true;
        }
    }
    if (changed)
        emit itemsChanged();
}

void NotificationCenter::markAppRead(const QString& app)
{
    bool changed = false;
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("app")).toString() == app && !m.value(QStringLiteral("read")).toBool()) {
            m[QStringLiteral("read")] = true;
            v = m;
            changed = true;
        }
    }
    if (changed)
        emit itemsChanged();
}

void NotificationCenter::setMuted(const QString& app, bool muted)
{
    if (app.isEmpty() || muted == m_muted.contains(app))
        return;
    if (muted) {
        m_muted.insert(app);
        // Muting also clears what that app already posted.
        bool removed = false;
        for (int i = m_items.size() - 1; i >= 0; --i) {
            if (m_items.at(i).toMap().value(QStringLiteral("app")).toString() == app) {
                m_items.removeAt(i);
                removed = true;
            }
        }
        if (removed)
            emit itemsChanged();
    } else {
        m_muted.remove(app);
    }
    QSettings().setValue(QLatin1String(kMutedKey), mutedApps());
    emit mutedAppsChanged();
}

void NotificationCenter::activate(const QString& id)
{
    for (const QVariant& v : std::as_const(m_items)) {
        const QVariantMap n = v.toMap();
        if (n.value(QStringLiteral("id")).toString() != id)
            continue;
        const QString app = n.value(QStringLiteral("app")).toString();
        markRead(id);
        emit activated(app);
        return;
    }
}
