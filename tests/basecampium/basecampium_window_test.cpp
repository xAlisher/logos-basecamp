// Basecampium's title row (shells/basecampium/BasecampiumWindow.h): the system
// draws none, the tab bar is the top of the window, and it does what a title
// bar does, also while a dialog or the onboarding covers the shell. The shell
// is loaded as Basecamp loads one, on shell-preview's fixture host. Clicks go
// through the window, so what lies on top gets them.

#include "FixtureBackend.h"
#include "IShellHost.h"
#include "IShellView.h"
#include "boundary_check.h"
#include "trafficLightsTitleBar.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QMainWindow>
#include <QPluginLoader>
#include <QPushButton>
#include <QQmlListReference>
#include <QQuickItem>
#include <QQuickWidget>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QtTest>
#include <private/qwindow_p.h>
#include <qpa/qplatformwindow.h>
#include <qpa/qwindowsysteminterface.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <utility>

#ifdef Q_OS_MACOS
constexpr bool kSystemButtons = true;    // Basecamp's, over the window's top left
#else
constexpr bool kSystemButtons = false;
#endif

// The fixture's backend, asking as Basecamp's does; `said` is what it hears.
class AskingBackend : public FixtureBackend
{
    Q_OBJECT

public:
    using FixtureBackend::FixtureBackend;
    QStringList said;
    std::function<void()> onNo;

    Q_INVOKABLE void confirmInstallGate(const QString&, const QVariant& = {}, const QVariant& = {}, bool = false)
    {
        said << QStringLiteral("install");
    }
    Q_INVOKABLE void cancelInstallGate(const QString&) { said << QStringLiteral("no"); }
    Q_INVOKABLE void resolveIntentChooser(const QString&, const QString&, const QString& = {})
    {
        said << QStringLiteral("use it");
    }
    Q_INVOKABLE void cancelIntentChooser(const QString&) { said << QStringLiteral("no"); }
    Q_INVOKABLE void intentChooserClosed(const QString&) {}
    Q_INVOKABLE QVariantMap providerDetailsFor(const QString&) const { return {}; }
    Q_INVOKABLE QVariantList installableProvidersFor(const QString&) const { return {}; }
    Q_INVOKABLE void confirmUninstallCascade(const QString&, const QVariant& = {}, const QVariant& = {}, bool = false)
    {
        said << QStringLiteral("uninstall");
    }
    Q_INVOKABLE void confirmUnloadCascade(const QString&) { said << QStringLiteral("unload"); }
    Q_INVOKABLE void cancelPendingAction(const QString&)
    {
        said << QStringLiteral("no");
        if (const auto next = std::exchange(onNo, nullptr)) next();
    }
    Q_INVOKABLE void setOverlayActive(bool) {}

signals:
    void installGateConfirmationRequested(const QString& name, const QString& releaseTag,
                                          const QVariantList& depChanges, const QString& requesterName,
                                          bool requesterBundled, bool depChangesResolved, const QString& requestId);
    void intentChooserRequested(const QString& dispatchId, const QString& intent, const QString& requesterName,
                                const QVariantList& providers);
    void uninstallPlanRequested(const QVariantMap& plan);
    void unloadCascadeConfirmationRequested(const QString& name, const QStringList& loadedDependents);
    void upgradeCascadeConfirmationRequested(const QString& name, const QString& releaseTag, int mode,
                                             const QStringList& installedDependents,
                                             const QStringList& loadedDependents, const QVariantList& depChanges,
                                             const QString& requesterName, bool requesterBundled,
                                             const QString& requestId);
};

class AskingHost : public IShellHost
{
public:
    AskingHost(const QJsonObject& fixture, const QString& themes)
        : backend(fixture), m_themes(themes) {}
    QObject* backendObject() override { return &backend; }
    QString themesDirectory() const override { return m_themes; }
    void setObserver(IShellObserver*) override {}

    AskingBackend backend;

private:
    QString m_themes;
};

// The window as the system has it, while this is there: what it is asked to do,
// which the offscreen platform can't.
class SystemWindow : public QPlatformWindow
{
public:
    explicit SystemWindow(QWindow* window)
        : QPlatformWindow(window), m_window(window), m_own(window->handle())
    {
        qt_window_private(window)->platformWindow = this;
    }
    ~SystemWindow() override { qt_window_private(m_window)->platformWindow = m_own; }
    bool startSystemMove() override { return ++moves; }
    bool startSystemResize(Qt::Edges edges) override
    {
        resizes << edges;
        return true;
    }

    int moves = 0;
    QList<Qt::Edges> resizes;

private:
    QWindow* m_window;
    QPlatformWindow* m_own;
};

class BasecampiumWindowTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_temp;
    QPluginLoader m_loader{QStringLiteral(BASECAMPIUM_PLUGIN)};
    IShellView* m_view = nullptr;
    std::unique_ptr<AskingHost> m_host;
    std::unique_ptr<QMainWindow> m_window;
    QWidget* m_shell = nullptr;
    int m_moves = 0;                    // begun by drag()
    QList<Qt::Edges> m_resizes;

    // Stops the test it is called in: a shell without a title row fails, and
    // doesn't crash what follows.
