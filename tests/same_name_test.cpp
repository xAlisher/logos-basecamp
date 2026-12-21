// srcdeps: utils/SameName.cpp
// libdeps: basecamp_installer_trust
//
// Unit tests for look-alike app names at install (app/utils/SameName.{h,cpp},
// #680): which names match or nearly match, whose apps are never compared,
// and what the install dialogs are told, a catalogue that couldn't be read
// included.

#include "../app/utils/SameName.h"

#include <QtTest/QtTest>

using namespace logos::samename;
using logos::trust::LogosKeys;

namespace {

// Canonical did:jwk of made-up Ed25519 keys (bytes 1..32, 101..132, 151..182
// and 201..232), spelled the way liblgx spells them.
const QString kOtherDid = QStringLiteral(
    "did:jwk:eyJjcnYiOiJFZDI1NTE5Iiwia3R5IjoiT0tQIiwieCI6IkFRSURCQVVHQndnSkNnc01EUTRQRUJFU0V4"
    "UVZGaGNZR1JvYkhCMGVIeUEifQ");
const QString kThirdDid = QStringLiteral(
    "did:jwk:eyJjcnYiOiJFZDI1NTE5Iiwia3R5IjoiT0tQIiwieCI6IlpXWm5hR2xxYTJ4dGJtOXdjWEp6ZEhWMmQz"
    "aDVlbnQ4Zlg1X2dJR0NnNFEifQ");
const QString kLogosDid = QStringLiteral(
    "did:jwk:eyJjcnYiOiJFZDI1NTE5Iiwia3R5IjoiT0tQIiwieCI6Imw1aVptcHVjblo2Zm9LR2lvNlNscHFlb3Fh"
    "cXJySzJ1cjdDeHNyTzB0YlkifQ");
const QString kOldLogosDid = QStringLiteral(
    "did:jwk:eyJjcnYiOiJFZDI1NTE5Iiwia3R5IjoiT0tQIiwieCI6Inljckx6TTNPejlEUjB0UFUxZGJYMk5uYTI5"
    "emQzdF9nNGVMajVPWG01LWcifQ");

const LogosKeys kLogos{{kLogosDid, kOldLogosDid}, {}};

const QString kLogosRepo = QStringLiteral("https://logos.example/logos-repo.json");
const QString kOtherRepo = QStringLiteral("https://apps.example/logos-repo.json");

App logosAddressBook()
{
    return App{QStringLiteral("address_book_ui"), QStringLiteral("Address Book"), kLogosDid,
               kLogosRepo, QStringLiteral("Logos Apps")};
}

App fromOther(const QString& name, const QString& displayName, const QString& did = kOtherDid)
{
    return App{name, displayName, did, kOtherRepo, QStringLiteral("Other Apps")};
}

QVariantList sameNames(const QVariantMap& summary)
{
    return summary.value(QStringLiteral("sameNames")).toList();
}

} // namespace

class SameNameTest : public QObject
{
    Q_OBJECT

private slots:
    // ── The near-match rules ──

    void keyFoldsCaseAndSeparators()
    {
        QCOMPARE(key(QStringLiteral("Address Book")), QStringLiteral("addressbook"));
        QCOMPARE(key(QStringLiteral("address_book-ui.v2")), QStringLiteral("addressbookuiv2"));
        // NFKC: a full-width letter is its letter.
        QCOMPARE(key(QStringLiteral("Ａddress")), QStringLiteral("address"));
    }

    void sameNameIsSame()
    {
        QCOMPARE(compare(QStringLiteral("Address Book"), QStringLiteral("address_book")), QStringLiteral("same"));
        QCOMPARE(compare(QStringLiteral("ADDRESS-BOOK"), QStringLiteral("Address Book")), QStringLiteral("same"));
    }

    void oneEditIsALookalike()
    {
        QCOMPARE(compare(QStringLiteral("Adress Book"), QStringLiteral("Address Book")), QStringLiteral("lookalike"));
        QCOMPARE(compare(QStringLiteral("adress_book_ui"), QStringLiteral("address_book_ui")), QStringLiteral("lookalike"));
        QCOMPARE(compare(QStringLiteral("Wallet"), QStringLiteral("Wa11et")), QStringLiteral("lookalike"));
        // Two edits apart: another name.
        QCOMPARE(compare(QStringLiteral("Adres Book"), QStringLiteral("Address Book")), QString());
    }

