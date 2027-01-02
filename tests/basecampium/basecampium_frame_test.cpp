// Basecampium's frame on its own, bound to Basecamp's frame service (a real
// FrameService on a fake host, tests/fake_frame_host.h), with no core, as
// legacy_frame_test drives Legacy's: a tab for each open app and for the New
// tab, Settings and the other sections from when they first show, the tab of
// what shows marked; a click on a tab asks Basecamp to show it, its × to close
// it; and each app's view, its stopped panel and Settings show where Basecamp
// says. Its QML contexts carry shell-preview's fixture backend, for the New
// tab's `backend.home`.

#include "BasecampiumFrame.h"
#include "FixtureBackend.h"
#include "FrameClient.h"
#include "ShellViews.h"
#include "ShortcutBridge.h"
#include "fake_frame_host.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QQmlListReference>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWidget>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QtTest/QtTest>
#include <utility>

namespace {

QJsonObject fixture()
{
    QFile file(QStringLiteral(PREVIEW_FIXTURE));
    if (!file.open(QIODevice::ReadOnly)) qFatal("no fixture at %s", PREVIEW_FIXTURE);
    return QJsonDocument::fromJson(file.readAll()).object();
}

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

// An app with a text field, the focus in it, and shortcuts of its own that
// write in it.
QQuickWidget* appWithKeys(const QStringList& keys = {},
                          const QString& kind = "Shortcut { sequence: \"%1\"; onActivated: field.text += \"%1 \" }\n")
{
    QString qml = QStringLiteral("import QtQuick\nimport QtQuick.Controls.Basic\n"
                                 "Item { TextInput { id: field; objectName: \"field\"; focus: true }\n");
    for (const QString& key : keys) qml += kind.arg(key);
    auto* view = new QQuickWidget;
    view->setSource(QUrl(QStringLiteral("data:text/plain,") + (qml + QLatin1Char('}')).toUtf8().toPercentEncoding()));
    return view;
}
QString written(QWidget* app)
{
    return findIn(qobject_cast<QQuickWidget*>(app), QStringLiteral("field"))->property("text").toString();
}

// The warnings said while it is there.
class Warnings {
public:
    Warnings() { s_said.clear(); s_before = qInstallMessageHandler(&Warnings::hear); }
    ~Warnings() { qInstallMessageHandler(s_before); }
    QStringList said() const { return s_said; }

private:
    static void hear(QtMsgType type, const QMessageLogContext& context, const QString& text)
    {
        // The offscreen platform's own.
        if (text.contains(QLatin1String("propagateSizeHints"))) return;
        if (type >= QtWarningMsg && type != QtInfoMsg) s_said << text;
        else s_before(type, context, text);
    }
    static inline QStringList s_said;
    static inline QtMessageHandler s_before = nullptr;
};

// The app side's hot-reload view as the shell sees it: it replaces its
// QQuickWidget on every save, and says so.
class ReloadingView : public QWidget {
    Q_OBJECT
public:
    QQuickWidget* view = nullptr;
    void load(QQuickWidget* next)
    {
        delete std::exchange(view, next);
        next->setParent(this);
        next->setGeometry(rect());
        next->show();
        emit viewReplaced(next);
    }

signals:
    void viewReplaced(QQuickWidget* view);

protected:
    void resizeEvent(QResizeEvent*) override
    {
        if (view) view->setGeometry(rect());
    }
};

struct Shell {
    FixtureBackend backend;
    TestFrame basecamp;
    FrameClient api{basecamp.service.get()};
    ShellViews views;
    QQuickWidget* settings = new QQuickWidget;
    std::unique_ptr<BasecampiumFrame> frame;

    // Not built yet: the frame finds what is open already.
    explicit Shell(bool built = true, const QJsonObject& basecamps = fixture())
        : backend(basecamps)
    {
        basecamp.host->titles = {{"chat_ui", "Chat"}, {"notes_ui", "Notes"}};
        views.setSettings(settings);
        if (built) build();
    }
    void build()
    {
        frame = std::make_unique<BasecampiumFrame>(ShellFrameParts{&api, &views, &backend, nullptr});
        frame->resize(1280, 800);
        frame->show();
    }
    FrameService& service() { return *basecamp.service; }
    QStackedWidget* pages() const { return frame->findChild<QStackedWidget*>("basecampium.pages"); }
    QStackedWidget* workspace() const
    {
        return frame->findChild<QStackedWidget*>("basecampium.workspace");
    }
    QWidget* page(const char* name) const { return frame->findChild<QWidget*>(name); }
    QQuickWidget* tabsView() const { return frame->findChild<QQuickWidget*>("basecampium.tabsView"); }
    QQuickWidget* newTab() const { return frame->findChild<QQuickWidget*>("basecampium.newTabView"); }
    QQuickItem* bar() const { return findIn(tabsView(), "basecampium.tabBar"); }
    QQuickItem* tab(const QString& name) const { return findIn(tabsView(), name); }
    QQuickItem* closeOf(const QString& tabName) const { return part(tab(tabName), "closeItem"); }
    QQuickItem* plus() const { return part(bar(), "newTabItem"); }
    static QQuickItem* part(QQuickItem* item, const char* name)
    {
        return item ? item->property(name).value<QQuickItem*>() : nullptr;
    }
    QList<QQuickItem*> tabItems() const
    {
        QList<QQuickItem*> items;
        const QQmlListReference inBar(bar(), "tabs");
        // The Repeater is among them.
        for (int i = 0; i < inBar.count(); ++i)
            if (inBar.at(i)->property("closable").isValid()) items << qobject_cast<QQuickItem*>(inBar.at(i));
        return items;
    }

    // The tabs' labels, in order, and the marked one's.
    QStringList tabs() const
    {
        QStringList labels;
        for (QQuickItem* tab : tabItems()) labels << tab->property("text").toString();
        return labels;
    }
    // Every marked one's: one, or something is wrong.
    QString marked() const
    {
        QStringList labels;
        for (QQuickItem* tab : tabItems())
            if (tab->property("current").toBool()) labels << tab->property("text").toString();
        return labels.join('|');
    }

    // Where it is drawn, once a frame is: a person clicks what they see,
    // after the tabs are laid out again. QQuickWidget renders offscreen, so
    // the click goes to the widget. False if it isn't there to click.
    bool click(QQuickItem* item, Qt::MouseButton button = Qt::LeftButton) const
    {
        tabsView()->grabFramebuffer();
        if (!item || !item->isVisible() || item->width() <= 0) return false;
        const QPoint centre = item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
        if (!tabsView()->rect().contains(centre)) return false;
        QTest::mouseClick(tabsView(), button, {}, centre);
        return true;
    }

    // A tab by the mouse to where another is drawn, and let go there.
    bool drag(const QString& tabName, const QString& over) const
    {
        QQuickItem* tab = this->tab(tabName);
        QQuickItem* place = this->tab(over);
        if (!tab || !place) return false;
        tabsView()->grabFramebuffer();
        // One dragged before glides to its place.
        const auto atRest = [](QQuickItem* item) {
            return qAbs(item->mapToItem(item->parentItem(), QPointF()).x() - item->x()) < 1;
        };
        if (!QTest::qWaitFor([&] { return atRest(tab) && atRest(place); })) return false;
        const auto centre = [](QQuickItem* item) {
            return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
        };
        const QPoint from = centre(tab);
        const QPoint to = centre(place);
        QTest::mousePress(tabsView(), Qt::LeftButton, {}, from);
        for (int step = 1; step <= 10; ++step) QTest::mouseMove(tabsView(), from + (to - from) * step / 10);
        QTest::mouseRelease(tabsView(), Qt::LeftButton, {}, to);
        return true;
    }

    // As the host has it: the view, then its row; the row goes, then its
    // view and panel, a turn later.
    QWidget* open(const QString& name, QWidget* view = new QQuickWidget)
    {
        views.setView(name, view);
        service().appOpened(name);
        return view;
    }
    QPointer<QWidget> close(const QString& name)
    {
        QPointer<QWidget> view = views.view(name);
        service().appClosed(name);
        views.remove(name);
        if (view) view->deleteLater();
        return view;
    }
    // Basecamp's part of a close asked for: what it was asked to unload goes.
    void unloadAsked()
    {
        for (const QString& call : std::exchange(basecamp.host->calls, {}))
            if (call.startsWith("unload ")) close(call.mid(7));
    }
    // And of a reopen: the app goes, is on its way, and `arrives`.
    void restartAsked()
    {
        for (const QString& call : std::exchange(basecamp.host->calls, {})) {
            if (!call.startsWith("restart ")) continue;
            close(call.mid(8));
            basecamp.host->loading << call.mid(8);
        }
        QCoreApplication::processEvents();
    }
    QWidget* arrives(const QString& name)
    {
        basecamp.host->loading.removeOne(name);
        return open(name);
    }
    // The menu open for a tab, or null.
    QQuickWidget* menuView() const
    {
        auto* view = frame->findChild<QQuickWidget*>("basecampium.tabMenuView");
        return view && view->isVisible() ? view : nullptr;
    }
    QObject* menu() const
    {
        return menuView() ? menuView()->rootObject()->findChild<QObject*>("basecampium.tabMenu.menu") : nullptr;
    }
    // "close", "closeOthers" or "closeAfter".
    QQuickItem* menuItem(const char* name) const
    {
        QObject* open = menu();
        for (int i = 0; open && i < open->property("count").toInt(); ++i) {
            QQuickItem* item = nullptr;
            QMetaObject::invokeMethod(open, "itemAt", Q_RETURN_ARG(QQuickItem*, item), Q_ARG(int, i));
            if (item && item->objectName() == QLatin1String("basecampium.tabMenu.") + QLatin1String(name)) return item;
        }
        return nullptr;
    }
    bool choose(const char* name) const
    {
        QQuickItem* item = menuItem(name);
        if (!item || !item->isEnabled()) return false;
        menuView()->grabFramebuffer();
        QTest::mouseClick(menuView(), Qt::LeftButton, {},
                          item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
        return QTest::qWaitFor([this] { return !menuView(); });
    }
    // The items that apply, as "close closeOthers closeAfter".
    QString offered() const
    {
        QStringList names;
        for (const char* name : {"close", "closeOthers", "closeAfter"})
            if (QQuickItem* item = menuItem(name); item && item->isEnabled()) names << QLatin1String(name);
        return names.join(' ');
    }
    bool openMenu(const QString& tabName) const
    {
        return click(tab(tabName), Qt::RightButton) && QTest::qWaitFor([this] {
            return menu() && menu()->property("opened").toBool();
        });
    }
    // As the core has it: the shortcuts of the view in front, and a person's
    // key through the window, to whatever has the focus.
    std::unique_ptr<ShortcutBridge> bridge;
    bool bindKeys()
    {
        bridge = std::make_unique<ShortcutBridge>(frame.get(), [this] { return frame->viewInFront(); },
                                                  [this] { return frame->viewOver(); });
        QObject::connect(frame.get(), &ShellFrame::viewInFrontChanged, bridge.get(), &ShortcutBridge::rebindDeferred);
        frame->activateWindow();
        return QTest::qWaitForWindowActive(frame.get());
    }
    void press(int key, Qt::KeyboardModifiers modifiers = Qt::ControlModifier) const
    {
        // The bridge reads the view in front a turn later.
        QCoreApplication::processEvents();
        QTest::keyClick(frame->windowHandle(), Qt::Key(key), modifiers);
        QCoreApplication::processEvents();
    }

    void type(const char* text) const
    {
        for (const char* letter = text; *letter; ++letter) QTest::keyClick(frame->windowHandle(), *letter);
    }

    // What shows, each time it changes.
    QList<QWidget*> shown;
    bool watching = false;
    void watch()
    {
        shown.clear();
        if (std::exchange(watching, true)) return;
        const auto note = [this] {
            QWidget* page = pages()->currentWidget();
            shown << (page == workspace() ? workspace()->currentWidget() : page);
        };
        QObject::connect(pages(), &QStackedWidget::currentChanged, pages(), note);
        QObject::connect(workspace(), &QStackedWidget::currentChanged, workspace(), [this, note] {
            if (pages()->currentWidget() == workspace()) note();
        });
    }
};

// What Basecamp keeps from one start to the next.
class Session {
public:
    QString path() const { return m_dir.filePath(QStringLiteral("open-apps.ini")); }
    void start(Shell& shell) const
    {
        for (const char* name : {"chat_ui", "notes_ui", "calc_ui", "link_ui"})
            shell.basecamp.host->launcher << QVariantMap{{"name", name}};
        shell.service().keepOpenApps(std::make_unique<OpenAppsStore>(path()));
        shell.build();
    }
    // The first start, past what a start waits for.
    void begin(Shell& shell) const
    {
        start(shell);
        shell.basecamp.host->appsKnown();
        QCoreApplication::processEvents();
    }

private:
    QTemporaryDir m_dir;
};

} // namespace

class BasecampiumFrameTest : public QObject {
    Q_OBJECT

private slots:
    // The style the shell's plugin sets: macOS's own warns of what Logos.Controls
    // draws, and the tests count warnings.
    void initTestCase() { qputenv("QT_QUICK_CONTROLS_STYLE", "Basic"); }

