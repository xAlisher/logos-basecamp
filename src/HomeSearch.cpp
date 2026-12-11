#include "HomeSearch.h"

#include "BasecampModelRoles.h"

#include <QAbstractItemModel>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace {

// Whitespace and the ASCII punctuation ranges !-/ :-@ [-` {-~: the same words
// SearchHighlight.js marks, so what is marked is why it matched.
const QRegularExpression& separators()
{
    static const QRegularExpression re(QStringLiteral("[\\s!-/:-@\\[-`{-~]+"),
                                       QRegularExpression::UseUnicodePropertiesOption);
    return re;
}

int stateOrder(const QString& state)
{
    if (state == QLatin1String("running"))    return 0;
    if (state == QLatin1String("installed"))  return 1;
    if (state == QLatin1String("installing")) return 2;
    return 3;
}

bool anyStartsWith(const QStringList& words, const QString& token)
{
    return std::any_of(words.cbegin(), words.cend(),
                       [&token](const QString& w) { return w.startsWith(token); });
}

} // namespace

HomeSearch::HomeSearch(QObject* backend, QObject* parent)
    : QObject(parent)
    , m_backend(backend)
{
    if (!backend) return;
    connect(backend, SIGNAL(launcherAppsChanged()), this, SIGNAL(appsChanged()));
    connect(backend, SIGNAL(loadingModulesChanged()), this, SIGNAL(appsChanged()));
    if (auto* model = backend->property("appsModel").value<QAbstractItemModel*>()) {
        connect(model, &QAbstractItemModel::modelReset, this, &HomeSearch::appsChanged);
        connect(model, &QAbstractItemModel::rowsInserted, this, &HomeSearch::appsChanged);
        connect(model, &QAbstractItemModel::rowsRemoved, this, &HomeSearch::appsChanged);
        connect(model, &QAbstractItemModel::dataChanged, this, &HomeSearch::appsChanged);
    }
}

QStringList HomeSearch::tokens(const QString& text)
{
    return text.toLower().split(separators(), Qt::SkipEmptyParts);
}

QVariantList HomeSearch::catalogRows() const
{
    QVariantList out;
    auto* model = m_backend ? m_backend->property("appsModel").value<QAbstractItemModel*>() : nullptr;
    if (!model) return out;
    for (int r = 0; r < model->rowCount(); ++r) {
        const QModelIndex i = model->index(r, 0);
        out << QVariantMap{
            { QStringLiteral("name"), i.data(AppsModelRoles::NameRole) },
            { QStringLiteral("displayName"), i.data(AppsModelRoles::DisplayNameRole) },
            { QStringLiteral("type"), i.data(AppsModelRoles::TypeRole) },
            { QStringLiteral("iconUrl"), i.data(AppsModelRoles::IconUrlRole) },
            { QStringLiteral("supportsFullBleedIcon"), i.data(AppsModelRoles::SupportsFullBleedIconRole) },
            { QStringLiteral("hasInstallableVersion"), i.data(AppsModelRoles::HasInstallableVersionRole) },
            { QStringLiteral("blocked"), i.data(AppsModelRoles::BlockedRole) },
            { QStringLiteral("repositoryUrl"), i.data(AppsModelRoles::RepositoryUrlRole) },
        };
    }
    return out;
}

QList<HomeSearch::Candidate> HomeSearch::current() const
{
    if (!m_backend) return {};
    QVariantList installed = m_backend->property("launcherApps").toList();
    // An app on its way up counts as running for the row: it is opening.
    const QStringList loading = m_backend->property("loadingModules").toStringList();
    for (QVariant& v : installed) {
        QVariantMap m = v.toMap();
        if (loading.contains(m.value(QStringLiteral("name")).toString()))
            m[QStringLiteral("isLoaded")] = true;
        v = m;
    }
    return candidates(installed, catalogRows());
}

QVariantMap HomeSearch::toMap(const Candidate& c)
{
    return QVariantMap{
        { QStringLiteral("name"), c.name },
        { QStringLiteral("title"), c.title },
        { QStringLiteral("icon"), c.icon },
        { QStringLiteral("fullBleed"), c.fullBleed },
        { QStringLiteral("state"), c.state },
        { QStringLiteral("repositoryUrl"), c.repositoryUrl },
    };
}

