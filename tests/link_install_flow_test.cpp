// srcdeps: links/LinkInstallFlow.cpp links/LinkUrl.cpp
//
// "Add this repository and install these apps" from a link
// (docs/experiments/DEEPLINK-INSTALL.md), against a fake Basecamp.
//
// Mostly refusals: a link is untrusted input, so what matters is that every
// state but the person's click on a listed app stops before anything is added
// or installed, and that the click cannot be stretched to anything it didn't
// show.

#include "links/LinkInstallFlow.h"
#include "links/LinkUrl.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

namespace {

const QString kRepo = QStringLiteral("https://apps.example.org/logos-repo.json");
const QString kIndex = QStringLiteral("https://apps.example.org/index.json");

QJsonObject version(const QString& name, const QString& v, const QString& type,
                    const QJsonObject& extra = {})
{
    QJsonObject manifest{{QStringLiteral("name"), name},
                         {QStringLiteral("version"), v},
                         {QStringLiteral("type"), type},
                         {QStringLiteral("display_name"), name.toUpper()}};
    for (auto it = extra.begin(); it != extra.end(); ++it) manifest.insert(it.key(), it.value());
    return QJsonObject{{QStringLiteral("manifest"), manifest}, {QStringLiteral("size"), 2048}};
}

QJsonObject package(const QString& name, const QJsonArray& versions)
{
    return QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("versions"), versions}};
}

// The fake: a repository at kRepo, what is added and installed, and a log of
// every change the flow asked for.
struct Fake {
    QHash<QString, QByteArray> bodies;      // url -> body; absent = unreachable
    QVariantList repositories;
    QHash<QString, QString> installed;
    QStringList catalogLists;               // what Basecamp's catalog lists after adding
    bool addOk = true;
    bool handOffOk = true;
    bool deferReady = false;
    std::function<void()> pendingReady;

    QStringList log;                         // "add <url>", "enable <url>", "approve a,b", "handOff a,b"

    LinkInstallFlow::Host host()
    {
        LinkInstallFlow::Host h;
        h.fetch = [this](const QUrl& url, qint64 maxBytes,
                         std::function<void(bool, const QByteArray&, const QString&)> done) {
            const QString u = url.toString();
            log << QStringLiteral("fetch ") + u;
            if (!bodies.contains(u)) { done(false, {}, QStringLiteral("it timed out")); return; }
            const QByteArray b = bodies.value(u);
            if (b.size() > maxBytes) { done(false, {}, QStringLiteral("too large")); return; }
            done(true, b, {});
        };
        h.whenReady = [this](std::function<void()> then) {
            if (deferReady) pendingReady = then; else then();
        };
        h.repositories = [this]() { return repositories; };
        h.installedVersion = [this](const QString& n) { return installed.value(n); };
        h.addRepository = [this](const QString& url, std::function<void(bool, const QString&)> done) {
            log << QStringLiteral("add ") + url;
            done(addOk, addOk ? QString() : QStringLiteral("no route"));
        };
        h.enableRepository = [this](const QString& url, std::function<void(bool, const QString&)> done) {
            log << QStringLiteral("enable ") + url;
            done(true, {});
        };
        h.awaitCatalog = [this](const QString&, const QStringList& names,
                                std::function<void(const QStringList&)> done) {
            QStringList listed;
            for (const QString& n : names) if (catalogLists.contains(n)) listed << n;
            done(listed);
        };
        h.approve = [this](const QString&, const QStringList& names) {
            log << QStringLiteral("approve ") + names.join(QLatin1Char(','));
        };
        h.handOff = [this](const QString&, const QStringList& names,
                           std::function<void(bool, const QString&)> done) {
            log << QStringLiteral("handOff ") + names.join(QLatin1Char(','));
            done(handOffOk, handOffOk ? QString() : QStringLiteral("failed"));
        };
        h.showApps = [this]() { log << QStringLiteral("showApps"); };
        return h;
    }

    // Changes asked of Basecamp: anything but reads.
    QStringList changes() const
    {
        QStringList out;
        for (const QString& l : log)
            if (!l.startsWith(QStringLiteral("fetch "))) out << l;
        return out;
    }

