// srcdeps: IntentChoices.cpp
//
// Remembered chooser answers (#612): which rule routes a request, which
// refuses one, when one stops applying, and the history's cap. Persistence
// is checked through a second store over the same file, as a restart reads it.

#include "../app/IntentChoices.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class IntentChoicesTest : public QObject {
    Q_OBJECT

private slots:
    void noRuleOpensTheChooser()
    {
        IntentChoices choices;
        QCOMPARE(choices.providerFor("wallet.send", "chat_ui", {"wallet_a", "wallet_b"}), QString());
    }

    void requesterRuleBeatsAnyApp()
    {
        IntentChoices choices;
        choices.remember("wallet.send", IntentChoices::kAnyApp, "wallet_a");
        choices.remember("wallet.send", "chat_ui", "wallet_b");
        const QStringList offered{"wallet_a", "wallet_b"};
        QCOMPARE(choices.providerFor("wallet.send", "chat_ui", offered), QStringLiteral("wallet_b"));
        QCOMPARE(choices.providerFor("wallet.send", "notes_ui", offered), QStringLiteral("wallet_a"));
        // Another intent is untouched.
        QCOMPARE(choices.providerFor("wallet.sign", "chat_ui", offered), QString());
    }

    void appliesOnlyToAnOfferedProvider()
    {
        IntentChoices choices;
        choices.remember("wallet.send", "chat_ui", "wallet_b");
        // wallet_b no longer installed or no longer declares it: the chooser.
        QCOMPARE(choices.providerFor("wallet.send", "chat_ui", {"wallet_a"}), QString());
        // An "any app" rule still applies when the requester's own can't.
        choices.remember("wallet.send", IntentChoices::kAnyApp, "wallet_a");
        QCOMPARE(choices.providerFor("wallet.send", "chat_ui", {"wallet_a"}), QStringLiteral("wallet_a"));
    }

    void rememberReplacesAndRevokeRemoves()
    {
        IntentChoices choices;
        choices.remember("wallet.send", "chat_ui", "wallet_a");
        choices.remember("wallet.send", "chat_ui", "wallet_b");
        QCOMPARE(choices.rules().size(), 1);
        QCOMPARE(choices.rules().first().provider, QStringLiteral("wallet_b"));
        QVERIFY(choices.revoke("wallet.send", "chat_ui"));
        QVERIFY(!choices.revoke("wallet.send", "chat_ui"));
        QCOMPARE(choices.providerFor("wallet.send", "chat_ui", {"wallet_b"}), QString());
    }

    void anIncompleteChoiceIsNotKept()
    {
        IntentChoices choices;
        choices.remember("", "chat_ui", "wallet_a");
        choices.remember("wallet.send", "", "wallet_a");
        choices.remember("wallet.send", "chat_ui", "");
        QVERIFY(choices.rules().isEmpty());
    }

    void revokeAllDropsEveryRuleAndKeepsHistory()
    {
        IntentChoices choices;
        QCOMPARE(choices.revokeAll(), 0);
        choices.remember("wallet.send", "chat_ui", "wallet_a");
        choices.remember("wallet.send", IntentChoices::kAnyApp, "wallet_b");
        choices.record("chat_ui", "wallet.send", "wallet_a", "chosen");
        QCOMPARE(choices.revokeAll(), 2);
        QVERIFY(choices.rules().isEmpty());
        QCOMPARE(choices.history().size(), 1);
        QCOMPARE(choices.providerFor("wallet.send", "chat_ui", {"wallet_a", "wallet_b"}), QString());
    }

    void pruneDropsUninstalledAndUndeclared()
    {
        IntentChoices choices;
        choices.remember("wallet.send", "chat_ui", "wallet_a");      // uninstalled
        choices.remember("wallet.sign", "chat_ui", "wallet_b");      // no longer declares it
        choices.remember("wallet.send", IntentChoices::kAnyApp, "wallet_b");   // still fine
        const int gone = choices.prune([](const QString& provider, const QString& intent) {
            return provider == "wallet_b" && intent == "wallet.send";
        });
        QCOMPARE(gone, 2);
        QCOMPARE(choices.rules().size(), 1);
        // A new provider for the intent inherits nothing.
        QCOMPARE(choices.providerFor("wallet.send", "chat_ui", {"wallet_a", "wallet_c"}), QString());
    }

    void historyIsCappedNewestFirst()
    {
        IntentChoices choices;
        for (int i = 0; i < IntentChoices::kHistoryCap + 25; ++i)
            choices.record("chat_ui", QStringLiteral("intent.%1").arg(i), "wallet_a", "chosen");
        QCOMPARE(choices.history().size(), IntentChoices::kHistoryCap);
        QCOMPARE(choices.history().first().intent,
                 QStringLiteral("intent.%1").arg(IntentChoices::kHistoryCap + 24));
        choices.clearHistory();
        QVERIFY(choices.history().isEmpty());
    }

    void survivesARestart()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("profile/intent-choices.json");
        {
            IntentChoices choices(path);
            choices.remember("wallet.send", "chat_ui", "wallet_b");
            choices.record("chat_ui", "wallet.send", "wallet_b", "remembered");
        }
        IntentChoices again(path);
        QCOMPARE(again.providerFor("wallet.send", "chat_ui", {"wallet_b"}), QStringLiteral("wallet_b"));
        QCOMPARE(again.history().size(), 1);
        QCOMPARE(again.history().first().outcome, QStringLiteral("remembered"));
    }

    // A hand-edited file never yields a rule that names no provider or no
    // intent: such a rule would answer for nobody, or for everything.
    void aBadRuleOnDiskIsDropped()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("intent-choices.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"rules":[
            {"intent":"wallet.send","requester":"*","provider":""},
            {"intent":"","requester":"chat_ui","provider":"wallet_a"},
            {"intent":"wallet.sign","requester":"","provider":"wallet_a"},
            {"intent":"wallet.sign","requester":"chat_ui","provider":"wallet_a"}
        ]})");
        file.close();
        IntentChoices edited(path);
        QCOMPARE(edited.rules().size(), 1);
        QCOMPARE(edited.rules().first().intent, QStringLiteral("wallet.sign"));
    }
    // "Never allow this app to ask for this": refused with no chooser and no
    // provider, even where an "any app" rule would have routed it.
    void aBlockRefusesThatAppOnly()
    {
        IntentChoices choices;
        choices.remember("wallet.send", IntentChoices::kAnyApp, "wallet_a");
        QVERIFY(choices.block("wallet.send", "chat_ui"));
        QVERIFY(choices.blocks("wallet.send", "chat_ui"));
        QCOMPARE(choices.providerFor("wallet.send", "chat_ui", {"wallet_a"}), QString());
        // Another app, or another intent from the same app, is not blocked.
        QVERIFY(!choices.blocks("wallet.send", "notes_ui"));
        QCOMPARE(choices.providerFor("wallet.send", "notes_ui", {"wallet_a"}), QStringLiteral("wallet_a"));
        QVERIFY(!choices.blocks("wallet.sign", "chat_ui"));
    }

    void aBlockIsForOneAppNeverAny()
    {
        IntentChoices choices;
        QVERIFY(!choices.block("wallet.send", IntentChoices::kAnyApp));
        QVERIFY(!choices.blocks("wallet.send", IntentChoices::kAnyApp));
        QVERIFY(choices.rules().isEmpty());
    }

    // One rule per intent and app: a block replaces an "Always", and back.
    void aBlockAndAnAlwaysReplaceEachOther()
    {
        IntentChoices choices;
        choices.remember("wallet.send", "chat_ui", "wallet_a");
        QVERIFY(choices.block("wallet.send", "chat_ui"));
        QCOMPARE(choices.rules().size(), 1);
        QVERIFY(choices.rules().first().blocked);
        QVERIFY(choices.rules().first().provider.isEmpty());
        choices.remember("wallet.send", "chat_ui", "wallet_b");
        QCOMPARE(choices.rules().size(), 1);
        QVERIFY(!choices.blocks("wallet.send", "chat_ui"));
        QCOMPARE(choices.providerFor("wallet.send", "chat_ui", {"wallet_b"}), QStringLiteral("wallet_b"));
    }

    // Revoking a block, alone or with Revoke all, brings the chooser back.
    void revokingABlockAsksAgain()
    {
        IntentChoices choices;
        choices.block("wallet.send", "chat_ui");
        QVERIFY(choices.revoke("wallet.send", "chat_ui"));
        QVERIFY(!choices.blocks("wallet.send", "chat_ui"));
        choices.block("wallet.send", "chat_ui");
        choices.remember("wallet.sign", "chat_ui", "wallet_a");
        QCOMPARE(choices.revokeAll(), 2);
        QVERIFY(!choices.blocks("wallet.send", "chat_ui"));
    }

    void pruneKeepsBlocks()
    {
        IntentChoices choices;
        choices.block("wallet.send", "chat_ui");
        QCOMPARE(choices.prune([](const QString&, const QString&) { return false; }), 0);
        QVERIFY(choices.blocks("wallet.send", "chat_ui"));
    }

    void aBlockSurvivesARestartAndABadOneIsDropped()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("intent-choices.json");
        {
            IntentChoices choices(path);
            choices.block("wallet.send", "chat_ui");
            choices.record("chat_ui", "wallet.send", QString(), "blocked");
        }
        QVERIFY(IntentChoices(path).blocks("wallet.send", "chat_ui"));
        QCOMPARE(IntentChoices(path).history().first().outcome, QStringLiteral("blocked"));

        // Hand-edited: a block on every app, and one that names a provider.
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(R"({"rules":[
            {"intent":"wallet.send","requester":"*","provider":"","blocked":true},
            {"intent":"wallet.sign","requester":"chat_ui","provider":"wallet_a","blocked":true}
        ]})");
        file.close();
        IntentChoices edited(path);
        QVERIFY(edited.rules().isEmpty());
    }

    // The blocked toast's cue: once per app and intent in a session, never
    // again for repeats, and back with a new session (a new store).
    void firstRefusalOncePerAppAndIntent()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("intent-choices.json");
        {
            IntentChoices choices(path);
            QVERIFY(choices.firstRefusal("wallet.send", "chat_ui"));
            QVERIFY(!choices.firstRefusal("wallet.send", "chat_ui"));
            QVERIFY(!choices.firstRefusal("wallet.send", "chat_ui"));
            QVERIFY(choices.firstRefusal("wallet.sign", "chat_ui"));
            QVERIFY(choices.firstRefusal("wallet.send", "notes_ui"));
            choices.record("chat_ui", "wallet.send", QString(), "blocked");
        }
        IntentChoices nextSession(path);
        QVERIFY(nextSession.firstRefusal("wallet.send", "chat_ui"));
    }

    // Blocked requests in a row from one app for one intent are one entry
    // with a count and the latest time; anything between starts a new one.
    void blockedRunsCollapseIntoOneEntry()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("intent-choices.json");
        {
            IntentChoices choices(path);
            choices.record("chat_ui", "wallet.send", QString(), "blocked");
            const QDateTime first = choices.history().first().at;
            QTest::qWait(5);
            choices.record("chat_ui", "wallet.send", QString(), "blocked");
            choices.record("chat_ui", "wallet.send", QString(), "blocked");
            QCOMPARE(choices.history().size(), 1);
            QCOMPARE(choices.history().first().count, 3);
            QVERIFY(choices.history().first().at > first);

            // Another app, another intent or another outcome breaks the run.
            choices.record("notes_ui", "wallet.send", QString(), "blocked");
            choices.record("chat_ui", "wallet.send", QString(), "blocked");
            choices.record("chat_ui", "wallet.sign", QString(), "blocked");
            choices.record("chat_ui", "wallet.sign", QString(), "cancelled");
            choices.record("chat_ui", "wallet.sign", QString(), "cancelled");
            QCOMPARE(choices.history().size(), 6);
            QCOMPARE(choices.history().at(0).count, 1);
            QCOMPARE(choices.history().at(1).count, 1);
            QCOMPARE(choices.history().at(5).count, 3);
        }
        IntentChoices again(path);
        QCOMPARE(again.history().at(5).count, 3);
        QCOMPARE(again.history().at(0).count, 1);
    }
};

QTEST_GUILESS_MAIN(IntentChoicesTest)
#include "intent_choices_test.moc"
