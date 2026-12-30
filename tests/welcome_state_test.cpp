// srcdeps: WelcomeState.cpp
//
// Whether the home screen's welcome was closed, kept in the user dir
// (app/WelcomeState.{h,cpp}). Each check reads through a fresh call, as a
// restart would.

#include "../app/WelcomeState.h"

#include <QtTest/QtTest>
#include <QTemporaryDir>

class WelcomeStateTest : public QObject {
    Q_OBJECT

private slots:
    void closedStaysClosedInThatUserDirOnly()
    {
        QTemporaryDir dir, other;
        QVERIFY(!WelcomeState::closed(dir.path()));
        // Asking does not close it.
        QVERIFY(!WelcomeState::closed(dir.path()));

        // Basecamp's first write there makes the user dir.
        const QString userDir = dir.filePath(QStringLiteral("new/user"));
        QVERIFY(WelcomeState::close(userDir));
        QVERIFY(WelcomeState::closed(userDir));
        QVERIFY(!WelcomeState::closed(other.path()));
    }

    // Told, so Basecamp can say so in its log.
    void saysWhenItCouldNotBeKept()
    {
        QTemporaryDir dir;
        const QString userDir = dir.filePath(QStringLiteral("a-file"));
        QFile file(userDir);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(!WelcomeState::close(userDir));
        QVERIFY(!WelcomeState::closed(userDir));
    }
};

QTEST_GUILESS_MAIN(WelcomeStateTest)
#include "welcome_state_test.moc"
