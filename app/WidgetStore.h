#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class QTimer;

// Home widgets that apps provide (docs/custom-shell/WIDGETS.md, spec v0): what
// each installed app declares in its metadata.json `widgets`, the state it
// last sent through basecamp.widgets.update, and its buttons' busy and failed
// states. Memory only: a restart, or the app stopping, leaves every card of it
// without a state, and home shows "Open <App> to see this" (G8).
//
// The app is always the requester the broker attests, never a payload field
// (G1); the host's own fields (`updated`, busy, failed) never come from a
// request. Sending a button's home.widget.action is MainUIBackend's: this only
// says which action may go and hears how it ended.
class WidgetStore : public QObject {
    Q_OBJECT
public:
    // Declarations (§1).
    static constexpr int kMaxWidgetsPerApp = 4;
    static constexpr int kMaxIdLength = 32;
    static constexpr int kMaxTitle = 24;
    static constexpr int kMaxDescription = 80;
    // The glance template (§2).
    static constexpr int kMaxStatusText = 16;
    static constexpr int kMaxHeadline = 40;
    static constexpr int kMaxDetail = 80;
    static constexpr int kMaxRows = 4;
    static constexpr int kMaxRowTitle = 40;
    static constexpr int kMaxRowSubtitle = 60;
    static constexpr int kMaxRowTrailing = 16;
    static constexpr int kMaxActions = 2;
    static constexpr int kMaxActionId = 24;
    static constexpr int kMaxActionLabel = 16;
    // Rate (§2): one update a second per widget, newer ones merged; 30 a
    // minute per app in all, then `failed`.
    static constexpr int kMinIntervalMs = 1000;
    static constexpr int kMaxPerMinute = 30;
    static constexpr int kWindowMs = 60 * 1000;
    // A button (§3): busy until the app answers, 10 s at most; then
    // "Couldn't <label>" for a few seconds.
    static constexpr int kActionTimeoutMs = 10 * 1000;
    static constexpr int kFailedShownMs = 4000;

    using Clock = std::function<qint64()>;

    explicit WidgetStore(QObject* parent = nullptr);

    // The rate's clock and the buttons' timings; tests move and shorten them.
    void setClock(Clock clock) { m_clock = std::move(clock); }
    void setActionTimings(int timeoutMs, int failedShownMs)
    {
        m_actionTimeoutMs = timeoutMs;
        m_failedShownMs = failedShownMs;
    }

    struct AppDeclaration {
        QString app;
        QVariant widgets;            // metadata.json `widgets`, as it is on disk
        bool takesActions = false;   // provides home.widget.action
    };
    // Every installed app that declares basecamp.widgets.update. Replaces the
    // set: an app no longer in it, or a widget it no longer declares, goes
    // with its state. Entries that break §1's rules are skipped and logged.
    void setDeclared(const QList<AppDeclaration>& apps);

    // basecamp.widgets.update from `app`: "" when taken (merged ones too),
    // else `not_declared` (the app declares no widgets), `bad_request` (not a
    // widget it declared, or a state outside the template) or `failed` (over
    // 30 a minute).
    QString update(const QString& app, const QVariantMap& params);

    // The app stopped: its cards show the placeholder again.
    void appStopped(const QString& app);

    // What home draws, declaration order per app, apps by name:
    // [{ app, id, title, description, size, live, state?, updated?, busy, failed }].
    // `busy` is the action id waiting for the app's answer, `failed` the
    // label of one that failed a moment ago.
    QVariantList widgets() const;

    // A button was pressed: a token for its answer when the card shows that
    // action and nothing of it is busy, else 0 (nothing is sent).
    quint64 beginAction(const QString& app, const QString& widget, const QString& action);
    // The app answered `token`'s action; a late or unknown token does nothing.
    void actionEnded(quint64 token, bool ok);

signals:
    void changed();

private:
    struct Widget {
        QString id;
        QString title;
        QString description;
        QString size;
        bool live = false;
        QVariantMap state;
        qint64 updated = 0;          // wall clock, ms
        qint64 appliedAt = -1;       // m_clock, ms
        bool pending = false;        // a merged state waits for its second
        QVariantMap pendingState;
        QString busy;                // action id
        quint64 token = 0;
        QString failed;              // action label
        quint64 failedSerial = 0;
    };
    struct App {
        QList<Widget> widgets;
        bool takesActions = false;
        QList<qint64> stamps;        // accepted updates in the last minute
    };

    qint64 now() const { return m_clock(); }
    Widget* find(const QString& app, const QString& id);
    void apply(Widget& w, const QVariantMap& state);
    void flushDue();
    void scheduleFlush();
    void endAction(const QString& app, const QString& id, quint64 token, bool ok);

    Clock m_clock;
    int m_actionTimeoutMs = kActionTimeoutMs;
    int m_failedShownMs = kFailedShownMs;
    QHash<QString, App> m_apps;
    QTimer* m_flush = nullptr;
    quint64 m_nextToken = 0;
    QHash<quint64, QPair<QString, QString>> m_tokens;   // token -> app, widget
};
