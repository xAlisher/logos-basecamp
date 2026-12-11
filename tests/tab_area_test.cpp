// srcdeps: TabArea.cpp
// libdeps: Logos::DesignSystem
//
// Basecamp's tab frame (src/TabArea): the tab bar's Activity button, and the
// one bar at phone width, where home is not a tab and the app switcher lists
// the open apps (docs/experiments/MOBILE.md).
//
//   nix build .#unit-tests -L
#include "TabArea.h"

#include <QtTest/QtTest>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QSignalSpy>
#include <QToolButton>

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

} // namespace

class TabAreaTest : public QObject
{
    Q_OBJECT

private:
    // A tab area at `width`, home open, then apps "a" and "b" opened from it.
    struct Fixture {
        QWidget* home = new QLabel(QStringLiteral("home"));
        TabArea area{ home };
        explicit Fixture(int width)
        {
            area.resize(width, 700);
            area.show();
            settle();
            const QString first = area.addNewTab();
            area.openContent(QStringLiteral("a"), QStringLiteral("App A"), QString(), page("a"), first);
            area.openContent(QStringLiteral("b"), QStringLiteral("App B"), QString(), page("b"));
            settle();
        }
        QToolButton* appsButton() { return area.findChild<QToolButton*>(QStringLiteral("basecampium.tabSwitcher")); }
        bool switcherOpen() { return appsButton()->isChecked(); }
        bool homeOpen() const
        {
            for (const QString& k : area.keys())
                if (TabArea::isNewTabKey(k))
                    return true;
            return false;
        }
    };

private slots:
    void desktopHasTheTabBarAndActivityButton()
    {
        Fixture f(1280);
        QVERIFY(!f.area.isCompact());
        QWidget* activity = f.area.activityButton();
        QVERIFY(activity && activity->isVisible());
        QVERIFY(!f.area.findChild<QWidget*>(QStringLiteral("basecampium.bottomBar"))->isVisible());

        QSignalSpy clicked(&f.area, &TabArea::activityClicked);
        auto* button = static_cast<QToolButton*>(activity);
        button->click();
        QCOMPARE(clicked.count(), 1);
        // The shell decides whether the panel opened; the button follows it.
        QVERIFY(!button->isChecked());
        f.area.setActivityOpen(true);
        QVERIFY(button->isChecked());
        // No switcher outside phone width.
        f.area.showSwitcher(true);
        QVERIFY(!f.switcherOpen());
    }

    void oneActivityButtonItsBadgeCountsWhatNeedsYou()
    {
        // The bell is merged into Activity (docs/experiments/NOTIFICATIONS.md).
        Fixture f(1280);
        QVERIFY(!f.area.findChild<QWidget*>(QStringLiteral("basecampium.notifications")));
        QWidget* activity = f.area.activityButton();
        QCOMPARE(activity->accessibleName(), QStringLiteral("Activity"));
        f.area.setActivityCount(1);
        QCOMPARE(activity->accessibleName(), QStringLiteral("Activity, 1 needs you"));
        f.area.setActivityCount(3);
        QCOMPARE(activity->accessibleName(), QStringLiteral("Activity, 3 need you"));
        // The phone bar's button, where the bell was, says the same.
        f.area.resize(390, 700);
        settle();
        QWidget* phone = f.area.activityButton();
        QVERIFY(phone != activity);
        QVERIFY(phone->isVisible());
        QCOMPARE(phone->objectName(), QStringLiteral("basecampium.compactActivity"));
        QCOMPARE(phone->accessibleName(), QStringLiteral("Activity, 3 need you"));
        QSignalSpy clicked(&f.area, &TabArea::activityClicked);
        static_cast<QToolButton*>(phone)->click();
        QCOMPARE(clicked.count(), 1);
        f.area.setActivityOpen(true);
        QVERIFY(static_cast<QToolButton*>(phone)->isChecked());
        f.area.setActivityCount(0);
        QCOMPARE(phone->accessibleName(), QStringLiteral("Activity"));
    }