    void shortNamesNeedMoreThanOneEdit()
    {
        // Under five characters, one edit makes another word, not a copy.
        QCOMPARE(compare(QStringLiteral("Mail"), QStringLiteral("Maps")), QString());
        QCOMPARE(compare(QStringLiteral("Chat"), QStringLiteral("Chats")), QString());
        QCOMPARE(compare(QStringLiteral("Chat"), QStringLiteral("Chat")), QStringLiteral("same"));
    }

    void confusablesAreLookalikes()
    {
        // Cyrillic А and В in a Latin name.
        QCOMPARE(compare(QStringLiteral("Аddress Вook"), QStringLiteral("Address Book")),
                 QStringLiteral("lookalike"));
        // "rn" reads as "m", 0 as O, even in a short name.
        QCOMPARE(compare(QStringLiteral("Sterns"), QStringLiteral("Stems")), QStringLiteral("lookalike"));
        QCOMPARE(compare(QStringLiteral("B00k"), QStringLiteral("Book")), QStringLiteral("lookalike"));
    }

    void unrelatedNamesDoNotMatch()
    {
        QCOMPARE(compare(QStringLiteral("Address Book"), QStringLiteral("Wallet")), QString());
        QCOMPARE(compare(QString(), QStringLiteral("Wallet")), QString());
    }

    // ── Whose apps are compared ──

    void samePublisherIsTheKeyOrLogos()
    {
        QVERIFY(samePublisher(fromOther("a", "A"), fromOther("b", "B"), kLogos));
        QVERIFY(!samePublisher(fromOther("a", "A"), fromOther("b", "B", kThirdDid), kLogos));
        // Logos's old key and its new one are one publisher, and so is what
        // Basecamp ships.
        App old = logosAddressBook();
        old.did = kOldLogosDid;
        QVERIFY(samePublisher(logosAddressBook(), old, kLogos));
        App shipped{QStringLiteral("address_book_ui")};
        shipped.bundled = true;
        shipped.installed = true;
        QVERIFY(samePublisher(logosAddressBook(), shipped, kLogos));
        // Nobody signed either: no publisher to be the same as.
        QVERIFY(!samePublisher(fromOther("a", "A", {}), fromOther("b", "B", {}), kLogos));
    }

    // ── What the dialog is told ──

    void anExactMatchWarns()
    {
        const App copy = fromOther(QStringLiteral("addressbook_ui"), QStringLiteral("Address Book"));
        const QVariantMap out = withSameNames({{QStringLiteral("needsPrompt"), false}}, copy,
                                              {logosAddressBook()}, true, kLogos);
        const QVariantList hits = sameNames(out);
        QCOMPARE(hits.size(), 1);
        const QVariantMap hit = hits.first().toMap();
        QCOMPARE(hit.value("kind").toString(), QStringLiteral("same"));
        QCOMPARE(hit.value("app").toString(), QStringLiteral("Address Book"));
        QCOMPARE(hit.value("name").toString(), QStringLiteral("address_book_ui"));
        QCOMPARE(hit.value("displayName").toString(), QStringLiteral("Address Book"));
        QCOMPARE(hit.value("repository").toString(), QStringLiteral("Logos Apps"));
        QCOMPARE(hit.value("installed").toBool(), false);
        QCOMPARE(hit.value("logos").toBool(), true);
        QCOMPARE(hit.value("fingerprint").toString(), logos::trust::fingerprint(kLogosDid));
        QCOMPARE(hit.value("ownLogos").toBool(), false);
        QCOMPARE(hit.value("ownFingerprint").toString(), logos::trust::fingerprint(kOtherDid));
        QVERIFY(!hit.value("ownFingerprint").toString().isEmpty());
        // A match asks, whoever signed it.
        QCOMPARE(out.value("needsPrompt").toBool(), true);
        QVERIFY(!out.value("sameNamesUnchecked").toBool());
    }

