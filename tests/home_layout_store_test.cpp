// srcdeps: HomeLayoutStore.cpp
//
// Home's widget grid as it was left: kept across starts, bounded in size.

#include "HomeLayoutStore.h"

#include <QCoreApplication>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestHomeLayoutStore : public QObject
{
    Q_OBJECT

    // QSettings fails silently where it can't write (the build sandbox's
    // HOME): keep it in a directory of the test's own.
    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("HomeLayoutStoreTest"));
        QCoreApplication::setApplicationName(QStringLiteral("HomeLayoutStoreTest"));
    }
    void init() { QSettings().clear(); }

    void keptAcrossStarts()
    {
        {
            HomeLayoutStore store;
            QCOMPARE(store.layout(), QString());
            QSignalSpy changed(&store, &HomeLayoutStore::layoutChanged);
            store.setLayout(QStringLiteral("{\"version\":1}"));
            store.setLayout(QStringLiteral("{\"version\":1}"));
            QCOMPARE(changed.count(), 1);
        }
        HomeLayoutStore again;
        QCOMPARE(again.layout(), QStringLiteral("{\"version\":1}"));
    }

    void tooLargeIsRefused()
    {
        HomeLayoutStore store;
        store.setLayout(QStringLiteral("small"));
        store.setLayout(QString(HomeLayoutStore::kMaxBytes + 1, QLatin1Char('x')));
        QCOMPARE(store.layout(), QStringLiteral("small"));
        // A saved one that is too large (written by something else) is dropped.
        QSettings().setValue(QStringLiteral("Home/layout"), QString(HomeLayoutStore::kMaxBytes + 1, QLatin1Char('x')));
        HomeLayoutStore again;
        QCOMPARE(again.layout(), QString());
    }
};

QTEST_MAIN(TestHomeLayoutStore)
#include "home_layout_store_test.moc"
