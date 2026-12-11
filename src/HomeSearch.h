#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QAbstractItemModel;

// Apps in home's search results (basecamp-experiments#32, docs/experiments/EXPERIMENTS.md):
// which installed and catalog apps match what is typed, and what each row offers.
//
//   * The query splits into words; every word must start a word of the app's
//     title or of its module name ("wal" finds "LEZ Wallet" and lez_wallet).
//     An empty query finds nothing.
//   * One row per app. An installed app is that row; a catalog row only adds
//     an app not installed, and only one this Basecamp can install.
//   * state: "running" (open now), "installed", "installing" (on its way) or
//     "available" (in the catalog).
//   * Best first: every word in the title before a match on the name only,
//     then a title starting with the first word, then running, installed,
//     installing, available, then title, then name.
//
// Read in the shell from what the host already publishes (launcherApps,
// appsModel); no new host API. The pure parts are unit-tested.
class HomeSearch : public QObject {
    Q_OBJECT
public:
    struct Candidate {
        QString name;
        QString title;
        QString icon;
        bool fullBleed = false;
        QString state;
        QString repositoryUrl;   // a catalog row's, for Install
    };

    explicit HomeSearch(QObject* backend, QObject* parent = nullptr);

    // [{ name, title, icon, fullBleed, state, repositoryUrl }], best first, at most `max`.
    Q_INVOKABLE QVariantList findApps(const QString& query, int max = 8) const;
    // One app by module name, in findApps' shape, or {} when it is neither
    // installed nor in the catalog (home's Welcome card: Open or Install).
    Q_INVOKABLE QVariantMap app(const QString& name) const;

    // Pure parts.
    static QStringList tokens(const QString& text);
    // `installed` in launcherApps' shape, `catalog` as { name, displayName,
    // type, iconUrl, supportsFullBleedIcon, hasInstallableVersion, blocked,
    // repositoryUrl }.
    static QList<Candidate> candidates(const QVariantList& installed, const QVariantList& catalog);
    static QList<Candidate> match(const QList<Candidate>& candidates, const QString& query, int max);
    // The candidate named `name`, or null.
    static const Candidate* find(const QList<Candidate>& candidates, const QString& name);

signals:
    // What findApps would answer changed (installs, runs, the catalog).
    void appsChanged();

private:
    QVariantList catalogRows() const;
    QList<Candidate> current() const;
    static QVariantMap toMap(const Candidate& c);

    QPointer<QObject> m_backend;
};
