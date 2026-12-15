// srcdeps: NotificationCenter.cpp
//
// What apps post (app/NotificationCenter, docs/experiments/NOTIFICATIONS.md):
// plain text within limits, the sender from the host only, activity or
// important (with an action), seen vs done, rate caps, tag replaces (and
// resolves), and a muted or quiet app answered like any other.

#include "NotificationCenter.h"

#include <QCoreApplication>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestNotificationCenter : public QObject
{
    Q_OBJECT

    // QSettings fails silently where it can't write (the build sandbox's
    // HOME): keep it in a directory of the test's own.
    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("basecamp-notification-test"));
        QCoreApplication::setApplicationName(QStringLiteral("notification-center"));
    }
    void init() { QSettings().clear(); }

    void postStoresPlainFieldsSetByTheHost()
    {
        NotificationCenter c;
        c.setIconResolver([](const QString& app) { return QStringLiteral("file:///icons/%1.png").arg(app); });
        c.setClock([] { return qint64(1000); });
        QSignalSpy posted(&c, &NotificationCenter::posted);
        QString error;
        // Fields that would let a sender pass as someone else are ignored.
        const QString id = c.post(QStringLiteral("radio_ui"),
                                  { { QStringLiteral("title"), QStringLiteral("  New station ") },
                                    { QStringLiteral("body"), QStringLiteral("<b>Parallel</b>") },
                                    { QStringLiteral("app"), QStringLiteral("wallet_ui") },
                                    { QStringLiteral("icon"), QStringLiteral("file:///evil.png") },
                                    { QStringLiteral("id"), QStringLiteral("n999") },
                                    { QStringLiteral("important"), true } },
                                  &error);
        QVERIFY(!id.isEmpty());
        QVERIFY(error.isEmpty());
        QCOMPARE(c.items().size(), 1);
        const QVariantMap n = c.items().first().toMap();
        QCOMPARE(n.value(QStringLiteral("id")).toString(), id);
        QCOMPARE(n.value(QStringLiteral("app")).toString(), QStringLiteral("radio_ui"));
        QCOMPARE(n.value(QStringLiteral("icon")).toString(), QStringLiteral("file:///icons/radio_ui.png"));
        QCOMPARE(n.value(QStringLiteral("title")).toString(), QStringLiteral("New station"));
        QCOMPARE(n.value(QStringLiteral("body")).toString(), QStringLiteral("<b>Parallel</b>"));
        QCOMPARE(n.value(QStringLiteral("level")).toString(), QStringLiteral("info"));
        QCOMPARE(n.value(QStringLiteral("time")).toLongLong(), qint64(1000));
        QCOMPARE(n.value(QStringLiteral("read")).toBool(), false);
        QCOMPARE(n.value(QStringLiteral("important")).toBool(), true);
        QCOMPARE(n.value(QStringLiteral("action")).toString(), QString());
        QCOMPARE(n.value(QStringLiteral("open")).toBool(), false);
        QCOMPARE(n.value(QStringLiteral("pinned")).toBool(), true);
        QCOMPARE(posted.count(), 1);
        QCOMPARE(c.unreadCount(), 1);
        QCOMPARE(c.unreadApps(), QStringList{ QStringLiteral("radio_ui") });
    }

    // The limits are what the panel shows in full at its width: a title in
    // two lines, a body in three.
    void theLongestTextFits()
    {
        NotificationCenter c;
        QVERIFY(!c.post(QStringLiteral("radio_ui"),
            { { QStringLiteral("title"), QString(60, QLatin1Char('x')) },
              { QStringLiteral("body"), QString(120, QLatin1Char('x')) } }).isEmpty());
    }

    void badShapesAreRefused_data()
    {
        QTest::addColumn<QVariantMap>("params");
        QTest::newRow("no title") << QVariantMap{};
        QTest::newRow("blank title") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("   ") } };
        QTest::newRow("title not a string") << QVariantMap{ { QStringLiteral("title"), 42 } };
        QTest::newRow("title too long") << QVariantMap{ { QStringLiteral("title"), QString(61, QLatin1Char('x')) } };
        QTest::newRow("body too long") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                       { QStringLiteral("body"), QString(121, QLatin1Char('x')) } };
        QTest::newRow("body not a string") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                           { QStringLiteral("body"), QVariantList{} } };
        QTest::newRow("unknown level") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                       { QStringLiteral("level"), QStringLiteral("urgent") } };
        QTest::newRow("tag too long") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                      { QStringLiteral("tag"), QString(65, QLatin1Char('x')) } };
        QTest::newRow("important not a bool") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                              { QStringLiteral("important"), QStringLiteral("yes") } };
        QTest::newRow("action not a string") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                             { QStringLiteral("important"), true },
                                                             { QStringLiteral("action"), 1 } };
        QTest::newRow("action too long") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                         { QStringLiteral("important"), true },
                                                         { QStringLiteral("action"), QString(25, QLatin1Char('x')) } };
        QTest::newRow("action without important") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                                  { QStringLiteral("action"), QStringLiteral("Claim") } };
    }
    void badShapesAreRefused()
    {
        QFETCH(QVariantMap, params);
        NotificationCenter c;
        QString error;
        QVERIFY(c.post(QStringLiteral("radio_ui"), params, &error).isEmpty());
        QCOMPARE(error, QStringLiteral("bad_request"));
        QVERIFY(c.items().isEmpty());
    }

    void noSenderIsRefused()
    {
        NotificationCenter c;
        QString error;
        QVERIFY(c.post(QString(), { { QStringLiteral("title"), QStringLiteral("t") } }, &error).isEmpty());
        QCOMPARE(error, QStringLiteral("bad_request"));
    }

    // Past five important a minute an app's important ones arrive as
    // activity; past thirty posts it is refused.
    void ratesDemoteThenRefuse()
    {
        NotificationCenter c;
        qint64 t = 0;
        c.setClock([&t] { return t; });
        const QVariantMap p{ { QStringLiteral("title"), QStringLiteral("t") }, { QStringLiteral("important"), true },
                             { QStringLiteral("action"), QStringLiteral("Claim") } };
        QSignalSpy posted(&c, &NotificationCenter::posted);
        for (int i = 0; i < NotificationCenter::kImportantPerMinute; ++i)
            QVERIFY(!c.post(QStringLiteral("a"), p).isEmpty());
        QCOMPARE(posted.count(), NotificationCenter::kImportantPerMinute);
        QVERIFY(!c.post(QStringLiteral("a"), p).isEmpty());
        QCOMPARE(posted.count(), NotificationCenter::kImportantPerMinute);   // kept, quietly
        const QVariantMap demoted = c.items().first().toMap();
        QCOMPARE(demoted.value(QStringLiteral("important")).toBool(), false);
        QCOMPARE(demoted.value(QStringLiteral("action")).toString(), QString());
        QCOMPARE(demoted.value(QStringLiteral("pinned")).toBool(), false);
        for (int i = NotificationCenter::kImportantPerMinute + 1; i < NotificationCenter::kPostsPerMinute; ++i)
            QVERIFY(!c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("t") } }).isEmpty());
        QString error;
        QVERIFY(c.post(QStringLiteral("a"), p, &error).isEmpty());
        QCOMPARE(error, QStringLiteral("failed"));
        // Another app has its own budget.
        QVERIFY(!c.post(QStringLiteral("b"), p).isEmpty());
        QCOMPARE(posted.count(), NotificationCenter::kImportantPerMinute + 1);
        // A minute later, the first may post again.
        t = NotificationCenter::kRateWindowMs;
        QVERIFY(!c.post(QStringLiteral("a"), p).isEmpty());
        QCOMPARE(posted.count(), NotificationCenter::kImportantPerMinute + 2);
    }

    // Activity: a line in the record, nothing to see or do.
    void activityIsQuiet()
    {
        NotificationCenter c;
        QSignalSpy posted(&c, &NotificationCenter::posted);
        c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("Epoch 3 started") } });
        QCOMPARE(c.items().size(), 1);
        const QVariantMap n = c.items().first().toMap();
        QCOMPARE(n.value(QStringLiteral("important")).toBool(), false);
        QCOMPARE(n.value(QStringLiteral("read")).toBool(), true);
        QCOMPARE(n.value(QStringLiteral("pinned")).toBool(), false);
        QVERIFY(!NotificationCenter::isPinned(n));
        QCOMPARE(posted.count(), 0);
        QCOMPARE(c.unreadCount(), 0);
        QVERIFY(c.unreadApps().isEmpty());
    }

    // Seen clears the dot; an action stays pinned until done or resolved.
    void seenIsNotDone()
    {
        NotificationCenter c;
        const QString claim = c.post(QStringLiteral("node"), { { QStringLiteral("title"), QStringLiteral("Reward to claim") },
                                                               { QStringLiteral("important"), true },
                                                               { QStringLiteral("action"), QStringLiteral("Claim") },
                                                               { QStringLiteral("tag"), QStringLiteral("vouchers") } });
        const QString ok = c.post(QStringLiteral("node"), { { QStringLiteral("title"), QStringLiteral("Back online") },
                                                            { QStringLiteral("important"), true } });
        QCOMPARE(c.unreadCount(), 2);
        c.markAppRead(QStringLiteral("node"));   // its tab opened
        QCOMPARE(c.unreadCount(), 0);
        QVERIFY(c.unreadApps().isEmpty());
        auto item = [&c](const QString& id) {
            for (const QVariant& v : c.items())
                if (v.toMap().value(QStringLiteral("id")).toString() == id) return v.toMap();
            return QVariantMap();
        };
        QVERIFY(item(claim).value(QStringLiteral("pinned")).toBool());   // still to do
        QVERIFY(!item(ok).value(QStringLiteral("pinned")).toBool());     // seen: done
        c.activate(claim);   // opening the app is not doing it
        QVERIFY(item(claim).value(QStringLiteral("pinned")).toBool());
        // The app resolves it under the same tag: the outcome, in the feed.
        c.post(QStringLiteral("node"), { { QStringLiteral("title"), QStringLiteral("Claimed 2 vouchers") },
                                         { QStringLiteral("tag"), QStringLiteral("vouchers") } });
        QVERIFY(item(claim).isEmpty());
        QCOMPARE(c.items().first().toMap().value(QStringLiteral("pinned")).toBool(), false);
        // ✕ is done too.
        const QString retry = c.post(QStringLiteral("wallet"), { { QStringLiteral("title"), QStringLiteral("Transfer failed") },
                                                                 { QStringLiteral("important"), true },
                                                                 { QStringLiteral("action"), QStringLiteral("Retry") } });
        c.markRead(retry);
        QVERIFY(item(retry).value(QStringLiteral("pinned")).toBool());
        QSignalSpy changed(&c, &NotificationCenter::itemsChanged);
        c.done(retry);
        QVERIFY(!item(retry).value(QStringLiteral("pinned")).toBool());
        c.done(retry);   // not pinned: nothing to do
        QCOMPARE(changed.count(), 1);
    }

    // Activity only: the person's word beats the app's "important".
    void quietAppsArriveAsActivityAndAreRemembered()
    {
        {
            NotificationCenter c;
            c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("t") }, { QStringLiteral("important"), true },
                                          { QStringLiteral("action"), QStringLiteral("Claim") } });
            c.setQuiet(QStringLiteral("a"), true);
            QVERIFY(!c.items().first().toMap().value(QStringLiteral("pinned")).toBool());   // what was pinned is done
            QSignalSpy posted(&c, &NotificationCenter::posted);
            QString error;
            QVERIFY(!c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("t") },
                                                   { QStringLiteral("important"), true } }, &error).isEmpty());
            QVERIFY(error.isEmpty());
            QCOMPARE(posted.count(), 0);
            QCOMPARE(c.items().first().toMap().value(QStringLiteral("important")).toBool(), false);
            QCOMPARE(c.unreadCount(), 0);
        }
        NotificationCenter again;
        QCOMPARE(again.quietApps(), QStringList{ QStringLiteral("a") });
        again.setQuiet(QStringLiteral("a"), false);
        NotificationCenter third;
        QVERIFY(third.quietApps().isEmpty());
    }

    void sameTagReplaces()
    {
        NotificationCenter c;
        c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("1 new station") },
                                      { QStringLiteral("tag"), QStringLiteral("stations") } });
        c.post(QStringLiteral("b"), { { QStringLiteral("title"), QStringLiteral("other") },
                                      { QStringLiteral("tag"), QStringLiteral("stations") } });
        c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("2 new stations") },
                                      { QStringLiteral("tag"), QStringLiteral("stations") } });
        QCOMPARE(c.items().size(), 2);
        QCOMPARE(c.items().first().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("2 new stations"));
    }

    void keepsTheNewestFifty()
    {
        NotificationCenter c;
        qint64 t = 0;
        c.setClock([&t] { return t; });
        for (int i = 0; i < NotificationCenter::kMaxItems + 5; ++i) {
            t += NotificationCenter::kRateWindowMs;   // past the rate cap
            c.post(QStringLiteral("a"), { { QStringLiteral("title"), QString::number(i) } });
        }
        QCOMPARE(c.items().size(), NotificationCenter::kMaxItems);
        QCOMPARE(c.items().first().toMap().value(QStringLiteral("title")).toString(),
                 QString::number(NotificationCenter::kMaxItems + 4));
    }

    // A sender must not learn the person's choice: muted is answered with an id.
    void mutedIsAnsweredButNotShownAndRemembered()
    {
        {
            NotificationCenter c;
            c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("before") } });
            QSignalSpy posted(&c, &NotificationCenter::posted);
            c.setMuted(QStringLiteral("a"), true);
            QVERIFY(c.items().isEmpty());   // what it posted goes too
            QString error;
            QVERIFY(!c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("t") } }, &error).isEmpty());
            QVERIFY(error.isEmpty());
            QVERIFY(c.items().isEmpty());
            QCOMPARE(posted.count(), 0);
        }
        NotificationCenter again;
        QCOMPARE(again.mutedApps(), QStringList{ QStringLiteral("a") });
        again.setMuted(QStringLiteral("a"), false);
        NotificationCenter third;
        QVERIFY(third.mutedApps().isEmpty());
    }

    void lookingReadsAndOpeningReads()
    {
        NotificationCenter c;
        const QVariantMap p{ { QStringLiteral("title"), QStringLiteral("t") }, { QStringLiteral("important"), true } };
        const QString a = c.post(QStringLiteral("a"), p);
        const QString b = c.post(QStringLiteral("b"), p);
        c.markAppRead(QStringLiteral("a"));
        QCOMPARE(c.unreadApps(), QStringList{ QStringLiteral("b") });
        QCOMPARE(c.unreadCount(), 1);
        // Clicking one opens its app and reads it: it stays, as what happened.
        QSignalSpy activated(&c, &NotificationCenter::activated);
        c.activate(b);
        QCOMPARE(activated.count(), 1);
        QCOMPARE(activated.first().first().toString(), QStringLiteral("b"));
        QCOMPARE(c.items().size(), 2);
        QCOMPARE(c.unreadCount(), 0);
        c.activate(QStringLiteral("nope"));
        QCOMPARE(activated.count(), 1);
        // Dismiss removes it for good.
        c.dismiss(a);
        QCOMPARE(c.items().size(), 1);
    }

    void markReadSeesOneDoneAllUnpinsAll()
    {
        NotificationCenter c;
        const QString a = c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("one") },
                                                        { QStringLiteral("important"), true } });
        c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("two") }, { QStringLiteral("important"), true },
                                      { QStringLiteral("action"), QStringLiteral("Claim") } });
        QSignalSpy changed(&c, &NotificationCenter::itemsChanged);
        c.markRead(a);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(c.unreadCount(), 1);
        QCOMPARE(c.items().size(), 2);   // read, not removed
        c.markRead(a);                    // already read: no change
        c.markRead(QStringLiteral("nope"));
        QCOMPARE(changed.count(), 1);
        c.doneAll();
        QCOMPARE(c.unreadCount(), 0);
        QCOMPARE(changed.count(), 2);
        for (const QVariant& v : c.items())
            QVERIFY(!v.toMap().value(QStringLiteral("pinned")).toBool());
    }

    // A core module's button that asks for an intent (docs/experiments/
    // NOTIFICATIONS.md): kept with its intent and params, only when the
    // host's rule allows it; clicking it asks, and does not open the sender.
    void aButtonMayAskForAnIntentTheRuleAllows()
    {
        NotificationCenter c;
        c.setNameResolver([](const QString& app) {
            return app == QLatin1String("rln_notify_stub") ? QStringLiteral("Messaging membership") : QString();
        });
        QStringList asked;
        c.setActionIntentRule([&asked](const QString& app, const QString& intent) {
            asked << app + QLatin1Char(' ') + intent;
            return intent == QLatin1String("rln.membership.get") ? QString() : QStringLiteral("bad_request");
        });
        const QVariantMap action{ { QStringLiteral("label"), QStringLiteral("Get a membership") },
                                  { QStringLiteral("intent"), QStringLiteral("rln.membership.get") },
                                  { QStringLiteral("params"), QVariantMap{ { QStringLiteral("network"), QStringLiteral("logos.test") } } } };
        QString error;
        const QString id = c.post(QStringLiteral("rln_notify_stub"),
                                  { { QStringLiteral("title"), QStringLiteral("Messages can't be sent yet") },
                                    { QStringLiteral("important"), true },
                                    { QStringLiteral("level"), QStringLiteral("warning") },
                                    { QStringLiteral("tag"), QStringLiteral("rln-membership") },
                                    { QStringLiteral("action"), action },
                                    { QStringLiteral("senderName"), QStringLiteral("Basecamp") } },
                                  &error);
        QVERIFY2(!id.isEmpty(), qPrintable(error));
        QCOMPARE(asked, QStringList{ QStringLiteral("rln_notify_stub rln.membership.get") });
        const QVariantMap n = c.items().first().toMap();
        QCOMPARE(n.value(QStringLiteral("action")).toString(), QStringLiteral("Get a membership"));
        QCOMPARE(n.value(QStringLiteral("actionIntent")).toString(), QStringLiteral("rln.membership.get"));
        QCOMPARE(n.value(QStringLiteral("actionParams")).toMap().value(QStringLiteral("network")).toString(),
                 QStringLiteral("logos.test"));
        // The name is the host's, never the request's.
        QCOMPARE(n.value(QStringLiteral("senderName")).toString(), QStringLiteral("Messaging membership"));

        QSignalSpy opened(&c, &NotificationCenter::activated);
        QSignalSpy raised(&c, &NotificationCenter::actionIntentRequested);
        c.activateAction(id);
        QCOMPARE(opened.count(), 0);
        QCOMPARE(raised.count(), 1);
        QCOMPARE(raised.first().at(0).toString(), id);
        QCOMPARE(raised.first().at(1).toString(), QStringLiteral("rln_notify_stub"));
        QCOMPARE(raised.first().at(2).toString(), QStringLiteral("rln.membership.get"));
        // Asking is not done: it stays pinned until its sender clears it.
        QVERIFY(c.items().first().toMap().value(QStringLiteral("pinned")).toBool());

        // A label alone still opens the sender.
        const QString plain = c.post(QStringLiteral("radio_ui"),
                                     { { QStringLiteral("title"), QStringLiteral("New station") },
                                       { QStringLiteral("important"), true },
                                       { QStringLiteral("action"), QStringLiteral("Listen") } });
        c.activateAction(plain);
        QCOMPARE(opened.count(), 1);
        QCOMPARE(raised.count(), 1);
    }

    void aButtonAskingForWhatTheRuleRefusesIsRefused_data()
    {
        QTest::addColumn<QVariant>("action");
        QTest::addColumn<int>("ruleCalls");
        auto a = [](const QString& intent) {
            return QVariant(QVariantMap{ { QStringLiteral("label"), QStringLiteral("Go") },
                                         { QStringLiteral("intent"), intent } });
        };
        QTest::newRow("refused by the rule (basecamp.*)") << a(QStringLiteral("basecamp.packages.confirm_install")) << 1;
        QTest::newRow("refused by the rule (nothing provides)") << a(QStringLiteral("nobody.answers")) << 1;
        QTest::newRow("no intent") << a(QString()) << 0;
        QTest::newRow("no label") << QVariant(QVariantMap{ { QStringLiteral("intent"), QStringLiteral("rln.membership.get") } }) << 0;
        QTest::newRow("params not a map") << QVariant(QVariantMap{ { QStringLiteral("label"), QStringLiteral("Go") },
                                                                   { QStringLiteral("intent"), QStringLiteral("rln.membership.get") },
                                                                   { QStringLiteral("params"), QStringLiteral("x") } }) << 0;
        QTest::newRow("a list") << QVariant(QVariantList{ QStringLiteral("Go") }) << 0;
    }

    void aButtonAskingForWhatTheRuleRefusesIsRefused()
    {
        QFETCH(QVariant, action);
        QFETCH(int, ruleCalls);
        NotificationCenter c;
        int calls = 0;
        c.setActionIntentRule([&calls](const QString&, const QString& intent) {
            ++calls;
            return intent == QLatin1String("rln.membership.get") ? QString() : QStringLiteral("bad_request");
        });
        QString error;
        const QString id = c.post(QStringLiteral("rln_notify_stub"),
                                  { { QStringLiteral("title"), QStringLiteral("T") },
                                    { QStringLiteral("important"), true },
                                    { QStringLiteral("action"), action } },
                                  &error);
        QVERIFY(id.isEmpty());
        QCOMPARE(error, QStringLiteral("bad_request"));
        QCOMPARE(calls, ruleCalls);
        QVERIFY(c.items().isEmpty());
    }

    // No rule set: no intent button at all (fail closed).
    void withoutARuleNoIntentButtonIsTaken()
    {
        NotificationCenter c;
        QString error;
        const QString id = c.post(QStringLiteral("rln_notify_stub"),
                                  { { QStringLiteral("title"), QStringLiteral("T") },
                                    { QStringLiteral("important"), true },
                                    { QStringLiteral("action"), QVariantMap{ { QStringLiteral("label"), QStringLiteral("Go") },
                                                                             { QStringLiteral("intent"), QStringLiteral("rln.membership.get") } } } },
                                  &error);
        QVERIFY(id.isEmpty());
        QCOMPARE(error, QStringLiteral("bad_request"));
    }

    // The sender's problem is gone: `clear` removes its notification under
    // the tag, and only its own.
    void clearRemovesTheSendersTaggedOneOnly()
    {
        NotificationCenter c;
        c.post(QStringLiteral("rln_notify_stub"), { { QStringLiteral("title"), QStringLiteral("Mine") },
                                                    { QStringLiteral("important"), true },
                                                    { QStringLiteral("tag"), QStringLiteral("rln-membership") } });
        c.post(QStringLiteral("other_module"), { { QStringLiteral("title"), QStringLiteral("Theirs") },
                                                 { QStringLiteral("important"), true },
                                                 { QStringLiteral("tag"), QStringLiteral("rln-membership") } });
        QCOMPARE(c.items().size(), 2);
        QString error;
        QVERIFY(!c.post(QStringLiteral("rln_notify_stub"), { { QStringLiteral("clear"), true },
                                                             { QStringLiteral("tag"), QStringLiteral("rln-membership") } },
                        &error).isEmpty());
        QCOMPARE(c.items().size(), 1);
        QCOMPARE(c.items().first().toMap().value(QStringLiteral("app")).toString(), QStringLiteral("other_module"));
        // Nothing left under the tag: answered alike.
        QVERIFY(!c.post(QStringLiteral("rln_notify_stub"), { { QStringLiteral("clear"), true },
                                                             { QStringLiteral("tag"), QStringLiteral("rln-membership") } }).isEmpty());
        // No tag: nothing to clear.
        QVERIFY(c.post(QStringLiteral("rln_notify_stub"), { { QStringLiteral("clear"), true } }, &error).isEmpty());
        QCOMPARE(error, QStringLiteral("bad_request"));
    }

    void desktopIsOnByDefaultAndRemembered()
    {
        {
            NotificationCenter c;
            QVERIFY(c.desktop());
            c.setDesktop(false);
        }
        NotificationCenter again;
        QVERIFY(!again.desktop());
    }
};

QTEST_MAIN(TestNotificationCenter)
#include "notification_center_test.moc"