    void serveStandardRepository()
    {
        bodies.insert(kRepo, QJsonDocument(QJsonObject{
            {QStringLiteral("name"), QStringLiteral("example-apps")},
            {QStringLiteral("displayName"), QStringLiteral("Example Apps")},
            {QStringLiteral("indexUrl"), kIndex}}).toJson());
        const QJsonArray packages{
            package(QStringLiteral("a_ui"), {version(QStringLiteral("a_ui"), QStringLiteral("1.2.0"), QStringLiteral("ui_qml")),
                                             version(QStringLiteral("a_ui"), QStringLiteral("1.10.0"), QStringLiteral("ui_qml"))}),
            package(QStringLiteral("b_ui"), {version(QStringLiteral("b_ui"), QStringLiteral("0.1.0"), QStringLiteral("ui_qml"))}),
            package(QStringLiteral("c_ui"), {version(QStringLiteral("c_ui"), QStringLiteral("0.1.0"), QStringLiteral("ui_qml"))}),
            package(QStringLiteral("mac_ui"), {version(QStringLiteral("mac_ui"), QStringLiteral("1.0.0"), QStringLiteral("ui_qml"),
                QJsonObject{{QStringLiteral("main"), QJsonObject{{QStringLiteral("darwin-arm64"), QStringLiteral("x.dylib")}}}})}),
            package(QStringLiteral("a_module"), {version(QStringLiteral("a_module"), QStringLiteral("1.0.0"), QStringLiteral("core"))}),
        };
        bodies.insert(kIndex, QJsonDocument(QJsonObject{{QStringLiteral("packages"), packages}}).toJson());
        catalogLists = {QStringLiteral("a_ui"), QStringLiteral("b_ui"), QStringLiteral("c_ui")};
    }
};

QVariantMap rowOf(const LinkInstallFlow& flow, const QString& name)
{
    for (const QVariant& v : flow.state().value(QStringLiteral("apps")).toList())
        if (v.toMap().value(QStringLiteral("name")).toString() == name) return v.toMap();
    return {};
}

QString phaseOf(const LinkInstallFlow& flow)
{
    return flow.state().value(QStringLiteral("phase")).toString();
}

} // namespace

class TestLinkInstallFlow : public QObject
{
    Q_OBJECT

private slots:
    void readyListsTheRepositoryApps();
    void oneAppLinkShowsOnlyThatApp();
    void namedAppsComeFirstInTheLinksOrder();
    void wholeRepositoryChecksEveryApp();
    void appStatuses();
    void waitsUntilBasecampIsReady();
    void unreachableThenRetry();
    void notARepositoryIsInvalid();
    void indexMustBeHttps();
    void cancelChangesNothing();
    void confirmAddsApprovesAndHandsOver();
    void confirmRefusesWhatWasNotOffered();
    void confirmRefusesMoreThanTheLimit();
    void confirmRefusedBeforeReady();
    void addFailureInstallsNothing();
    void appMissingFromCatalogIsDropped();
    void alreadyAddedSkipsTheAdd();
    void disabledRepositoryIsTurnedOn();
    void sameNameIsFlagged();
    void secondLinkRefusedWhileOneIsUp();
    void nonHttpsRefusedAtStart();
};

void TestLinkInstallFlow::readyListsTheRepositoryApps()
{
    Fake fake;
    fake.serveStandardRepository();
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui"), QStringLiteral("b_ui")}));
    QCOMPARE(phaseOf(flow), QStringLiteral("ready"));

    const QVariantMap repo = flow.state().value(QStringLiteral("repository")).toMap();
    QCOMPARE(repo.value(QStringLiteral("displayName")).toString(), QStringLiteral("Example Apps"));
    QCOMPARE(repo.value(QStringLiteral("added")).toBool(), false);
    QCOMPARE(repo.value(QStringLiteral("unsigned")).toBool(), true);

    // Apps only, never a core module; the newest version by number, not order.
    QVERIFY(rowOf(flow, QStringLiteral("a_module")).isEmpty());
    QCOMPARE(rowOf(flow, QStringLiteral("a_ui")).value(QStringLiteral("version")).toString(),
             QStringLiteral("1.10.0"));
    QCOMPARE(rowOf(flow, QStringLiteral("a_ui")).value(QStringLiteral("checked")).toBool(), true);
    QCOMPARE(rowOf(flow, QStringLiteral("b_ui")).value(QStringLiteral("checked")).toBool(), true);
    QCOMPARE(rowOf(flow, QStringLiteral("c_ui")).value(QStringLiteral("checked")).toBool(), false);
    QVERIFY(fake.changes().isEmpty());
}