QVariantList HomeSearch::findApps(const QString& query, int max) const
{
    QVariantList out;
    for (const Candidate& c : match(current(), query, max))
        out << toMap(c);
    return out;
}

QVariantMap HomeSearch::app(const QString& name) const
{
    const QList<Candidate> all = current();
    const Candidate* c = find(all, name);
    return c ? toMap(*c) : QVariantMap{};
}

const HomeSearch::Candidate* HomeSearch::find(const QList<Candidate>& candidates, const QString& name)
{
    for (const Candidate& c : candidates)
        if (!name.isEmpty() && c.name == name) return &c;
    return nullptr;
}

QList<HomeSearch::Candidate> HomeSearch::candidates(const QVariantList& installed, const QVariantList& catalog)
{
    QList<Candidate> out;
    QSet<QString> seen;
    for (const QVariant& v : installed) {
        const QVariantMap row = v.toMap();
        const QString name = row.value(QStringLiteral("name")).toString();
        if (name.isEmpty() || seen.contains(name)) continue;
        seen.insert(name);
        Candidate c;
        c.name = name;
        c.title = row.value(QStringLiteral("displayName")).toString();
        if (c.title.isEmpty()) c.title = name;
        c.icon = row.value(QStringLiteral("iconPath")).toString();
        c.fullBleed = row.value(QStringLiteral("supportsFullBleedIcon")).toBool();
        c.state = row.value(QStringLiteral("isLoaded")).toBool() ? QStringLiteral("running")
                                                                 : QStringLiteral("installed");
        out.append(c);
    }
    // A catalog app can be offered by several repositories: the first row
    // this Basecamp can install stands for it.
    for (const QVariant& v : catalog) {
        const QVariantMap row = v.toMap();
        const QString name = row.value(QStringLiteral("name")).toString();
        if (name.isEmpty() || seen.contains(name)) continue;
        if (row.value(QStringLiteral("type")).toString() != QLatin1String("ui_qml")) continue;
        if (!row.value(QStringLiteral("hasInstallableVersion"), true).toBool()) continue;
        if (row.value(QStringLiteral("blocked")).toBool()) continue;
        seen.insert(name);
        Candidate c;
        c.name = name;
        c.title = row.value(QStringLiteral("displayName")).toString();
        if (c.title.isEmpty()) c.title = name;
        c.icon = row.value(QStringLiteral("iconUrl")).toString();
        c.fullBleed = row.value(QStringLiteral("supportsFullBleedIcon")).toBool();
        c.state = QStringLiteral("available");
        c.repositoryUrl = row.value(QStringLiteral("repositoryUrl")).toString();
        out.append(c);
    }
    return out;
}

QList<HomeSearch::Candidate> HomeSearch::match(const QList<Candidate>& candidates, const QString& query, int max)
{
    const QStringList toks = tokens(query);
    if (toks.isEmpty() || max <= 0) return {};

    struct Hit { Candidate c; int titleTokens; bool leads; };
    QList<Hit> hits;
    for (const Candidate& c : candidates) {
        const QStringList titleWords = tokens(c.title);
        const QStringList nameWords = tokens(c.name);
        int inTitle = 0;
        bool all = true;
        for (const QString& t : toks) {
            if (anyStartsWith(titleWords, t)) ++inTitle;
            else if (!anyStartsWith(nameWords, t)) { all = false; break; }
        }
        if (!all) continue;
        hits.append({c, inTitle, !titleWords.isEmpty() && titleWords.first().startsWith(toks.first())});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
        if (a.titleTokens != b.titleTokens) return a.titleTokens > b.titleTokens;
        if (a.leads != b.leads) return a.leads;
        const int sa = stateOrder(a.c.state), sb = stateOrder(b.c.state);
        if (sa != sb) return sa < sb;
        const int byTitle = QString::compare(a.c.title, b.c.title, Qt::CaseInsensitive);
        if (byTitle != 0) return byTitle < 0;
        return a.c.name < b.c.name;
    });
    QList<Candidate> out;
    for (const Hit& h : hits) {
        if (out.size() >= max) break;
        out.append(h.c);
    }
    return out;
}
