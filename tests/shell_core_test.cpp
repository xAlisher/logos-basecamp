// srcdeps: ShellCore.cpp ShellFrame.cpp FrameClient.cpp FrameService.cpp OpenAppsStore.cpp ShellDevQml.cpp ShellPicture.cpp ShortcutBridge.cpp
// libdeps: Logos::DesignSystem
//
// ShellCore with a frame of the test's own, over Basecamp's frame service (a
// real FrameService on a fake host): the views the host gives are kept by app
// name, a stopped app gets its panel before the frame shows it, and what the
// frame and the panels ask reaches Basecamp through FrameClient. No Legacy
// code is built in. The shell's QML isn't in unit tests: the dialogs and the
// first-run setup are stand-ins, the core's other views load nothing.
// tests/qml and the UI tests cover the real ones.

#include "FrameClient.h"
#include "ShellCore.h"
#include "ShellSections.h"
#include "fake_shell_host.h"

#include <QAbstractItemModel>
#include <QDir>
#include <QMainWindow>
#include <QPointer>
#include <QPushButton>
#include <QQuickItem>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QShortcut>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

namespace {

// Places nothing: what is in front is the test's to say, or a stopped app's
// panel, which takes its view's place unannounced.
class FakeFrame : public ShellFrame {
public:
    explicit FakeFrame(const ShellFrameParts& parts)
        : ShellFrame(parts), given(parts), area(new QWidget(this))
    {
        connect(parts.api->apps(), &QAbstractItemModel::dataChanged, this, [this](const QModelIndex& row) {
            const FrameClient::App app = api()->at(row.row());
            if (app.stopped) front = qobject_cast<QQuickWidget*>(views().stoppedPanel(app.name));
        });
    }
    ~FakeFrame() override
    {
        if (!closesOnItsWayOut.isEmpty()) api()->close(closesOnItsWayOut);
    }

    ShellFrameParts given;
    QWidget* area;
    QPointer<QQuickWidget> front;
    QPointer<QQuickWidget> over;
    QString closesOnItsWayOut;

    QQuickWidget* viewInFront() const override { return front; }
    QQuickWidget* viewOver() const override { return over; }
    QWidget* contentArea() const override { return area; }
    int tooltipListeners() const { return receivers(SIGNAL(tooltipRequested(QString,QPointF))); }
};

struct Shell {
    FakeShellHost host;
    FakeFrame* frame = nullptr;
    ShellCore core{&host, [this](const ShellFrameParts& parts) {
        frame = new FakeFrame(parts);
        return frame;
    }};
    FrameService& service() { return host.service(); }
    QStringList& calls() { return host.frameHost().calls; }
};

// An app's view with a Ctrl+K shortcut.
QQuickWidget* makeShortcutPane(QWidget* parent)
{
    auto* pane = new QQuickWidget(parent);
    pane->setSource(QUrl(QStringLiteral("data:text/plain,") + QString::fromUtf8(QByteArray(
        "import QtQuick\nItem { Shortcut { sequence: \"Ctrl+K\" } }\n").toPercentEncoding())));
    return pane;
}

void pump()
{
    for (int i = 0; i < 2; ++i) {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
}

} // namespace

class ShellCoreTest : public QObject {
    Q_OBJECT

