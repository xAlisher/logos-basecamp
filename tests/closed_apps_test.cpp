// srcdeps: ClosedApps.cpp
//
// When what is left of closed apps goes: between two starts, step by step.

#include "ClosedApps.h"

#include <QEventLoop>
#include <QSignalSpy>
#include <QtTest/QtTest>

class ClosedAppsTest : public QObject {
    Q_OBJECT

    bool m_starting = false;
    QStringList m_done;

    std::function<void()> step(const QString& what)
    {
        return [this, what] { m_done << what; };
    }

private slots:
    void init()
    {
        m_starting = false;
        m_done.clear();
    }

    void aClosedAppGoesInATurnOfItsOwn()
    {
        ClosedApps closed([this] { return m_starting; });
        QSignalSpy gone(&closed, &ClosedApps::gone);
        closed.add("wallet", step("view"));
        closed.add("wallet", step("backend"));
        QCOMPARE(m_done, QStringList());
        QVERIFY(closed.contains("wallet"));
        QTRY_COMPARE(gone.count(), 1);
        QCOMPARE(m_done, (QStringList{"view", "backend"}));
        QVERIFY(!closed.contains("wallet"));
        QVERIFY(closed.isEmpty());
    }

    void itWaitsWhileAnAppStarts()
    {
        ClosedApps closed([this] { return m_starting; });
        m_starting = true;
        closed.add("wallet", step("view"));
        QTest::qWait(50);
        QCOMPARE(m_done, QStringList());
        m_starting = false;
        closed.next();
        QTRY_COMPARE(m_done, QStringList{"view"});
    }

    // One starts between two steps: the rest waits for it.
    void aStartBetweenTwoStepsIsNotDisturbed()
    {
        ClosedApps closed([this] { return m_starting; });
        closed.add("wallet", [this] { m_done << "view"; m_starting = true; });
        closed.add("wallet", step("backend"));
        QTRY_COMPARE(m_done, QStringList{"view"});
        QTest::qWait(50);
        QCOMPARE(m_done, QStringList{"view"});
        QVERIFY(closed.contains("wallet"));
        m_starting = false;
        closed.next();
        QTRY_VERIFY(closed.isEmpty());
        QCOMPARE(m_done, (QStringList{"view", "backend"}));
    }

    void anAppThatNeverStartsHoldsItNoLongerThanTheLimit()
    {
        ClosedApps closed([this] { return m_starting; });
        closed.setLimitMs(60);
        m_starting = true;
        closed.add("wallet", step("view"));
        closed.add("wallet", step("backend"));
        QTest::qWait(20);
        QCOMPARE(m_done, QStringList());
        QTRY_VERIFY(closed.isEmpty());
        QCOMPARE(m_done, (QStringList{"view", "backend"}));
    }

    void theLimitIsCountedFromWhenAnAppHadToWait()
    {
        ClosedApps closed([this] { return m_starting; });
        closed.setLimitMs(200);
        m_starting = true;
        closed.add("wallet", step("wallet"));
        QTest::qWait(20);
        m_starting = false;
        closed.next();
        QTRY_VERIFY(closed.isEmpty());
        m_starting = true;
        QTest::qWait(100);
        closed.add("chat", step("chat"));
        QTest::qWait(140);
        QCOMPARE(m_done, QStringList{"wallet"});
        QTRY_VERIFY(closed.isEmpty());
    }

    void quittingTakesAllDownAtOnce()
    {
        ClosedApps closed([this] { return m_starting; });
        m_starting = true;
        closed.add("wallet", step("wallet"));
        closed.add("chat", step("chat"));
        closed.takeDownNow();
        QCOMPARE(m_done, (QStringList{"wallet", "chat"}));
        QVERIFY(closed.isEmpty());
        QTest::qWait(20);
        QCOMPARE(m_done.size(), 2);
    }

    // The core's unload runs an event loop: nothing else goes within it. If
    // Basecamp quits there, the rest goes right after it, with no event loop.
    void aStepWithAnEventLoopIsNotEntered()
    {
        ClosedApps closed([this] { return m_starting; });
        closed.add("wallet", [&] {
            m_done << "begins";
            QEventLoop loop;
            QTimer::singleShot(30, &loop, &QEventLoop::quit);
            closed.next();
            m_starting = true;
            closed.takeDownNow();
            loop.exec();
            m_done << "ends";
        });
        closed.add("chat", step("chat"));
        closed.next();
        QCOMPARE(m_done, (QStringList{"begins", "ends", "chat"}));

        // That was for those two: a later one waits again.
        closed.add("news", step("news"));
        QTest::qWait(20);
        QVERIFY(closed.contains("news"));
    }
};

QTEST_MAIN(ClosedAppsTest)
#include "closed_apps_test.moc"
