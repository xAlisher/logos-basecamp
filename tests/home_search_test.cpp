// srcdeps: HomeSearch.cpp
//
// Apps in home's search results (src/HomeSearch, basecamp-experiments#32):
// word-start matching on title or name, one row per app, best first.

#include "HomeSearch.h"

#include <QTest>
#include <QVariantMap>

class TestHomeSearch : public QObject
{
    Q_OBJECT

    static QVariantMap installed(const QString& name, const QString& title, bool loaded = false)
    {
        return { { QStringLiteral("name"), name }, { QStringLiteral("displayName"), title },
                 { QStringLiteral("iconPath"), QStringLiteral("file:///%1.png").arg(name) },
                 { QStringLiteral("isLoaded"), loaded } };
    }
    static QVariantMap catalog(const QString& name, const QString& title, bool installable = true,
                               const QString& type = QStringLiteral("ui_qml"))
    {
        return { { QStringLiteral("name"), name }, { QStringLiteral("displayName"), title },
                 { QStringLiteral("type"), type }, { QStringLiteral("hasInstallableVersion"), installable },
                 { QStringLiteral("repositoryUrl"), QStringLiteral("https://repo/") } };
    }
    static QStringList names(const QList<HomeSearch::Candidate>& list)
    {
        QStringList out;
        for (const auto& c : list) out << c.name;
        return out;
    }

private slots:
    void tokensSplitOnSpacesAndPunctuation()
    {
        QCOMPARE(HomeSearch::tokens(QStringLiteral("  LEZ-Wallet  v2.0 ")),
                 (QStringList{ "lez", "wallet", "v2", "0" }));
        QVERIFY(HomeSearch::tokens(QStringLiteral("   ")).isEmpty());
    }

    void installedWinsOverItsCatalogRowAndOnlyInstallableAppsAreOffered()
    {
        const auto c = HomeSearch::candidates(
            { installed("wallet_ui", "Wallet", true), installed("chat_ui", "Chat") },
            { catalog("wallet_ui", "Wallet"), catalog("radio_ui", "Radio"),
              catalog("old_ui", "Old", false), catalog("wallet_module", "Wallet core", true, "core") });
        QCOMPARE(names(c), (QStringList{ "wallet_ui", "chat_ui", "radio_ui" }));
        QCOMPARE(c.at(0).state, QStringLiteral("running"));
        QCOMPARE(c.at(1).state, QStringLiteral("installed"));
        QCOMPARE(c.at(2).state, QStringLiteral("available"));
        QCOMPARE(c.at(2).repositoryUrl, QStringLiteral("https://repo/"));
    }

    void everyWordMustStartAWord()
    {
        const auto c = HomeSearch::candidates(
            { installed("lez_wallet_ui", "LEZ Wallet"), installed("chat_ui", "Chat") }, {});
        QCOMPARE(names(HomeSearch::match(c, QStringLiteral("wal"), 8)), QStringList{ "lez_wallet_ui" });
        QCOMPARE(names(HomeSearch::match(c, QStringLiteral("lez wal"), 8)), QStringList{ "lez_wallet_ui" });
        QVERIFY(HomeSearch::match(c, QStringLiteral("allet"), 8).isEmpty());
        QVERIFY(HomeSearch::match(c, QStringLiteral("wal chat"), 8).isEmpty());
        QVERIFY(HomeSearch::match(c, QString(), 8).isEmpty());
        // The module name counts too.
        QCOMPARE(names(HomeSearch::match(c, QStringLiteral("ui"), 8)).size(), 2);
    }

    void bestFirst()
    {
        const auto c = HomeSearch::candidates(
            { installed("b_ui", "Notes Wallet"), installed("wallet_ui", "Wallet"),
              installed("w_ui", "Wallet Pro", true) },
            { catalog("wallet_lite", "Wallet Lite") });
        // A title leading with the word, then running before installed before
        // the catalog, then by title.
        QCOMPARE(names(HomeSearch::match(c, QStringLiteral("wallet"), 8)),
                 (QStringList{ "w_ui", "wallet_ui", "wallet_lite", "b_ui" }));
        QCOMPARE(HomeSearch::match(c, QStringLiteral("wallet"), 2).size(), 2);
    }

    // Home's Welcome card asks for one app by name: installed (running or
    // not) says Open, the catalog's says Install, and an app that is neither
    // is not found, so the card never offers to open something missing.
    void findOneAppByNameOnly()
    {
        const auto c = HomeSearch::candidates(
            { installed("chat_ui", "Chat"), installed("blockchain_ui", "Blockchain", true) },
            { catalog("radio_ui", "Radio"), catalog("chat_ui", "Chat"), catalog("old_ui", "Old", false) });
        QCOMPARE(HomeSearch::find(c, QStringLiteral("chat_ui"))->state, QStringLiteral("installed"));
        QCOMPARE(HomeSearch::find(c, QStringLiteral("blockchain_ui"))->state, QStringLiteral("running"));
        QCOMPARE(HomeSearch::find(c, QStringLiteral("radio_ui"))->state, QStringLiteral("available"));
        QVERIFY(!HomeSearch::find(c, QStringLiteral("old_ui")));      // not installable here
        QVERIFY(!HomeSearch::find(c, QStringLiteral("chat")));        // the name, not a word of it
        QVERIFY(!HomeSearch::find(c, QString()));
        QVERIFY(!HomeSearch::find({}, QStringLiteral("chat_ui")));
    }
};

QTEST_MAIN(TestHomeSearch)
#include "home_search_test.moc"