void TestLinkInstallFlow::oneAppLinkShowsOnlyThatApp()
{
    Fake fake;
    fake.serveStandardRepository();
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("b_ui")}));
    QCOMPARE(flow.state().value(QStringLiteral("single")).toBool(), true);
    const QVariantList apps = flow.state().value(QStringLiteral("apps")).toList();
    QCOMPARE(apps.size(), 1);
    QCOMPARE(apps.first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("b_ui"));
    QCOMPARE(apps.first().toMap().value(QStringLiteral("checked")).toBool(), true);
}

void TestLinkInstallFlow::namedAppsComeFirstInTheLinksOrder()
{
    Fake fake;
    fake.serveStandardRepository();
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("c_ui"), QStringLiteral("ghost_ui"), QStringLiteral("a_ui")}));
    QStringList order;
    for (const QVariant& v : flow.state().value(QStringLiteral("apps")).toList())
        order.append(v.toMap().value(QStringLiteral("name")).toString());
    QCOMPARE(order.mid(0, 3), (QStringList{QStringLiteral("c_ui"), QStringLiteral("ghost_ui"), QStringLiteral("a_ui")}));
    QVERIFY(order.contains(QStringLiteral("b_ui")));
    QCOMPARE(order.count(QStringLiteral("a_ui")), 1);
}

void TestLinkInstallFlow::wholeRepositoryChecksEveryApp()
{
    Fake fake;
    fake.serveStandardRepository();
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {}));
    QCOMPARE(rowOf(flow, QStringLiteral("a_ui")).value(QStringLiteral("checked")).toBool(), true);
    QCOMPARE(rowOf(flow, QStringLiteral("c_ui")).value(QStringLiteral("checked")).toBool(), true);
    // Never one with no build here.
    QCOMPARE(rowOf(flow, QStringLiteral("mac_ui")).value(QStringLiteral("checked")).toBool(), false);
}

void TestLinkInstallFlow::appStatuses()
{
    Fake fake;
    fake.serveStandardRepository();
    fake.installed.insert(QStringLiteral("a_ui"), QStringLiteral("1.0.0"));
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui"), QStringLiteral("ghost_ui"),
                               QStringLiteral("a_module"), QStringLiteral("mac_ui")}));
    QCOMPARE(rowOf(flow, QStringLiteral("a_ui")).value(QStringLiteral("status")).toString(), QStringLiteral("installed"));
    QCOMPARE(rowOf(flow, QStringLiteral("a_ui")).value(QStringLiteral("checked")).toBool(), false);
    QCOMPARE(rowOf(flow, QStringLiteral("ghost_ui")).value(QStringLiteral("status")).toString(), QStringLiteral("not_found"));
    QCOMPARE(rowOf(flow, QStringLiteral("a_module")).value(QStringLiteral("status")).toString(), QStringLiteral("not_app"));
#if !defined(Q_OS_MACOS)
    QCOMPARE(rowOf(flow, QStringLiteral("mac_ui")).value(QStringLiteral("status")).toString(), QStringLiteral("no_build"));
#endif
    QCOMPARE(rowOf(flow, QStringLiteral("b_ui")).value(QStringLiteral("status")).toString(), QStringLiteral("available"));
}

void TestLinkInstallFlow::waitsUntilBasecampIsReady()
{
    Fake fake;
    fake.serveStandardRepository();
    fake.deferReady = true;
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    QCOMPARE(phaseOf(flow), QStringLiteral("loading"));
    QVERIFY(fake.log.isEmpty());   // not even read before the catalog is
    fake.pendingReady();
    QCOMPARE(phaseOf(flow), QStringLiteral("ready"));
}

void TestLinkInstallFlow::unreachableThenRetry()
{
    Fake fake;
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    QCOMPARE(phaseOf(flow), QStringLiteral("unreachable"));
    QVERIFY(!flow.state().value(QStringLiteral("message")).toString().isEmpty());
    QVERIFY(!flow.confirm({QStringLiteral("a_ui")}));   // G2: nothing past here
    QVERIFY(fake.changes().isEmpty());

    fake.serveStandardRepository();
    flow.retry();
    QCOMPARE(phaseOf(flow), QStringLiteral("ready"));
}

void TestLinkInstallFlow::notARepositoryIsInvalid()
{
    Fake fake;
    fake.bodies.insert(kRepo, QByteArrayLiteral("<html>not json</html>"));
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {}));
    QCOMPARE(phaseOf(flow), QStringLiteral("invalid"));

    // An index that isn't a package list.
    Fake fake2;
    fake2.serveStandardRepository();
    fake2.bodies.insert(kIndex, QByteArrayLiteral("{\"packages\": 3}"));
    LinkInstallFlow flow2(fake2.host());
    QVERIFY(flow2.start(kRepo, {}));
    QCOMPARE(phaseOf(flow2), QStringLiteral("invalid"));
    QVERIFY(!flow2.confirm({}));
}

