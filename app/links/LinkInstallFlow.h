#pragma once

#include <functional>

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

// ── LinkInstallFlow ──────────────────────────────────────────────────────────
//
// "Add this repository and install these apps", from a `basecamp://` link
// (LinkUrl's AddAndInstall). docs/experiments/DEEPLINK-INSTALL.md is the spec.
//
// A LINK MAY SUGGEST, NEVER DECIDE. Everything it carries came from a web page
// with no identity Basecamp can vouch for. This class reads the repository the
// link names (a read, nothing more), shows what it holds through `state`, and
// does exactly what the person's click picked from what it showed: never a name
// it did not list, never from another repository, never more than kMaxLinkApps.
// Unknown, unreachable and malformed all stop before anything is added.
//
// The flow lives here, not in QML: it outlives the dialog (the dialog closes on
// the click while the repository is added and the installs are handed over),
// and every module call it needs comes in through Host, so the whole of it is
// tested without modules.
class LinkInstallFlow : public QObject {
    Q_OBJECT
public:
    // What the flow asks of Basecamp. Every member must be set.
    struct Host {
        // GET `url`, at most `maxBytes`; done(ok, body, error). https only is
        // the caller's to check (it is, before every call).
        std::function<void(const QUrl& url, qint64 maxBytes,
                           std::function<void(bool ok, const QByteArray& body, const QString& error)>)>
            fetch;
        // Runs `then` once the repositories and what is installed are known.
        std::function<void(std::function<void()> then)> whenReady;
        // The added repositories: [{url, enabled, name, displayName}].
        std::function<QVariantList()> repositories;
        // The installed version of a package, "" when it isn't installed.
        std::function<QString(const QString& name)> installedVersion;

        // After the click, in this order.
        std::function<void(const QString& url, std::function<void(bool ok, const QString& error)>)>
            addRepository;
        std::function<void(const QString& url, std::function<void(bool ok, const QString& error)>)>
            enableRepository;
        // Waits for Basecamp's own catalog to list `names` from `url`, then
        // answers with those it lists (a deadline answers with what it has).
        std::function<void(const QString& url, const QStringList& names,
                           std::function<void(const QStringList& listed)>)>
            awaitCatalog;
        // The click's consent for these, from this repository, for one batch.
        std::function<void(const QString& url, const QStringList& names)> approve;
        // App Manager's apps.install {name, repositoryUrl, names}.
        std::function<void(const QString& url, const QStringList& names,
                           std::function<void(bool ok, const QString& error)>)>
            handOff;
        // Applications to the front, where the progress shows.
        std::function<void()> showApps;
    };

    // Bounds on what is read; see the spec's validation table.
    static constexpr qint64 kMaxDescriptorBytes = 64 * 1024;
    static constexpr qint64 kMaxIndexBytes = 8 * 1024 * 1024;

    explicit LinkInstallFlow(Host host, QObject* parent = nullptr);

    // A link's request. False, and nothing changes, while another is on screen
    // or being carried out.
    bool start(const QString& repositoryUrl, const QStringList& apps);

    // What the dialog shows. `phase`: "idle", "loading", "ready",
    // "unreachable" (with `message`) or "invalid" (with `message`);
    // `repository`: {url, name, displayName, description, added, enabled,
    // sameNameAs, signers, unsigned}; `apps`: [{name, displayName, version,
    // size, description, status, checked}] where status is "available",
    // "installed", "no_build", "not_found" or "not_app"; `single`: the link
    // named one app.
    QVariantMap state() const { return m_state; }

    // The person's click, with the names checked. False when refused (G3): a
    // name the dialog did not offer as available, more than kMaxLinkApps, not
    // `ready`, or nothing to do. Nothing happens then.
    bool confirm(const QStringList& names);
    void cancel();
    // `unreachable` only: read the repository again.
    void retry();

    // Normalised as package_downloader does it, for comparing with the added
    // repositories: lower-case scheme and host, no :443.
    static QString normalizedRepositoryUrl(const QString& url);

signals:
    void stateChanged();
    // Something after the dialog closed went wrong, or partly: for a notice.
    void notice(const QString& title, const QString& message);

private:
    void setPhase(const QString& phase, const QString& message = {});
    void read();
    void readIndex(const QUrl& indexUrl, const QVariantMap& descriptor);
    void build(const QVariantMap& descriptor, const QVariantList& packages);
    void carryOut(const QStringList& names, bool add, bool enable);
    void handOver(const QStringList& names);
    void finish();

    Host m_host;
    QVariantMap m_state;
    QString m_url;
    QStringList m_requested;
    // Bumped on every start/cancel: an answer for an older read is dropped.
    quint64 m_epoch = 0;
    // Between the click and the hand-over: the dialog is gone, the flow is not.
    bool m_carrying = false;
};
