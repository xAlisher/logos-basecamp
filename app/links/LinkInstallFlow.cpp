#include "LinkInstallFlow.h"

#include "LinkUrl.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QPointer>
#include <QHash>
#include <QSet>
#include <QSysInfo>

#include <algorithm>

namespace {

const QString kIdle        = QStringLiteral("idle");
const QString kLoading     = QStringLiteral("loading");
const QString kReady       = QStringLiteral("ready");
const QString kUnreachable = QStringLiteral("unreachable");
const QString kInvalid     = QStringLiteral("invalid");

const QString kAvailable = QStringLiteral("available");
const QString kInstalled = QStringLiteral("installed");
const QString kNoBuild   = QStringLiteral("no_build");
const QString kNotFound  = QStringLiteral("not_found");
const QString kNotApp    = QStringLiteral("not_app");

// What a repository says about itself is shown beside what Basecamp knows
// (the package name, the address), never instead of it, and never at length.
QString shortText(const QVariant& v, int max)
{
    QString s = v.toString().simplified();
    if (s.size() > max) s = s.left(max - 1) + QChar(0x2026);
    return s;
}

// Major.minor.patch, numerically; anything after is ignored. Enough to pick
// the newest of a package's versions the way a person reads them. The install
// itself resolves its version through package_downloader, and App Manager
// shows that one.
bool newerThan(const QString& a, const QString& b)
{
    const auto parts = [](const QString& v) {
        QList<int> out;
        const QString core = v.section(QLatin1Char('-'), 0, 0).section(QLatin1Char('+'), 0, 0);
        for (const QString& p : core.split(QLatin1Char('.')))
            out.append(p.toInt());
        while (out.size() < 3) out.append(0);
        return out;
    };
    const QList<int> pa = parts(a), pb = parts(b);
    for (int i = 0; i < 3; ++i)
        if (pa.at(i) != pb.at(i)) return pa.at(i) > pb.at(i);
    return false;
}

// The OS this Basecamp runs on, as variant keys start ("linux-amd64").
QString hostOs()
{
#if defined(Q_OS_MACOS)
    return QStringLiteral("darwin");
#elif defined(Q_OS_WIN)
    return QStringLiteral("windows");
#else
    return QStringLiteral("linux");
#endif
}

// No build for this OS at all, by what the manifest itself lists. Only the
// certain negative: an architecture or flavour mismatch is left to the install,
// which knows the host's variants (G8: no guess shown as a fact).
bool noBuildForThisOs(const QVariantMap& manifest)
{
    const QVariant main = manifest.value(QStringLiteral("main"));
    if (main.typeId() != QMetaType::QVariantMap) return false;
    const QVariantMap byVariant = main.toMap();
    if (byVariant.isEmpty()) return false;
    for (auto it = byVariant.cbegin(); it != byVariant.cend(); ++it)
        if (it.key().startsWith(hostOs())) return false;
    return true;
}

bool parseObject(const QByteArray& body, QVariantMap* out)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) return false;
    *out = doc.object().toVariantMap();
    return true;
}

} // namespace

LinkInstallFlow::LinkInstallFlow(Host host, QObject* parent)
    : QObject(parent)
    , m_host(std::move(host))
{
    m_state.insert(QStringLiteral("phase"), kIdle);
}

QString LinkInstallFlow::normalizedRepositoryUrl(const QString& raw)
{
    QUrl url(raw, QUrl::StrictMode);
    if (!url.isValid()) return raw;
    url.setScheme(url.scheme().toLower());
    url.setHost(url.host().toLower());
    if (url.scheme() == QStringLiteral("https") && url.port() == 443) url.setPort(-1);
    return url.toString(QUrl::FullyEncoded);
}

bool LinkInstallFlow::start(const QString& repositoryUrl, const QStringList& apps)
{
    if (m_carrying || m_state.value(QStringLiteral("phase")).toString() != kIdle) {
        qWarning() << "LinkInstallFlow: a link is already being handled; refusing another";
        return false;
    }
    // The parser checked it; checked again where it is acted on.
    const QString problem = LinkUrl::repositoryUrlProblem(repositoryUrl);
    if (!problem.isEmpty() || apps.size() > LinkUrl::kMaxLinkApps) {
        qWarning().noquote() << "LinkInstallFlow: refusing" << repositoryUrl << problem;
        return false;
    }
    ++m_epoch;
    m_url = normalizedRepositoryUrl(repositoryUrl);
    m_requested = apps;
    m_state = {
        {QStringLiteral("phase"), kLoading},
        {QStringLiteral("message"), QString()},
        {QStringLiteral("single"), apps.size() == 1},
        {QStringLiteral("repository"), QVariantMap{{QStringLiteral("url"), m_url}}},
        {QStringLiteral("apps"), QVariantList{}},
    };
    emit stateChanged();

    const quint64 epoch = m_epoch;
    QPointer<LinkInstallFlow> self(this);
    m_host.whenReady([self, epoch]() {
        if (self && self->m_epoch == epoch) self->read();
    });
    return true;
}