void TestLinkInstallFlow::indexMustBeHttps()
{
    Fake fake;
    fake.serveStandardRepository();
    fake.bodies.insert(kRepo, QJsonDocument(QJsonObject{
        {QStringLiteral("name"), QStringLiteral("x")},
        {QStringLiteral("indexUrl"), QStringLiteral("http://apps.example.org/index.json")}}).toJson());
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {}));
    QCOMPARE(phaseOf(flow), QStringLiteral("invalid"));
    for (const QString& l : fake.log) QVERIFY2(!l.contains(QStringLiteral("http://")), qPrintable(l));
}

void TestLinkInstallFlow::cancelChangesNothing()
{
    Fake fake;
    fake.serveStandardRepository();
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    flow.cancel();
    QCOMPARE(phaseOf(flow), QStringLiteral("idle"));
    QVERIFY(!flow.confirm({QStringLiteral("a_ui")}));
    QVERIFY(fake.changes().isEmpty());
    // And a new link can start.
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
}

void TestLinkInstallFlow::confirmAddsApprovesAndHandsOver()
{
    Fake fake;
    fake.serveStandardRepository();
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui"), QStringLiteral("b_ui")}));
    QSignalSpy notices(&flow, &LinkInstallFlow::notice);
    QVERIFY(flow.confirm({QStringLiteral("a_ui"), QStringLiteral("c_ui")}));   // the person's picks
    QCOMPARE(fake.changes(), (QStringList{QStringLiteral("showApps"), QStringLiteral("add ") + kRepo,
                                          QStringLiteral("approve a_ui,c_ui"),
                                          QStringLiteral("handOff a_ui,c_ui")}));
    QCOMPARE(phaseOf(flow), QStringLiteral("idle"));
    QCOMPARE(notices.count(), 0);
}

void TestLinkInstallFlow::confirmRefusesWhatWasNotOffered()
{
    Fake fake;
    fake.serveStandardRepository();
    fake.installed.insert(QStringLiteral("b_ui"), QStringLiteral("0.1.0"));
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui"), QStringLiteral("ghost_ui")}));
    // Not in the repository, a core module, installed, no build: each refuses the whole click.
    for (const QString& bad : {QStringLiteral("ghost_ui"), QStringLiteral("a_module"),
                               QStringLiteral("b_ui"), QStringLiteral("mac_ui"),
                               QStringLiteral("other_ui")}) {
        QVERIFY2(!flow.confirm({QStringLiteral("a_ui"), bad}), qPrintable(bad));
    }
    QVERIFY(fake.changes().isEmpty());
    QCOMPARE(phaseOf(flow), QStringLiteral("ready"));
}

void TestLinkInstallFlow::confirmRefusesMoreThanTheLimit()
{
    Fake fake;
    fake.bodies.insert(kRepo, QJsonDocument(QJsonObject{{QStringLiteral("name"), QStringLiteral("big")},
                                                        {QStringLiteral("indexUrl"), kIndex}}).toJson());
    QJsonArray packages;
    QStringList all;
    for (int i = 0; i < LinkUrl::kMaxLinkApps + 1; ++i) {
        const QString n = QStringLiteral("app_%1").arg(i);
        all << n;
        packages.append(package(n, {version(n, QStringLiteral("1.0.0"), QStringLiteral("ui_qml"))}));
    }
    fake.bodies.insert(kIndex, QJsonDocument(QJsonObject{{QStringLiteral("packages"), packages}}).toJson());
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {}));
    // More than a batch takes: none checked to begin with.
    QCOMPARE(rowOf(flow, QStringLiteral("app_0")).value(QStringLiteral("checked")).toBool(), false);
    QVERIFY(!flow.confirm(all));
    QVERIFY(fake.changes().isEmpty());
    QVERIFY(flow.confirm(all.mid(0, LinkUrl::kMaxLinkApps)));
}

void TestLinkInstallFlow::confirmRefusedBeforeReady()
{
    Fake fake;
    fake.serveStandardRepository();
    fake.deferReady = true;
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    QVERIFY(!flow.confirm({QStringLiteral("a_ui")}));
    QVERIFY(fake.changes().isEmpty());
}

