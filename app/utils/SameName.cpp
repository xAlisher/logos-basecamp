#include "SameName.h"

#include <QSet>

#include <unicode/uspoof.h>

#include <memory>

namespace logos::samename {

namespace {

// Names at least this long count one edit as a look-alike; under it, one edit
// mostly makes another word ("Mail", "Maps").
constexpr int kMinEditLength = 5;

bool isSeparator(QChar c)
{
    return c == QLatin1Char('_') || c == QLatin1Char('-') || c == QLatin1Char('.') || c.isSpace();
}

// Unicode's confusable skeleton (UTS #39), the one trust::summary() compares
// publisher names by: characters that look alike share one.
QString confusableSkeleton(const QString& text)
{
    static const std::unique_ptr<USpoofChecker, decltype(&uspoof_close)> checker = [] {
        UErrorCode status = U_ZERO_ERROR;
        USpoofChecker* opened = uspoof_open(&status);
        if (U_FAILURE(status)) opened = nullptr;
        return std::unique_ptr<USpoofChecker, decltype(&uspoof_close)>(opened, &uspoof_close);
    }();
    if (!checker || text.isEmpty()) return text;
    const auto* source = reinterpret_cast<const UChar*>(text.utf16());
    UErrorCode status = U_ZERO_ERROR;
    const int32_t size = uspoof_getSkeleton(checker.get(), 0, source, int32_t(text.size()), nullptr, 0, &status);
    if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) return text;
    QString out(size, Qt::Uninitialized);
    status = U_ZERO_ERROR;
    uspoof_getSkeleton(checker.get(), 0, source, int32_t(text.size()),
                       reinterpret_cast<UChar*>(out.data()), size, &status);
    return U_FAILURE(status) ? text : out;
}

// At most one insertion, deletion or substitution apart.
bool oneEditApart(const QString& a, const QString& b)
{
    const QString& longer = a.size() >= b.size() ? a : b;
    const QString& shorter = a.size() >= b.size() ? b : a;
    if (longer.size() - shorter.size() > 1) return false;
    int i = 0;
    while (i < shorter.size() && shorter[i] == longer[i]) ++i;
    if (longer.size() == shorter.size())
        return QStringView(shorter).mid(i + 1) == QStringView(longer).mid(i + 1);
    return QStringView(shorter).mid(i) == QStringView(longer).mid(i + 1);
}

bool isLogos(const App& app, const trust::LogosKeys& logos)
{
    return app.bundled || (!app.did.isEmpty() && (logos.dids.contains(app.did) || logos.revoked.contains(app.did)));
}

QString shownName(const App& app)
{
    return trust::shown(app.displayName.isEmpty() ? app.name : app.displayName);
}

// "same" or "lookalike" for the closest of the two apps' names, "" if none.
QString closest(const App& a, const App& b)
{
    QString best;
    for (const QString& x : {a.name, a.displayName}) {
        for (const QString& y : {b.name, b.displayName}) {
            const QString kind = compare(x, y);
            if (kind == QLatin1String("same")) return kind;
            if (!kind.isEmpty()) best = kind;
        }
    }
    return best;
}

} // namespace

QString key(const QString& text)
{
    QString folded = text.normalized(QString::NormalizationForm_KC).toCaseFolded();
    folded.removeIf(isSeparator);
    return folded;
}

QString skeleton(const QString& text)
{
    return confusableSkeleton(key(text)).toCaseFolded();
}

QString compare(const QString& a, const QString& b)
{
    const QString ka = key(a);
    const QString kb = key(b);
    if (ka.isEmpty() || kb.isEmpty()) return {};
    if (ka == kb) return QStringLiteral("same");
    const QString sa = skeleton(a);
    const QString sb = skeleton(b);
    if (sa == sb) return QStringLiteral("lookalike");
    if (sa.size() >= kMinEditLength && sb.size() >= kMinEditLength && oneEditApart(sa, sb))
        return QStringLiteral("lookalike");
    return {};
}

bool samePublisher(const App& a, const App& b, const trust::LogosKeys& logos)
{
    if (isLogos(a, logos) && isLogos(b, logos)) return true;
    return !a.did.isEmpty() && a.did == b.did;
}

