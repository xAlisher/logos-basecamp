// srcdeps: NotificationCenter.cpp
//
// What apps post (app/NotificationCenter, docs/experiments/NOTIFICATIONS.md):
// plain text within limits, the sender from the host only, a rate cap, tag
// replaces, and a muted app answered like any other.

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
                                    { QStringLiteral("id"), QStringLiteral("n999") } },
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
        QCOMPARE(posted.count(), 1);
        QCOMPARE(c.unreadCount(), 1);
        QCOMPARE(c.unreadApps(), QStringList{ QStringLiteral("radio_ui") });
    }

    void badShapesAreRefused_data()
    {
        QTest::addColumn<QVariantMap>("params");
        QTest::newRow("no title") << QVariantMap{};
        QTest::newRow("blank title") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("   ") } };
        QTest::newRow("title not a string") << QVariantMap{ { QStringLiteral("title"), 42 } };
        QTest::newRow("title too long") << QVariantMap{ { QStringLiteral("title"), QString(81, QLatin1Char('x')) } };
        QTest::newRow("body too long") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                       { QStringLiteral("body"), QString(301, QLatin1Char('x')) } };
        QTest::newRow("body not a string") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                           { QStringLiteral("body"), QVariantList{} } };
        QTest::newRow("unknown level") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                       { QStringLiteral("level"), QStringLiteral("urgent") } };
        QTest::newRow("tag too long") << QVariantMap{ { QStringLiteral("title"), QStringLiteral("t") },
                                                      { QStringLiteral("tag"), QString(65, QLatin1Char('x')) } };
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

    void fivePerMinutePerApp()
    {
        NotificationCenter c;
        qint64 t = 0;
        c.setClock([&t] { return t; });
        const QVariantMap p{ { QStringLiteral("title"), QStringLiteral("t") } };
        for (int i = 0; i < NotificationCenter::kRatePerMinute; ++i)
            QVERIFY(!c.post(QStringLiteral("a"), p).isEmpty());
        QString error;
        QVERIFY(c.post(QStringLiteral("a"), p, &error).isEmpty());
        QCOMPARE(error, QStringLiteral("failed"));
        // Another app has its own budget.
        QVERIFY(!c.post(QStringLiteral("b"), p).isEmpty());
        // A minute later, the first may post again.
        t = NotificationCenter::kRateWindowMs;
        QVERIFY(!c.post(QStringLiteral("a"), p).isEmpty());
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
        const QString a = c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("t") } });
        const QString b = c.post(QStringLiteral("b"), { { QStringLiteral("title"), QStringLiteral("t") } });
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

    void markReadMovesOneOutOfNeedsYou()
    {
        NotificationCenter c;
        const QString a = c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("one") } });
        c.post(QStringLiteral("a"), { { QStringLiteral("title"), QStringLiteral("two") } });
        QSignalSpy changed(&c, &NotificationCenter::itemsChanged);
        c.markRead(a);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(c.unreadCount(), 1);
        QCOMPARE(c.items().size(), 2);   // read, not removed
        c.markRead(a);                    // already read: no change
        c.markRead(QStringLiteral("nope"));
        QCOMPARE(changed.count(), 1);
        c.markAllRead();
        QCOMPARE(c.unreadCount(), 0);
        QCOMPARE(changed.count(), 2);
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