    void phoneWidthIsOneBarAtTheBottom()
    {
        Fixture f(390);
        QVERIFY(f.area.isCompact());
        QVERIFY(f.area.findChild<QWidget*>(QStringLiteral("basecampium.bottomBar"))->isVisible());
        QVERIFY(!f.area.findChild<QWidget*>(QStringLiteral("basecampium.bar"))->isVisible());
        QVERIFY(!f.area.findChild<QWidget*>(QStringLiteral("basecampium.activity"))->isVisible());
        QVERIFY(f.area.activityButton()->isVisible());   // in the one bar
        QVERIFY(f.area.findChild<QWidget*>(QStringLiteral("basecampium.pill"))->isVisible());
    }

    void homeIsNotATabAtPhoneWidth()
    {
        Fixture f(390);
        // "a" replaced the home it was opened from: two apps, no home.
        QCOMPARE(f.area.contentTabCount(), 2);
        QVERIFY(!f.homeOpen());

        f.area.openHome();
        settle();
        QVERIFY(TabArea::isNewTabKey(f.area.currentKey()));
        QCOMPARE(f.area.contentTabCount(), 2);   // not counted
        auto* search = f.area.findChild<QLineEdit*>(QStringLiteral("basecampium.barSearch"));
        QVERIFY(search->isVisible());   // on home the bar is the search

        QSignalSpy typed(&f.area, &TabArea::homeQueryChanged);
        search->setText(QStringLiteral("cha"));
        QCOMPARE(typed.count(), 1);
        QCOMPARE(typed.first().first().toString(), QStringLiteral("cha"));

        // Going to an app closes home.
        f.area.activate(QStringLiteral("a"));
        settle();
        QCOMPARE(f.area.currentKey(), QStringLiteral("a"));
        QVERIFY(!f.homeOpen());
        QVERIFY(!search->isVisible());
    }

    void backLeavesHomeForTheLastAppAndClosesTheSwitcher()
    {
        Fixture f(390);
        QCOMPARE(f.area.currentKey(), QStringLiteral("b"));
        f.area.openHome();
        settle();
        QVERIFY(f.area.handleBack());
        settle();
        QCOMPARE(f.area.currentKey(), QStringLiteral("b"));
        QVERIFY(!f.homeOpen());

        f.area.showSwitcher(true);
        QVERIFY(f.switcherOpen());
        QVERIFY(f.area.handleBack());
        QVERIFY(!f.switcherOpen());
        QVERIFY(!f.area.handleBack());   // nothing left to go back from

        Fixture desk(1280);
        QVERIFY(!desk.area.handleBack());   // Esc goes on to the page
    }

    void closingAnAppKeepsTheSwitcherUntilTheLastOne()
    {
        Fixture f(390);
        f.area.showSwitcher(true);
        QVERIFY(f.area.findChild<QWidget*>(QStringLiteral("basecampium.tabCard.a")));
        QVERIFY(!f.area.findChild<QWidget*>(QStringLiteral("basecampium.tabCard.new:1")));

        delete f.area.takeTab(QStringLiteral("a"));
        settle();
        QVERIFY(f.switcherOpen());
        QCOMPARE(f.area.contentTabCount(), 1);

        delete f.area.takeTab(QStringLiteral("b"));
        settle();
        QVERIFY(!f.switcherOpen());
        QVERIFY(TabArea::isNewTabKey(f.area.currentKey()));   // the last one went: home
    }

    void closeAllAppsAsksForEveryAppNotHome()
    {
        Fixture f(390);
        f.area.openHome();
        settle();
        QSignalSpy asked(&f.area, &TabArea::closeRequested);
        f.area.closeAllTabs();
        QCOMPARE(asked.count(), 2);
        for (const auto& args : asked)
            QVERIFY(!TabArea::isNewTabKey(args.first().toString()));
    }
};

QTEST_MAIN(TabAreaTest)
#include "tab_area_test.moc"