void LinkInstallFlow::setPhase(const QString& phase, const QString& message)
{
    m_state.insert(QStringLiteral("phase"), phase);
    m_state.insert(QStringLiteral("message"), message);
    emit stateChanged();
}

void LinkInstallFlow::read()
{
    setPhase(kLoading);
    const quint64 epoch = m_epoch;
    QPointer<LinkInstallFlow> self(this);
    m_host.fetch(QUrl(m_url), kMaxDescriptorBytes,
                 [self, epoch](bool ok, const QByteArray& body, const QString& error) {
        if (!self || self->m_epoch != epoch) return;
        if (!ok) {
            self->setPhase(kUnreachable, error);
            return;
        }
        QVariantMap descriptor;
        if (!parseObject(body, &descriptor)) {
            self->setPhase(kInvalid, tr("It didn't answer with a repository description."));
            return;
        }
        const QString indexUrl = descriptor.value(QStringLiteral("indexUrl")).toString();
        const QString problem = LinkUrl::repositoryUrlProblem(indexUrl);
        if (!problem.isEmpty()) {
            self->setPhase(kInvalid, tr("Its index address is %1.")
                                         .arg(indexUrl.isEmpty() ? tr("missing") : problem));
            return;
        }
        self->readIndex(QUrl(indexUrl), descriptor);
    });
}

void LinkInstallFlow::readIndex(const QUrl& indexUrl, const QVariantMap& descriptor)
{
    const quint64 epoch = m_epoch;
    QPointer<LinkInstallFlow> self(this);
    m_host.fetch(indexUrl, kMaxIndexBytes,
                 [self, epoch, descriptor](bool ok, const QByteArray& body, const QString& error) {
        if (!self || self->m_epoch != epoch) return;
        if (!ok) {
            self->setPhase(kUnreachable, error);
            return;
        }
        QVariantMap index;
        if (!parseObject(body, &index)
            || index.value(QStringLiteral("packages")).typeId() != QMetaType::QVariantList) {
            self->setPhase(kInvalid, tr("Its index isn't a list of packages."));
            return;
        }
        self->build(descriptor, index.value(QStringLiteral("packages")).toList());
    });
}