    // The New tab, marked, shows Home's Welcome page; the core's shortcuts
    // bind to it (Ctrl+K, search).
    void itStartsOnTheNewTab()
    {
        Shell shell;
        QVERIFY2(shell.tabsView()->errors().isEmpty(), qPrintable(shell.tabsView()->errors().value(0).toString()));
        QVERIFY2(shell.newTab()->errors().isEmpty(), qPrintable(shell.newTab()->errors().value(0).toString()));
        QCOMPARE(shell.tabs(), QStringList{"New tab"});
        QCOMPARE(shell.marked(), QString("New tab"));
        QCOMPARE(shell.pages()->currentWidget(), shell.workspace());
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());
        QVERIFY(findIn(shell.newTab(), "welcomePage.page"));
        QCOMPARE(shell.frame->viewInFront(), shell.newTab());
        QCOMPARE(shell.frame->contentArea(), shell.pages());
        // As tall as its tabs.
        QVERIFY(shell.tabsView()->height() > 0);
        QCOMPARE(shell.tabsView()->height(), qCeil(shell.tabsView()->rootObject()->property("implicitHeight").toReal()));
    }

    // Each open app has a tab with its icon and title, in the order they
    // opened; the one in front is marked and shows. One without an icon, or
    // with one that can't be read, has its title alone.
    void eachOpenAppHasATab()
    {
        QTemporaryDir dir;
        QImage icon(16, 16, QImage::Format_RGB32);
        icon.fill(Qt::red);
        QVERIFY(icon.save(dir.filePath("icon.png")));
        const QString url = QUrl::fromLocalFile(dir.filePath("icon.png")).toString() + "?v=1";
        Shell shell;
        shell.basecamp.host->icons.insert("chat_ui", url);
        shell.basecamp.host->icons.insert("calc_ui", "file:///not/there.png?v=1");
        QWidget* chat = shell.open("chat_ui");
        QWidget* notes = shell.open("notes_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes"}));
        QCOMPARE(shell.marked(), QString("Notes"));
        QCOMPARE(shell.workspace()->currentWidget(), notes);
        QVERIFY(shell.service().bringToFront("chat_ui"));
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(shell.workspace()->currentWidget(), chat);

        QQuickItem* tab = shell.tab("basecampium.tab.chat_ui");
        QCOMPARE(tab->property("iconSource").toUrl(), QUrl(url));
        QVERIFY(Shell::part(tab, "iconItem")->isVisible());
        shell.open("calc_ui");
        for (const char* name : {"basecampium.tab.notes_ui", "basecampium.tab.calc_ui"}) {
            tab = shell.tab(name);
            QTRY_VERIFY(!Shell::part(tab, "iconItem")->isVisible());
            QVERIFY(Shell::part(tab, "labelItem")->isVisible());
        }
    }

    // + shows the Welcome page as a tab, last; again, the same tab. What
    // opens over it takes its place, an app that is open already too; a tab
    // picked beside it leaves it there.
    void thePlusShowsTheNewTab()
    {
        Shell shell;
        shell.open("chat_ui");
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "New tab"}));
        QCOMPARE(shell.marked(), QString("New tab"));
        QCOMPARE(shell.service().front(), QString());
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());

        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "New tab"}));
        QCOMPARE(shell.marked(), QString("Chat"));
        // Last as it is new; from then on in its place, also as another opens.
        shell.open("calc_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "New tab", "calc_ui"}));
        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "New tab", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("New tab"));

        QVERIFY(shell.service().open("notes_ui"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("Notes"));
        shell.open("notes_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("Notes"));

        QVERIFY(shell.click(shell.plus()));
        QVERIFY(shell.service().open("chat_ui"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("Chat"));
    }

    // As Legacy's sidebar has them, and said by a screen reader.
    void aSectionsTabHasItsNameAndIcon()
    {
        Shell shell;
        const auto said = [](QQuickItem* item) {
            return QQmlProperty::read(item, "Accessible.name", qmlContext(item)).toString();
        };
        QCOMPARE(said(shell.bar()), QString("Open apps"));
        QCOMPARE(said(shell.plus()), QString("New tab"));
        const struct { const char* section; const char* name; const char* icon; } sections[] = {
            {"workspace", "New tab", "tent"},
            {"app_manager", "Applications", "dashboard"},
            {"package_manager", "Package Manager", "module"},
            {"settings", "Settings", "settings"},
        };
        for (const auto& expected : sections) {
            QVERIFY(shell.service().go(expected.section));
            QQuickItem* tab = shell.tabItems().last();
            QCOMPARE(shell.marked(), QString(expected.name));
            QCOMPARE(said(tab), QString(expected.name));
            const QString file = QFileInfo(tab->property("iconSource").toUrl().path()).baseName();
            QVERIFY2(file.contains(QLatin1String(expected.icon)), qPrintable(file));
        }
        QCOMPARE(said(shell.closeOf("basecampium.tab.settings")), QString("Close Settings"));
        shell.open("chat_ui");
        QCOMPARE(said(shell.tab("basecampium.tab.chat_ui")), QString("Chat"));
    }

    // An app that doesn't come leaves the New tab it was opened from.
    void theNewTabStaysIfTheAppDoesntCome()
    {
        Shell shell;
        QVERIFY(shell.service().open("notes_ui"));
        shell.service().appFailed("notes_ui");
        QCOMPARE(shell.tabs(), QStringList{"New tab"});
        QCOMPARE(shell.marked(), QString("New tab"));
    }

    // × and a middle click ask Basecamp; the tab goes once the app has, and
    // the next one shows, else the one before. Until then, or if the person
    // says no, all stays as it is.
    void closingATabClosesItsApp()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        QWidget* notes = shell.open("notes_ui");
        shell.open("calc_ui");
        QVERIFY(shell.service().bringToFront("notes_ui"));

        QVERIFY(shell.click(shell.closeOf("basecampium.tab.notes_ui")));
        QCOMPARE(shell.basecamp.host->calls, QStringList{"unload notes_ui"});
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("Notes"));
        QCOMPARE(shell.workspace()->currentWidget(), notes);

        shell.unloadAsked();
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "calc_ui"}));
        QCOMPARE(shell.workspace()->indexOf(notes), -1);
        QCOMPARE(shell.marked(), QString("calc_ui"));
        QCOMPARE(shell.service().front(), QString("calc_ui"));

        QVERIFY(shell.click(shell.tab("basecampium.tab.calc_ui"), Qt::MiddleButton));
        QCOMPARE(shell.basecamp.host->calls, QStringList{"unload calc_ui"});
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(shell.service().front(), QString("chat_ui"));
        QCOMPARE(shell.workspace()->currentWidget(), chat);
    }

    // One behind the tab that shows goes alone.
    void closingAnotherTabKeepsWhatShows()
    {
        Shell shell;
        shell.open("chat_ui");
        QWidget* notes = shell.open("notes_ui");
        shell.watch();
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.chat_ui")));
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"Notes"});
        QCOMPARE(shell.shown, QList<QWidget*>());
        QCOMPARE(shell.workspace()->currentWidget(), notes);

        QVERIFY(shell.service().go("settings"));
        shell.watch();
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.notes_ui")));
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"Settings"});
        QCOMPARE(shell.marked(), QString("Settings"));
        QCOMPARE(shell.shown, QList<QWidget*>());
    }

    // The window is never without a tab: the last one closed leaves the New
    // tab, which has no × while it is the only one.
    void theLastTabLeavesTheNewTab()
    {
        Shell shell;
        shell.open("chat_ui");
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.chat_ui")));
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"New tab"});
        QCOMPARE(shell.marked(), QString("New tab"));
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());
        QVERIFY(!shell.closeOf("basecampium.newTab")->isVisible());
        QVERIFY(shell.click(shell.tab("basecampium.newTab"), Qt::MiddleButton));
        QCOMPARE(shell.tabs(), QStringList{"New tab"});

        QVERIFY(shell.service().go("settings"));
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.settings")));
        QCOMPARE(shell.tabs(), QStringList{"New tab"});
        QCOMPARE(shell.service().section(), QString("workspace"));
    }

    // The New tab closes as any other.
    void theNewTabCloses()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        QVERIFY(shell.click(shell.plus()));
        QVERIFY(shell.click(shell.closeOf("basecampium.newTab")));
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(shell.workspace()->currentWidget(), chat);
        QCOMPARE(shell.basecamp.host->calls, QStringList());
    }

    // Settings and a section's app close as tabs do, the neighbour showing.
    // They are Basecamp's own: the app stays loaded, there when the section
    // shows again.
    void aSectionsTabCloses()
    {
        Shell shell;
        const QString packages = sectionApp(ShellSection::PackageManager);
        QWidget* chat = shell.open("chat_ui");
        QVERIFY(shell.service().go("package_manager"));
        QWidget* view = shell.open(packages);
        QVERIFY(shell.service().go("settings"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Package Manager", "Settings"}));
        shell.basecamp.host->calls.clear();

        QVERIFY(shell.click(shell.closeOf("basecampium.tab.settings")));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Package Manager"}));
        QCOMPARE(shell.marked(), QString("Package Manager"));
        QCOMPARE(shell.pages()->currentWidget(), view);
        QVERIFY(shell.click(shell.tab("basecampium.tab.package_manager"), Qt::MiddleButton));
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(shell.workspace()->currentWidget(), chat);
        QCOMPARE(shell.basecamp.host->calls, QStringList());
        QVERIFY(shell.service().isOpen(packages));

        QVERIFY(shell.service().go("package_manager"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Package Manager"}));
        QCOMPARE(shell.pages()->currentWidget(), view);
    }

    // One closed before its app came doesn't come back with the app.
    void aSectionClosedWhileItsAppComesStaysClosed()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        QVERIFY(shell.service().go("app_manager"));
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.app_manager")));
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        shell.open(sectionApp(ShellSection::AppManager));
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QCOMPARE(shell.workspace()->currentWidget(), chat);
    }

    // With another app on its way, another tab closes and it still shows; it
    // closes too, and its neighbour shows.
    void closingWhatShowsWhileAnAppComes()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        shell.open("notes_ui");
        QVERIFY(shell.service().open("calc_ui"));
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.notes_ui")));
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("calc_ui"));
        QCOMPARE(shell.workspace()->currentWidget(), shell.page("basecampium.waitingApp"));
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.calc_ui")));
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(shell.workspace()->currentWidget(), chat);
    }

    // A stopped app closes as any other.
    void aStoppedAppCloses()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        shell.open("notes_ui");
        QPointer<QWidget> panel = new QWidget;
        shell.views.setStoppedPanel("notes_ui", panel);
        shell.service().appStopped("notes_ui");
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.notes_ui")));
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QCOMPARE(shell.workspace()->currentWidget(), chat);
        QCOMPARE(shell.workspace()->indexOf(panel), -1);
    }

    // A right click opens a tab's menu where it was, with what applies to it;
    // the tab isn't chosen. Escape closes it, and the keys go back to the tab
    // bar, which has them since the click.
    void aTabHasAMenu()
    {
        Shell shell;
        shell.open("chat_ui");
        shell.open("notes_ui");
        shell.frame->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(shell.frame.get()));
        QVERIFY(shell.openMenu("basecampium.tab.chat_ui"));
        QCOMPARE(shell.marked(), QString("Notes"));
        QCOMPARE(shell.offered(), QString("close closeOthers closeAfter"));
        QCOMPARE(shell.menuView()->geometry(), shell.frame->rect());
        // Not the size of the tab bar's own view.
        QQuickItem* tab = shell.tab("basecampium.tab.chat_ui");
        const QPointF click = shell.tabsView()->mapTo(shell.frame.get(),
            tab->mapToScene(QPointF(tab->width() / 2, tab->height() / 2)));
        QVERIFY(qAbs(shell.menu()->property("x").toReal() - click.x()) <= 1);
        QVERIFY(qAbs(shell.menu()->property("y").toReal() - click.y()) <= 1);
        QVERIFY(shell.menu()->property("height").toReal() > shell.tabsView()->height());

        QTest::keyClick(shell.menuView(), Qt::Key_Escape);
        QTRY_VERIFY(!shell.menuView());
        QCOMPARE(QApplication::focusWidget(), shell.tabsView());
        // As after any click: without the keyboard's focus ring.
        QVERIFY(!shell.tab("basecampium.tab.notes_ui")->property("visualFocus").toBool());
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes"}));

        // The last tab has none after it; the New tab alone has nothing.
        QVERIFY(shell.openMenu("basecampium.tab.notes_ui"));
        QCOMPARE(shell.offered(), QString("close closeOthers"));
        QTest::keyClick(shell.menuView(), Qt::Key_Escape);
        QTRY_VERIFY(!shell.menuView());
        Shell empty;
        QVERIFY(empty.openMenu("basecampium.newTab"));
        QCOMPARE(empty.offered(), QString());
    }

    // While it is open its keys aren't an app's, nor the frame's.
    void theMenuHasTheKeys()
    {
        Shell shell;
        QVERIFY(shell.bindKeys());
        QWidget* chat = shell.open("chat_ui", appWithKeys({"Escape", "Ctrl+S"}));
        shell.press(Qt::Key_Escape, Qt::NoModifier);
        QCOMPARE(written(chat), QString("Escape "));
        QVERIFY(shell.openMenu("basecampium.tab.chat_ui"));
        shell.press(Qt::Key_S);
        shell.press(Qt::Key_T);
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QVERIFY(shell.menuView());
        shell.press(Qt::Key_Escape, Qt::NoModifier);
        QTRY_VERIFY(!shell.menuView());
        QCOMPARE(written(chat), QString("Escape "));
        shell.press(Qt::Key_S);
        QCOMPARE(written(chat), QString("Escape Ctrl+S "));
    }

    // Close asks Basecamp, as × does.
    void theMenuClosesItsTab()
    {
        Shell shell;
        shell.open("chat_ui");
        QWidget* notes = shell.open("notes_ui");
        QVERIFY(shell.openMenu("basecampium.tab.chat_ui"));
        QVERIFY(shell.choose("close"));
        QCOMPARE(shell.basecamp.host->calls, QStringList{"unload chat_ui"});
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes"}));
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"Notes"});
        QCOMPARE(shell.workspace()->currentWidget(), notes);
    }

    // The others, sections and the New tab among them; the one kept shows at
    // once, and none of the others on the way.
    void theMenuClosesTheOtherTabs()
    {
        Shell shell;
        shell.open("chat_ui");
        QWidget* notes = shell.open("notes_ui");
        shell.open("calc_ui");
        QVERIFY(shell.service().go("settings"));
        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui", "Settings", "New tab"}));
        shell.basecamp.host->calls.clear();
        shell.watch();

        QVERIFY(shell.openMenu("basecampium.tab.notes_ui"));
        QVERIFY(shell.choose("closeOthers"));
        QCOMPARE(shell.marked(), QString("Notes"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));
        QCOMPARE(shell.basecamp.host->calls, (QStringList{"unload chat_ui", "unload calc_ui"}));
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"Notes"});
        QCOMPARE(shell.shown, QList<QWidget*>{notes});
    }

    // Those to the right, and what showed stays if it isn't one of them.
    void theMenuClosesTheTabsToTheRight()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        shell.open("notes_ui");
        shell.open("calc_ui");
        QVERIFY(shell.service().bringToFront("chat_ui"));
        shell.watch();
        QVERIFY(shell.openMenu("basecampium.tab.notes_ui"));
        QVERIFY(shell.choose("closeAfter"));
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes"}));
        QCOMPARE(shell.shown, QList<QWidget*>());
        QCOMPARE(shell.workspace()->currentWidget(), chat);
    }

    // The tabs may change while the menu is open: one whose tab went closes
    // nothing else, and the New tab stays if it is the last by then.
    void aMenuOutlivesItsTabs()
    {
        Shell shell;
        shell.open("chat_ui");
        shell.open("notes_ui");
        QVERIFY(shell.openMenu("basecampium.tab.chat_ui"));
        QVERIFY(shell.close("chat_ui"));
        shell.open("calc_ui");
        QVERIFY(shell.choose("closeOthers"));
        QCOMPARE(shell.basecamp.host->calls, QStringList());
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui"}));

        QVERIFY(shell.click(shell.plus()));
        QVERIFY(shell.openMenu("basecampium.newTab"));
        QVERIFY(shell.close("notes_ui"));
        QVERIFY(shell.close("calc_ui"));
        QVERIFY(shell.choose("close"));
        QCOMPARE(shell.tabs(), QStringList{"New tab"});
        QCOMPARE(shell.marked(), QString("New tab"));
    }

    // A title cut off and the + have a tooltip, which the core shows below
    // them: the bar's view is too low for it. A press puts it away.
    void aCutOffTitleHasATooltip()
    {
        Shell shell;
        QSignalSpy tips(shell.frame.get(), &ShellFrame::tooltipRequested);
        const auto over = [&shell](QQuickItem* item) {
            QTest::mouseMove(shell.tabsView(), item->mapToScene(QPointF(item->width() / 4, item->height() / 2)).toPoint());
        };
        const auto below = [&shell](QQuickItem* item) {
            const QPointF at = shell.tabsView()->mapTo(shell.frame.get(),
                                                       item->mapToScene(QPointF(item->width() / 2, 0)));
            return QPointF(at.x(), shell.tabsView()->geometry().bottom() + 1);
        };
        shell.basecamp.host->titles.insert("long_ui", "Decentralised Community Calendar and Meeting Planner");
        shell.open("notes_ui");
        shell.open("long_ui");
        QQuickItem* tab = shell.tab("basecampium.tab.long_ui");
        QTRY_VERIFY(tab->width() > 200);

        over(shell.tab("basecampium.tab.notes_ui"));
        QCOMPARE(tips.size(), 0);
        over(tab);
        QTRY_COMPARE(tips.size(), 1);
        QCOMPARE(tips.at(0).at(0).toString(), QString("Decentralised Community Calendar and Meeting Planner"));
        QCOMPARE(tips.at(0).at(1).toPointF().x(), below(tab).x());
        QVERIFY(tips.at(0).at(1).toPointF().y() >= below(tab).y());
        QCOMPARE(tips.at(0).at(2).value<Qt::Edge>(), Qt::BottomEdge);
        QTest::mouseClick(shell.tabsView(), Qt::LeftButton, {},
                          tab->mapToScene(QPointF(tab->width() / 4, tab->height() / 2)).toPoint());
        QTRY_COMPARE(tips.size(), 2);
        QCOMPARE(tips.at(1).at(0).toString(), QString());

        over(shell.plus());
        QTRY_COMPARE(tips.size(), 3);
        QCOMPARE(tips.at(2).at(0).toString(), QString("New tab"));
        QCOMPARE(tips.at(2).at(1).toPointF().x(), below(shell.plus()).x());
        over(shell.tab("basecampium.tab.notes_ui"));
        QTRY_COMPARE(tips.size(), 4);
        QCOMPARE(tips.at(3).at(0).toString(), QString());

        // The tab's menu instead of it.
        over(tab);
        QTRY_COMPARE(tips.size(), 5);
        QCOMPARE(tips.at(4).at(0).toString(), QString("Decentralised Community Calendar and Meeting Planner"));
        QVERIFY(shell.openMenu("basecampium.tab.long_ui"));
        QCOMPARE(tips.last().at(0).toString(), QString());
    }

    // A finger's tap shows a tab, and does no more. Held, it opens the tab's
    // menu, a sheet at a phone's width, and doesn't choose the tab.
    void aFingerTapsOrHoldsATab()
    {
        static QPointingDevice* finger = QTest::createTouchDevice();
        Shell shell;
        shell.frame->resize(390, 800);
        shell.open("chat_ui");
        shell.open("notes_ui");
        shell.tabsView()->grabFramebuffer();
        QSignalSpy tips(shell.frame.get(), &ShellFrame::tooltipRequested);
        QQuickItem* tab = shell.tab("basecampium.tab.chat_ui");
        const QPoint at = tab->mapToScene(QPointF(tab->width() / 4, tab->height() / 2)).toPoint();
        QTest::touchEvent(shell.tabsView(), finger).press(0, at);
        QTest::touchEvent(shell.tabsView(), finger).release(0, at);
        QTRY_COMPARE(shell.marked(), QString("Chat"));
        QVERIFY(!shell.menu());
        QCOMPARE(shell.basecamp.host->calls, QStringList());
        QVERIFY(shell.service().bringToFront("notes_ui"));

        QTest::touchEvent(shell.tabsView(), finger).press(0, at);
        QTRY_VERIFY(shell.menu() && shell.menu()->property("opened").toBool());
        QTest::touchEvent(shell.tabsView(), finger).release(0, at);
        QCOMPARE(shell.marked(), QString("Notes"));
        QTRY_VERIFY(shell.menu() && shell.menu()->property("sheet").toBool());
        QCOMPARE(shell.menu()->property("width").toInt(), 390);
        QCOMPARE(tips.size(), 0);
        QVERIFY(shell.choose("close"));
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"Notes"});
    }

    // ── The tabs of the last quit ──

    // The same tabs in the same order with the same one in front, at once, by
    // their names; then their apps, however they come, and no other one shows
    // meanwhile.
    void theTabsComeBack()
    {
        const Session kept;
        {
            Shell shell(false);
            kept.begin(shell);
            QCOMPARE(shell.tabs(), QStringList{"New tab"});
            shell.open("chat_ui");
            shell.service().goTo(ShellSection::Settings);
            shell.open("notes_ui");
            shell.open("calc_ui");
            QVERIFY(shell.click(shell.tab("basecampium.tab.notes_ui")));
            QCOMPARE(shell.tabs(), (QStringList{"Chat", "Settings", "Notes", "calc_ui"}));
            // Nothing says goodbye: as a crash leaves it.
        }
        Shell shell(false);
        shell.basecamp.host->titles.clear();
        kept.start(shell);
        const QStringList all{"Chat", "Settings", "Notes", "calc_ui"};
        QCOMPARE(shell.tabs(), all);
        QCOMPARE(shell.marked(), QString("Notes"));
        QWidget* waiting = shell.page("basecampium.waitingApp");
        QCOMPARE(shell.workspace()->currentWidget(), waiting);
        shell.basecamp.host->titles = {{"chat_ui", "Talk"}, {"notes_ui", "Notes"}};
        shell.basecamp.host->appsKnown();
        QTRY_COMPARE(shell.basecamp.host->calls, (QStringList{"load notes_ui", "load chat_ui", "load calc_ui"}));
        QCOMPARE(shell.tabs(), (QStringList{"Talk", "Settings", "Notes", "calc_ui"}));
        shell.watch();
        shell.open("calc_ui");
        QCOMPARE(shell.workspace()->currentWidget(), waiting);
        shell.open("notes_ui");
        shell.open("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Talk", "Settings", "Notes", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("Notes"));
        QCOMPARE(shell.shown, QList<QWidget*>{shell.views.view("notes_ui")});

        // From here on as ever: opened again by hand, it is the last.
        shell.close("chat_ui");
        shell.open("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Settings", "Notes", "calc_ui", "Talk"}));
    }

    // One that waits for its app is a tab as any: picked, its app is next and
    // "Loading…" shows till it comes; closed, the one beside it shows and its
    // app doesn't come; and the person may go elsewhere meanwhile.
    void aTabThatWaitsIsATab()
    {
        const Session kept;
        {
            Shell shell(false);
            kept.begin(shell);
            for (const char* name : {"chat_ui", "notes_ui", "calc_ui", "link_ui"}) shell.open(name);
        }
        Shell shell(false);
        shell.basecamp.host->onLoad = [&shell](const QString& name) { shell.basecamp.host->loading << name; };
        const auto comes = [&shell](const QString& name) {
            shell.basecamp.host->loading.removeOne(name);
            emit shell.service().loadingAppsChanged();
            shell.open(name);
        };
        kept.start(shell);
        shell.basecamp.host->appsKnown();
        QTRY_COMPARE(shell.basecamp.host->calls, QStringList{"load link_ui"});
        QWidget* waiting = shell.page("basecampium.waitingApp");

        QVERIFY(shell.click(shell.tab("basecampium.tab.calc_ui")));
        QCOMPARE(shell.marked(), QString("calc_ui"));
        QCOMPARE(shell.workspace()->currentWidget(), waiting);
        comes("link_ui");
        QCOMPARE(shell.marked(), QString("calc_ui"));
        QCOMPARE(shell.workspace()->currentWidget(), waiting);
        QTRY_COMPARE(shell.basecamp.host->calls.last(), QString("load calc_ui"));

        QVERIFY(shell.click(shell.closeOf("basecampium.tab.calc_ui")));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "link_ui"}));
        QCOMPARE(shell.marked(), QString("link_ui"));
        QCOMPARE(shell.workspace()->currentWidget(), shell.views.view("link_ui"));
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.notes_ui")));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "link_ui"}));
        QCOMPARE(OpenAppsStore(kept.path()).apps().order, (QStringList{"chat_ui", "link_ui"}));
        QCOMPARE(shell.marked(), QString("link_ui"));

        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.marked(), QString("New tab"));
        shell.basecamp.host->loading.clear();
        emit shell.service().loadingAppsChanged();
        QTRY_COMPARE(shell.basecamp.host->calls.last(), QString("load chat_ui"));
        comes("chat_ui");
        QCOMPARE(shell.marked(), QString("New tab"));
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "link_ui", "New tab"}));
    }

    void settingsInFrontComesBackInFront()
    {
        const Session kept;
        {
            Shell shell(false);
            kept.begin(shell);
            shell.open("chat_ui");
            shell.service().goTo(ShellSection::Settings);
            shell.service().stopKeepingOpenApps();
            shell.close("chat_ui");
        }
        Shell shell(false);
        kept.start(shell);
        QCOMPARE(shell.marked(), QString("Settings"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Settings"}));
        shell.basecamp.host->appsKnown();
        QTRY_COMPARE(shell.basecamp.host->calls.size(), 1);
        shell.open("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Settings"}));
        QCOMPARE(shell.marked(), QString("Settings"));
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.settings")));
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(OpenAppsStore(kept.path()).apps().order, QStringList{"chat_ui"});
    }

    // One that can't start leaves no tab and holds up no other, in front or
    // not.
    void aTabWhoseAppDoesntComeIsLeftOut()
    {
        const Session kept;
        {
            Shell shell(false);
            kept.begin(shell);
            for (const char* name : {"chat_ui", "gone_ui", "notes_ui", "calc_ui"}) shell.open(name);
        }
        Shell shell(false);
        kept.start(shell);
        shell.basecamp.host->appsKnown();
        // Not one uninstalled meanwhile.
        QTRY_COMPARE(shell.basecamp.host->calls, (QStringList{"load calc_ui", "load chat_ui", "load notes_ui"}));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));
        shell.service().appFailed("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("calc_ui"));
        shell.service().appFailed("calc_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "New tab"}));
        QCOMPARE(shell.marked(), QString("New tab"));
        shell.open("notes_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "New tab"}));
    }

    // Kept by a shell without tabs: in the order the apps opened then.
    void aFirstStartHasTheAppsInTheirOrder()
    {
        const Session kept;
        OpenAppsStore(kept.path()).setApps({{"chat_ui", "notes_ui", "calc_ui"}, "chat_ui"});
        Shell shell(false);
        kept.start(shell);
        shell.basecamp.host->appsKnown();
        QTRY_COMPARE(shell.basecamp.host->calls.size(), 3);
        for (const char* name : {"calc_ui", "chat_ui", "notes_ui"}) shell.open(name);
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("Chat"));
    }

    // To the right and to the left; the tab dragged is picked, as by a click.
    void aTabDragsToAnotherPlace()
    {
        Shell shell;
        for (const char* name : {"chat_ui", "notes_ui", "calc_ui", "link_ui"}) shell.open(name);
        shell.watch();
        QVERIFY(shell.drag("basecampium.tab.chat_ui", "basecampium.tab.calc_ui"));
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui", "Chat", "link_ui"}));
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(shell.service().front(), QString("chat_ui"));
        QCOMPARE(shell.shown, QList<QWidget*>{shell.views.view("chat_ui")});
        QVERIFY(shell.drag("basecampium.tab.link_ui", "basecampium.tab.notes_ui"));
        QCOMPARE(shell.tabs(), (QStringList{"link_ui", "Notes", "calc_ui", "Chat"}));

        // The order they have now is the bar's for all else: what is beside
        // a tab that closes, and the next to open is still last.
        shell.basecamp.host->calls.clear();
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.link_ui")));
        shell.unloadAsked();
        QCOMPARE(shell.marked(), QString("Notes"));
        shell.open("mail_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui", "Chat", "mail_ui"}));
    }

    // As any other tab; what opens from it takes its place there.
    void theNewTabMovesToo()
    {
        Shell shell;
        for (const char* name : {"chat_ui", "notes_ui"}) shell.open(name);
        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "New tab"}));
        QVERIFY(shell.drag("basecampium.tab.chat_ui", "basecampium.newTab"));
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "New tab", "Chat"}));
        QVERIFY(shell.drag("basecampium.newTab", "basecampium.tab.notes_ui"));
        QCOMPARE(shell.tabs(), (QStringList{"New tab", "Notes", "Chat"}));
        QCOMPARE(shell.marked(), QString("New tab"));
        shell.open("calc_ui");
        QCOMPARE(shell.tabs(), (QStringList{"calc_ui", "Notes", "Chat"}));

        // Opened from elsewhere, an app comes last.
        QVERIFY(shell.click(shell.plus()));
        QVERIFY(shell.drag("basecampium.newTab", "basecampium.tab.calc_ui"));
        QVERIFY(shell.click(shell.tab("basecampium.tab.notes_ui")));
        shell.open("mail_ui");
        QCOMPARE(shell.tabs(), (QStringList{"New tab", "calc_ui", "Notes", "Chat", "mail_ui"}));
    }

    // Among the tabs at the quit, it is last at the next start.
    void theNewTabsPlaceIsNotKept()
    {
        const Session kept;
        {
            Shell shell(false);
            kept.begin(shell);
            for (const char* name : {"chat_ui", "notes_ui"}) shell.open(name);
            QVERIFY(shell.click(shell.plus()));
            QVERIFY(shell.drag("basecampium.newTab", "basecampium.tab.chat_ui"));
            QCOMPARE(shell.tabs(), (QStringList{"New tab", "Chat", "Notes"}));
        }
        Shell shell(false);
        kept.start(shell);
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "New tab"}));
        QCOMPARE(shell.marked(), QString("New tab"));
    }

    void theOrderDraggedToComesBack()
    {
        const Session kept;
        {
            Shell shell(false);
            kept.begin(shell);
            for (const char* name : {"chat_ui", "notes_ui", "calc_ui"}) shell.open(name);
            QVERIFY(shell.drag("basecampium.tab.calc_ui", "basecampium.tab.chat_ui"));
            QCOMPARE(shell.tabs(), (QStringList{"calc_ui", "Chat", "Notes"}));
        }
        Shell shell(false);
        kept.start(shell);
        shell.basecamp.host->appsKnown();
        QTRY_COMPARE(shell.basecamp.host->calls.size(), 3);
        for (const char* name : {"chat_ui", "notes_ui", "calc_ui"}) shell.open(name);
        QCOMPARE(shell.tabs(), (QStringList{"calc_ui", "Chat", "Notes"}));
    }

    // One whose app isn't here yet moves as any other, and the app comes there.
    void aTabThatWaitsDrags()
    {
        const Session kept;
        {
            Shell shell(false);
            kept.begin(shell);
            for (const char* name : {"chat_ui", "notes_ui", "calc_ui"}) shell.open(name);
        }
        Shell shell(false);
        FakeFrameHost* host = shell.basecamp.host;
        host->onLoad = [host](const QString& name) { host->loading << name; };
        kept.start(shell);
        QVERIFY(shell.drag("basecampium.tab.chat_ui", "basecampium.tab.calc_ui"));
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui", "Chat"}));
        QCOMPARE(shell.marked(), QString("Chat"));
        host->appsKnown();
        // Then the one that was in front at the quit.
        for (const char* name : {"chat_ui", "calc_ui", "notes_ui"}) {
            QTRY_COMPARE(host->calls.value(host->calls.size() - 1), QLatin1String("load ") + QLatin1String(name));
            host->loading.removeOne(QLatin1String(name));
            emit shell.service().loadingAppsChanged();
            shell.open(name);
        }
        QCOMPARE(host->calls.size(), 3);
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui", "Chat"}));
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(OpenAppsStore(kept.path()).apps().order, (QStringList{"notes_ui", "calc_ui", "chat_ui"}));
    }

    // Two slow apps start side by side: the one started last has the ring; its
    // tab closed, the other has it, not the one that waits.
    void theRingIsOnTheAppStartedLast()
    {
        Shell shell;
        FakeFrameHost* host = shell.basecamp.host;
        host->onLoad = [host](const QString& name) { host->loading << name; };
        const auto ringed = [&shell] {
            QStringList names;
            for (const char* name : {"chat_ui", "notes_ui", "calc_ui"}) {
                const QQuickItem* tab = shell.tab(QLatin1String("basecampium.tab.") + QLatin1String(name));
                if (tab && tab->property("busy").toBool()) names << name;
            }
            return names.join(QLatin1Char(' '));
        };
        shell.service().setStartLimitMs(30);
        QVERIFY(shell.service().open("chat_ui"));
        QTRY_COMPARE(ringed(), QString("chat_ui"));
        QVERIFY(shell.service().open("notes_ui"));
        QTRY_COMPARE(host->loading.size(), 2);
        shell.service().setStartLimitMs(15000);
        QTRY_COMPARE(ringed(), QString("notes_ui"));
        QVERIFY(shell.service().open("calc_ui"));
        QVERIFY(shell.click(shell.closeOf("basecampium.tab.notes_ui")));
        QCOMPARE(ringed(), QString("chat_ui"));
        QCOMPARE(host->loading.size(), 2);
        shell.arrives("chat_ui");
        emit shell.service().loadingAppsChanged();
        QCOMPARE(ringed(), QString());
    }

    // Of the apps on their way the one that starts has the ring, those that
    // wait their turn don't; nor a tab whose app is here.
    void onlyTheAppThatStartsHasTheRing()
    {
        const Session kept;
        {
            Shell shell(false);
            kept.begin(shell);
            for (const char* name : {"chat_ui", "notes_ui", "calc_ui"}) shell.open(name);
        }
        Shell shell(false);
        FakeFrameHost* host = shell.basecamp.host;
        host->onLoad = [host](const QString& name) { host->loading << name; };
        const auto ringed = [&shell] {
            QStringList names;
            for (const char* name : {"chat_ui", "notes_ui", "calc_ui"}) {
                const QQuickItem* tab = shell.tab(QLatin1String("basecampium.tab.") + QLatin1String(name));
                if (tab && tab->property("busy").toBool()) names << name;
            }
            return names.join(QLatin1Char(' '));
        };
        kept.start(shell);
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));
        QCOMPARE(ringed(), QString());
        host->appsKnown();
        for (const char* name : {"calc_ui", "chat_ui", "notes_ui"}) {
            QTRY_COMPARE(ringed(), QLatin1String(name));
            shell.arrives(name);
            emit shell.service().loadingAppsChanged();
        }
        QTRY_COMPARE(ringed(), QString());

        // Started again, it is on its way again.
        QVERIFY(shell.service().reopen("chat_ui"));
        shell.restartAsked();
        emit shell.service().loadingAppsChanged();
        QCOMPARE(ringed(), QString("chat_ui"));
        shell.arrives("chat_ui");
        emit shell.service().loadingAppsChanged();
        QCOMPARE(ringed(), QString());
    }

    // None, or a file by hand with what isn't a tab: the New tab, and nothing
    // to warn of.
    void withNothingKeptTheNewTabShows()
    {
        for (const QStringList& order : {QStringList{}, QStringList{"section:nope", "section:", "section:workspace", "", "gone_ui"}}) {
            const Session kept;
            OpenAppsStore(kept.path()).setApps({{}, {}, "nope", order});
            Shell shell(false);
            const Warnings warnings;
            kept.start(shell);
            shell.basecamp.host->appsKnown();
            QTest::qWait(20);
            QCOMPARE(shell.tabs(), QStringList{"New tab"});
            QCOMPARE(shell.marked(), QString("New tab"));
            QCOMPARE(warnings.said().join(QLatin1Char('\n')), QString());
            shell.open("chat_ui");
            QCOMPARE(shell.tabs(), QStringList{"Chat"});
            QCOMPARE(OpenAppsStore(kept.path()).apps().order, QStringList{"chat_ui"});
        }
    }

    // A link's app stays in front, after the others.
    void anAppOpenedMeanwhileStaysInFront()
    {
        const Session kept;
        {
            Shell shell(false);
            kept.begin(shell);
            for (const char* name : {"chat_ui", "notes_ui", "calc_ui"}) shell.open(name);
        }
        Shell shell(false);
        kept.start(shell);
        QVERIFY(shell.service().open("link_ui"));
        shell.basecamp.host->appsKnown();
        QTRY_COMPARE(shell.basecamp.host->calls.size(), 4);
        shell.open("link_ui");
        for (const char* name : {"calc_ui", "chat_ui", "notes_ui"}) shell.open(name);
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui", "link_ui"}));
        QCOMPARE(shell.marked(), QString("link_ui"));
    }

    // ── The keyboard ──

    void aKeyShowsTheNewTabAndClosesATab()
    {
        Shell shell;
        QVERIFY(shell.bindKeys());
        QWidget* chat = shell.open("chat_ui", appWithKeys());
        shell.open("notes_ui", appWithKeys());
        shell.frame->viewInFront()->setFocus();

        // Out of a text field, which keeps what is typed.
        shell.type("hi");
        QCOMPARE(written(shell.views.view("notes_ui")), QStringLiteral("hi"));
        shell.press(Qt::Key_T);
        QCOMPARE(shell.tabs(), QStringList({"Chat", "Notes", "New tab"}));
        QCOMPARE(shell.marked(), QStringLiteral("New tab"));
        QVERIFY(shell.newTab()->hasFocus());
        shell.press(Qt::Key_T);
        QCOMPARE(shell.tabs(), QStringList({"Chat", "Notes", "New tab"}));

        shell.press(Qt::Key_W);
        QCOMPARE(shell.tabs(), QStringList({"Chat", "Notes"}));
        QCOMPARE(shell.marked(), QStringLiteral("Notes"));
        QVERIFY(shell.views.view("notes_ui")->hasFocus());
        // An app's goes once the app has.
        shell.basecamp.host->calls.clear();
        shell.press(Qt::Key_W);
        QCOMPARE(shell.basecamp.host->calls, QStringList{"unload notes_ui"});
        QCOMPARE(shell.marked(), QStringLiteral("Notes"));
        shell.unloadAsked();
        QCOMPARE(shell.marked(), QStringLiteral("Chat"));
        QVERIFY(chat->hasFocus());
        shell.press(Qt::Key_W);
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"New tab"});
        shell.press(Qt::Key_W);
        QCOMPARE(shell.tabs(), QStringList{"New tab"});
        QCOMPARE(written(shell.open("notes_ui", appWithKeys())), QString());
    }

    // Held down, it closes one tab only.
    void aHeldKeyClosesOneTab()
    {
        Shell shell;
        QVERIFY(shell.bindKeys());
        for (const int section : {ShellSection::AppManager, ShellSection::PackageManager, ShellSection::Settings})
            shell.service().goTo(section);
        QCOMPARE(shell.tabs().size(), 3);
        for (const bool repeats : {false, true, true})
            qt_sendShortcutOverrideEvent(shell.frame->windowHandle(), 0, Qt::Key_W, Qt::ControlModifier, {}, repeats);
        QCOMPARE(shell.tabs().size(), 2);
    }

    void keysGoThroughTheTabs()
    {
        Shell shell;
        QVERIFY(shell.bindKeys());
        QWidget* chat = shell.open("chat_ui", appWithKeys());
        shell.open("notes_ui", appWithKeys());
        shell.service().goTo(ShellSection::Settings);
        QCOMPARE(shell.tabs(), QStringList({"Chat", "Notes", "Settings"}));

        // Control+Tab on macOS too, where Command+Tab is the system's.
#ifdef Q_OS_MACOS
        constexpr auto tabModifier = Qt::MetaModifier;
#else
        constexpr auto tabModifier = Qt::ControlModifier;
#endif
        // Round the ends.
        shell.press(Qt::Key_Tab, tabModifier);
        QCOMPARE(shell.marked(), QStringLiteral("Chat"));
        QVERIFY(chat->hasFocus());
        shell.press(Qt::Key_Tab, tabModifier);
        QCOMPARE(shell.marked(), QStringLiteral("Notes"));
        shell.press(Qt::Key_Backtab, tabModifier | Qt::ShiftModifier);
        QCOMPARE(shell.marked(), QStringLiteral("Chat"));
        shell.press(Qt::Key_Tab, tabModifier | Qt::ShiftModifier);
        QCOMPARE(shell.marked(), QStringLiteral("Settings"));
        // Held down, on and on; a new tab only once.
        const auto held = [&shell](Qt::Key key, Qt::KeyboardModifiers modifiers) {
            QCoreApplication::processEvents();
            qt_sendShortcutOverrideEvent(shell.frame->windowHandle(), 0, key, modifiers, {}, true);
            QCoreApplication::processEvents();
        };
        for (const char* title : {"Chat", "Notes", "Settings"}) {
            held(Qt::Key_Tab, tabModifier);
            QCOMPARE(shell.marked(), QLatin1String(title));
        }
        held(Qt::Key_T, Qt::ControlModifier);
        QCOMPARE(shell.marked(), QStringLiteral("Settings"));

        shell.press(Qt::Key_2);
        QCOMPARE(shell.marked(), QStringLiteral("Notes"));
        shell.press(Qt::Key_1);
        QCOMPARE(shell.marked(), QStringLiteral("Chat"));
        shell.press(Qt::Key_7);
        QCOMPARE(shell.marked(), QStringLiteral("Chat"));
        // The last, however many there are.
        shell.press(Qt::Key_9);
        QCOMPARE(shell.marked(), QStringLiteral("Settings"));

        // From the tab bar too, where a click leaves the keyboard.
        QVERIFY(shell.click(shell.tab("basecampium.tab.notes_ui")));
        QVERIFY(shell.tabsView()->hasFocus());
        shell.press(Qt::Key_1);
        QCOMPARE(shell.marked(), QStringLiteral("Chat"));
        QVERIFY(chat->hasFocus());
    }

    void aKeyReopensTheTabClosedLast()
    {
        Shell shell;
        const auto installed = [&shell](const QStringList& names) {
            shell.basecamp.host->launcher.clear();
            for (const QString& name : names) shell.basecamp.host->launcher << QVariantMap{{"name", name}};
        };
        installed({"chat_ui", "notes_ui"});
        QVERIFY(shell.bindKeys());
        const auto reopen = [&shell] {
            shell.basecamp.host->calls.clear();
            shell.press(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
            // Asked a turn later.
            QCoreApplication::processEvents();
            return shell.basecamp.host->calls;
        };
        QCOMPARE(reopen(), QStringList());
        shell.open("chat_ui");
        shell.open("notes_ui");
        shell.service().goTo(ShellSection::Settings);
        shell.press(Qt::Key_W);
        QCOMPARE(shell.tabs(), QStringList({"Chat", "Notes"}));
        shell.close("chat_ui");
        shell.close("notes_ui");
        QCOMPARE(shell.tabs(), QStringList{"New tab"});

        QCOMPARE(reopen(), QStringList{"load notes_ui"});
        shell.open("notes_ui");
        // Opened again by hand: not one to reopen.
        shell.open("chat_ui");
        QCOMPARE(reopen(), QStringList());
        QCOMPARE(shell.marked(), QStringLiteral("Settings"));
        QCOMPARE(shell.tabs(), QStringList({"Notes", "Chat", "Settings"}));
        QCOMPARE(reopen(), QStringList());

        // One no longer installed: the one before it.
        shell.close("notes_ui");
        shell.close("chat_ui");
        installed({"notes_ui"});
        QCOMPARE(reopen(), QStringList{"load notes_ui"});
    }

    // Among the others, where it was; one opened by hand comes last.
    void aReopenedTabIsBackInItsPlace()
    {
        Shell shell;
        const QStringList apps{"chat_ui", "notes_ui", "calc_ui", "mail_ui"};
        for (const QString& name : apps) shell.basecamp.host->launcher << QVariantMap{{"name", name}};
        QVERIFY(shell.bindKeys());
        const auto reopen = [&shell](const QString& name) {
            shell.press(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
            shell.open(name);
        };
        for (const char* name : {"chat_ui", "notes_ui", "calc_ui"}) shell.open(name);
        shell.close("notes_ui");
        shell.close("chat_ui");
        reopen("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "calc_ui"}));
        reopen("notes_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));

        // Settings too.
        shell.service().goTo(ShellSection::Settings);
        shell.open("mail_ui");
        shell.service().goTo(ShellSection::Settings);
        shell.press(Qt::Key_W);
        shell.press(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui", "Settings", "mail_ui"}));

        for (const char* name : {"mail_ui", "notes_ui", "calc_ui"}) shell.close(name);
        for (const char* name : {"calc_ui", "notes_ui"}) reopen(name);
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui", "Settings"}));

        // By hand: last, also right after it was back in its place.
        shell.close("chat_ui");
        reopen("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui", "Settings"}));
        shell.close("chat_ui");
        shell.open("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui", "Settings", "Chat"}));

        // Fewer tabs than there were: last too. The others are uninstalled.
        shell.service().goTo(ShellSection::Settings);
        shell.press(Qt::Key_W);
        shell.close("calc_ui");
        shell.close("chat_ui");
        shell.basecamp.host->launcher = {QVariantMap{{"name", "notes_ui"}}};
        shell.press(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "Settings"}));
    }

    void aKeyShowsSettingsAndTheSearch()
    {
        Shell shell;
        QVERIFY(shell.bindKeys());
        shell.open("chat_ui", appWithKeys());
        QQuickItem* search = findIn(shell.newTab(), "welcomePage.search");
        QVERIFY(search);
        auto* input = search->property("textInput").value<QQuickItem*>();
        QVERIFY(input);
        // Not where the page had the focus last.
        shell.press(Qt::Key_T);
        findIn(shell.newTab(), "welcomePage.page")->forceActiveFocus();
        QVERIFY(!input->hasActiveFocus());
        shell.press(Qt::Key_Comma);
        QCOMPARE(shell.marked(), QStringLiteral("Settings"));
        shell.press(Qt::Key_K);
        QCOMPARE(shell.marked(), QStringLiteral("New tab"));
        QVERIFY(shell.newTab()->hasFocus());
        QVERIFY(input->hasActiveFocus());
        shell.type("no");
        QCOMPARE(search->property("text").toString(), QStringLiteral("no"));
    }

    // With no catalogue the page has no search: only it shows, and what is
    // typed goes nowhere.
    void aKeyShowsThePageWithoutACatalogue()
    {
        QJsonObject none = fixture();
        none["packageCatalog"] = false;
        Shell shell(true, none);
        QVERIFY(shell.bindKeys());
        shell.open("chat_ui", appWithKeys());
        QQuickItem* search = findIn(shell.newTab(), "welcomePage.search");
        QVERIFY(search);
        shell.press(Qt::Key_K);
        QCOMPARE(shell.marked(), QStringLiteral("New tab"));
        shell.type("no");
        QCOMPARE(search->property("text").toString(), QString());
        QVERIFY(!search->property("textInput").value<QQuickItem*>()->hasActiveFocus());
    }

    // As on any control with a menu: the Menu key, or Shift+F10.
    void aKeyOpensATabsMenu()
    {
        Shell shell;
        QVERIFY(shell.bindKeys());
        shell.open("chat_ui", appWithKeys());
        shell.open("notes_ui", appWithKeys());
        QQuickItem* tab = shell.tab("basecampium.tab.chat_ui");
        for (const auto& [key, modifiers] : {std::pair{Qt::Key_Menu, Qt::NoModifier},
                                             std::pair{Qt::Key_F10, Qt::ShiftModifier}}) {
            shell.tabsView()->setFocus();
            tab->forceActiveFocus(Qt::TabFocusReason);
            shell.press(Qt::Key_F10, Qt::NoModifier);
            QVERIFY(!shell.menuView());
            shell.press(key, modifiers);
            QTRY_VERIFY(shell.menu() && shell.menu()->property("opened").toBool());
            QCOMPARE(shell.menuView()->rootObject()->property("key").toString(), QStringLiteral("chat_ui"));
            // Below its tab.
            const QPointF corner = shell.tabsView()->mapTo(shell.frame.get(), tab->mapToScene(QPointF(0, tab->height())));
            QVERIFY(qAbs(shell.menu()->property("x").toReal() - corner.x()) <= 1);
            QVERIFY(qAbs(shell.menu()->property("y").toReal() - corner.y()) <= 1);
            QTest::keyClick(shell.frame->windowHandle(), Qt::Key_Escape);
            QTRY_VERIFY(!shell.menuView());
            // Back on the tab.
            QVERIFY(shell.tabsView()->hasFocus());
            QVERIFY(tab->hasActiveFocus());
        }
        QCOMPARE(shell.marked(), QStringLiteral("Notes"));

        // Its items by keyboard too.
        shell.press(Qt::Key_Menu, Qt::NoModifier);
        QTRY_VERIFY(shell.menu() && shell.menu()->property("opened").toBool());
        QTest::keyClick(shell.frame->windowHandle(), Qt::Key_Down);
        QTest::keyClick(shell.frame->windowHandle(), Qt::Key_Return);
        QTRY_COMPARE(shell.basecamp.host->calls.filter("unload"), QStringList{"unload chat_ui"});
    }

    void aKeyFillsTheScreen()
    {
        Shell shell;
        QVERIFY(shell.bindKeys());
        const auto fullScreen = [&shell] { return shell.frame->window()->isFullScreen(); };
#ifdef Q_OS_MACOS
        const auto key = [&shell] { shell.press(Qt::Key_F, Qt::ControlModifier | Qt::MetaModifier); };
#else
        const auto key = [&shell] { shell.press(Qt::Key_F11, Qt::NoModifier); };
#endif
        key();
        QVERIFY(fullScreen());
        key();
        QVERIFY(!fullScreen());
    }

    // While it is in front, and at every press; but not those for the tabs.
    void anAppKeepsItsOwnKeys()
    {
        Shell shell;
        QVERIFY(shell.bindKeys());
#ifdef Q_OS_MACOS
        const QString fullScreen = QStringLiteral("Ctrl+Meta+F");
        const auto pressFullScreen = [&shell] { shell.press(Qt::Key_F, Qt::ControlModifier | Qt::MetaModifier); };
#else
        const QString fullScreen = QStringLiteral("F11");
        const auto pressFullScreen = [&shell] { shell.press(Qt::Key_F11, Qt::NoModifier); };
#endif
        QWidget* chat = shell.open("chat_ui", appWithKeys({"Ctrl+K", "Ctrl+2", "Ctrl+,", "Ctrl+9", fullScreen}));
        QWidget* notes = shell.open("notes_ui", appWithKeys());
        shell.press(Qt::Key_1);
        QCOMPARE(shell.marked(), QStringLiteral("Chat"));
        for (int i = 0; i < 3; ++i) shell.press(Qt::Key_2);
        for (int i = 0; i < 3; ++i) shell.press(Qt::Key_Comma);
        shell.press(Qt::Key_K);
        shell.press(Qt::Key_9);
        pressFullScreen();
        const QString all = QStringLiteral("Ctrl+2 Ctrl+2 Ctrl+2 Ctrl+, Ctrl+, Ctrl+, Ctrl+K Ctrl+9 ") + fullScreen + ' ';
        QCOMPARE(written(chat), all);
        QCOMPARE(shell.marked(), QStringLiteral("Chat"));
        QVERIFY(!shell.frame->window()->isFullScreen());

        // Behind, it has none.
        QVERIFY(shell.service().bringToFront("notes_ui"));
        QCOMPARE(shell.marked(), QStringLiteral("Notes"));
        shell.press(Qt::Key_K);
        QCOMPARE(shell.marked(), QStringLiteral("New tab"));
        QCOMPARE(written(chat), all);
        QCOMPARE(written(notes), QString());
    }

    void noAppHasTheTabsKeys_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::newRow("shortcuts") << "Shortcut { sequence: \"%1\"; onActivated: field.text += \"%1 \" }\n";
        QTest::newRow("actions") << "Action { shortcut: \"%1\"; onTriggered: field.text += \"%1 \" }\n";
    }
    void noAppHasTheTabsKeys()
    {
        QFETCH(QString, kind);
#ifdef Q_OS_MACOS
        const QStringList tabKeys{"Meta+Tab", "Meta+Shift+Tab"};
        constexpr auto tabModifier = Qt::MetaModifier;
#else
        const QStringList tabKeys{"Ctrl+Tab", "Ctrl+Shift+Tab"};
        constexpr auto tabModifier = Qt::ControlModifier;
#endif
        Shell shell;
        shell.basecamp.host->launcher << QVariantMap{{"name", "notes_ui"}};
        QVERIFY(shell.bindKeys());
        const QStringList keys = QStringList{"Ctrl+T", "Ctrl+W", "Ctrl+Shift+T"} + tabKeys;
        QWidget* chat = shell.open("chat_ui", appWithKeys(keys, kind));
        for (int time = 0; time < 3; ++time) {
            shell.open("notes_ui", appWithKeys());
            shell.close("notes_ui");
            QCOMPARE(shell.marked(), QStringLiteral("Chat"));
            shell.basecamp.host->calls.clear();
            shell.press(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
            QCoreApplication::processEvents();
            QCOMPARE(shell.basecamp.host->calls, QStringList{"load notes_ui"});
            shell.service().appFailed("notes_ui");
            shell.press(Qt::Key_T);
            QCOMPARE(shell.marked(), QStringLiteral("New tab"));
            for (const Qt::KeyboardModifiers back : {Qt::NoModifier, Qt::ShiftModifier}) {
                shell.press(Qt::Key_Tab, tabModifier | back);
                QCOMPARE(shell.marked(), QStringLiteral("Chat"));
                shell.press(Qt::Key_Tab, tabModifier | back);
                QCOMPARE(shell.marked(), QStringLiteral("New tab"));
            }
            shell.press(Qt::Key_W);
            QCOMPARE(shell.tabs(), QStringList{"Chat"});
            shell.basecamp.host->calls.clear();
            shell.press(Qt::Key_W);
            QCOMPARE(shell.basecamp.host->calls, QStringList{"unload chat_ui"});
        }
        QCOMPARE(written(chat), QString());
    }

    // A dialog over the frame, or a tab's menu, has the keyboard.
    void theKeysWaitForWhatIsOverTheFrame()
    {
        Shell shell;
        QVERIFY(shell.bindKeys());
        shell.open("chat_ui", appWithKeys());
        shell.open("notes_ui", appWithKeys());
        QVERIFY(shell.openMenu("basecampium.tab.chat_ui"));
        shell.press(Qt::Key_1);
        QCOMPARE(shell.marked(), QStringLiteral("Notes"));
        QVERIFY(shell.menuView());
        QTest::keyClick(shell.frame->windowHandle(), Qt::Key_Escape);
        QTRY_VERIFY(!shell.menuView());

        QWidget window;
        shell.frame->setParent(&window);
        const auto back = qScopeGuard([&shell] { shell.frame->setParent(nullptr); });
        QLineEdit dialog(&window);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        const auto press = [&window](int key) { QTest::keyClick(window.windowHandle(), Qt::Key(key), Qt::ControlModifier); };
        dialog.setFocus();
        press(Qt::Key_1);
        QCOMPARE(shell.marked(), QStringLiteral("Notes"));
        shell.views.view("notes_ui")->setFocus();
        press(Qt::Key_1);
        QCOMPARE(shell.marked(), QStringLiteral("Chat"));
    }

    // A new view of an open app takes the old one's place, and shows no other
    // app meanwhile.
    void aNewViewOfAnOpenAppKeepsItInFront()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        shell.open("notes_ui");
        QWidget* calc = shell.open("calc_ui");
        QVERIFY(shell.service().bringToFront("notes_ui"));
        shell.watch();
        // As the host has it: the old row, then the views, then the new row.
        shell.service().appGoing("notes_ui");
        QWidget* again = shell.open("notes_ui");
        QVERIFY(!shell.shown.contains(chat) && !shell.shown.contains(calc));
        QCOMPARE(shell.workspace()->currentWidget(), again);
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("Notes"));
    }

    // A click on a tab asks Basecamp; what Basecamp shows is marked.
    void aClickOnATabShowsIt()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        shell.open("notes_ui");
        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        QCOMPARE(shell.service().front(), QString("chat_ui"));
        QCOMPARE(shell.workspace()->currentWidget(), chat);
        QCOMPARE(shell.marked(), QString("Chat"));

        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.service().front(), QString());
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());
        QCOMPARE(shell.marked(), QString("New tab"));
        QCOMPARE(shell.frame->viewInFront(), shell.newTab());
    }

    // From the keyboard: Enter shows the focused tab, Delete closes it.
    void theKeyboardShowsAndClosesATab()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        shell.open("notes_ui");
        shell.frame->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(shell.frame.get()));
        shell.tabsView()->setFocus();
        shell.tab("basecampium.tab.notes_ui")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(shell.tabsView(), Qt::Key_Left);
        QCOMPARE(shell.marked(), QString("Notes"));
        QTest::keyClick(shell.tabsView(), Qt::Key_Return);
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(shell.workspace()->currentWidget(), chat);
        QTest::keyClick(shell.tabsView(), Qt::Key_Delete);
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"Notes"});
        QCOMPARE(shell.marked(), QString("Notes"));
    }

    // A held Delete closes one app; one Basecamp doesn't close keeps the focus.
    void deleteClosesOneAtATime()
    {
        Shell shell;
        shell.open("chat_ui");
        shell.open("notes_ui");
        shell.open("calc_ui");
        shell.frame->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(shell.frame.get()));
        shell.tabsView()->setFocus();
        const auto press = [&shell](bool held) {
            QKeyEvent event(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier, QString(), held);
            QCoreApplication::sendEvent(shell.tabsView(), &event);
        };
        QQuickItem* chat = shell.tab("basecampium.tab.chat_ui");
        chat->forceActiveFocus(Qt::TabFocusReason);
        press(false);
        QCOMPARE(shell.basecamp.host->calls, QStringList{"unload chat_ui"});
        // The person said no; another tab goes meanwhile.
        shell.basecamp.host->calls.clear();
        QVERIFY(shell.close("calc_ui"));
        QTRY_COMPARE(shell.tabs(), (QStringList{"Chat", "Notes"}));
        QVERIFY(chat->hasActiveFocus());

        press(false);
        shell.unloadAsked();
        QCOMPARE(shell.tabs(), QStringList{"Notes"});
        QTRY_VERIFY(shell.tab("basecampium.tab.notes_ui")->hasActiveFocus());
        press(true);
        QCOMPARE(shell.basecamp.host->calls, QStringList());
    }

    // An app that opens or closes leaves the other tabs as they were: the one
    // with the focus, and the place the person scrolled to.
    void theOtherTabsStayAsAnAppComesOrGoes()
    {
        Shell shell;
        shell.frame->resize(700, 800);
        for (int i = 0; i < 15; ++i) shell.open(QStringLiteral("app%1_ui").arg(i));
        shell.frame->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(shell.frame.get()));
        shell.tabsView()->setFocus();
        QQuickItem* view = Shell::part(shell.bar(), "viewItem");
        const auto at = [view] { return view->property("contentX").toReal(); };
        const auto end = [view] { return view->property("contentWidth").toReal() - view->width(); };
        QTRY_VERIFY(at() > 0 && at() == end());
        QQuickItem* focused = shell.tab("basecampium.tab.app9_ui");
        focused->forceActiveFocus(Qt::TabFocusReason);
        const QPointF over(300, 20);
        QWheelEvent wheel(over, shell.tabsView()->mapToGlobal(over), {}, QPoint(0, 120), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(shell.tabsView(), &wheel);
        const qreal scrolled = at();
        QVERIFY(scrolled > 0 && scrolled < end());
        const QList<QQuickItem*> tabs = shell.tabItems();

        QVERIFY(shell.close("app12_ui"));
        QTest::qWait(300);
        QCOMPARE(at(), scrolled);
        QVERIFY(focused->hasActiveFocus());

        // A new one is in front, so the bar scrolls to it.
        shell.open("notes_ui");
        QTRY_VERIFY(at() > scrolled && at() == end());
        QVERIFY(focused->hasActiveFocus());
        QList<QQuickItem*> now = shell.tabItems();
        now.removeLast();
        QCOMPARE(now, tabs.first(12) + tabs.sliced(13));
    }

    // From Settings, the New tab brings the workspace back with the home.
    void theNewTabLeavesASection()
    {
        Shell shell;
        shell.open("chat_ui");
        QVERIFY(shell.service().go("settings"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Settings"}));
        QCOMPARE(shell.marked(), QString("Settings"));
        QCOMPARE(shell.pages()->currentWidget(), shell.settings);

        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.service().section(), QString("workspace"));
        QCOMPARE(shell.service().front(), QString());
        QCOMPARE(shell.pages()->currentWidget(), shell.workspace());
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Settings", "New tab"}));
        QCOMPARE(shell.marked(), QString("New tab"));
    }

    // So does an app's tab. What was in front behind Settings doesn't show
    // on the way, even for a moment.
    void aTabLeavesSettings()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        QWidget* notes = shell.open("notes_ui");
        shell.watch();
        QList<QWidget*>& shown = shell.shown;

        QVERIFY(shell.service().go("settings"));
        QCOMPARE(shown, QList<QWidget*>{shell.settings});
        shown.clear();
        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        QCOMPARE(shell.service().section(), QString("workspace"));
        QCOMPARE(shown, QList<QWidget*>{chat});
        QCOMPARE(shell.marked(), QString("Chat"));

        // The one in front already, too.
        QVERIFY(shell.service().go("settings"));
        shown.clear();
        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        QCOMPARE(shell.service().section(), QString("workspace"));
        QCOMPARE(shown, QList<QWidget*>{chat});

        QVERIFY(shell.service().bringToFront("notes_ui"));
        QVERIFY(shell.service().go("settings"));
        shown.clear();
        QVERIFY(shell.click(shell.plus()));
        QVERIFY(!shown.contains(notes));
        QCOMPARE(shown, QList<QWidget*>{shell.newTab()});
    }

    // A section's app is its section's page, with its own tab, which shows
    // its section; until it comes, the section shows a waiting page.
    void aSectionsAppIsItsSectionsPage()
    {
        Shell shell;
        const QString apps = sectionApp(ShellSection::AppManager);
        // The tab has the section's name and icon, as Legacy's sidebar.
        shell.basecamp.host->titles.insert(apps, "App Manager");
        QVERIFY(shell.service().go("app_manager"));
        QCOMPARE(shell.pages()->currentWidget(), shell.page("basecampium.waiting"));

        QWidget* view = shell.open(apps);
        QCOMPARE(shell.pages()->currentWidget(), view);
        QCOMPARE(shell.workspace()->indexOf(view), -1);
        QCOMPARE(shell.tabs(), QStringList{"Applications"});
        QCOMPARE(shell.marked(), QString("Applications"));
        QVERIFY(!shell.tab("basecampium.tab.app_manager")->property("iconSource").toUrl().isEmpty());

        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.pages()->currentWidget(), shell.workspace());
        QVERIFY(shell.click(shell.tab("basecampium.tab.app_manager")));
        QCOMPARE(shell.service().section(), QString("app_manager"));
        QCOMPARE(shell.pages()->currentWidget(), view);

        QVERIFY(shell.close(apps));
        QCOMPARE(shell.pages()->indexOf(view), -1);
        QCOMPARE(shell.pages()->currentWidget(), shell.page("basecampium.waiting"));
    }

    // It can wait for others to start: its tab is there at the click, with its
    // title and icon, over "Loading…". It takes the New tab's place, which is
    // back if it doesn't come.
    void anOpenedAppHasItsTabAtOnce()
    {
        Shell shell;
        QWidget* waiting = shell.page("basecampium.waitingApp");
        const auto isOnItsWay = [&](const QStringList& tabs, const QString& title) {
            QCOMPARE(shell.tabs(), tabs);
            QCOMPARE(shell.marked(), title);
            QCOMPARE(shell.workspace()->currentWidget(), waiting);
            QCOMPARE(shell.frame->viewInFront(), nullptr);
        };
        shell.basecamp.host->icons.insert("chat_ui", "file:///chat.png");
        QVERIFY(shell.service().open("chat_ui"));
        isOnItsWay({"Chat"}, "Chat");
        QCOMPARE(shell.tab("basecampium.tab.chat_ui")->property("iconSource").toString(), QString("file:///chat.png"));
        shell.service().appFailed("chat_ui");
        QCOMPARE(shell.tabs(), QStringList{"New tab"});
        QCOMPARE(shell.marked(), QString("New tab"));
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());

        QVERIFY(shell.service().open("chat_ui"));
        QWidget* chat = shell.open("chat_ui");
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QCOMPARE(shell.workspace()->currentWidget(), chat);
        QVERIFY(shell.service().open("notes_ui"));
        isOnItsWay({"Chat", "Notes"}, "Notes");
        shell.service().appFailed("notes_ui");
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(shell.workspace()->currentWidget(), chat);
    }

    // Asked for from a section, such as App Manager: its tab comes, and the
    // section shows until the app is here.
    void aSectionStaysWhileAnOpenedAppComes()
    {
        Shell shell;
        shell.open("chat_ui");
        QVERIFY(shell.service().go("settings"));
        QVERIFY(shell.service().open("notes_ui"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Settings", "Notes"}));
        QCOMPARE(shell.marked(), QString("Settings"));
        QVERIFY(shell.click(shell.tab("basecampium.tab.notes_ui")));
        QCOMPARE(shell.marked(), QString("Notes"));
        QCOMPARE(shell.workspace()->currentWidget(), shell.page("basecampium.waitingApp"));
        // It leaves the person in Settings, then, and is behind it.
        QVERIFY(shell.service().go("settings"));
        QWidget* notes = shell.open("notes_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Settings", "Notes"}));
        QCOMPARE(shell.marked(), QString("Settings"));
        QCOMPARE(shell.service().section(), QString("settings"));
        QVERIFY(shell.service().go("workspace"));
        QCOMPARE(shell.marked(), QString("Notes"));
        QCOMPARE(shell.workspace()->currentWidget(), notes);
    }

    // A click on the New tab shows it while an app is on its way too, and it
    // stays, as another tab does: the app is here behind it.
    void theNewTabShowsWhileAnAppComes()
    {
        Shell shell;
        shell.open("chat_ui");
        QVERIFY(shell.service().open("notes_ui"));
        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());
        QCOMPARE(shell.marked(), QString("New tab"));
        QCOMPARE(shell.frame->viewInFront(), shell.newTab());

        // Another tab meanwhile, and back.
        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        QCOMPARE(shell.marked(), QString("Chat"));
        QVERIFY(shell.click(shell.tab("basecampium.newTab")));
        QCOMPARE(shell.marked(), QString("New tab"));

        QWidget* notes = shell.open("notes_ui");
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());
        QCOMPARE(shell.marked(), QString("New tab"));
        QVERIFY(shell.click(shell.tab("basecampium.tab.notes_ui")));
        QCOMPARE(shell.workspace()->currentWidget(), notes);
        QVERIFY(shell.service().open("draw_ui"));
        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        shell.open("draw_ui");
        QCOMPARE(shell.marked(), QString("Chat"));

        // From Settings, and an app that doesn't come.
        QVERIFY(shell.service().open("calc_ui"));
        QVERIFY(shell.service().go("settings"));
        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.service().section(), QString("workspace"));
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());
        QCOMPARE(shell.marked(), QString("New tab"));
        shell.service().appFailed("calc_ui");
        QCOMPARE(shell.workspace()->currentWidget(), shell.newTab());
        QCOMPARE(shell.marked(), QString("New tab"));
    }

    // A section waiting for its app says so, under a tab with its name.
    void aSectionHasATabWhileItsAppComes()
    {
        Shell shell;
        shell.open("chat_ui");
        QVERIFY(shell.service().go("app_manager"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Applications"}));
        QCOMPARE(shell.marked(), QString("Applications"));
        auto* waiting = shell.frame->findChild<QLabel*>("basecampium.waiting");
        QVERIFY(waiting);
        QCOMPARE(shell.pages()->currentWidget(), waiting);
        QVERIFY(!waiting->text().isEmpty());
        QVERIFY(shell.service().go("package_manager"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Applications", "Package Manager"}));
        QCOMPARE(shell.marked(), QString("Package Manager"));

        shell.open(sectionApp(ShellSection::PackageManager));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Applications", "Package Manager"}));
        QCOMPARE(shell.marked(), QString("Package Manager"));
    }

    // The core binds the shortcuts of the view in front again each time it
    // may be another: an app over an app, a page over a page.
    void itSaysWhenTheViewInFrontChanges()
    {
        Shell shell;
        QWidget* chat = shell.open("chat_ui");
        QWidget* notes = shell.open("notes_ui");
        QSignalSpy changed(shell.frame.get(), &ShellFrame::viewInFrontChanged);
        QVERIFY(shell.service().bringToFront("chat_ui"));
        QCOMPARE(changed.size(), 1);
        QCOMPARE(shell.frame->viewInFront(), chat);
        QVERIFY(shell.service().go("settings"));
        QCOMPARE(changed.size(), 2);
        QCOMPARE(shell.frame->viewInFront(), shell.settings);
        QVERIFY(shell.service().go("workspace"));
        QCOMPARE(changed.size(), 3);
        QVERIFY(shell.service().bringToFront("notes_ui"));
        QCOMPARE(changed.size(), 4);
        QCOMPARE(shell.frame->viewInFront(), notes);
    }

    // At a phone's width the tabs are its size to touch, and the New tab's
    // greeting fits on one line.
    void theTabsAndTheNewTabFollowTheirWidth()
    {
        Shell shell;
        QQuickItem* tab = shell.tab("basecampium.newTab");
        QQuickItem* greeting = findIn(shell.newTab(), "welcomePage.greeting");
        QVERIFY(tab && greeting);
        QVERIFY(tab->height() < 44);
        shell.frame->resize(390, 800);
        QTRY_COMPARE(tab->height(), 44.0);
        QTRY_COMPARE(shell.tabsView()->height(), qCeil(shell.tabsView()->rootObject()->property("implicitHeight").toReal()));
        QTRY_COMPARE(greeting->property("lineCount").toInt(), 1);
    }

    // Each app's view is told its width and its place in the window. An app
    // run from its sources is in a container, which has a new view after
    // each save.
    void anAppsViewFollowsItsWidth()
    {
        QTemporaryDir dir;
        QFile qml(dir.filePath("App.qml"));
        QVERIFY(qml.open(QIODevice::WriteOnly));
        qml.write("import QtQuick\nimport Logos.Theme\n"
                  "Item { property real seen: Theme.viewWidth; property size window: Theme.windowSize }\n");
        qml.close();
        const auto makeView = [&qml] {
            auto* view = new QQuickWidget;
            view->setResizeMode(QQuickWidget::SizeRootObjectToView);
            view->setSource(QUrl::fromLocalFile(qml.fileName()));
            return view;
        };
        const auto seen = [](QQuickWidget* view) { return view->rootObject()->property("seen").toInt(); };
        const auto window = [](QQuickWidget* view) { return view->rootObject()->property("window").toSize(); };

        Shell shell;
        auto* chat = makeView();
        shell.open("chat_ui", chat);
        QTRY_COMPARE(seen(chat), 1280);
        shell.frame->resize(390, 800);
        QTRY_COMPARE(seen(chat), 390);
        QCOMPARE(window(chat), QSize(390, 800));

        auto* notes = new ReloadingView;
        notes->load(makeView());
        shell.open("notes_ui", notes);
        QTRY_COMPARE(seen(notes->view), 390);
        notes->load(makeView());
        QTRY_COMPARE(seen(notes->view), 390);
        QCOMPARE(window(notes->view), QSize(390, 800));
    }

    // The view in front, for the shortcuts, is the one in the container.
    void anAppRunFromItsSourcesHasItsShortcuts()
    {
        Shell shell;
        auto* notes = new ReloadingView;
        notes->load(new QQuickWidget);
        shell.open("notes_ui", notes);
        QCOMPARE(shell.workspace()->currentWidget(), notes);
        QCOMPARE(shell.frame->viewInFront(), notes->view);
        notes->load(new QQuickWidget);
        QCOMPARE(shell.frame->viewInFront(), notes->view);
    }

    // Built after apps opened: each in its place, with its tab, a stopped
    // one's panel, the section shown.
    void itShowsWhatIsOpenAlready()
    {
        Shell shell(false);
        const QString apps = sectionApp(ShellSection::AppManager);
        QWidget* chat = shell.open("chat_ui");
        auto* panel = new QWidget;
        shell.views.setStoppedPanel("chat_ui", panel);
        shell.service().appStopped("chat_ui");
        QVERIFY(shell.service().go("app_manager"));
        QWidget* view = shell.open(apps);

        shell.build();
        QCOMPARE(shell.pages()->currentWidget(), view);
        QCOMPARE(shell.workspace()->currentWidget(), panel);
        QCOMPARE(shell.workspace()->indexOf(chat), -1);
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Applications"}));
        QCOMPARE(shell.marked(), QString("Applications"));
    }

    // A stopped app's panel takes its view's place, shown if it was; the
    // reopened app's new view replaces both, the New tab meanwhile (not the
    // app beside it, even for a moment).
    void aStoppedAppsPanelTakesItsPlace()
    {
        Shell shell;
        shell.open("notes_ui");
        QWidget* chat = shell.open("chat_ui");
        QList<QWidget*> shown;
        QObject::connect(shell.workspace(), &QStackedWidget::currentChanged, shell.workspace(),
                         [&shown, &shell](int index) { shown << shell.workspace()->widget(index); });
        auto* panel = new QWidget;
        shell.views.setStoppedPanel("chat_ui", panel);
        shell.service().appStopped("chat_ui");
        QCOMPARE(shown, QList<QWidget*>{panel});
        QCOMPARE(shell.marked(), QString("Chat"));
        QCOMPARE(shell.workspace()->indexOf(chat), -1);

    }

    // Its tab stays where it is, over "Loading…", and no other app shows.
    void aStoppedAppReopensInItsTab()
    {
        Shell shell;
        const QStringList tabs{"Notes", "Chat", "calc_ui"};
        shell.open("notes_ui");
        shell.open("chat_ui");
        shell.open("calc_ui");
        QVERIFY(shell.service().bringToFront("chat_ui"));
        QPointer<QWidget> panel = new QWidget;
        shell.views.setStoppedPanel("chat_ui", panel);
        shell.service().appStopped("chat_ui");

        const auto reopen = [&shell] {
            QVERIFY(shell.service().reopen("chat_ui"));
            shell.watch();
            shell.restartAsked();
        };
        reopen();
        QWidget* waiting = shell.page("basecampium.waitingApp");
        QVERIFY(waiting && waiting->isVisible());
        QCOMPARE(shell.shown, QList<QWidget*>{waiting});
        QCOMPARE(shell.workspace()->indexOf(panel), -1);
        QCOMPARE(shell.tabs(), tabs);
        QCOMPARE(shell.marked(), QString("Chat"));
        // Away and back.
        QVERIFY(shell.click(shell.plus()));
        QCOMPARE(shell.marked(), QString("New tab"));
        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        QCOMPARE(shell.marked(), QString("Chat"));
        QVERIFY(waiting->isVisible());
        QWidget* again = shell.arrives("chat_ui");
        QCOMPARE(shell.workspace()->currentWidget(), again);
        QCOMPARE(shell.tabs(), tabs + QStringList{"New tab"});
        QCOMPARE(shell.marked(), QString("Chat"));
        // An app like the others again: its tab stays as another comes to the front.
        QVERIFY(shell.click(shell.tab("basecampium.tab.notes_ui")));
        QCOMPARE(shell.tabs(), tabs + QStringList{"New tab"});
        shell.watch();
        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        QCOMPARE(shell.shown, QList<QWidget*>{again});

        // It doesn't come back: its tab goes, and the next one shows.
        reopen();
        shell.basecamp.host->loading.clear();
        shell.service().appFailed("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui", "New tab"}));
        QCOMPARE(shell.marked(), QString("calc_ui"));
        QCOMPARE(shell.workspace()->currentWidget(), shell.views.view("calc_ui"));
    }

    // Dragged there, its tab stays while the app restarts, whatever the person
    // shows meanwhile; the app comes to the front only if they stayed.
    void aRestartingAppKeepsItsPlace()
    {
        Shell shell;
        for (const char* name : {"notes_ui", "calc_ui", "chat_ui"}) shell.open(name);
        QVERIFY(shell.drag("basecampium.tab.chat_ui", "basecampium.tab.notes_ui"));
        const QStringList tabs{"Chat", "Notes", "calc_ui"};
        const auto restart = [&shell] {
            QVERIFY(shell.service().bringToFront("chat_ui"));
            QVERIFY(shell.service().reopen("chat_ui"));
            shell.restartAsked();
        };
        restart();
        QVERIFY(shell.click(shell.tab("basecampium.tab.notes_ui")));
        QCOMPARE(shell.tabs(), tabs);
        QCOMPARE(shell.marked(), QString("Notes"));
        shell.arrives("chat_ui");
        QCOMPARE(shell.tabs(), tabs);
        QCOMPARE(shell.marked(), QString("Notes"));

        // Picked again before it is here.
        restart();
        QVERIFY(shell.click(shell.tab("basecampium.tab.calc_ui")));
        QVERIFY(shell.click(shell.tab("basecampium.tab.chat_ui")));
        QCOMPARE(shell.workspace()->currentWidget(), shell.page("basecampium.waitingApp"));
        shell.arrives("chat_ui");
        QCOMPARE(shell.tabs(), tabs);
        QCOMPARE(shell.marked(), QString("Chat"));

        // Closed meanwhile, or it doesn't come: the tab goes, the other shows.
        for (const bool closed : {true, false}) {
            restart();
            QVERIFY(shell.click(shell.tab("basecampium.tab.notes_ui")));
            if (closed) QVERIFY(shell.click(shell.closeOf("basecampium.tab.chat_ui")));
            shell.basecamp.host->loading.clear();
            if (!closed) shell.service().appFailed("chat_ui");
            QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui"}));
            QCOMPARE(shell.marked(), QString("Notes"));
            shell.service().appFailed("chat_ui");
            shell.open("chat_ui");
            QVERIFY(shell.drag("basecampium.tab.chat_ui", "basecampium.tab.notes_ui"));
        }
    }

    // Nor does it lose its place when it restarts behind another.
    void anAppRestartingBehindAnotherKeepsItsPlace()
    {
        Shell shell;
        for (const char* name : {"chat_ui", "notes_ui", "calc_ui"}) shell.open(name);
        const QStringList tabs{"Chat", "Notes", "calc_ui"};
        QVERIFY(shell.service().reopen("chat_ui"));
        shell.restartAsked();
        QCOMPARE(shell.tabs(), tabs);
        QCOMPARE(shell.marked(), QString("calc_ui"));
        shell.arrives("chat_ui");
        QCOMPARE(shell.tabs(), tabs);
        QCOMPARE(shell.marked(), QString("calc_ui"));

        // It doesn't come back: its tab goes.
        QVERIFY(shell.service().reopen("chat_ui"));
        shell.restartAsked();
        shell.basecamp.host->loading.clear();
        shell.service().appFailed("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Notes", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("calc_ui"));
    }

    // Another app opened while the only one reopens: the first keeps its tab.
    void anAppOpensWhileTheOnlyOneReopens()
    {
        Shell shell;
        shell.open("chat_ui");
        QVERIFY(shell.service().reopen("chat_ui"));
        shell.restartAsked();
        QCOMPARE(shell.tabs(), QStringList{"Chat"});
        shell.basecamp.host->loading << "notes_ui";
        QVERIFY(shell.service().open("notes_ui"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes"}));
        QCOMPARE(shell.workspace()->currentWidget(), shell.page("basecampium.waitingApp"));
        shell.arrives("notes_ui");
        shell.arrives("chat_ui");
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes"}));
        QCOMPARE(shell.marked(), QString("Notes"));

        // From Settings, which stays in front until the app is here.
        QVERIFY(shell.service().bringToFront("chat_ui"));
        QVERIFY(shell.service().reopen("chat_ui"));
        shell.restartAsked();
        QVERIFY(shell.service().go("settings"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "Settings"}));
        shell.basecamp.host->loading << "calc_ui";
        QVERIFY(shell.service().open("calc_ui"));
        QCOMPARE(shell.tabs(), (QStringList{"Chat", "Notes", "Settings", "calc_ui"}));
        QCOMPARE(shell.marked(), QString("Settings"));
        QVERIFY(shell.service().go("workspace"));
        QCOMPARE(shell.marked(), QString("calc_ui"));
        QCOMPARE(shell.workspace()->currentWidget(), shell.page("basecampium.waitingApp"));
    }
};

QTEST_MAIN(BasecampiumFrameTest)
#include "basecampium_frame_test.moc"
