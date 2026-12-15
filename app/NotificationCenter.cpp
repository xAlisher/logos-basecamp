#include "NotificationCenter.h"

#include <QMetaType>
#include <QSettings>

namespace {

// The person's per-app choice outlives the session, like the shell's other
// preferences.
constexpr const char* kMutedKey = "Notifications/muted";
constexpr const char* kQuietKey = "Notifications/quiet";
constexpr const char* kDesktopKey = "Notifications/desktop";

const QStringList kLevels = { QStringLiteral("info"), QStringLiteral("success"),
                              QStringLiteral("warning"), QStringLiteral("error") };

bool isString(const QVariant& v)
{
    return v.metaType().id() == QMetaType::QString;
}

bool flag(const QVariantMap& n, const char* key)
{
    return n.value(QLatin1String(key)).toBool();
}

} // namespace

NotificationCenter::NotificationCenter(QObject* parent)
    : QObject(parent)
{
    const QStringList muted = QSettings().value(QLatin1String(kMutedKey)).toStringList();
    m_muted = QSet<QString>(muted.begin(), muted.end());
    const QStringList quiet = QSettings().value(QLatin1String(kQuietKey)).toStringList();
    m_quiet = QSet<QString>(quiet.begin(), quiet.end());
    m_desktop = QSettings().value(QLatin1String(kDesktopKey), true).toBool();
}

qint64 NotificationCenter::now() const
{
    return m_now ? m_now() : QDateTime::currentMSecsSinceEpoch();
}

int NotificationCenter::unreadCount() const
{
    int n = 0;
    for (const QVariant& v : m_items) {
        const QVariantMap m = v.toMap();
        if (flag(m, "important") && !flag(m, "read"))
            ++n;
    }
    return n;
}

bool NotificationCenter::isPinned(const QVariantMap& n)
{
    return flag(n, "important") && (!flag(n, "read") || flag(n, "open"));
}

