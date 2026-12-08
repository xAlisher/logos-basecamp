#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

// The home page's Activity: what happened in this Basecamp, newest first, from
// what the host already tells the shell (no new intent, no app can write here):
//   an app installed, updated or removed      (launcherAppsChanged)
//   an app stopped, or couldn't open          (stoppedAppsChanged, loadFailureNoticeRequested)
//   an install failed                         (installFailureNoticeRequested)
//   Basecamp went offline or back online       (onlineChanged)
// Kept on this device (QSettings), the last kMax entries. Shown in the tab
// bar's Activity panel and, at phone width, on Basecamp's home.
class ActivityLog : public QObject {
    Q_OBJECT
    // [{ kind, time (ms since epoch), app, title, detail }], newest first.
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    // Entries newer than the last time Activity was on screen (markSeen).
    Q_PROPERTY(int unseen READ unseen NOTIFY unseenChanged)

public:
    static constexpr int kMax = 100;
    // Changes in the first seconds are the app list filling in, not installs.
    static constexpr int kSettleMs = 10000;
    // An app that leaves and comes back within this was updated, not removed.
    static constexpr int kUpdateWindowMs = 30000;

    explicit ActivityLog(QObject* backend, QObject* parent = nullptr);

    QVariantList entries() const { return m_entries; }
    int unseen() const;

    Q_INVOKABLE void clear();
    // Activity is on screen: everything in it now counts as seen.
    Q_INVOKABLE void markSeen();

    // Pure parts, for tests.
    static QStringList added(const QStringList& before, const QStringList& after);
    static QStringList removed(const QStringList& before, const QStringList& after);

signals:
    void entriesChanged();
    void unseenChanged();

private slots:
    void onAppsChanged();
    void onStoppedChanged();
    void onLoadFailed(const QString& name, const QString& message);
    void onInstallFailed(const QString& name, const QString& message);
    void onOnlineChanged();
    void flushRemovals();

private:
    void add(const QString& kind, const QString& app, const QString& title, const QString& detail = {});
    QString nameOf(const QString& app) const;
    void save() const;

    QObject* m_backend = nullptr;
    QVariantList m_entries;
    QStringList m_apps;                  // installed app names, last seen
    QHash<QString, QString> m_names;     // app -> display name
    QStringList m_stopped;
    QHash<QString, qint64> m_pendingRemoval;  // app -> when it left
    QTimer m_removalTimer;
    bool m_online = true;
    bool m_settled = false;
    qint64 m_seenAt = 0;                 // newest entry's time when last seen
};