void LinkInstallFlow::build(const QVariantMap& descriptor, const QVariantList& packages)
{
    // ── The repository ──────────────────────────────────────────────────
    const QString name = shortText(descriptor.value(QStringLiteral("name")), 64);
    const QString displayName = shortText(descriptor.value(QStringLiteral("displayName")), 64);
    bool added = false, enabled = false;
    QString sameNameAs;
    for (const QVariant& v : m_host.repositories()) {
        const QVariantMap repo = v.toMap();
        const QString url = normalizedRepositoryUrl(repo.value(QStringLiteral("url")).toString());
        if (url == m_url) {
            added = true;
            enabled = repo.value(QStringLiteral("enabled"), true).toBool();
            continue;
        }
        const QString otherName = repo.value(QStringLiteral("name")).toString().trimmed();
        const QString otherDisplay = repo.value(QStringLiteral("displayName")).toString().trimmed();
        if ((!name.isEmpty() && otherName.compare(name, Qt::CaseInsensitive) == 0)
            || (!displayName.isEmpty() && otherDisplay.compare(displayName, Qt::CaseInsensitive) == 0))
            sameNameAs = otherDisplay.isEmpty() ? otherName : otherDisplay;
    }

    // ── Its apps, at their newest version ───────────────────────────────
    struct Entry { QVariantMap row; bool app = false; };
    QHash<QString, Entry> byName;
    QStringList signers;
    bool anySigned = false;
    for (const QVariant& p : packages) {
        const QVariantMap pkg = p.toMap();
        const QString pkgName = pkg.value(QStringLiteral("name")).toString();
        if (!LinkUrl::isValidAppName(pkgName) || byName.contains(pkgName)) continue;
        QVariantMap newest;
        for (const QVariant& v : pkg.value(QStringLiteral("versions")).toList()) {
            const QVariantMap version = v.toMap();
            const QString number = version.value(QStringLiteral("manifest")).toMap()
                                       .value(QStringLiteral("version")).toString();
            if (newest.isEmpty()
                || newerThan(number, newest.value(QStringLiteral("manifest")).toMap()
                                         .value(QStringLiteral("version")).toString()))
                newest = version;
        }
        if (newest.isEmpty()) continue;
        const QVariantMap manifest = newest.value(QStringLiteral("manifest")).toMap();
        Entry e;
        e.app = manifest.value(QStringLiteral("type")).toString() == QStringLiteral("ui_qml");
        const QString shown = shortText(manifest.value(QStringLiteral("display_name")), 64);
        QString status = kAvailable;
        if (!m_host.installedVersion(pkgName).isEmpty()) status = kInstalled;
        else if (noBuildForThisOs(manifest)) status = kNoBuild;
        e.row = {
            {QStringLiteral("name"), pkgName},
            {QStringLiteral("displayName"), shown.isEmpty() ? pkgName : shown},
            {QStringLiteral("version"), shortText(manifest.value(QStringLiteral("version")), 32)},
            {QStringLiteral("size"), newest.value(QStringLiteral("size")).toLongLong()},
            {QStringLiteral("description"), shortText(manifest.value(QStringLiteral("description")), 200)},
            {QStringLiteral("status"), status},
        };
        byName.insert(pkgName, e);
        if (!e.app) continue;
        const QVariantMap signature = newest.value(QStringLiteral("signature")).toMap();
        if (!signature.isEmpty()) {
            anySigned = true;
            const QString signer = shortText(signature.value(QStringLiteral("signer")).toMap()
                                                 .value(QStringLiteral("name")), 48);
            if (!signer.isEmpty() && !signers.contains(signer)) signers.append(signer);
        }
    }

    const bool single = m_requested.size() == 1;
    QVariantList rows;
    const auto missing = [&byName](const QString& n) {
        return QVariantMap{{QStringLiteral("name"), n}, {QStringLiteral("displayName"), n},
                           {QStringLiteral("status"),
                            byName.contains(n) ? kNotApp : kNotFound}};
    };
    if (single) {
        const QString n = m_requested.first();
        rows.append(byName.contains(n) && byName.value(n).app ? QVariant(byName.value(n).row)
                                                               : QVariant(missing(n)));
    } else {
        // What the link named first, in its order (one it can't have is seen
        // without scrolling), then the rest of the repository by name.
        for (const QString& n : std::as_const(m_requested))
            rows.append(byName.contains(n) && byName.value(n).app ? QVariant(byName.value(n).row)
                                                                   : QVariant(missing(n)));
        QList<QVariantMap> apps;
        for (const Entry& e : std::as_const(byName))
            if (e.app && !m_requested.contains(e.row.value(QStringLiteral("name")).toString()))
                apps.append(e.row);
        std::sort(apps.begin(), apps.end(), [](const QVariantMap& a, const QVariantMap& b) {
            const int c = a.value(QStringLiteral("displayName")).toString().compare(
                b.value(QStringLiteral("displayName")).toString(), Qt::CaseInsensitive);
            return c != 0 ? c < 0 : a.value(QStringLiteral("name")).toString()
                                        < b.value(QStringLiteral("name")).toString();
        });
        for (const QVariantMap& a : apps) rows.append(a);
    }

    // Checked: what the link named, or the whole repository when it named
    // nothing and that is not more than one batch takes.
    int available = 0;
    for (const QVariant& r : std::as_const(rows))
        if (r.toMap().value(QStringLiteral("status")).toString() == kAvailable) ++available;
    for (QVariant& r : rows) {
        QVariantMap row = r.toMap();
        const bool canCheck = row.value(QStringLiteral("status")).toString() == kAvailable;
        const bool named = m_requested.contains(row.value(QStringLiteral("name")).toString());
        row.insert(QStringLiteral("checked"),
                   canCheck && (named || (m_requested.isEmpty() && available <= LinkUrl::kMaxLinkApps)));
        r = row;
    }

    m_state.insert(QStringLiteral("repository"), QVariantMap{
        {QStringLiteral("url"), m_url},
        {QStringLiteral("name"), name},
        {QStringLiteral("displayName"), displayName.isEmpty() ? (name.isEmpty() ? QUrl(m_url).host() : name)
                                                              : displayName},
        {QStringLiteral("description"), shortText(descriptor.value(QStringLiteral("description")), 200)},
        {QStringLiteral("added"), added},
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("sameNameAs"), sameNameAs},
        {QStringLiteral("signers"), signers},
        {QStringLiteral("unsigned"), !anySigned},
    });
    m_state.insert(QStringLiteral("apps"), rows);
    setPhase(kReady);
}