    QTemporaryDir m_qml;

private slots:
    void initTestCase()
    {
        const auto write = [this](const QString& file, const QByteArray& text) {
            QFile qml(m_qml.filePath("Basecamp/Shell/" + file));
            return qml.open(QIODevice::WriteOnly) && qml.write(text) == text.size();
        };
        QVERIFY(QDir(m_qml.path()).mkpath("Basecamp/Shell"));
        QVERIFY(write("OverlayDialogs.qml", R"(
            import QtQuick
            import QtQuick.Controls.Basic
            Item {
                id: root
                property bool anyDialogOpen: dialog.visible
                property alias dialog: dialog
                property string tooltipText
                property rect toastRect
                property rect contentArea
                signal overlayActiveChanged(bool active)
                onAnyDialogOpenChanged: overlayActiveChanged(anyDialogOpen)
                Dialog { id: dialog; modal: true; closePolicy: Popup.CloseOnEscape; width: 90; height: 90; Button { text: "Close"; onClicked: dialog.close() } }
            })"));
        QVERIFY(write("OnboardingShell.qml", R"(
            import QtQuick
            import QtQuick.Controls.Basic
            Item {
                signal finished()
                Row { Button { objectName: "first" } Button { objectName: "last" } }
            })"));
        qputenv("DEV_QML_PATH", m_qml.path().toUtf8());
        qputenv("LOGOS_QML_HOT_RELOAD", "0");
    }

    // A dialog has the keyboard while it is up: what is typed doesn't reach
    // the app behind it, and Escape closes it. Then the app has it again.
    void aDialogHasTheKeyboard()
    {
        Shell shell;
        shell.core.resize(400, 300);
        auto* app = new QPushButton(shell.frame->area);
        auto* other = new QPushButton(shell.frame->area);
        app->show();
        other->show();
        shell.core.show();
        QVERIFY(QTest::qWaitForWindowActive(&shell.core));
        QSignalSpy pressed(app, &QPushButton::clicked);
        QObject* overlay = nullptr;
        for (auto* view : shell.core.findChildren<QQuickWidget*>())
            if (view->rootObject() && view->rootObject()->property("dialog").isValid()) overlay = view->rootObject();
        QVERIFY(overlay);
        auto* dialog = overlay->property("dialog").value<QObject*>();

        for (QPushButton* before : {app, other}) {
            before->setFocus();
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY(dialog->property("opened").toBool());
            QVERIFY(!before->hasFocus());
            QTest::keyClick(shell.core.windowHandle(), Qt::Key_Space);
            // A tooltip meanwhile changes nothing.
            emit shell.frame->tooltipRequested("Chat", {});
            emit shell.frame->tooltipRequested({}, {});
            QCOMPARE(pressed.size(), 0);
            QTest::keyClick(shell.core.windowHandle(), Qt::Key_Escape);
            QTRY_VERIFY(!dialog->property("visible").toBool());
            QVERIFY(before->hasFocus());
        }

        // Its buttons are a Tab away.
        QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
        QTRY_VERIFY(dialog->property("opened").toBool());
        QTest::keyClick(shell.core.windowHandle(), Qt::Key_Tab);
        QTest::keyClick(shell.core.windowHandle(), Qt::Key_Space);
        QTRY_VERIFY(!dialog->property("visible").toBool());

        // Without a dialog, a tooltip leaves the keyboard where it is.
        emit shell.frame->tooltipRequested("Chat", {});
        QVERIFY(other->hasFocus());

        // Off the screen meanwhile, as a dock behind others: the view in front.
        auto* view = new QQuickWidget(shell.frame->area);
        view->show();
        shell.frame->front = view;
        QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
        other->move(-2000, 0);
        QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        QTRY_VERIFY(view->hasFocus());
    }

    // A toast lets the keyboard be where it is: a click on it, as on its link
    // or its close button, takes no more than the click.
    void aClickOnAToastLeavesTheKeyboard()
    {
        Shell shell;
        shell.core.resize(400, 300);
        auto* app = new QPushButton(shell.frame->area);
        app->show();
        shell.core.show();
        QVERIFY(QTest::qWaitForWindowActive(&shell.core));
        QQuickWidget* overlay = nullptr;
        for (auto* view : shell.core.findChildren<QQuickWidget*>())
            if (view->rootObject() && view->rootObject()->property("dialog").isValid()) overlay = view;
        QVERIFY(overlay);
        app->setFocus();
        QVERIFY(overlay->rootObject()->setProperty("toastRect", QRectF(100, 100, 80, 40)));
        QTRY_VERIFY(overlay->isVisible());
        QTest::mouseClick(overlay, Qt::LeftButton, {}, {120, 120});
        QVERIFY(app->hasFocus());
        QCOMPARE(shell.core.childAt(120, 120), overlay);

        auto* offline = shell.core.findChild<QQuickWidget*>("offlineToast");
        QVERIFY(offline);
        offline->setGeometry(100, 200, 80, 40);
        offline->show();
        QTest::mouseClick(offline, Qt::LeftButton, {}, {20, 20});
        QVERIFY(app->hasFocus());
    }

    // The first-run setup has it from the start.
    void theFirstRunSetupHasTheKeyboard()
    {
        FakeShellHost host;
        host.backend.setProperty("onboardingRequired", true);
        FakeFrame* frame = nullptr;
        QMainWindow window;
        window.setCentralWidget(new ShellCore(&host, [&frame](const ShellFrameParts& parts) {
            frame = new FakeFrame(parts);
            return frame;
        }));
        auto* app = new QPushButton(frame->area);
        auto* view = new QQuickWidget(frame->area);
        frame->front = view;
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        auto* setup = qobject_cast<QQuickWidget*>(window.focusWidget());
        QVERIFY(setup && setup->rootObject());
        QVERIFY(setup->rootObject()->metaObject()->indexOfSignal("finished()") >= 0);
        QVERIFY(!app->hasFocus());
        // Tab stays in it: past the last button is the first again.
        QStringList reached;
        for (int i = 0; i < 3; ++i) {
            QTest::keyClick(window.windowHandle(), Qt::Key_Tab);
            QCOMPARE(window.focusWidget(), setup);
            const QQuickItem* item = setup->quickWindow()->activeFocusItem();
            reached << (item ? item->objectName() : QString());
        }
        QCOMPARE(reached, (QStringList{"first", "last", "first"}));
        QVERIFY(QMetaObject::invokeMethod(setup->rootObject(), "finished"));
        QCOMPARE(window.focusWidget(), view);
    }

    void theFrameIsTheCoresAndHasItsParts()
    {
        Shell shell;
        QVERIFY(shell.frame);
        QCOMPARE(shell.frame->parentWidget(), &shell.core);
        QCOMPARE(shell.frame->given.api, shell.core.api());
        QCOMPARE(shell.core.api()->service(), static_cast<QObject*>(&shell.service()));
        QCOMPARE(shell.frame->given.views, &shell.core.views());
        QVERIFY(shell.core.views().settings());
        QCOMPARE(shell.frame->given.backend, &shell.host.backend);
        QCOMPARE(shell.host.observer, static_cast<IShellObserver*>(&shell.core));
    }

    // The view comes before its row, and goes after it.
    void anAppsViewIsKeptByName()
    {
        Shell shell;
        QWidget view;
        QStringList seen;
        QObject watching;
        connect(shell.service().apps(), &QAbstractItemModel::rowsInserted, &watching,
                [&] { seen << (shell.core.views().view("chat_ui") ? "view" : "none"); });
        connect(shell.service().apps(), &QAbstractItemModel::rowsRemoved, &watching,
                [&] { seen << (shell.core.views().view("chat_ui") ? "view" : "none"); });
        shell.host.openView(&view, "chat_ui");
        QCOMPARE(shell.core.views().view("chat_ui"), &view);
        QCOMPARE(shell.core.api()->rowOf("chat_ui"), 0);
        shell.host.closeView(&view, "chat_ui");
        QVERIFY(!shell.core.views().view("chat_ui"));
        QCOMPARE(seen, (QStringList{"view", "view"}));
        shell.core.onPluginWindowRemoveRequested(&view);   // gone: nothing
    }

    // The old row goes while the frame still has the old view.
    void aNewViewOfAnOpenAppReplacesIt()
    {
        Shell shell;
        QWidget earlier, later;
        shell.host.openView(&earlier, "chat_ui");
        shell.service().appStopped("chat_ui");
        QPointer<QWidget> panel = shell.core.views().stoppedPanel("chat_ui");
        QVERIFY(panel);
        QList<QWidget*> seen;
        QObject watching;
        const auto look = [&] { seen << shell.core.views().view("chat_ui"); };
        connect(shell.service().apps(), &QAbstractItemModel::rowsAboutToBeRemoved, &watching, look);
        connect(shell.service().apps(), &QAbstractItemModel::rowsInserted, &watching, look);
        shell.host.openView(&later, "chat_ui");
        QCOMPARE(seen, (QList<QWidget*>{&earlier, &later}));
        QCOMPARE(shell.core.views().view("chat_ui"), &later);
        QCOMPARE(shell.core.api()->count(), 1);
        QVERIFY(!shell.core.api()->at(0).stopped);
        QTRY_VERIFY(!panel);
    }

    // FrameClient: Basecamp's frame, read and asked by type.
    void theClientReadsAndAsksBasecamp()
    {
        Shell shell;
        shell.host.frameHost().titles.insert("chat_ui", "Chat");
        shell.host.frameHost().icons.insert("chat_ui", "file:///apps/chat_ui/icon.png");
        QWidget chat, apps;
        const QString appsName = sectionApp(ShellSection::AppManager);
        shell.host.openView(&chat, "chat_ui");
        shell.host.openView(&apps, appsName);
        FrameClient* client = shell.core.api();
        QCOMPARE(client->count(), 2);
        QCOMPARE(client->at(0).name, QString("chat_ui"));
        QCOMPARE(client->at(0).title, QString("Chat"));
        QCOMPARE(client->at(0).iconPath, QString("file:///apps/chat_ui/icon.png"));
        QCOMPARE(client->at(0).section, int(ShellSection::Workspace));
        QCOMPARE(client->at(1).section, int(ShellSection::AppManager));
        QCOMPARE(client->at(1).iconPath, QString());
        QCOMPARE(client->at(2).name, QString());
        QCOMPARE(client->rowOf(appsName), 1);
        QCOMPARE(client->rowOf("notes_ui"), -1);
        QCOMPARE(client->front(), QString("chat_ui"));
        QCOMPARE(client->section(), int(ShellSection::Workspace));

        QSignalSpy sections(client, &FrameClient::sectionChanged);
        QSignalSpy fronts(client, &FrameClient::frontChanged);
        QVERIFY(client->go(ShellSection::Settings));
        QCOMPARE(client->section(), int(ShellSection::Settings));
        QVERIFY(!client->go(-1));
        QVERIFY(client->bringToFront({}));
        QVERIFY(!client->bringToFront(appsName));
        QVERIFY(client->close("chat_ui"));
        QVERIFY(!client->close(appsName));
        QVERIFY(client->reopen(appsName));
        QVERIFY(client->open("notes_ui"));
        QVERIFY(!client->open({}));
        QTRY_COMPARE(shell.calls(),
                     (QStringList{"unload chat_ui", "restart " + appsName, "load notes_ui"}));
        QCOMPARE(sections.size(), 1);
        QCOMPARE(fronts.size(), 2);
    }

    // The core's panel is there by the time the frame hears of the stop.
    void aStoppedAppGetsItsPanelBeforeTheFrameShowsIt()
    {
        Shell shell;
        QWidget view;
        shell.host.openView(&view, "chat_ui");
        shell.service().appStopped("chat_ui");
        QPointer<QWidget> panel = shell.core.views().stoppedPanel("chat_ui");
        QVERIFY(panel);
        QCOMPARE(shell.frame->front.data(), panel.data());
        pump();
        QVERIFY(panel);   // the core's until its app goes

        // Once only, and only for an app whose view it has.
        shell.service().appStopped("chat_ui");
        QCOMPARE(shell.core.views().stoppedPanel("chat_ui"), panel.data());
        shell.service().appOpened("notes_ui");
        shell.service().appStopped("notes_ui");
        QVERIFY(!shell.core.views().stoppedPanel("notes_ui"));
    }

    // Its Reopen and Close go to Basecamp, which says what happens.
    void aStoppedPanelAsksBasecamp()
    {
        Shell shell;
        QWidget view;
        shell.host.openView(&view, "chat_ui");
        shell.service().appStopped("chat_ui");
        QVERIFY(QMetaObject::invokeMethod(&shell.core, "onStoppedAppReopenRequested",
                                          Q_ARG(QString, "chat_ui")));
        QVERIFY(QMetaObject::invokeMethod(&shell.core, "onStoppedAppCloseRequested",
                                          Q_ARG(QString, "chat_ui")));
        QCOMPARE(shell.calls(), (QStringList{"restart chat_ui", "unload chat_ui"}));
    }

    void aStoppedPanelGoesWithItsApp()
    {
        Shell shell;
        QWidget view;
        shell.host.openView(&view, "chat_ui");
        shell.service().appStopped("chat_ui");
        QPointer<QWidget> panel = shell.core.views().stoppedPanel("chat_ui");
        QVERIFY(panel);
        shell.host.closeView(&view, "chat_ui");
        QTRY_VERIFY(!panel);
    }

    // The frame's tooltips show over everything: the core's overlay.
    void theCoreShowsTheFramesTooltips()
    {
        Shell shell;
        QCOMPARE(shell.frame->tooltipListeners(), 1);
    }

    // The shortcuts in force are those of the frame's view in front.
    void shortcutsFollowTheViewInFront()
    {
        Shell shell;
        shell.core.show();
        QQuickWidget* pane = makeShortcutPane(shell.frame);
        QTRY_COMPARE(pane->status(), QQuickWidget::Ready);
        pane->show();
        pump();
        QCOMPARE(shell.core.findChildren<QShortcut*>().size(), 0);

        shell.frame->front = pane;
        emit shell.frame->viewInFrontChanged();
        QTRY_COMPARE(shell.core.findChildren<QShortcut*>().size(), 1);

        shell.frame->front = nullptr;
        emit shell.frame->viewInFrontChanged();
        QTRY_COMPARE(shell.core.findChildren<QShortcut*>().size(), 0);
    }

    // Nor does the frame have its keys under what it shows over itself, a
    // menu: as under a dialog.
    void theFramesKeysWaitForWhatItShowsOverItself()
    {
        Shell shell;
        shell.core.show();
        QVERIFY(QTest::qWaitForWindowActive(&shell.core));
        auto* menu = new QQuickWidget(shell.frame);
        QShortcut key(Qt::CTRL | Qt::Key_J, shell.frame);
        QSignalSpy ran(&key, &QShortcut::activated);
        const auto press = [&shell] { QTest::keyClick(shell.core.windowHandle(), Qt::Key_J, Qt::ControlModifier); };
        press();
        QCOMPARE(ran.size(), 1);
        shell.frame->over = menu;
        press();
        QCOMPARE(ran.size(), 1);
        shell.frame->over = nullptr;
        press();
        QCOMPARE(ran.size(), 2);
    }

    // A stopped app's shortcuts go with its view, whether or not the frame
    // says what's in front changed.
    void aStoppedAppsShortcutsGo()
    {
        Shell shell;
        shell.core.show();
        QQuickWidget* pane = makeShortcutPane(shell.frame);
        QTRY_COMPARE(pane->status(), QQuickWidget::Ready);
        pane->show();
        shell.host.openView(pane, "chat_ui");
        shell.frame->front = pane;
        emit shell.frame->viewInFrontChanged();
        QTRY_COMPARE(shell.core.findChildren<QShortcut*>().size(), 1);

        shell.service().appStopped("chat_ui");
        QTRY_COMPARE(shell.core.findChildren<QShortcut*>().size(), 0);
    }

    // The offline notice floats over the frame's content wherever the frame
    // puts it, moved or resized.
    void theOfflineNoticeFollowsTheContent()
    {
        FakeShellHost host;
        host.backend.setProperty("online", false);
        FakeFrame* frame = nullptr;
        ShellCore core(&host, [&frame](const ShellFrameParts& parts) {
            frame = new FakeFrame(parts);
            return frame;
        });
        core.resize(400, 300);
        core.show();
        QVERIFY(QTest::qWaitForWindowExposed(&core));
        auto* toast = core.findChild<QQuickWidget*>("offlineToast");
        QVERIFY(toast && !toast->isHidden());
        const auto over = [&] { return QRect(frame->area->mapTo(&core, QPoint()), frame->area->size()); };

        frame->area->setGeometry(0, 0, 200, 100);
        QTRY_COMPARE(toast->geometry(), over());
        frame->area->move(60, 40);
        QTRY_COMPARE(toast->geometry(), over());
    }

    void theHostLetsGoOfTheCore()
    {
        FakeShellHost host;
        {
            ShellCore core(&host, [](const ShellFrameParts& parts) { return new FakeFrame(parts); });
            core.detachFromHost();
            QVERIFY(!host.observer);
            host.setObserver(&core);
        }
        QVERIFY(!host.observer);
    }

    // The core watches the frame's content (for the offline notice). The
    // frame goes first, and is no longer asked for its content as it goes:
    // a half-destroyed frame has no contentArea() to call.
    void theFrameGoesFirstUnasked()
    {
        FakeShellHost host;
        host.backend.setProperty("online", false);
        {
            ShellCore core(&host, [](const ShellFrameParts& parts) { return new FakeFrame(parts); });
            core.show();
            QVERIFY(QTest::qWaitForWindowExposed(&core));
        }
        QVERIFY(!host.observer);
    }

    // Nothing the frame asks on its way out reaches Basecamp.
    void whatTheFrameAsksOnItsWayOutGoesNowhere()
    {
        FakeShellHost host;
        QWidget view;
        {
            ShellCore core(&host, [](const ShellFrameParts& parts) {
                auto* frame = new FakeFrame(parts);
                frame->closesOnItsWayOut = QStringLiteral("chat_ui");
                return frame;
            });
            host.openView(&view, "chat_ui");
        }
        QVERIFY(host.frameHost().calls.isEmpty());
    }
};

QTEST_MAIN(ShellCoreTest)
#include "shell_core_test.moc"
