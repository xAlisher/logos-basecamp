#pragma once

#include <QDateTime>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

// What the person told the chooser to remember, and what was asked (#612).
//
// A rule is { intent, requester | "*", provider, createdAt }. It routes a
// request without the chooser only while its provider is among the ones the
// chooser would have offered, which is "still installed and still declares the
// intent". A requester's own rule wins over an "any app" one.
//
// A blocked rule ("Never allow this app to ask for this") has no provider and
// one requester, never "*": that app's requests for the intent are refused
// without the chooser, as if the person had dismissed it. It also beats an
// "any app" rule, and goes like any other rule (revoke, revokeAll).
//
// The shell's alone: no app reads the rules or the history, and a request
// answers exactly as it would through the chooser, so this adds no way to learn
// what is installed. Kept in the profile (--user-dir), so it resets with it.
//
// Dependency-free like RecentlyClosedStore, so the matching rules are unit
// tested without a shell.
class IntentChoices {
public:
    static constexpr int kHistoryCap = 200;
    static inline const QString kAnyApp = QStringLiteral("*");

    struct Rule {
        QString intent;
        QString requester;   // an app, or kAnyApp
        QString provider;    // empty when blocked
        QDateTime createdAt;
        bool blocked = false;
    };

    // What happened to one request that reached the chooser step.
    struct Event {
        QDateTime at;
        QString requester;
        QString intent;
        QString provider;    // empty when none was picked
        QString outcome;     // "chosen", "remembered", "blocked", "cancelled", "ended"
        int count = 1;       // blocked requests in a row, collapsed into one
    };

    // An empty path keeps everything in memory.
    explicit IntentChoices(QString filePath = QString());

    // The provider a rule routes this request to, or "" for the chooser.
    // Never one for a blocked requester.
    QString providerFor(const QString& intent, const QString& requester,
                        const QStringList& offered) const;
    // Whether this requester may not ask for this intent: refuse, no chooser.
    bool blocks(const QString& intent, const QString& requester) const;

    // Replaces the rule for the same intent and requester.
    void remember(const QString& intent, const QString& requester, const QString& provider);
    // The same, as a block. One app only: false, and nothing kept, for "*".
    bool block(const QString& intent, const QString& requester);
    bool revoke(const QString& intent, const QString& requester);
    // Drops every rule; the history stays. Returns how many went.
    int revokeAll();

    // Drops the rules whose provider no longer provides their intent. A new
    // provider of the intent never inherits them. Blocks stay: they name no
    // provider. Returns how many went.
    int prune(const std::function<bool(const QString& provider, const QString& intent)>& stillProvides);

    // True only the first time this session a block refuses this app this
    // intent: the cue for the one toast. Held in memory, never saved.
    bool firstRefusal(const QString& intent, const QString& requester);

    // Newest first, at most kHistoryCap. A blocked request right after one
    // from the same app for the same intent is counted into that entry,
    // which takes the later time.
    void record(const QString& requester, const QString& intent,
                const QString& provider, const QString& outcome);
    void clearHistory();

    const QList<Rule>& rules() const { return m_rules; }
    const QList<Event>& history() const { return m_history; }

private:
    void load();
    void save() const;

    QString m_path;
    QList<Rule> m_rules;
    QList<Event> m_history;
    QSet<QString> m_refused;
};