bool LinkInstallFlow::confirm(const QStringList& picked)
{
    if (m_carrying || m_state.value(QStringLiteral("phase")).toString() != kReady) return false;

    // G3, where it is acted on: only names this dialog listed as available.
    QSet<QString> offered;
    for (const QVariant& r : m_state.value(QStringLiteral("apps")).toList()) {
        const QVariantMap row = r.toMap();
        if (row.value(QStringLiteral("status")).toString() == kAvailable)
            offered.insert(row.value(QStringLiteral("name")).toString());
    }
    QStringList names;
    for (const QString& n : picked) {
        if (!offered.contains(n)) {
            qWarning().noquote() << "LinkInstallFlow: refusing a confirm naming" << n
                                 << "which the dialog did not offer";
            return false;
        }
        if (!names.contains(n)) names.append(n);
    }
    if (names.size() > LinkUrl::kMaxLinkApps) {
        qWarning() << "LinkInstallFlow: refusing" << names.size() << "apps in one batch";
        return false;
    }
    const QVariantMap repo = m_state.value(QStringLiteral("repository")).toMap();
    const bool add = !repo.value(QStringLiteral("added")).toBool();
    const bool enable = !add && !repo.value(QStringLiteral("enabled")).toBool();
    if (names.isEmpty() && !add && !enable) return false;   // nothing to do

    qInfo().noquote() << "LinkInstallFlow: confirmed" << m_url << "add:" << add
                      << "enable:" << enable << "install:" << names.join(QLatin1Char(','));
    m_carrying = true;
    ++m_epoch;
    setPhase(kIdle);   // the dialog closes; the flow goes on
    if (m_host.showApps) m_host.showApps();
    carryOut(names, add, enable);
    return true;
}

void LinkInstallFlow::carryOut(const QStringList& names, bool add, bool enable)
{
    QPointer<LinkInstallFlow> self(this);
    const QString url = m_url;
    const auto afterRepository = [self, names](bool ok, const QString& error) {
        if (!self) return;
        if (!ok) {
            emit self->notice(tr("Couldn't add the repository"),
                              tr("Nothing was installed. %1").arg(error));
            self->finish();
            return;
        }
        self->handOver(names);
    };
    if (add) m_host.addRepository(url, afterRepository);
    else if (enable) m_host.enableRepository(url, afterRepository);
    else afterRepository(true, {});
}

void LinkInstallFlow::handOver(const QStringList& names)
{
    if (names.isEmpty()) {
        finish();
        return;
    }
    QPointer<LinkInstallFlow> self(this);
    const QString url = m_url;
    m_host.awaitCatalog(url, names, [self, url, names](const QStringList& listed) {
        if (!self) return;
        // G3 again: Basecamp's own catalog, from this URL, is what installs.
        QStringList go, dropped;
        for (const QString& n : names) (listed.contains(n) ? go : dropped).append(n);
        if (!dropped.isEmpty())
            emit self->notice(tr("Some apps weren't found"),
                              tr("Basecamp's catalog doesn't list %1 from this repository, so "
                                 "they weren't installed.").arg(dropped.join(QStringLiteral(", "))));
        if (go.isEmpty()) {
            self->finish();
            return;
        }
        self->m_host.approve(url, go);
        self->m_host.handOff(url, go, [self](bool ok, const QString& error) {
            if (!self) return;
            if (!ok)
                emit self->notice(tr("The installs didn't start"),
                                  tr("App Manager couldn't take them (%1).").arg(error));
            self->finish();
        });
    });
}

void LinkInstallFlow::finish()
{
    m_carrying = false;
    m_state = {{QStringLiteral("phase"), kIdle}};
    emit stateChanged();
}

void LinkInstallFlow::cancel()
{
    if (m_carrying) return;   // the click was given; the dialog is gone
    if (m_state.value(QStringLiteral("phase")).toString() == kIdle) return;
    qInfo().noquote() << "LinkInstallFlow: cancelled" << m_url;
    ++m_epoch;
    m_state = {{QStringLiteral("phase"), kIdle}};
    emit stateChanged();
}

void LinkInstallFlow::retry()
{
    if (m_state.value(QStringLiteral("phase")).toString() != kUnreachable) return;
    ++m_epoch;
    read();
}
