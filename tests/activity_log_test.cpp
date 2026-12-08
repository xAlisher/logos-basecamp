// srcdeps: ActivityLog.cpp
//
// The home page's Activity (src/ActivityLog): only what the host reported,
// newest first, capped, kept on this device.

#include "ActivityLog.h"

#include <QCoreApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QTest>
#include <QVariantMap>

class FakeBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList launcherApps MEMBER apps NOTIFY launcherAppsChanged)
    Q_PROPERTY(QStringList stoppedApps MEMBER stopped NOTIFY stoppedAppsChanged)
    Q_PROPERTY(bool online MEMBER online NOTIFY onlineChanged)
public:
    QVariantList apps;
    QStringList stopped;
    bool online = true;
signals:
    void launcherAppsChanged();
    void stoppedAppsChanged();
    void onlineChanged();
    void loadFailureNoticeRequested(const QString& name, const QString& message);
    void installFailureNoticeRequested(const QString& name, const QString& message);
};

static QVariantMap row(const QString& name, const QString& dn)
{
    return { { QStringLiteral("name"), name }, { QStringLiteral("displayName"), dn } };
}

class TestActivityLog : public QObject
{
    Q_OBJECT
    // QSettings fails silently where it can't write (the build sandbox's
    // HOME), so point it at a folder this test owns.
    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("ActivityLogTest"));
        QCoreApplication::setApplicationName(QStringLiteral("ActivityLogTest"));
    }
    void init() { QSettings().clear(); }

    void diffsAreByName()
    {
        const QStringList a{ "x", "y" }, b{ "y", "z" };
        QCOMPARE(ActivityLog::added(a, b), QStringList{ "z" });
        QCOMPARE(ActivityLog::removed(a, b), QStringList{ "x" });
    }

    void aStoppedAppIsReportedOnceWithItsName()
    {
        FakeBackend b;
        b.apps = { row("receiver_ui", "Receiver") };
        ActivityLog log(&b);
        b.stopped = { "receiver_ui" };
        emit b.stoppedAppsChanged();
        emit b.stoppedAppsChanged();   // no change: nothing new
        QCOMPARE(log.entries().size(), 1);
        const QVariantMap e = log.entries().first().toMap();
        QCOMPARE(e.value("kind").toString(), QStringLiteral("stopped"));
        QCOMPARE(e.value("title").toString(), QStringLiteral("Receiver stopped"));
    }

    void failuresAndConnectivityAreLoggedNewestFirst()
    {
        FakeBackend b;
        ActivityLog log(&b);
        emit b.loadFailureNoticeRequested("a_ui", "missing dependency");
        b.online = false;
        emit b.onlineChanged();
        QCOMPARE(log.entries().size(), 2);
        QCOMPARE(log.entries().at(0).toMap().value("kind").toString(), QStringLiteral("offline"));
        QCOMPARE(log.entries().at(1).toMap().value("detail").toString(), QStringLiteral("missing dependency"));
    }

    void keptAcrossRestartsAndCapped()
    {
        {
            FakeBackend b;
            ActivityLog log(&b);
            for (int i = 0; i < ActivityLog::kMax + 5; ++i)
                emit b.installFailureNoticeRequested(QStringLiteral("app%1").arg(i), "x");
            QCOMPARE(log.entries().size(), ActivityLog::kMax);
        }
        FakeBackend b;
        ActivityLog again(&b);
        QCOMPARE(again.entries().size(), ActivityLog::kMax);
        again.clear();
        QCOMPARE(again.entries().size(), 0);
        FakeBackend b2;
        QCOMPARE(ActivityLog(&b2).entries().size(), 0);
    }

    void unseenCountsWhatCameSinceActivityWasShown()
    {
        FakeBackend b;
        {
            ActivityLog log(&b);
            QSignalSpy changed(&log, &ActivityLog::unseenChanged);
            QCOMPARE(log.unseen(), 0);
            emit b.loadFailureNoticeRequested("a_ui", "x");
            emit b.loadFailureNoticeRequested("b_ui", "y");
            QCOMPARE(log.unseen(), 2);
            QVERIFY(changed.count() >= 2);
            log.markSeen();
            QCOMPARE(log.unseen(), 0);
            QTest::qWait(2);   // a later millisecond than the seen entries
            emit b.loadFailureNoticeRequested("c_ui", "z");
            QCOMPARE(log.unseen(), 1);
        }
        // Seen is kept on this device too.
        ActivityLog again(&b);
        QCOMPARE(again.unseen(), 1);
        again.clear();
        QCOMPARE(again.unseen(), 0);
    }

    void theAppListFillingInIsNotAnInstall()
    {
        FakeBackend b;
        ActivityLog log(&b);
        b.apps = { row("a_ui", "A"), row("b_ui", "B") };
        emit b.launcherAppsChanged();   // before it settles
        QCOMPARE(log.entries().size(), 0);
    }
};

QTEST_GUILESS_MAIN(TestActivityLog)
#include "activity_log_test.moc"