    void aNearMatchWarns()
    {
        const App copy = fromOther(QStringLiteral("adress_book_ui"), QStringLiteral("Adress Book"));
        const QVariantList hits = sameNames(withSameNames({}, copy, {logosAddressBook()}, true, kLogos));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().toMap().value("kind").toString(), QStringLiteral("lookalike"));
        QCOMPARE(hits.first().toMap().value("app").toString(), QStringLiteral("Adress Book"));
    }

    void aConfusableWarns()
    {
        const App copy = fromOther(QStringLiteral("contacts_ui"), QStringLiteral("Аddress Book"));
        const QVariantList hits = sameNames(withSameNames({}, copy, {logosAddressBook()}, true, kLogos));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().toMap().value("kind").toString(), QStringLiteral("lookalike"));
    }

    void anInstalledAppIsComparedToo()
    {
        App installed = fromOther(QStringLiteral("address_book_ui"), QStringLiteral("Address Book"), kThirdDid);
        installed.repositoryUrl.clear();
        installed.repository.clear();
        installed.installed = true;
        const App copy = fromOther(QStringLiteral("adress_book_ui"), QStringLiteral("Adress Book"));
        const QVariantList hits = sameNames(withSameNames({}, copy, {installed}, true, kLogos));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().toMap().value("installed").toBool(), true);
        QCOMPARE(hits.first().toMap().value("fingerprint").toString(), logos::trust::fingerprint(kThirdDid));
    }

    void anInstalledAppItsRepositoryListsIsNamedOnce()
    {
        const App listed = fromOther(QStringLiteral("address_book_ui"), QStringLiteral("Address Book"), kThirdDid);
        App installed = listed;
        installed.repositoryUrl.clear();
        installed.repository.clear();
        installed.installed = true;
        const App copy = fromOther(QStringLiteral("adress_book_ui"), QStringLiteral("Adress Book"));
        const QVariantList hits = sameNames(withSameNames({}, copy, {listed, installed}, true, kLogos));
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits.first().toMap().value("installed").toBool(), false);
    }

    void anUnsignedLookalikeWarnsWithNoKey()
    {
        const App copy = fromOther(QStringLiteral("adress_book_ui"), QStringLiteral("Adress Book"), QString());
        const QVariantMap hit = sameNames(withSameNames({}, copy, {logosAddressBook()}, true, kLogos)).first().toMap();
        QCOMPARE(hit.value("ownFingerprint").toString(), QString());
        QCOMPARE(hit.value("ownLogos").toBool(), false);
    }

    void theSamePublishersUpdateDoesNotWarn()
    {
        // Its own installed copy, and the same app in another repository it
        // signed, are its own.
        App installed = fromOther(QStringLiteral("address_book_ui"), QStringLiteral("Address Book"));
        installed.repositoryUrl.clear();
        installed.installed = true;
        App mirror = fromOther(QStringLiteral("address_book_ui"), QStringLiteral("Address Book"));
        mirror.repositoryUrl = QStringLiteral("https://mirror.example/logos-repo.json");
        const App update = fromOther(QStringLiteral("address_book_ui"), QStringLiteral("Address Book"));
        const QVariantMap out = withSameNames({{QStringLiteral("needsPrompt"), false}}, update,
                                              {installed, mirror, update}, true, kLogos);
        QVERIFY(sameNames(out).isEmpty());
        QCOMPARE(out.value("needsPrompt").toBool(), false);
    }

    void aLogosAppIsNeverWarnedAgainstItself()
    {
        App shipped{QStringLiteral("address_book_ui"), QStringLiteral("Address Book")};
        shipped.installed = true;
        shipped.bundled = true;
        App oldKey = logosAddressBook();
        oldKey.name = QStringLiteral("address_book_legacy_ui");
        oldKey.did = kOldLogosDid;
        const QVariantMap out = withSameNames({}, logosAddressBook(),
                                              {logosAddressBook(), shipped, oldKey}, true, kLogos);
        QVERIFY(sameNames(out).isEmpty());
    }

    void theCopyItReplacesIsLeftToTheReplacementCheck()
    {
        // Another publisher's copy of this very package name, installed: the
        // dialog already says it changes who signed it.
        App installed = logosAddressBook();
        installed.repositoryUrl.clear();
        installed.installed = true;
        const App other = fromOther(QStringLiteral("address_book_ui"), QStringLiteral("Address Book"));
        QVERIFY(sameNames(withSameNames({}, other, {installed}, true, kLogos)).isEmpty());
        // Listed by another repository, it is compared.
        QCOMPARE(sameNames(withSameNames({}, other, {logosAddressBook()}, true, kLogos)).size(), 1);
    }

    void anUnreadableCatalogueSaysItCouldNotCheck()
    {
        const App copy = fromOther(QStringLiteral("adress_book_ui"), QStringLiteral("Adress Book"));
        const QVariantMap out = withSameNames({{QStringLiteral("needsPrompt"), false}}, copy, {}, false, kLogos);
        QCOMPARE(out.value("sameNamesUnchecked").toBool(), true);
        QVERIFY(sameNames(out).isEmpty());
    }

    void noAppNoChange()
    {
        const QVariantMap in{{QStringLiteral("needsPrompt"), false}};
        QCOMPARE(withSameNames(in, App{}, {logosAddressBook()}, false, kLogos), in);
    }

    void namesAreShownAsText()
    {
        App other = logosAddressBook();
        other.displayName = QStringLiteral("Address\nBook");
        const App copy = fromOther(QStringLiteral("adress_book_ui"), QStringLiteral("Adress Book"));
        const QVariantMap hit = sameNames(withSameNames({}, copy, {other}, true, kLogos)).first().toMap();
        QVERIFY(!hit.value("displayName").toString().contains(QLatin1Char('\n')));
    }

    // ── Where the apps come from ──

    void catalogAppsAreAppsOfRepositoriesThatAreOn()
    {
        const auto row = [](const QString& repo, const QString& name, const QString& type, const QString& did) {
            QVariantMap manifest{{"name", name}, {"display_name", name.toUpper()}, {"type", type}};
            QVariantMap version{{"manifest", manifest}};
            if (!did.isEmpty()) version.insert("signature", QVariantMap{{"did", did}});
            return QVariantMap{{"name", name}, {"repositoryUrl", repo}, {"repositoryDisplayName", repo + " name"},
                               {"versions", QVariantList{version}}};
        };
        const QVariantList catalog{row(kLogosRepo, "address_book_ui", "ui_qml", kLogosDid),
                                   row(kLogosRepo, "storage_module", "core", kLogosDid),
                                   row(kOtherRepo, "wallet_ui", "ui_qml", QString()),
                                   row("https://off.example/r.json", "notes_ui", "ui_qml", kThirdDid)};
        const QVariantList repositories{
            QVariantMap{{"url", kLogosRepo}, {"enabled", true}},
            QVariantMap{{"url", kOtherRepo}, {"enabled", true}},
            QVariantMap{{"url", "https://off.example/r.json"}, {"enabled", false}}};
        const QList<App> apps = catalogApps(catalog, repositories);
        QCOMPARE(apps.size(), 2);
        QCOMPARE(apps[0].name, QStringLiteral("address_book_ui"));
        QCOMPARE(apps[0].displayName, QStringLiteral("ADDRESS_BOOK_UI"));
        QCOMPARE(apps[0].did, kLogosDid);
        QCOMPARE(apps[0].repositoryUrl, kLogosRepo);
        QCOMPARE(apps[0].repository, kLogosRepo + " name");
        QCOMPARE(apps[1].name, QStringLiteral("wallet_ui"));
        QCOMPARE(apps[1].did, QString());
    }

    void installedAppsAreAppsOnDisk()
    {
        const QVariantList installed{
            QVariantMap{{"name", "address_book_ui"}, {"displayName", "Address Book"}, {"type", "ui_qml"},
                        {"installType", "user"}, {"signerDid", kOtherDid}},
            QVariantMap{{"name", "package_manager_ui"}, {"displayName", "Package Manager"}, {"type", "ui_qml"},
                        {"installType", "embedded"}},
            QVariantMap{{"name", "storage_module"}, {"type", "core"}, {"installType", "user"}}};
        const QList<App> apps = installedApps(installed);
        QCOMPARE(apps.size(), 2);
        QCOMPARE(apps[0].did, kOtherDid);
        QVERIFY(apps[0].installed);
        QVERIFY(!apps[0].bundled);
        QVERIFY(apps[1].bundled);
    }
};

QTEST_GUILESS_MAIN(SameNameTest)
#include "same_name_test.moc"