QVariantMap withSameNames(QVariantMap summary, const App& app, const QList<App>& others, bool othersRead,
                          const trust::LogosKeys& logos)
{
    if (app.name.isEmpty()) return summary;
    if (!othersRead) {
        summary.insert(QStringLiteral("sameNamesUnchecked"), true);
        return summary;
    }
    const bool ownLogos = isLogos(app, logos);
    QVariantList hits;
    for (const App& other : others) {
        const bool samePackage = other.name.compare(app.name, Qt::CaseInsensitive) == 0;
        // Its own listing, and the copy it would replace: the install dialog
        // says when that one was signed by someone else.
        if (samePackage && (other.installed || other.repositoryUrl == app.repositoryUrl)) continue;
        if (samePublisher(app, other, logos)) continue;
        const QString kind = closest(app, other);
        if (kind.isEmpty()) continue;
        hits << QVariantMap{
            {QStringLiteral("app"), shownName(app)},
            {QStringLiteral("name"), trust::shown(other.name)},
            {QStringLiteral("displayName"), trust::shown(other.displayName)},
            {QStringLiteral("repository"), trust::shown(other.repository)},
            {QStringLiteral("installed"), other.installed},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("fingerprint"), trust::fingerprint(other.did)},
            {QStringLiteral("logos"), isLogos(other, logos)},
            {QStringLiteral("ownFingerprint"), trust::fingerprint(app.did)},
            {QStringLiteral("ownLogos"), ownLogos},
        };
    }
    // An installed app its repository lists too is named once, by where it
    // is listed.
    hits.removeIf([&hits](const QVariant& v) {
        const QVariantMap hit = v.toMap();
        if (!hit.value(QStringLiteral("installed")).toBool()) return false;
        for (const QVariant& w : hits) {
            const QVariantMap listed = w.toMap();
            if (!listed.value(QStringLiteral("installed")).toBool()
                && listed.value(QStringLiteral("name")) == hit.value(QStringLiteral("name"))
                && listed.value(QStringLiteral("fingerprint")) == hit.value(QStringLiteral("fingerprint"))
                && listed.value(QStringLiteral("logos")) == hit.value(QStringLiteral("logos")))
                return true;
        }
        return false;
    });
    if (!hits.isEmpty()) {
        summary.insert(QStringLiteral("sameNames"), hits);
        summary.insert(QStringLiteral("needsPrompt"), true);
    }
    return summary;
}

QList<App> catalogApps(const QVariantList& catalog, const QVariantList& repositories)
{
    QSet<QString> off;
    for (const QVariant& v : repositories) {
        const QVariantMap r = v.toMap();
        if (r.contains(QStringLiteral("enabled")) && !r.value(QStringLiteral("enabled")).toBool())
            off.insert(r.value(QStringLiteral("url")).toString());
    }
    QList<App> out;
    for (const QVariant& v : catalog) {
        const QVariantMap row = v.toMap();
        const QString repo = row.value(QStringLiteral("repositoryUrl")).toString();
        if (off.contains(repo)) continue;
        const QVariantMap newest = row.value(QStringLiteral("versions")).toList().value(0).toMap();
        const QVariantMap manifest = newest.value(QStringLiteral("manifest")).toMap();
        if (manifest.value(QStringLiteral("type")).toString() != QLatin1String("ui_qml")) continue;
        QString repository = row.value(QStringLiteral("repositoryDisplayName")).toString();
        if (repository.isEmpty()) repository = row.value(QStringLiteral("repositoryName")).toString();
        if (repository.isEmpty()) repository = repo;
        App app;
        app.name = row.value(QStringLiteral("name")).toString();
        app.displayName = manifest.value(QStringLiteral("display_name")).toString();
        app.did = newest.value(QStringLiteral("signature")).toMap().value(QStringLiteral("did")).toString();
        app.repositoryUrl = repo;
        app.repository = repository;
        if (!app.name.isEmpty()) out << app;
    }
    return out;
}

QList<App> installedApps(const QVariantList& installed)
{
    QList<App> out;
    for (const QVariant& v : installed) {
        const QVariantMap record = v.toMap();
        if (record.value(QStringLiteral("type")).toString() != QLatin1String("ui_qml")) continue;
        App app;
        app.name = record.value(QStringLiteral("name")).toString();
        app.displayName = record.value(QStringLiteral("displayName")).toString();
        app.did = record.value(QStringLiteral("signerDid")).toString();
        app.installed = true;
        app.bundled = record.value(QStringLiteral("installType")).toString() == QLatin1String("embedded");
        if (!app.name.isEmpty()) out << app;
    }
    return out;
}

} // namespace logos::samename