#define OPEN(...) do { open(__VA_ARGS__); if (QTest::currentTestFailed()) return; } while (false)
    void open(bool onboarding = false, QSize size = {1280, 800})
    {
        makeHost();
        m_host->backend.setProperty("onboardingRequired", onboarding);
        m_window = std::make_unique<QMainWindow>();
        m_shell = m_view->createShell(m_host.get());
        m_window->setCentralWidget(m_shell);
        m_window->resize(size);
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
        QVERIFY(strip() && bar());
        QVERIFY2(titleRow(), "the shell has no title row");
        QCOMPARE(buttons() != nullptr, !kSystemButtons);
    }
    void makeHost()
    {
        QFile fixture(QStringLiteral(PREVIEW_FIXTURE));
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        m_host = std::make_unique<AskingHost>(QJsonDocument::fromJson(fixture.readAll()).object(),
                                              m_temp.filePath(QStringLiteral("themes")));
    }

    QQuickWidget* view(const char* name) const { return m_window->findChild<QQuickWidget*>(QLatin1String(name)); }
    QQuickWidget* strip() const { return view("basecampium.tabsView"); }
    QQuickWidget* buttons() const { return view("basecampium.windowButtonsView"); }
    QQuickItem* bar() const { return strip()->rootObject()->findChild<QQuickItem*>(QStringLiteral("basecampium.tabBar")); }
    QObject* titleRow() const { return m_window->findChild<QObject*>(QStringLiteral("basecampium.window")); }
    QList<QWidget*> edges() const { return m_window->findChildren<QWidget*>(QStringLiteral("basecampium.windowEdge")); }

    // The middle of an item, in the window.
    QPoint middle(QQuickWidget* in, QQuickItem* item) const
    {
        return in->mapTo(m_window.get(), item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    }
    QPoint middle(const char* button) const
    {
        auto* item = buttons()->rootObject()->findChild<QQuickItem*>(QLatin1String(button));
        return item ? middle(buttons(), item) : QPoint(-1, -1);
    }
    QQuickItem* tab(int index) const
    {
        const QQmlListReference inBar(bar(), "tabs");
        // The Repeater is among them.
        for (int i = 0; i < inBar.count(); ++i)
            if (inBar.at(i)->property("closable").isValid() && index-- == 0)
                return qobject_cast<QQuickItem*>(inBar.at(i));
        return nullptr;
    }
    // Basecamp's question over the shell, by its objectName, once it is up.
    QObject* question(const char* name) const
    {
        for (QQuickWidget* view : m_window->findChildren<QQuickWidget*>())
            if (view->rootObject() && view->rootObject()->objectName() == QLatin1String("overlayDialogs"))
                return view->rootObject()->findChild<QObject*>(QLatin1String(name));
        return nullptr;
    }
    QObject* ask(const QString& what)
    {
        const char* dialogs = "intentChooserDialog";
        if (what == QLatin1String("install")) {
            dialogs = "confirmationDialog.installGate";
            emit m_host->backend.installGateConfirmationRequested(
                QStringLiteral("notes"), QStringLiteral("1.0.0"), {}, QStringLiteral("app_manager_ui"), true, true,
                QStringLiteral("request-1"));
        } else if (what == QLatin1String("uninstall")) {
            dialogs = "uninstallDialog";
            emit m_host->backend.uninstallPlanRequested(
                {{"targetName", "notes"}, {"batch", QStringList{"notes"}}, {"multi", false}, {"kind", "app"}});
        } else if (what == QLatin1String("unload")) {
            dialogs = "confirmationDialog.unloadCascade";
            emit m_host->backend.unloadCascadeConfirmationRequested(QStringLiteral("notes"), {QStringLiteral("shop")});
        } else if (what == QLatin1String("upgrade")) {
            dialogs = "confirmationDialog.upgradeCascade";
            emit m_host->backend.upgradeCascadeConfirmationRequested(
                QStringLiteral("notes"), QStringLiteral("1.0.0"), 0, {}, {QStringLiteral("shop")}, {},
                QStringLiteral("app_manager_ui"), true, QStringLiteral("request-1"));
        } else {
            emit m_host->backend.intentChooserRequested(
                QStringLiteral("dispatch-1"), QStringLiteral("wallet.send"), QStringLiteral("shop"),
                {QVariantMap{{"moduleName", "wallet_ui"}, {"displayName", "Wallet"}}});
        }
        QObject* dialog = question(dialogs);
        return dialog && dialog->property("visible").toBool() ? dialog : nullptr;
    }
    // The bar's empty part: from the + to the window's buttons, or its end.
    QRect emptyPart() const
    {
        auto* plus = bar()->property("newTabItem").value<QQuickItem*>();
        const int from = strip()->mapTo(m_window.get(), plus->mapToScene({plus->width(), 0}).toPoint()).x();
        const int to = kSystemButtons ? m_window->width() : middle("windowButtons.minimize").x() - 14;
        return {from, 0, to - from, strip()->height()};
    }
    // Over the shell, as Basecamp's window has it on macOS.
    std::unique_ptr<TrafficLightsTitleBar> basecampsRow() const
    {
        auto row = std::make_unique<TrafficLightsTitleBar>(m_window.get());
        row->place();
        row->show();
        row->raise();
        return row;
    }
    void click(const QPoint& at) { QTest::mouseClick(m_window->windowHandle(), Qt::LeftButton, {}, at); }
    void drag(const QPoint& from, const QPoint& by)
    {
        QWindow* window = m_window->windowHandle();
        SystemWindow system(window);
        QTest::mousePress(window, Qt::LeftButton, {}, from);
        for (int step = 1; step <= 4; ++step) QTest::mouseMove(window, from + by * step / 4);
        QTest::mouseRelease(window, Qt::LeftButton, {}, from + by);
        m_moves += system.moves;
        m_resizes += system.resizes;
    }
    void askingRows()
    {
        QTest::addColumn<QString>("what");
        for (const char* what : {"install", "consent", "uninstall", "unload", "upgrade"})
            QTest::newRow(what) << QString::fromLatin1(what);
    }

private slots:
    void initTestCase()
    {
        // As a desktop has it, and "offscreen" not: the bar's view then takes
        // the moves over it.
        QGuiApplication::styleHints()->setUseHoverEffects(true);
        QVERIFY(m_temp.isValid());
        QVERIFY(QDir().mkpath(m_temp.filePath(QStringLiteral("themes"))));
        QVERIFY2(m_loader.load(), qPrintable(m_loader.errorString()));
        m_view = qobject_cast<IShellView*>(m_loader.instance());
        QVERIFY(m_view);
    }

    void cleanup()
    {
        if (m_window) m_view->destroyShell(m_window->takeCentralWidget());
        m_window.reset();
        m_host.reset();
        m_moves = 0;
        m_resizes.clear();
    }

    void theTabsAreTheTopOfTheWindow()
    {
        OPEN();
#ifdef Q_OS_LINUX
        QVERIFY(m_window->windowFlags() & Qt::FramelessWindowHint);
#endif
        QCOMPARE(strip()->mapTo(m_window.get(), QPoint()), QPoint());
        // As high as its tabs: no empty row above them, on macOS either.
        QCOMPARE(strip()->height(), 40);
        QCOMPARE(buttons() != nullptr, !kSystemButtons);
        if (kSystemButtons) {
            QVERIFY(middle(strip(), tab(0)).x() - tab(0)->width() / 2 >= 70);
            return;
        }
        QVERIFY(buttons()->isVisible());
        QVERIFY2(buttons()->errors().isEmpty(), qPrintable(buttons()->errors().value(0).toString()));
        const QPoint close = middle("windowButtons.close");
        QVERIFY(close.x() < m_window->width() && close.x() > m_window->width() - 40);
        QCOMPARE(m_window->childAt(close), buttons());
        // What it doesn't draw is the bar's.
        QCOMPARE(m_window->childAt(emptyPart().center()), strip());
    }

    void theButtonsDoWhatTheyShow()
    {
        if (kSystemButtons) QSKIP("Basecamp draws them on macOS");
        OPEN();
        click(middle("windowButtons.maximize"));
        QTRY_VERIFY(m_window->isMaximized());
        QTRY_VERIFY(middle("windowButtons.close").x() > m_window->width() - 40);
        click(middle("windowButtons.maximize"));
        QTRY_VERIFY(!m_window->isMaximized());
        // From full screen to what it was before, as F11.
        for (const bool maximized : {false, true}) {
            m_window->setWindowState(maximized ? Qt::WindowMaximized : Qt::WindowNoState);
            m_window->setWindowState(m_window->windowState() | Qt::WindowFullScreen);
            QTRY_VERIFY(m_window->isFullScreen());
            click(middle("windowButtons.maximize"));
            QTRY_VERIFY(!m_window->isFullScreen());
            QCOMPARE(m_window->isMaximized(), maximized);
        }
        m_window->showNormal();
        click(middle("windowButtons.minimize"));
        QTRY_VERIFY(m_window->isMinimized());
        m_window->showNormal();
        click(middle("windowButtons.close"));
        QTRY_VERIFY(!m_window->isVisible());
    }

    // A large window, full screen too, shows the way back, and has no edges to
    // resize it by.
    void aLargeWindowShowsTheWayBack()
    {
        if (kSystemButtons) QSKIP("Basecamp draws them on macOS");
        OPEN();
        const auto shows = [this](const char* icon) {
            const auto* button = buttons()->rootObject()->findChild<QQuickItem*>("windowButtons.maximize");
            const QList<QWidget*> all = edges();
            const bool large = icon == QLatin1String("restore");
            return button->property("iconSource").toUrl().fileName() == QStringLiteral("window-%1.svg").arg(icon)
                && std::none_of(all.begin(), all.end(), [large](QWidget* edge) { return edge->isVisible() == large; });
        };
        QVERIFY(!edges().isEmpty());
        QVERIFY(shows("maximize"));
        for (const Qt::WindowStates state : {Qt::WindowStates(Qt::WindowMaximized), Qt::WindowStates(Qt::WindowFullScreen),
                                             Qt::WindowMaximized | Qt::WindowFullScreen}) {
            m_window->setWindowState(state);
            QTRY_VERIFY2(shows("restore"), qPrintable(QString::number(state)));
            m_window->setWindowState(Qt::WindowNoState);
            QTRY_VERIFY(shows("maximize"));
        }
    }

    // On Windows the title row goes before the window fills the screen
    // (toggleFullScreen()). No other system shows the difference, so this reads
    // the shell's files: nothing in it but the title row changes the window's
    // state, the key for full screen (aKeyFillsTheScreen, the frame's test) as
    // little as the rest.
    void onlyTheTitleRowChangesTheWindow()
    {
        static const QRegularExpression changes(
            QStringLiteral("\\b(setWindowStates?|showFullScreen|showMaximized|showMinimized|showNormal)\\s*\\("));
        const QDir shell(QStringLiteral(BASECAMPIUM_DIR));
        QStringList elsewhere;
        bool titleRowDoes = false;
        QDirIterator files(shell.path(), {"*.h", "*.cpp", "*.qml"}, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            QFile file(files.next());
            QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
            const QString name = shell.relativeFilePath(file.fileName());
            const QString code = boundary_check::scan(QString::fromUtf8(file.readAll())).bare;
            for (auto it = changes.globalMatch(code); it.hasNext();) {
                const auto found = it.next();
                if (name == QLatin1String("BasecampiumWindow.cpp")) titleRowDoes = true;
                else elsewhere << QStringLiteral("%1:%2: %3, which is the title row's").arg(name)
                                      .arg(boundary_check::lineOf(code, found.capturedStart())).arg(found.captured(1));
            }
        }
        QVERIFY(titleRowDoes);
        QVERIFY2(elsewhere.isEmpty(), qPrintable(elsewhere.join(QLatin1Char('\n'))));
    }

    // Basecamp's red one, on macOS: as the others, and the shells hear of it.
    void theRedButtonCloses()
    {
        OPEN();
        const auto row = basecampsRow();
        struct Closes : QObject
        {
            int count = 0;
            bool eventFilter(QObject*, QEvent* event) override
            {
                count += event->type() == QEvent::Close;
                return false;
            }
        } closes;
        m_window->installEventFilter(&closes);
        click(row->findChild<QPushButton*>()->geometry().center());
        QTRY_VERIFY(!m_window->isVisible());
        QCOMPARE(closes.count, 1);
    }

    // On the line of the tabs, also where these are higher, for touch.
    void theButtonsStandWithTheTabs()
    {
        if (kSystemButtons) QSKIP("Basecamp draws them on macOS");
        OPEN(false, QSize(390, 700));
        for (const int width : {390, 1280, 390}) {
            m_window->resize(width, 700);
            QTRY_COMPARE(buttons()->height(), strip()->height());
            QTRY_COMPARE(middle("windowButtons.close").y(), middle(strip(), tab(0)).y());
        }
        // Nor are the tabs cut where the window begins above the screen.
        const auto top = [this] { return tab(0)->mapToScene({0, 0}).y(); };
        const qreal before = top();
        strip()->rootObject()->setProperty("roomAbove", 9);
        QTRY_COMPARE(top(), 9);
        QTRY_COMPARE(middle("windowButtons.close").y(), middle(strip(), tab(0)).y());
        strip()->rootObject()->setProperty("roomAbove", 2);
        QTRY_COMPARE(top(), before);
    }

    // The system says a window's new place before its new monitor, so neither
    // says where the tabs are: on one above this they would go down by it.
    void theTabsStayAtTheTop()
    {
#ifdef Q_OS_WIN
        QSKIP("a maximised window's edges are past the screen there");
#endif
        OPEN();
        const qreal top = tab(0)->mapToScene({0, 0}).y();
        const int height = strip()->height();
        const Qt::WindowStates normal, maximized = Qt::WindowMaximized, full = Qt::WindowFullScreen;
        for (const Qt::WindowStates state : {normal, maximized, full, maximized | full}) {
            m_window->setWindowState(state);
            QTRY_COMPARE(m_window->windowState() & ~Qt::WindowActive, state);
            const QRect here = m_window->geometry();
            for (const int by : {-900, -31, -7, 7, 900, 0}) {
                QWindowSystemInterface::handleGeometryChange<QWindowSystemInterface::SynchronousDelivery>(
                    m_window->windowHandle(), here.translated(0, by));
                QTest::qWait(20);
                QCOMPARE(strip()->height(), height);
                QCOMPARE(tab(0)->mapToScene({0, 0}).y(), top);
            }
        }
    }

    void theEmptyPartDragsTheWindow()
    {
        OPEN();
        const QPoint at = emptyPart().center();
        // A press alone doesn't: a system move takes the pointer, and the
        // second click of a double one would never come.
        drag(at, {1, 0});
        QCOMPARE(m_moves, 0);
        drag(at, {80, 40});
        QCOMPARE(m_moves, 1);
        // Nor does what is not the bar's empty part.
        drag(middle(strip(), tab(0)), {80, 0});
        drag({m_window->width() / 2, m_window->height() - 40}, {80, 0});
        auto* plus = bar()->property("newTabItem").value<QQuickItem*>();
        drag(middle(strip(), plus), {-3, 80});
        if (buttons()) drag(middle("windowButtons.minimize"), {-80, 0});
        QCOMPARE(m_moves, 1);
        // Nor a drag from a page, which may pass its moves on, after a click here.
        click(at);
        SystemWindow system(m_window->windowHandle());
        const QPoint page(at.x(), 300);
        QMouseEvent move(QEvent::MouseMove, page, m_window->mapToGlobal(page), Qt::NoButton, Qt::LeftButton, {});
        QCoreApplication::sendEvent(m_window.get(), &move);
        QCOMPARE(system.moves, 0);
    }

    // Also where Basecamp has its row on macOS: that keeps to its buttons, so a
    // tab is a tab by its whole height, to drag it too, and the empty part ours.
    void aTabIsATabUnderBasecampsRow()
    {
        OPEN();
        const auto row = basecampsRow();
        struct Drags : QObject
        {
            int count = 0;
            bool eventFilter(QObject*, QEvent* event) override
            {
                count += event->type() == QEvent::MouseMove
                    && static_cast<QMouseEvent*>(event)->buttons() == Qt::LeftButton;
                return false;
            }
        } drags;
        strip()->installEventFilter(&drags);
        for (const int width : {1280, 700, 390}) {
            m_window->resize(width, 800);
            row->place();
            QVERIFY(row->findChildren<QPushButton*>().last()->geometry().right() < row->width());
            for (const int y : {8, 20, 34}) {
                drags.count = 0;
                m_moves = 0;
                drag({middle(strip(), tab(0)).x(), y}, {60, 4});
                QVERIFY2(drags.count > 0, qPrintable(QStringLiteral("%1 %2").arg(width).arg(y)));
                QCOMPARE(m_moves, 0);
                drag({emptyPart().center().x(), y}, {60, 4});
                QCOMPARE(m_moves, 1);
            }
        }
    }

    // A shell that leaves the title row to Basecamp, as today's, is moved by all
    // of it.
    void basecampsRowIsAsWideAsTheWindow()
    {
        m_window = std::make_unique<QMainWindow>();
        m_window->setCentralWidget(new QWidget);
        m_window->resize(1280, 800);
        QCOMPARE(basecampsRow()->width(), 1280);
        delete m_window->takeCentralWidget();
        m_window.reset();
    }

    // As a title bar: at once, and inside the bar too, where its view reacts to
    // the pointer. What is dragged before the system takes over is lost.
    void theWindowFollowsAfterAFewPixels_data()
    {
        QTest::addColumn<QString>("cover");
        for (const char* cover : {"none", "consent", "onboarding"}) QTest::newRow(cover) << QString::fromLatin1(cover);
    }
    void theWindowFollowsAfterAFewPixels()
    {
        QFETCH(QString, cover);
        OPEN(cover == QLatin1String("onboarding"));
        if (cover == QLatin1String("consent")) QVERIFY(ask(cover));
        QWindow* window = m_window->windowHandle();
        const QPoint from = emptyPart().center();
        for (const QPoint towards : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)}) {
            SystemWindow system(window);
            QTest::mouseMove(window, from - towards);
            QTest::mouseMove(window, from);
            QTest::mousePress(window, Qt::LeftButton, {}, from);
            // A click with an unsteady hand.
            QTest::mouseMove(window, from + towards * 2);
            QCOMPARE(system.moves, 0);
            // Let go where nobody told us: the window sticks to no pointer.
            const QPointF away = from + towards * 30;
            QMouseEvent loose(QEvent::MouseMove, away, m_window->mapToGlobal(away), Qt::NoButton, Qt::NoButton, {});
            QCoreApplication::sendEvent(m_window.get(), &loose);
            QCOMPARE(system.moves, 0);
            QTest::mouseMove(window, from + towards * 5);
            QCOMPARE(system.moves, 1);
            QTest::mouseMove(window, from + towards * 9);
            QCOMPARE(system.moves, 1);
            QTest::mouseRelease(window, Qt::LeftButton, {}, from);
        }
    }

    // The release of a press on the bar can get lost, to a window manager that
    // took the pointer. The next drag is still where it begins.
    void aLostReleaseMovesNothing_data()
    {
        QTest::addColumn<QString>("where");
        for (const char* where : {"tab", "plus", "page"}) QTest::newRow(where) << QString::fromLatin1(where);
    }
    void aLostReleaseMovesNothing()
    {
        QFETCH(QString, where);
        OPEN();
        QWindow* window = m_window->windowHandle();
        auto* plus = bar()->property("newTabItem").value<QQuickItem*>();
        const QPointF from = where == QLatin1String("page") ? QPoint(600, 400)
            : middle(strip(), where == QLatin1String("tab") ? tab(0) : plus);
        SystemWindow system(window);
        const auto send = [&](QEvent::Type type, const QPointF& at, Qt::MouseButton button) {
            QMouseEvent event(type, at, m_window->mapToGlobal(at), button, Qt::LeftButton, {});
            QCoreApplication::sendEvent(window, &event);
        };
        send(QEvent::MouseButtonPress, emptyPart().center(), Qt::LeftButton);
        send(QEvent::MouseButtonPress, from, Qt::LeftButton);
        send(QEvent::MouseMove, from + QPointF(0, 30), Qt::NoButton);
        QCOMPARE(system.moves, 0);
        QTest::mouseRelease(window, Qt::LeftButton, {}, from.toPoint());
    }

    void aDoubleClickMaximises()
    {
        OPEN();
        const auto twice = [this](const QPoint& at, Qt::MouseButton button = Qt::LeftButton) {
            QTest::mouseClick(m_window->windowHandle(), button, {}, at);
            QTest::mouseDClick(m_window->windowHandle(), button, {}, at);
            QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
        };
        twice(middle(strip(), tab(0)));
        QVERIFY(!m_window->isMaximized());
        // Nor in the page, near the bar.
        twice({m_window->width() / 2, strip()->height() + 4});
        QVERIFY(!m_window->isMaximized());
        twice(emptyPart().center(), Qt::RightButton);
        QVERIFY(!m_window->isMaximized());
        twice(emptyPart().center());
        QTRY_VERIFY(m_window->isMaximized());
        twice(emptyPart().center());
        QTRY_VERIFY(!m_window->isMaximized());
    }

    // One double click is one, wherever it lands: a cover passes it on to its
    // parents, and Basecamp's own row on macOS, over the bar's upper part,
    // sends the shell a copy.
    void aDoubleClickCountsOnce_data()
    {
        QTest::addColumn<QString>("cover");
        QTest::addColumn<bool>("underARow");
        for (const char* cover : {"none", "consent", "onboarding"}) {
            QTest::addRow("%s", cover) << QString::fromLatin1(cover) << false;
            QTest::addRow("%s, under Basecamp's row", cover) << QString::fromLatin1(cover) << true;
        }
    }
    void aDoubleClickCountsOnce()
    {
        QFETCH(QString, cover);
        QFETCH(bool, underARow);
        OPEN(cover == QLatin1String("onboarding"));
        if (cover == QLatin1String("consent")) QVERIFY(ask(cover));
        QTest::qWait(200);
        const auto row = underARow ? basecampsRow() : nullptr;
        // Away from the corner: restored, it is no longer under the pointer.
        m_window->move(100, 60);
        struct Changes : QObject
        {
            int count = 0;
            bool eventFilter(QObject*, QEvent* event) override
            {
                count += event->type() == QEvent::WindowStateChange;
                return false;
            }
        } changes;
        m_window->installEventFilter(&changes);
        const auto twice = [&](int x, int y) {
            changes.count = 0;
            click({x, y});
            QTest::mouseDClick(m_window->windowHandle(), Qt::LeftButton, {}, {x, y});
            QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
            return changes.count;
        };
        for (const int y : {14, 34}) {
            QCOMPARE(twice(emptyPart().center().x(), y), 1);
            QVERIFY(m_window->isMaximized());
            QCOMPARE(twice(emptyPart().center().x(), y), 1);
            QVERIFY(!m_window->isMaximized());
            // A tab is no title bar, unless something covers it.
            QCOMPARE(twice(middle(strip(), tab(0)).x(), y), cover == QLatin1String("none") ? 0 : 1);
            m_window->showNormal();
        }
    }

    // However many tabs, some of the bar is left to take the window by.
    void aFullBarCanStillBeDragged()
    {
        OPEN(false, QSize(390, 700));
        QObject* frame = m_host->backend.frame();
        for (const char* section : {"settings", "app_manager", "package_manager", "workspace"})
            QMetaObject::invokeMethod(frame, "go", Q_ARG(QString, QLatin1String(section)));
        auto* plus = bar()->property("newTabItem").value<QQuickItem*>();
        click(middle(strip(), plus));
        QTRY_VERIFY(tab(3));
        // As narrow as a phone the tabs need the room more: the last is whole,
        // with its ×, once the bar has scrolled to it.
        const auto* view = bar()->property("viewItem").value<QQuickItem*>();
        QTest::qWait(500);
        const qreal end = tab(3)->mapToItem(view, {tab(3)->width(), 0}).x();
        QVERIFY2(end <= view->width() + 0.5, qPrintable(QString::number(end - view->width())));
        QVERIFY(!bar()->property("scrollRightItem").value<QQuickItem*>()->isVisible());
        QVERIFY2(emptyPart().width() >= 10, qPrintable(QString::number(emptyPart().width())));
        drag(emptyPart().center(), {0, 60});
        QCOMPARE(m_moves, 1);
        m_window->resize(700, 700);
        QTRY_VERIFY2(emptyPart().width() >= 40, qPrintable(QString::number(emptyPart().width())));
    }

    // As with a system's title bar, the page keeps the keyboard, and the
    // shell's keys work on: none does while the focus is outside the shell.
    void theTitleRowLeavesTheKeyboard()
    {
        OPEN();
        QQuickWidget* page = view("basecampium.newTabView");
        QVERIFY(page && page->isVisible());
        m_window->activateWindow();
        page->setFocus();
        QTRY_COMPARE(QApplication::focusWidget(), page);
        drag(emptyPart().center(), {80, 40});
        QCOMPARE(QApplication::focusWidget(), page);
        // A tab takes it, for the arrow keys.
        click(middle(strip(), tab(0)));
        QCOMPARE(QApplication::focusWidget(), strip());
        if (kSystemButtons) return;
        page->setFocus();
        click(middle("windowButtons.maximize"));
        QTRY_VERIFY(m_window->isMaximized());
        QCOMPARE(QApplication::focusWidget(), page);
        // Nor does it look as if the button had it.
        QVERIFY(!buttons()->rootObject()->findChild<QQuickItem*>("windowButtons.maximize")->hasActiveFocus());
    }

    // As the mouse: a finger too moves the window, but not from a tab, which it
    // picks. With a question open too.
    void aFingerDragsTheWindow()
    {
        if (kSystemButtons) QSKIP("Macs have no touch screen");
        OPEN();
        std::unique_ptr<QPointingDevice> finger(QTest::createTouchDevice());
        QWindow* window = m_window->windowHandle();
        const auto pull = [&](const QPoint& from, const QPoint& by) {
            SystemWindow system(window);
            QTest::touchEvent(window, finger.get()).press(0, from, window);
            for (int step = 1; step <= 4; ++step)
                QTest::touchEvent(window, finger.get()).move(0, from + by * step / 4, window);
            QTest::touchEvent(window, finger.get()).release(0, from + by, window);
            m_moves += system.moves;
        };
        pull(emptyPart().center(), {80, 40});
        QCOMPARE(m_moves, 1);
        pull(middle(strip(), tab(0)), {80, 0});
        QCOMPARE(m_moves, 1);
        QSignalSpy newTabs(strip()->rootObject(), SIGNAL(newTabRequested()));
        pull(middle(strip(), bar()->property("newTabItem").value<QQuickItem*>()), {});
        QTRY_COMPARE(newTabs.size(), 1);
        QVERIFY(ask(QStringLiteral("install")));
        pull(emptyPart().center(), {80, 40});
        QCOMPARE(m_moves, 2);
    }

    // Until the onboarding is done, the window moves, grows and closes, and
    // that is all: no tab and no + leads past it.
    void theOnboardingLeavesOnlyTheTitleRow()
    {
        OPEN(true);
        drag(emptyPart().center(), {80, 40});
        QCOMPARE(m_moves, 1);

        QSignalSpy newTabs(strip()->rootObject(), SIGNAL(newTabRequested()));
        QSignalSpy picked(strip()->rootObject(), SIGNAL(tabClicked(QString)));
        QVERIFY(newTabs.isValid() && picked.isValid());
        auto* plus = bar()->property("newTabItem").value<QQuickItem*>();
        for (const QPoint& at : {middle(strip(), plus), middle(strip(), tab(0))}) {
            QVERIFY(m_window->childAt(at) != strip());
            click(at);
        }
        QTest::qWait(50);
        QCOMPARE(newTabs.size() + picked.size(), 0);
        QTest::mouseDClick(m_window->windowHandle(), Qt::LeftButton, {}, emptyPart().center());
        QTRY_VERIFY(m_window->isMaximized());
        if (kSystemButtons) return;
        click(middle("windowButtons.maximize"));
        QTRY_VERIFY(!m_window->isMaximized());
        click(middle("windowButtons.close"));
        QTRY_VERIFY(!m_window->isVisible());
    }

    // A window closed on a question answers it no, once, whether by our
    // button or by the system's keys; it never takes the offer.
    void closingAnswersNo_data()
    {
        QTest::addColumn<QString>("what");
        QTest::addColumn<QString>("by");
        for (const char* what : {"install", "consent", "uninstall", "unload", "upgrade"})
            for (const char* by : {"our button", "the red button", "the system"})
                if (!kSystemButtons || by != QLatin1String("our button"))
                    QTest::addRow("%s, %s", what, by) << QString::fromLatin1(what) << QString::fromLatin1(by);
    }
    void closingAnswersNo()
    {
        QFETCH(QString, what);
        QFETCH(QString, by);
        OPEN();
        QPointer<QObject> dialog = ask(what);
        QVERIFY(dialog);
        QTest::qWait(200);
        const auto row = by == QLatin1String("the red button") ? basecampsRow() : nullptr;
        if (row) click(row->findChild<QPushButton*>()->geometry().center());
        else if (by == QLatin1String("our button")) click(middle("windowButtons.close"));
        else m_window->close();
        QTRY_VERIFY(!m_window->isVisible());
        QTRY_COMPARE(m_host->backend.said, QStringList{"no"});
        QTRY_VERIFY(dialog && !dialog->property("visible").toBool());
        // Back from the tray: nothing is asked, and nothing more was said.
        m_window->show();
        QTest::qWait(200);
        QVERIFY(!dialog->property("visible").toBool());
        QCOMPARE(m_host->backend.said, QStringList{"no"});
    }

    // A close the window doesn't follow, as in full screen on macOS, leaves
    // the question.
    void aWindowThatStaysKeepsItsQuestion()
    {
        OPEN();
        QObject* dialog = ask(QStringLiteral("consent"));
        QVERIFY(dialog);
        class Stay : public QObject
        {
            bool eventFilter(QObject*, QEvent* event) override
            {
                if (event->type() != QEvent::Close) return false;
                event->ignore();
                return true;
            }
        } stay;
        m_window->installEventFilter(&stay);
        m_window->close();
        QTest::qWait(300);
        QVERIFY(m_window->isVisible());
        QVERIFY(dialog->property("visible").toBool());
        // Nor does it make an answer of the next hiding.
        m_window->hide();
        m_window->show();
        QVERIFY(dialog->property("visible").toBool());
        QCOMPARE(m_host->backend.said, QStringList());
    }

    // The no is to what was asked, not to what it brings up.
    void whatANoBringsUpStays()
    {
        OPEN();
        QObject* dialog = ask(QStringLiteral("unload"));
        QVERIFY(dialog);
        QPointer<QObject> next;
        m_host->backend.onNo = [&] { next = ask(QStringLiteral("install")); };
        m_window->close();
        QTRY_VERIFY(next);
        m_window->show();
        QTest::qWait(300);
        QVERIFY(!dialog->property("visible").toBool());
        QVERIFY(next->property("visible").toBool());
        QCOMPARE(m_host->backend.said, QStringList{"no"});
    }

    // Basecamp hides and shows a window to bring it back, minimised or behind
    // others: by the tray, a link or a second start.
    void aWindowBroughtBackKeepsItsQuestion_data() { askingRows(); }
    void aWindowBroughtBackKeepsItsQuestion()
    {
        QFETCH(QString, what);
        OPEN();
        // Nothing asked, nothing said.
        m_window->close();
        QTRY_VERIFY(!m_window->isVisible());
        m_window->show();
        QCOMPARE(m_host->backend.said, QStringList());
        QObject* dialog = ask(what);
        QVERIFY(dialog);
        m_window->showMinimized();
        QTRY_VERIFY(m_window->isMinimized());
        m_window->setWindowState(m_window->windowState() & ~Qt::WindowMinimized);
        m_window->hide();
        m_window->show();
        QTest::qWait(300);
        QVERIFY(dialog->property("visible").toBool());
        QCOMPARE(m_host->backend.said, QStringList());
    }

    // Moving or growing the window under a question leaves it as it is.
    void movingLeavesTheQuestion_data() { askingRows(); }
    void movingLeavesTheQuestion()
    {
        QFETCH(QString, what);
        OPEN();
        QObject* dialog = ask(what);
        QVERIFY(dialog);
        QTest::qWait(200);
        const QString title = dialog->property("title").toString();
        QVERIFY(!title.isEmpty());
        drag(emptyPart().center(), {80, 40});
        QCOMPARE(m_moves, 1);
        // The tabs under it too: all the row is the window's then.
        drag(middle(strip(), tab(0)), {80, 40});
        QCOMPARE(m_moves, 2);
        for (bool maximized : {true, false}) {
            QTest::mouseDClick(m_window->windowHandle(), Qt::LeftButton, {}, emptyPart().center());
            QTRY_COMPARE(m_window->isMaximized(), maximized);
        }
        if (!kSystemButtons) {
            click(middle("windowButtons.maximize"));
            QTRY_VERIFY(m_window->isMaximized());
            click(middle("windowButtons.maximize"));
            QTRY_VERIFY(!m_window->isMaximized());
            click(middle("windowButtons.minimize"));
            QTRY_VERIFY(m_window->isMinimized());
            m_window->showNormal();
        }
        QTest::qWait(200);
        QVERIFY(dialog->property("visible").toBool());
        QCOMPARE(dialog->property("title").toString(), title);
        QCOMPARE(m_host->backend.said, QStringList());
    }

    // In a low window a dialog's own controls lie on the title row: a click is
    // theirs.
    void aClickOnACoverIsItsOwn()
    {
        OPEN(true);
        const QPoint at = middle(strip(), tab(0));
        QWidget* cover = m_window->childAt(at);
        QVERIFY(cover && cover != strip());
        struct Clicks : QObject
        {
            int presses = 0, releases = 0;
            bool eventFilter(QObject*, QEvent* event) override
            {
                presses += event->type() == QEvent::MouseButtonPress;
                releases += event->type() == QEvent::MouseButtonRelease;
                return false;
            }
        } clicks;
        cover->installEventFilter(&clicks);
        click(at);
        QVERIFY(clicks.presses > 0 && clicks.releases > 0);
    }

    // Each edge the system doesn't have resizes the window, but not a
    // maximised one's.
    void theEdgesResize()
    {
        OPEN();
#ifdef Q_OS_LINUX
        const int right = m_window->width() - 1, bottom = m_window->height() - 1;
        const QList<QPair<QPoint, Qt::Edges>> all{
            {{1, bottom / 2}, Qt::LeftEdge}, {{right - 1, bottom / 2}, Qt::RightEdge},
            {{right / 2, 1}, Qt::TopEdge}, {{right / 2, bottom - 1}, Qt::BottomEdge},
            {{1, 1}, Qt::LeftEdge | Qt::TopEdge}, {{right - 1, 1}, Qt::RightEdge | Qt::TopEdge},
            {{1, bottom - 1}, Qt::LeftEdge | Qt::BottomEdge}, {{right - 1, bottom - 1}, Qt::RightEdge | Qt::BottomEdge}};
        for (const auto& [at, edge] : all) {
            m_resizes.clear();
            drag(at, {5, 5});
            QCOMPARE(m_resizes, QList<Qt::Edges>{edge});
        }
        m_window->showMaximized();
        QTRY_VERIFY(m_window->isMaximized());
        m_resizes.clear();
        drag({1, bottom / 2}, {5, 5});
        QCOMPARE(m_resizes, QList<Qt::Edges>());
#else
        QSKIP("the system's own");
#endif
    }

    // Only a window that is all the shell's gives up its title bar.
    void aWindowThatHoldsMoreKeepsItsTitleBar()
    {
        makeHost();
        QWidget outer;
        auto* layout = new QVBoxLayout(&outer);
        QWidget* shell = m_view->createShell(m_host.get());
        layout->addWidget(new QWidget);
        auto* holder = new QWidget;
        (new QVBoxLayout(holder))->addWidget(shell);
        layout->addWidget(holder, 1);
        outer.show();
        QVERIFY(!(outer.windowFlags() & Qt::FramelessWindowHint));
        auto* unused = outer.findChild<QQuickWidget*>(QStringLiteral("basecampium.windowButtonsView"));
        QVERIFY(!unused || unused->isHidden());
        QCOMPARE(outer.findChildren<QWidget*>(QStringLiteral("basecampium.windowEdge")).size(), 0);
        m_view->destroyShell(shell);
    }
};

QTEST_MAIN(BasecampiumWindowTest)
#include "basecampium_window_test.moc"