void TestLinkInstallFlow::addFailureInstallsNothing()
{
    Fake fake;
    fake.serveStandardRepository();
    fake.addOk = false;
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    QSignalSpy notices(&flow, &LinkInstallFlow::notice);
    QVERIFY(flow.confirm({QStringLiteral("a_ui")}));
    QCOMPARE(fake.changes(), (QStringList{QStringLiteral("showApps"), QStringLiteral("add ") + kRepo}));
    QCOMPARE(notices.count(), 1);
    QCOMPARE(phaseOf(flow), QStringLiteral("idle"));
}

void TestLinkInstallFlow::appMissingFromCatalogIsDropped()
{
    Fake fake;
    fake.serveStandardRepository();
    fake.catalogLists = {QStringLiteral("a_ui")};   // Basecamp's own catalog disagrees about b_ui
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui"), QStringLiteral("b_ui")}));
    QSignalSpy notices(&flow, &LinkInstallFlow::notice);
    QVERIFY(flow.confirm({QStringLiteral("a_ui"), QStringLiteral("b_ui")}));
    QVERIFY(fake.changes().contains(QStringLiteral("handOff a_ui")));
    QVERIFY(!fake.changes().contains(QStringLiteral("handOff a_ui,b_ui")));
    QCOMPARE(notices.count(), 1);
    QVERIFY(notices.first().at(1).toString().contains(QStringLiteral("b_ui")));
}

void TestLinkInstallFlow::alreadyAddedSkipsTheAdd()
{
    Fake fake;
    fake.serveStandardRepository();
    // Spelled differently, the same repository (package_downloader's normalisation).
    fake.repositories = {QVariantMap{{QStringLiteral("url"), QStringLiteral("https://APPS.example.org:443/logos-repo.json")},
                                     {QStringLiteral("enabled"), true},
                                     {QStringLiteral("displayName"), QStringLiteral("Example Apps")}}};
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    QCOMPARE(flow.state().value(QStringLiteral("repository")).toMap().value(QStringLiteral("added")).toBool(), true);
    // Itself is not "another repository with the same name".
    QVERIFY(flow.state().value(QStringLiteral("repository")).toMap().value(QStringLiteral("sameNameAs")).toString().isEmpty());
    QVERIFY(flow.confirm({QStringLiteral("a_ui")}));
    for (const QString& l : fake.changes()) QVERIFY2(!l.startsWith(QStringLiteral("add ")), qPrintable(l));
    // Nothing to add and nothing checked: nothing to do, refused.
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    QVERIFY(!flow.confirm({}));
}

void TestLinkInstallFlow::disabledRepositoryIsTurnedOn()
{
    Fake fake;
    fake.serveStandardRepository();
    fake.repositories = {QVariantMap{{QStringLiteral("url"), kRepo}, {QStringLiteral("enabled"), false}}};
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    QVERIFY(flow.confirm({QStringLiteral("a_ui")}));
    QVERIFY(fake.changes().contains(QStringLiteral("enable ") + kRepo));
}

void TestLinkInstallFlow::sameNameIsFlagged()
{
    Fake fake;
    fake.serveStandardRepository();
    fake.repositories = {QVariantMap{{QStringLiteral("url"), QStringLiteral("https://other.example/logos-repo.json")},
                                     {QStringLiteral("enabled"), true},
                                     {QStringLiteral("displayName"), QStringLiteral("Example Apps")}}};
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    QCOMPARE(flow.state().value(QStringLiteral("repository")).toMap().value(QStringLiteral("sameNameAs")).toString(),
             QStringLiteral("Example Apps"));
}

void TestLinkInstallFlow::secondLinkRefusedWhileOneIsUp()
{
    Fake fake;
    fake.serveStandardRepository();
    LinkInstallFlow flow(fake.host());
    QVERIFY(flow.start(kRepo, {QStringLiteral("a_ui")}));
    QVERIFY(!flow.start(QStringLiteral("https://evil.example/logos-repo.json"), {QStringLiteral("x_ui")}));
    QCOMPARE(flow.state().value(QStringLiteral("repository")).toMap().value(QStringLiteral("url")).toString(), kRepo);
}

void TestLinkInstallFlow::nonHttpsRefusedAtStart()
{
    Fake fake;
    LinkInstallFlow flow(fake.host());
    QVERIFY(!flow.start(QStringLiteral("http://apps.example.org/logos-repo.json"), {}));
    QCOMPARE(phaseOf(flow), QStringLiteral("idle"));
    QVERIFY(fake.log.isEmpty());
}

QTEST_GUILESS_MAIN(TestLinkInstallFlow)
#include "link_install_flow_test.moc"
