// srcdeps: DesktopArea.cpp ShellFrame.cpp
// libdeps: Logos::DesignSystem
//
// The Basecamp shell's desktop layout (src/DesktopArea): DesktopFrame takes
// TabArea's place, so it answers MainContainer as the tabs do, with a window
// per key instead of a tab.
//
//   nix build .#unit-tests -L
#include "DesktopArea.h"

#include <QtTest/QtTest>
#include <QApplication>
#include <QLabel>
#include <QSignalSpy>
#include <QVBoxLayout>

namespace {

void settle()
{
    for (int i = 0; i < 3; ++i) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QCoreApplication::sendPostedEvents();
    }
}

QWidget* page(const QString& name)
{
    auto* w = new QLabel(name);
    w->setObjectName(name);
    return w;
}

// A shown desktop (windows activate only on screen; it goes full screen on
// its first show, which the offscreen platform takes as 800x600 or so).
struct Fixture {
    QWidget top;
    QWidget* home = new QLabel(QStringLiteral("home"));
    DesktopFrame* frame = new DesktopFrame(home, nullptr, &top);
    Fixture()
    {
        auto* layout = new QVBoxLayout(&top);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(frame);
        top.resize(1280, 800);
        top.show();
        settle();
    }
};

} // namespace

class DesktopAreaTest : public QObject
{
    Q_OBJECT

private slots:
    void homeIsAWindowAndKeepsItsPage()
    {
        Fixture f;
        QSignalSpy shown(f.frame, &ShellFrame::newTabShown);
        const QString key = f.frame->addNewTab();
        QCOMPARE(key, DesktopFrame::homeKey());
        QCOMPARE(shown.count(), 1);
        QCOMPARE(f.frame->contentFor(key), f.home);
        QCOMPARE(f.frame->currentKey(), key);
        // Closing Home keeps its page for the next one, as a New tab does.
        QCOMPARE(f.frame->takeTab(key), nullptr);
        QVERIFY(!f.frame->hasKey(key));
        QCOMPARE(f.home->parentWidget(), f.frame);
        f.frame->openHome();
        QCOMPARE(f.frame->contentFor(key), f.home);
    }

    void appsOpenAsWindowsInOrder()
    {
        Fixture f;
        QSignalSpy current(f.frame, &ShellFrame::currentKeyChanged);
        QWidget* a = page(QStringLiteral("a"));
        f.frame->openContent(QStringLiteral("a"), QStringLiteral("App A"), QString(), a);
        f.frame->openContent(QStringLiteral("b"), QStringLiteral("App B"), QString(), page(QStringLiteral("b")));
        QCOMPARE(f.frame->keys(), QStringList({QStringLiteral("a"), QStringLiteral("b")}));
        QCOMPARE(f.frame->currentKey(), QStringLiteral("b"));
        QCOMPARE(current.last().at(0).toString(), QStringLiteral("b"));
        QCOMPARE(f.frame->keyFor(a), QStringLiteral("a"));
        QVERIFY(f.frame->area()->window(QStringLiteral("a")));
        // Opening it again raises the window; no second one.
        f.frame->openContent(QStringLiteral("a"), QStringLiteral("App A"), QString(), a);
        QCOMPARE(f.frame->keys().size(), 2);
        QCOMPARE(f.frame->currentKey(), QStringLiteral("a"));
    }

    void anAppPickedFromHomePutsHomeAway()
    {
        Fixture f;
        const QString home = f.frame->addNewTab();
        f.frame->openContent(QStringLiteral("a"), QStringLiteral("App A"), QString(), page(QStringLiteral("a")), home);
        QVERIFY(f.frame->hasKey(home));   // minimised, not closed
        QVERIFY(!f.frame->area()->window(home)->isVisible());
        QCOMPARE(f.frame->currentKey(), QStringLiteral("a"));
    }

    void takingAWindowGivesItsContentBack()
    {
        Fixture f;
        QWidget* a = page(QStringLiteral("a"));
        f.frame->openContent(QStringLiteral("a"), QStringLiteral("App A"), QString(), a);
        QCOMPARE(f.frame->takeTab(QStringLiteral("a")), a);
        settle();
        QVERIFY(!f.frame->hasKey(QStringLiteral("a")));
        QVERIFY(f.frame->keys().isEmpty());
        // The host owns app widgets: the window's teardown leaves it alive.
        QCOMPARE(a->objectName(), QStringLiteral("a"));
        delete a;
    }

    void theTitleBarsCloseAsksTheShell()
    {
        Fixture f;
        f.frame->openContent(QStringLiteral("a"), QStringLiteral("App A"), QString(), page(QStringLiteral("a")));
        QSignalSpy close(f.frame, &ShellFrame::closeRequested);
        f.frame->area()->window(QStringLiteral("a"))->close();
        QCOMPARE(close.count(), 1);
        QCOMPARE(close.at(0).at(0).toString(), QStringLiteral("a"));
        QVERIFY(f.frame->hasKey(QStringLiteral("a")));   // the shell decides
    }

    void nextAndGoToWalkTheShownWindows()
    {
        Fixture f;
        for (const char* k : {"a", "b", "c"})
            f.frame->openContent(QString::fromLatin1(k), QString::fromLatin1(k), QString(), page(QString::fromLatin1(k)));
        f.frame->goToTab(0);
        QCOMPARE(f.frame->currentKey(), QStringLiteral("a"));
        f.frame->nextTab(1);
        QCOMPARE(f.frame->currentKey(), QStringLiteral("b"));
        f.frame->nextTab(-1);
        f.frame->nextTab(-1);
        QCOMPARE(f.frame->currentKey(), QStringLiteral("c"));
        f.frame->goToTab(-1);
        QCOMPARE(f.frame->currentKey(), QStringLiteral("c"));
    }

    void tilingLaysTheWindowsOutAsColumns()
    {
        Fixture f;
        for (const char* k : {"a", "b"})
            f.frame->openContent(QString::fromLatin1(k), QString::fromLatin1(k), QString(), page(QString::fromLatin1(k)));
        QSignalSpy tiling(f.frame->area(), &DesktopArea::tilingChanged);
        f.frame->area()->setTiling(true);
        QCOMPARE(tiling.count(), 1);
        const QRect a = f.frame->area()->window(QStringLiteral("a"))->geometry();
        const QRect b = f.frame->area()->window(QStringLiteral("b"))->geometry();
        QCOMPARE(a.width(), b.width());
        QCOMPARE(a.top(), b.top());
        QVERIFY(a.right() < b.left());
    }

    void activityButtonShowsCountAndState()
    {
        Fixture f;
        auto* button = qobject_cast<QToolButton*>(f.frame->activityButton());
        QVERIFY(button);
        f.frame->setActivityCount(3);
        QCOMPARE(button->accessibleName(), QStringLiteral("Activity, 3 new important"));
        f.frame->setActivityOpen(true);
        QVERIFY(button->isChecked());
        QSignalSpy clicked(f.frame, &ShellFrame::activityClicked);
        button->click();
        QCOMPARE(clicked.count(), 1);
        // The panel decides; the click alone doesn't flip the button.
        QVERIFY(button->isChecked());
    }
};

QTEST_MAIN(DesktopAreaTest)
#include "desktop_area_test.moc"
