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
// An app asks for one of two weights: activity (a row of the feed, quietly) or
// important (a toast, the desktop, a dot and the badge, pinned on top of
// Activity), and an important one may carry an action ("Claim"). Seen is not
// done: seeing an important one clears its dot; one with an action stays
// pinned until the person dismisses it or the app posts again under the same
// tag. The person's per-app setting and the rate overrule the app (🛡️ G1).
//
// Host-side and shell-agnostic: a shell renders `items` and reacts to `posted`
// for toasts; it never stores anything. Apps reach it only through the shell
// intent `basecamp.notifications.post`, and the sender is the requester the
// broker attests, never a field of the request. Basecamp's own events are not
// here: they are Activity (src/ActivityLog), which no app can write.
class NotificationCenter : public QObject {
    Q_OBJECT
    // Newest first. Each item: id, app, title, body, level, tag, icon,
    // time (ms since epoch), important, action ("" none), read (seen), open
    // (an action not yet done), pinned (isPinned).
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    // Important ones not seen yet: the Activity badge.
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY itemsChanged)
    // Apps with an important one not seen yet (a dot on their tab).
    Q_PROPERTY(QStringList unreadApps READ unreadApps NOTIFY itemsChanged)
    // Off: nothing from them is kept. Quiet ("activity only"): their important
    // ones arrive as activity.
    Q_PROPERTY(QStringList mutedApps READ mutedApps NOTIFY mutedAppsChanged)
    Q_PROPERTY(QStringList quietApps READ quietApps NOTIFY mutedAppsChanged)
    // Also hand notifications to the desktop's notification centre while
    // Basecamp is in the background. Remembered; on by default.
    Q_PROPERTY(bool desktop READ desktop WRITE setDesktop NOTIFY desktopChanged)

public:
    static constexpr int kMaxItems = 50;
    static constexpr int kMaxTitle = 60;
    static constexpr int kMaxBody = 120;
    static constexpr int kMaxTag = 64;
    static constexpr int kMaxAction = 24;
    // Per app per minute: past kImportantPerMinute an important one is kept as
    // activity; past kPostsPerMinute a post is refused ("failed").
    static constexpr int kImportantPerMinute = 5;
    static constexpr int kPostsPerMinute = 30;
    static constexpr qint64 kRateWindowMs = 60 * 1000;

    explicit NotificationCenter(QObject* parent = nullptr);

    QVariantList items() const { return m_items; }
    int unreadCount() const;
    QStringList unreadApps() const;
    QStringList mutedApps() const;
    QStringList quietApps() const;
    bool desktop() const { return m_desktop; }
    void setDesktop(bool on);

    // Validate and store a notification from `app` (the attested requester).
    // `action` is a label (the button opens the sender) or
    // { label, intent, params? } (the button asks for `intent`, see
    // activateAction). `clear: true` with a `tag` removes the sender's
    // notification under that tag instead (the problem it told of is gone).
    // Returns the id; on failure an empty string with *error set to the host's
    // intent vocabulary: "bad_request" (shape or limits) or "failed" (rate).
    // A muted app still gets an id and nothing is stored: a sender must not
    // learn the person's settings.
    QString post(const QString& app, const QVariantMap& params, QString* error = nullptr);

    // Who draws each sender: an icon URL for an app name ("" = none).
    void setIconResolver(std::function<QString(const QString&)> resolver) { m_iconFor = std::move(resolver); }
    // The sender's name as the person reads it, for a sender the shell's app
    // list doesn't hold (a core module: its metadata's display_name). Set by
    // the host, never read from the request. Stored as `senderName`.
    void setNameResolver(std::function<QString(const QString&)> resolver) { m_nameFor = std::move(resolver); }
    // Whether `app` may put a button asking for `intent` on a notification:
    // "" yes, else the refusal's code ("bad_request"). Without a rule no
    // intent button is taken at all (fail closed).
    void setActionIntentRule(std::function<QString(const QString& app, const QString& intent)> rule)
    { m_actionRule = std::move(rule); }
    // Tests: a fixed clock for the rate limit.
    void setClock(std::function<qint64()> now) { m_now = std::move(now); }

    // On top of Activity: important and not seen, or with an action not done.
    static bool isPinned(const QVariantMap& notification);

    // Gone from Basecamp (✕ on its feed row).
    Q_INVOKABLE void dismiss(const QString& id);
    // Seen: its dot goes. One with an action stays pinned until done.
    Q_INVOKABLE void markRead(const QString& id);
    // Done (✕ on a pinned row): seen and closed, a row of the feed now.
    Q_INVOKABLE void done(const QString& id);
    // Dismiss all: every pinned one done.
    Q_INVOKABLE void doneAll();
    // The person is looking at `app` (its tab is current): its notifications are seen.
    Q_INVOKABLE void markAppRead(const QString& app);
    Q_INVOKABLE void setMuted(const QString& app, bool muted);
    // Activity only: `app`'s important ones arrive as activity; what is pinned
    // of it now is done.
    Q_INVOKABLE void setQuiet(const QString& app, bool quiet);
    // The person clicked a notification or its action: open its sender and
    // mark it seen. An action stays open: opening the app is not doing it.
    Q_INVOKABLE void activate(const QString& id);
    // The person clicked its button. A button that asks for an intent makes
    // Basecamp ask for it (actionIntentRequested), under its own name: the
    // click is the person's. The notification stays pinned: asking is not
    // done; its sender clears it (`clear`) when the problem is gone. Any other
    // button is activate().
    Q_INVOKABLE void activateAction(const QString& id);

signals:
    void itemsChanged();
    void mutedAppsChanged();
    void desktopChanged();
    // A new or replacing important notification, to show as a toast. Never
    // for activity or a muted app.
    void posted(const QVariantMap& notification);
    // Open this app (a notification of it was clicked).
    void activated(const QString& app);
    // Ask for `intent` with `params`, from the button of notification `id`.
    void actionIntentRequested(const QString& id, const QString& app,
                               const QString& intent, const QVariantMap& params);

private:
    static bool within(std::deque<qint64>& times, qint64 t, int max);
    qint64 now() const;
    bool update(const std::function<bool(QVariantMap&)>& change);

    QVariantList m_items;
    QSet<QString> m_muted;
    QSet<QString> m_quiet;
    QHash<QString, std::deque<qint64>> m_recent;      // app -> post times (ms)
    QHash<QString, std::deque<qint64>> m_important;   // app -> important post times
    bool m_desktop = true;
    std::function<QString(const QString&)> m_iconFor;
    std::function<qint64()> m_now;
    std::function<QString(const QString&)> m_nameFor;
    std::function<QString(const QString&, const QString&)> m_actionRule;
    quint64 m_next = 0;
};
