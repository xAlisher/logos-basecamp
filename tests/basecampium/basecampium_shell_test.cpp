// Basecampium (shells/basecampium/), loaded as Basecamp loads a shell and run
// on shell-preview's fixture host: a tab bar with the New tab, marked, over
// Home's Welcome page, which lists the apps and opens Settings, with its own
// tab; a click on the New tab brings the Welcome page back; and the core's
// shortcuts reach the page in front (Ctrl+K, search).

#include "FixtureShellHost.h"
#include "IShellView.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMainWindow>
#include <QPluginLoader>
#include <QQmlContext>
#include <QQmlListReference>
#include <QQuickItem>
#include <QQuickWidget>
#include <QShortcut>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

namespace {

// By the QObject tree, then the item tree: a Repeater's items are only in
// the second.
QQuickItem* findIn(QQuickWidget* view, const QString& objectName)
{
    auto* root = view ? qobject_cast<QQuickItem*>(view->rootObject()) : nullptr;
    if (!root) return nullptr;
    if (auto* found = root->findChild<QQuickItem*>(objectName)) return found;
    const auto walk = [&objectName](const auto& self, QQuickItem* item) -> QQuickItem* {
        const auto children = item->childItems();
        for (QQuickItem* child : children) {
            if (child->objectName() == objectName) return child;
            if (QQuickItem* found = self(self, child)) return found;
        }
        return nullptr;
    };
    return walk(walk, root);
}

} // namespace

class BasecampiumShellTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_temp;
    QPluginLoader m_loader{QStringLiteral(BASECAMPIUM_PLUGIN)};
    IShellView* m_view = nullptr;
    QJsonObject m_fixture;
    std::unique_ptr<FixtureShellHost> m_host;
    std::unique_ptr<QMainWindow> m_window;
    QWidget* m_shell = nullptr;

    QObject* frame() const
    {
        return m_host->backendObject()->property("frame").value<QObject*>();
    }
    QQuickWidget* tabs() const
    {
        return m_shell->findChild<QQuickWidget*>(QStringLiteral("basecampium.tabsView"));
    }
    QQuickWidget* newTab() const
    {
        return m_shell->findChild<QQuickWidget*>(QStringLiteral("basecampium.newTabView"));
    }
    QStackedWidget* pages() const
    {
        return m_shell->findChild<QStackedWidget*>(QStringLiteral("basecampium.pages"));
    }
    QQuickItem* bar() const { return findIn(tabs(), QStringLiteral("basecampium.tabBar")); }
    // Each tab's title, the marked one's in brackets.
    QStringList titles() const
    {
        QStringList out;
        const QQmlListReference inBar(bar(), "tabs");
        for (int i = 0; i < inBar.count(); ++i) {
            QObject* tab = inBar.at(i);
            // The Repeater is among them.
            if (!tab->property("closable").isValid()) continue;
            const QString text = tab->property("text").toString();
            out << (tab->property("current").toBool() ? QLatin1Char('[') + text + QLatin1Char(']') : text);
        }
        return out;
    }

    bool start()
    {
        m_window = std::make_unique<QMainWindow>();
        m_shell = m_view->createShell(m_host.get());
        if (!m_shell) return false;
        m_window->setCentralWidget(m_shell);
        m_window->resize(1280, 860);
        m_window->show();
        return QTest::qWaitForWindowExposed(m_window.get());
    }
    // The root of the core's view that has this, whichever it is.
    QObject* inTheCore(const char* objectName) const
    {
        for (QQuickWidget* view : m_shell->findChildren<QQuickWidget*>()) {
            QObject* root = view->rootObject();
            if (root && root->objectName() == QLatin1String(objectName)) return root;
            if (QObject* found = root ? root->findChild<QObject*>(QLatin1String(objectName)) : nullptr) return found;
        }
        return nullptr;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_temp.isValid());
        // The fixture host keeps its themes under the temporary folder.
        qputenv("TMPDIR", m_temp.path().toUtf8());
        QVERIFY(QDir().mkpath(m_temp.filePath(QStringLiteral("basecamp-shell-preview/themes"))));

        QVERIFY2(m_loader.load(), qPrintable(m_loader.errorString()));
        m_view = qobject_cast<IShellView*>(m_loader.instance());
        QVERIFY2(m_view, "Basecampium is not an IShellView");
        QCOMPARE(m_view->hostAbiVersion(), IShellHost_abi);

        QFile fixture(QStringLiteral(PREVIEW_FIXTURE));
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        m_fixture = QJsonDocument::fromJson(fixture.readAll()).object();
        m_host = std::make_unique<FixtureShellHost>(m_fixture);

        QVERIFY(start());
    }

    void cleanupTestCase()
    {
        if (m_window) m_view->destroyShell(m_window->takeCentralWidget());
        m_window.reset();
    }

    void itOpensOnTheNewTab()
    {
        QVERIFY(tabs() && newTab());
        QVERIFY2(tabs()->errors().isEmpty(), qPrintable(tabs()->errors().value(0).toString()));
        QVERIFY2(newTab()->errors().isEmpty(), qPrintable(newTab()->errors().value(0).toString()));
        QCOMPARE(titles(), QStringList{"[New tab]"});
        // Home's page, on the fixture's home service, under the bar.
        QVERIFY(newTab()->isVisible());
        QQuickItem* greeting = findIn(newTab(), QStringLiteral("welcomePage.greeting"));
        QVERIFY(greeting && greeting->isVisible());
        QVERIFY(tabs()->geometry().bottom() < newTab()->mapTo(m_shell, QPoint(0, 0)).y() + 1);
    }

    // A frame's tooltip, over everything: beside what it is about, or below it
    // and inside the window.
    void aFramesTooltipShowsBesideOrBelow()
    {
        QObject* tip = inTheCore("overlay.frameTip");
        QVERIFY(tip);
        QWidget* frame = nullptr;
        for (QWidget* widget : m_shell->findChildren<QWidget*>())
            if (widget->inherits("ShellFrame")) frame = widget;
        QVERIFY(frame);
        const auto ask = [frame](const QString& text, const QPointF& at, Qt::Edge side) {
            return QMetaObject::invokeMethod(frame, "tooltipRequested", Q_ARG(QString, text), Q_ARG(QPointF, at),
                                             Q_ARG(Qt::Edge, side));
        };
        const auto shown = [tip] {
            return QRectF(tip->property("x").toReal(), tip->property("y").toReal(),
                          tip->property("width").toReal(), tip->property("height").toReal());
        };
        const QPointF origin = frame->mapTo(m_shell, QPointF());

        // As a frame that names no side asks.
        QVERIFY(QMetaObject::invokeMethod(frame, "tooltipRequested", Q_ARG(QString, QStringLiteral("Notes")),
                                          Q_ARG(QPointF, QPointF(60, 100))));
        QTRY_VERIFY(tip->property("visible").toBool());
        QCOMPARE(tip->property("text").toString(), QStringLiteral("Notes"));
        QCOMPARE(shown().left(), origin.x() + 60);
        QCOMPARE(shown().center().y(), origin.y() + 100);

        QVERIFY(ask(QStringLiteral("Notes"), QPointF(300, 50), Qt::BottomEdge));
        QCOMPARE(shown().center().x(), origin.x() + 300);
        QCOMPARE(shown().top(), origin.y() + 50);
        QVERIFY(ask(QStringLiteral("Notes"), QPointF(2, 50), Qt::BottomEdge));
        QCOMPARE(shown().left(), 0.0);
        QVERIFY(ask(QStringLiteral("Notes"), QPointF(frame->width() - 2, 50), Qt::BottomEdge));
        QCOMPARE(shown().right(), qreal(m_shell->width()));

        QVERIFY(ask(QString(), QPointF(), Qt::RightEdge));
        QTRY_VERIFY(!tip->property("visible").toBool());
    }

    // The bar is as low as its tabs, so the core draws their tooltips over the
    // page below: here the +'s.
    void aTooltipShowsBelowTheBar()
    {
        QObject* tip = inTheCore("overlay.frameTip");
        QVERIFY(tip);
        auto* plus = bar()->property("newTabItem").value<QQuickItem*>();
        QVERIFY(plus);
        const QPoint at = plus->mapToScene(QPointF(plus->width() / 2, plus->height() / 2)).toPoint();
        QTest::mouseMove(tabs(), at);
        QTRY_VERIFY(tip->property("visible").toBool());
        QCOMPARE(tip->property("text").toString(), QStringLiteral("New tab"));
        QCOMPARE(tip->property("x").toReal() + tip->property("width").toReal() / 2,
                 tabs()->mapTo(m_shell, plus->mapToScene(QPointF(plus->width() / 2, 0))).x());
        QVERIFY(tip->property("y").toReal() > tabs()->mapTo(m_shell, QPoint(0, tabs()->height())).y());
        QTest::mouseMove(tabs(), at - QPoint(plus->width() * 2, 0));
        QTRY_VERIFY(!tip->property("visible").toBool());
    }

    // The core binds the page in front's shortcuts: Ctrl+K reaches the
    // Welcome page's search.
    void theNewTabsShortcutsWork()
    {
        QObject* shortcut = findIn(newTab(), QStringLiteral("welcomePage.searchShortcut"));
        if (!shortcut) shortcut = newTab()->rootObject()->findChild<QObject*>(QStringLiteral("welcomePage.searchShortcut"));
        QVERIFY(shortcut);
        QTRY_VERIFY(m_shell->findChild<QShortcut*>(
            QStringLiteral("shortcutBridge.mirror.welcomePage.searchShortcut")));
        QSignalSpy activated(shortcut, SIGNAL(activated()));
        m_window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
        QTest::keyClick(m_window.get(), Qt::Key_K, Qt::ControlModifier);
        QTRY_COMPARE(activated.size(), 1);
    }

    // With no sidebar, the New tab is the launcher: every installed app.
    void theNewTabListsTheApps()
    {
        QQuickItem* apps = findIn(newTab(), QStringLiteral("welcomePage.allApps"));
        QVERIFY(apps && apps->isVisible());
        QVERIFY(findIn(newTab(), QStringLiteral("welcomePage.app.package_manager_ui")));
    }

    // Someone new is welcomed there, until they close it.
    void theNewTabWelcomesUntilClosed()
    {
        QQuickItem* welcome = findIn(newTab(), QStringLiteral("welcomePage.welcome"));
        QVERIFY(welcome && welcome->isVisible());
        QQuickItem* close = findIn(newTab(), QStringLiteral("welcomePage.welcome.close"));
        QVERIFY(close);
        const QPointF middle(close->width() / 2, close->height() / 2);
        QTest::mouseClick(newTab(), Qt::LeftButton, {}, close->mapToScene(middle).toPoint());
        QTRY_VERIFY(!welcome->isVisible());
    }

    // A dialog of Basecamp's has the keyboard, whatever has the focus: an app
    // behind the install question isn't closed, nor another page shown. Escape
    // closes the question, and the page has the keyboard again.
    void noKeyWorksUnderADialog()
    {
        QObject* dialog = inTheCore("confirmationDialog.installGate");
        QVERIFY(dialog);
        m_window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
        newTab()->setFocus();
        const auto showSettings = [this] {
            QTest::keyClick(m_window->windowHandle(), Qt::Key_Comma, Qt::ControlModifier);
            QCoreApplication::processEvents();
            return titles();
        };
        QVERIFY(QMetaObject::invokeMethod(dialog, "openWithInstallGate", Q_ARG(QVariant, "chat_ui"),
                                          Q_ARG(QVariant, "1.0.0"), Q_ARG(QVariant, QVariantList()),
                                          Q_ARG(QVariant, "app_manager_ui"), Q_ARG(QVariant, true),
                                          Q_ARG(QVariant, true), Q_ARG(QVariant, "r1")));
        QTRY_VERIFY(dialog->property("opened").toBool());
        QVERIFY(!newTab()->hasFocus());
        QCOMPARE(showSettings(), QStringList{"[New tab]"});
        QTest::keyClick(m_window->windowHandle(), Qt::Key_Escape);
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(newTab()->hasFocus());
        QCOMPARE(showSettings(), QStringList{"[Settings]"});
        QTest::keyClick(m_window->windowHandle(), Qt::Key_T, Qt::ControlModifier);
        QTest::keyClick(m_window->windowHandle(), Qt::Key_1, Qt::ControlModifier);
        QTest::keyClick(m_window->windowHandle(), Qt::Key_W, Qt::ControlModifier);
        QTRY_COMPARE(titles(), QStringList{"[New tab]"});
    }

    // Opened from the New tab, Settings takes its place; a click on the +,
    // where it is drawn, brings the Welcome page back.
    void thePlusLeavesSettings()
    {
        QQuickItem* settings = findIn(newTab(), QStringLiteral("welcomePage.settings"));
        QVERIFY(settings && settings->isVisible());
        const QPointF middle(settings->width() / 2, settings->height() / 2);
        QTest::mouseClick(newTab(), Qt::LeftButton, {}, settings->mapToScene(middle).toPoint());
        QTRY_COMPARE(titles(), QStringList{"[Settings]"});
        QTRY_VERIFY(!newTab()->isVisible());
        QVERIFY(pages()->currentWidget() != newTab()->parentWidget());

        auto* plus = bar()->property("newTabItem").value<QQuickItem*>();
        QVERIFY(plus);
        tabs()->grabFramebuffer();
        const QPoint centre = plus->mapToScene(QPointF(plus->width() / 2, plus->height() / 2)).toPoint();
        QVERIFY(tabs()->rect().contains(centre));
        // Nothing covers it.
        QCOMPARE(m_window->childAt(tabs()->mapTo(m_window.get(), centre)), tabs());
        QTest::mouseClick(tabs(), Qt::LeftButton, {}, centre);
        QTRY_COMPARE(frame()->property("section").toString(), QStringLiteral("workspace"));
        QTRY_VERIFY(newTab()->isVisible());
        QCOMPARE(titles(), (QStringList{"Settings", "[New tab]"}));
    }

    // Nor under the first-run setup. The last: another start.
    void noKeyWorksUnderTheFirstRunSetup()
    {
        cleanupTestCase();
        m_host = std::make_unique<FixtureShellHost>(m_fixture);
        m_host->backendObject()->setProperty("onboardingRequired", true);
        QVERIFY(start());
        m_window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
        newTab()->setFocus();
        QObject* setup = inTheCore("onboarding.page");
        QVERIFY(setup);
        QTest::keyClick(m_window->windowHandle(), Qt::Key_Comma, Qt::ControlModifier);
        QCOMPARE(titles(), QStringList{"[New tab]"});
        QVERIFY(QMetaObject::invokeMethod(setup, "finished"));
        QTest::keyClick(m_window->windowHandle(), Qt::Key_Comma, Qt::ControlModifier);
        QCOMPARE(titles(), QStringList{"[Settings]"});
    }
};

QTEST_MAIN(BasecampiumShellTest)
#include "basecampium_shell_test.moc"