QStringList NotificationCenter::unreadApps() const
{
    QStringList apps;
    for (const QVariant& v : m_items) {
        const QVariantMap n = v.toMap();
        const QString app = n.value(QStringLiteral("app")).toString();
        if (flag(n, "important") && !flag(n, "read") && !apps.contains(app))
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

QStringList NotificationCenter::quietApps() const
{
    QStringList out(m_quiet.begin(), m_quiet.end());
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

bool NotificationCenter::within(std::deque<qint64>& times, qint64 t, int max)
{
    while (!times.empty() && t - times.front() >= kRateWindowMs)
        times.pop_front();
    if (int(times.size()) >= max)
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
    const QVariant important = params.value(QStringLiteral("important"), false);
    const QVariant action = params.value(QStringLiteral("action"), QString());
    const QVariant clear = params.value(QStringLiteral("clear"), false);
    if (!isString(title) && !(clear.metaType().id() == QMetaType::Bool && clear.toBool()))
        return fail("bad_request");
    if (!isString(body) || !isString(level) || !isString(tag)
        || important.metaType().id() != QMetaType::Bool
        || clear.metaType().id() != QMetaType::Bool)
        return fail("bad_request");

    // The sender's problem is gone: its notification under `tag` goes.
    if (clear.toBool()) {
        if (tag.toString().isEmpty() || tag.toString().size() > kMaxTag)
            return fail("bad_request");
        if (!within(m_recent[app], now(), kPostsPerMinute))
            return fail("failed");
        for (int i = 0; i < m_items.size(); ++i) {
            const QVariantMap old = m_items.at(i).toMap();
            if (old.value(QStringLiteral("app")).toString() == app
                && old.value(QStringLiteral("tag")).toString() == tag.toString()) {
                m_items.removeAt(i);
                emit itemsChanged();
                break;
            }
        }
        // Answered alike whether there was one: nothing to learn here.
        return QStringLiteral("n%1").arg(++m_next);
    }

    // A label, or { label, intent, params? }: a button that asks for an intent.
    QString a;
    QString actionIntent;
    QVariantMap actionParams;
    if (isString(action)) {
        a = action.toString().trimmed();
    } else if (action.metaType().id() == QMetaType::QVariantMap) {
        const QVariantMap am = action.toMap();
        const QVariant label = am.value(QStringLiteral("label"));
        const QVariant intent = am.value(QStringLiteral("intent"));
        const QVariant ap = am.value(QStringLiteral("params"), QVariantMap());
        if (!isString(label) || !isString(intent) || ap.metaType().id() != QMetaType::QVariantMap)
            return fail("bad_request");
        a = label.toString().trimmed();
        actionIntent = intent.toString().trimmed();
        actionParams = ap.toMap();
        if (a.isEmpty() || actionIntent.isEmpty())
            return fail("bad_request");
        // Only what the host's rule allows: never a Basecamp intent, only one
        // something installed or in the catalog answers (🛡️ G1, G2).
        const QString refused = m_actionRule ? m_actionRule(app, actionIntent)
                                             : QStringLiteral("bad_request");
        if (!refused.isEmpty()) {
            if (error) *error = refused;
            return QString();
        }
    } else {
        return fail("bad_request");
    }
    const QString t = title.toString().trimmed();
    const QString b = body.toString().trimmed();
    const QString l = level.toString();
    if (t.isEmpty() || t.size() > kMaxTitle || b.size() > kMaxBody
        || tag.toString().size() > kMaxTag || !kLevels.contains(l) || a.size() > kMaxAction)
        return fail("bad_request");
    // An action asks something of the person: only an important one has it.
    if (!a.isEmpty() && !important.toBool())
        return fail("bad_request");

    const qint64 at = now();
    if (!within(m_recent[app], at, kPostsPerMinute))
        return fail("failed");
    // The app asks; the person's setting and the rate decide (🛡️ G1). Past the
    // budget an important one is kept as activity, not dropped.
    const bool imp = important.toBool() && !m_quiet.contains(app)
                     && within(m_important[app], at, kImportantPerMinute);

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
    n[QStringLiteral("time")] = at;
    n[QStringLiteral("important")] = imp;
    n[QStringLiteral("action")] = imp ? a : QString();
    n[QStringLiteral("actionIntent")] = imp ? actionIntent : QString();
    n[QStringLiteral("actionParams")] = imp ? actionParams : QVariantMap();
    n[QStringLiteral("senderName")] = m_nameFor ? m_nameFor(app) : QString();
    // Activity is never "new": nothing to see, nothing to do.
    n[QStringLiteral("read")] = !imp;
    n[QStringLiteral("open")] = imp && !a.isEmpty();
    n[QStringLiteral("pinned")] = imp;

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
    if (imp)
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

bool NotificationCenter::update(const std::function<bool(QVariantMap&)>& change)
{
    bool changed = false;
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (!change(m))
            continue;
        m[QStringLiteral("pinned")] = isPinned(m);
        v = m;
        changed = true;
    }
    if (changed)
        emit itemsChanged();
    return changed;
}

void NotificationCenter::markRead(const QString& id)
{
    update([&id](QVariantMap& m) {
        if (m.value(QStringLiteral("id")).toString() != id || flag(m, "read"))
            return false;
        m[QStringLiteral("read")] = true;
        return true;
    });
}

void NotificationCenter::done(const QString& id)
{
    update([&id](QVariantMap& m) {
        if (m.value(QStringLiteral("id")).toString() != id || !isPinned(m))
            return false;
        m[QStringLiteral("read")] = true;
        m[QStringLiteral("open")] = false;
        return true;
    });
}

void NotificationCenter::doneAll()
{
    update([](QVariantMap& m) {
        if (!isPinned(m))
            return false;
        m[QStringLiteral("read")] = true;
        m[QStringLiteral("open")] = false;
        return true;
    });
}

void NotificationCenter::markAppRead(const QString& app)
{
    update([&app](QVariantMap& m) {
        if (m.value(QStringLiteral("app")).toString() != app || flag(m, "read"))
            return false;
        m[QStringLiteral("read")] = true;
        return true;
    });
}

void NotificationCenter::setQuiet(const QString& app, bool quiet)
{
    if (app.isEmpty() || quiet == m_quiet.contains(app))
        return;
    if (quiet) {
        m_quiet.insert(app);
        update([&app](QVariantMap& m) {
            if (m.value(QStringLiteral("app")).toString() != app || !isPinned(m))
                return false;
            m[QStringLiteral("read")] = true;
            m[QStringLiteral("open")] = false;
            return true;
        });
    } else {
        m_quiet.remove(app);
    }
    QSettings().setValue(QLatin1String(kQuietKey), quietApps());
    emit mutedAppsChanged();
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

void NotificationCenter::activateAction(const QString& id)
{
    for (const QVariant& v : std::as_const(m_items)) {
        const QVariantMap n = v.toMap();
        if (n.value(QStringLiteral("id")).toString() != id)
            continue;
        const QString intent = n.value(QStringLiteral("actionIntent")).toString();
        if (intent.isEmpty()) {
            activate(id);
            return;
        }
        markRead(id);
        emit actionIntentRequested(id, n.value(QStringLiteral("app")).toString(), intent,
                                   n.value(QStringLiteral("actionParams")).toMap());
        return;
    }
}
