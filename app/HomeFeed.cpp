#include "HomeFeed.h"

#include "NotificationCenter.h"

#include <QList>
#include <algorithm>

namespace HomeFeed {

namespace {
QString s(const QVariantMap& m, const char* key) { return m.value(QLatin1String(key)).toString(); }
}

QVariantMap rowForObject(const QVariantMap& o, const QString& app)
{
    return {
        { QStringLiteral("id"), QStringLiteral("o:") + s(o, "id") },
        { QStringLiteral("source"), QStringLiteral("object") },
        { QStringLiteral("ref"), s(o, "id") },
        { QStringLiteral("app"), app.isEmpty() ? s(o, "app") : app },
        { QStringLiteral("type"), s(o, "type") },
        { QStringLiteral("title"), s(o, "title") },
        { QStringLiteral("subtitle"), s(o, "subtitle") },
        { QStringLiteral("icon"), s(o, "icon") },
        { QStringLiteral("iconFullBleed"), o.value(QStringLiteral("iconFullBleed")).toBool() },
        { QStringLiteral("time"), o.value(QStringLiteral("time")).toLongLong() },
        { QStringLiteral("unseen"), !o.value(QStringLiteral("seen")).toBool() },
        { QStringLiteral("level"), QString() },
    };
}

QVariantMap rowForNotification(const QVariantMap& n)
{
    return {
        { QStringLiteral("id"), QStringLiteral("n:") + s(n, "id") },
        { QStringLiteral("source"), QStringLiteral("notification") },
        { QStringLiteral("ref"), s(n, "id") },
        { QStringLiteral("app"), s(n, "app") },
        { QStringLiteral("type"), QStringLiteral("notification") },
        { QStringLiteral("title"), s(n, "title") },
        { QStringLiteral("subtitle"), s(n, "body") },
        { QStringLiteral("icon"), s(n, "icon") },
        { QStringLiteral("iconFullBleed"), false },
        { QStringLiteral("time"), n.value(QStringLiteral("time")).toLongLong() },
        { QStringLiteral("unseen"), !n.value(QStringLiteral("read")).toBool() },
        { QStringLiteral("level"), s(n, "level") },
        { QStringLiteral("senderName"), s(n, "senderName") },
    };
}

QVariantMap build(const QVariantList& objects, const QVariantList& notifications, int max,
                  const std::function<QString(const QString&)>& appOf, qint64 clearedAt)
{
    QList<QVariantMap> rows;
    rows.reserve(objects.size() + notifications.size());
    for (const QVariant& v : objects) {
        const QVariantMap o = v.toMap();
        if (s(o, "id").isEmpty() || s(o, "app").isEmpty())
            continue;
        rows << rowForObject(o, appOf ? appOf(s(o, "app")) : QString());
    }
    for (const QVariant& v : notifications) {
        const QVariantMap n = v.toMap();
        // Pinned (important, not seen or not done): on top, not in the feed.
        if (s(n, "id").isEmpty() || s(n, "app").isEmpty() || NotificationCenter::isPinned(n))
            continue;
        rows << rowForNotification(n);
    }
    if (clearedAt > 0)
        rows.erase(std::remove_if(rows.begin(), rows.end(), [clearedAt](const QVariantMap& r) {
            return r.value(QStringLiteral("time")).toLongLong() <= clearedAt;
        }), rows.end());
    std::sort(rows.begin(), rows.end(), [](const QVariantMap& a, const QVariantMap& b) {
        const qint64 ta = a.value(QStringLiteral("time")).toLongLong();
        const qint64 tb = b.value(QStringLiteral("time")).toLongLong();
        if (ta != tb) return ta > tb;
        return s(a, "id") < s(b, "id");
    });
    const int cap = std::clamp(max, 1, kMaxRows);
    QVariantList out;
    for (int i = 0; i < rows.size() && i < cap; ++i)
        out << rows.at(i);
    return { { QStringLiteral("rows"), out }, { QStringLiteral("total"), int(rows.size()) } };
}

} // namespace HomeFeed
