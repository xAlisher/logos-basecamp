#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <deque>
#include <functional>

// Notifications: what APPS tell the person (docs/experiments/NOTIFICATIONS.md).
// The "needs you" tier of Activity: an unread one sits at the top of the
// Activity panel and counts on its badge; read, it is a row of the feed
// (app/HomeFeed) until dismissed.
//
// Host-side and shell-agnostic: a shell renders `items` and reacts to `posted`
// for toasts; it never stores anything. Apps reach it only through the shell
// intent `basecamp.notifications.post`, and the sender is the requester the
// broker attests, never a field of the request. Basecamp's own events are not
// here: they are Activity (src/ActivityLog), which no app can write.
class NotificationCenter : public QObject {
    Q_OBJECT
    // Newest first. Each item: id, app, title, body, level, tag, icon,
    // time (ms since epoch), read.
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY itemsChanged)
    // Apps with at least one unread notification (a dot on their tab).
    Q_PROPERTY(QStringList unreadApps READ unreadApps NOTIFY itemsChanged)
    Q_PROPERTY(QStringList mutedApps READ mutedApps NOTIFY mutedAppsChanged)
    // Also hand notifications to the desktop's notification centre while
    // Basecamp is in the background. Remembered; on by default.
    Q_PROPERTY(bool desktop READ desktop WRITE setDesktop NOTIFY desktopChanged)

public:
    static constexpr int kMaxItems = 50;
    static constexpr int kMaxTitle = 80;
    static constexpr int kMaxBody = 300;
    static constexpr int kMaxTag = 64;
    static constexpr int kRatePerMinute = 5;
    static constexpr qint64 kRateWindowMs = 60 * 1000;

    explicit NotificationCenter(QObject* parent = nullptr);

    QVariantList items() const { return m_items; }
    int unreadCount() const;
    QStringList unreadApps() const;
    QStringList mutedApps() const;
    bool desktop() const { return m_desktop; }
    void setDesktop(bool on);

    // Validate and store a notification from `app` (the attested requester).
    // Returns the id; on failure an empty string with *error set to the host's
    // intent vocabulary: "bad_request" (shape or limits) or "failed" (rate).
    // A muted app still gets an id and nothing is stored: a sender must not
    // learn the person's settings.
    QString post(const QString& app, const QVariantMap& params, QString* error = nullptr);

    // Who draws each sender: an icon URL for an app name ("" = none).
    void setIconResolver(std::function<QString(const QString&)> resolver) { m_iconFor = std::move(resolver); }
    // Tests: a fixed clock for the rate limit.
    void setClock(std::function<qint64()> now) { m_now = std::move(now); }

    // Gone from Basecamp (✕ on its feed row).
    Q_INVOKABLE void dismiss(const QString& id);
    // Read: out of "needs you", into the feed (✕ there, Dismiss all).
    Q_INVOKABLE void markRead(const QString& id);
    Q_INVOKABLE void markAllRead();
    // The person is looking at `app` (its tab is current): its notifications are read.
    Q_INVOKABLE void markAppRead(const QString& app);
    Q_INVOKABLE void setMuted(const QString& app, bool muted);
    // The person clicked a notification: open its sender and mark it read; it
    // has done its job and stays in the feed as what happened.
    Q_INVOKABLE void activate(const QString& id);

signals:
    void itemsChanged();
    void mutedAppsChanged();
    void desktopChanged();
    // A new or replacing notification, to show as a toast. Never for a muted app.
    void posted(const QVariantMap& notification);
    // Open this app (a notification of it was clicked).
    void activated(const QString& app);

private:
    bool allow(const QString& app);
    qint64 now() const;

    QVariantList m_items;
    QSet<QString> m_muted;
    QHash<QString, std::deque<qint64>> m_recent;   // app -> post times (ms)
    bool m_desktop = true;
    std::function<QString(const QString&)> m_iconFor;
    std::function<qint64()> m_now;
    quint64 m_next = 0;
};
