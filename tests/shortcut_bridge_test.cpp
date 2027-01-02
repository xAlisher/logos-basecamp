// srcdeps: ShortcutBridge.cpp
//
// Unit tests for ShortcutBridge. Uses inline QML in a QQuickWidget as a
// stand-in for plugin panes. Run via `nix build .#unit-tests -L`.

#include "ShortcutBridge.h"

#include <QtTest/QtTest>
#include <QApplication>
#include <QJSValue>
#include <QKeySequence>
#include <QLineEdit>
#include <QDockWidget>
#include <QMainWindow>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QPointer>
#include <QQuickWidget>
#include <QShortcut>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWidget>

namespace {

// Loads inline QML into a QQuickWidget and returns the widget.
QQuickWidget* makePane(const QString& qml, QWidget* parent = nullptr)
{
    auto* qw = new QQuickWidget(parent);
    qw->setResizeMode(QQuickWidget::SizeRootObjectToView);
    qw->setSource(QUrl(QStringLiteral("data:text/plain,")
                       + qml.toUtf8().toPercentEncoding()));
    QTest::qWait(50);
    return qw;
}

QObject* findShortcutByObjectName(QQuickWidget* qw, const QString& name)
{
    if (!qw || !qw->rootObject()) return nullptr;
    return qw->rootObject()->findChild<QObject*>(name);
}

int mirrorCount(QWidget* host)
{
    return host->findChildren<QShortcut*>().size();
}

// Let the bridge's QueuedConnection rebind hop settle.
void pump()
{
    QCoreApplication::sendPostedEvents();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    QCoreApplication::sendPostedEvents();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
}

// A pane with a shortcut for each key, and how often each has run.
QQuickWidget* makePaneWithKeys(const QStringList& keys, QWidget* parent)
{
    QString qml = QStringLiteral("import QtQuick\nItem { id: root; property var hits: ({})\n"
                                 "function hit(key) { hits[key] = (hits[key] || 0) + 1 }\n");
    for (const QString& key : keys)
        qml += QStringLiteral("Shortcut { sequence: \"%1\"; onActivated: root.hit(\"%1\") }\n").arg(key);
    return makePane(qml + QLatin1Char('}'), parent);
}

int hits(QQuickWidget* pane, const QString& key)
{
    return pane->rootObject()->property("hits").value<QJSValue>().property(key).toInt();
}

// A pane that counts in `hits` how often its own shortcut has run.
QQuickWidget* makeCountingPane(const QString& body, QWidget* parent)
{
    return makePane(QStringLiteral("import QtQuick\nimport QtQuick.Controls.Basic\n"
                                   "Item { id: root; property int hits: 0\n%1\n}").arg(body), parent);
}

int hits(QQuickWidget* pane)
{
    // -1 for one that didn't load.
    return pane->rootObject() ? pane->rootObject()->property("hits").toInt() : -1;
}

// Each way an app can have Ctrl+S (or Alt+S).
void addWaysToHaveAKey()
{
    QTest::addColumn<QString>("body");
    QTest::addColumn<int>("modifier");
    const auto add = [](const char* way, const char* body, Qt::KeyboardModifier modifier = Qt::ControlModifier) {
        QTest::newRow(way) << QString::fromLatin1(body) << int(modifier);
    };
    add("a sequence", "Shortcut { sequence: \"Ctrl+S\"; onActivated: ++root.hits }");
    add("a standard key", "Shortcut { sequence: StandardKey.Save; onActivated: ++root.hits }");
    add("a list of standard keys", "Shortcut { sequences: [StandardKey.Save]; onActivated: ++root.hits }");
    add("an action", "Action { shortcut: \"Ctrl+S\"; onTriggered: ++root.hits }");
    add("an action's standard key", "Action { shortcut: StandardKey.Save; onTriggered: ++root.hits }");
    add("a menu's action", "MenuBar { Menu { title: \"File\"; Action { text: \"Save\"; shortcut: \"Ctrl+S\"; onTriggered: ++root.hits } } }");
    add("made later", "Timer { running: true; interval: 150; onTriggered: later.active = true }\n"
                      "Loader { id: later; active: false; sourceComponent: Item { Shortcut { sequence: \"Ctrl+S\"; onActivated: ++root.hits } } }");
    add("a repeater's", "Repeater { model: 1; Item { Shortcut { sequence: \"Ctrl+S\"; onActivated: ++root.hits } } }");
    add("a list's", "ListView { width: 90; height: 90; model: 1; delegate: Item { height: 20; Action { shortcut: \"Ctrl+S\"; onTriggered: ++root.hits } } }");
    add("a button's letter", "Button { text: \"&Save\"; onClicked: ++root.hits }", Qt::AltModifier);
}

// Qt gives a button's text no Alt+letter on macOS (QKeySequence::mnemonic()).
#ifdef Q_OS_MACOS
constexpr bool kButtonsHaveLetters = false;
#else
constexpr bool kButtonsHaveLetters = true;
#endif

// A key as the window gets it: first a shortcut's, or it is typed.
void press(QWidget* window, Qt::Key key, bool repeated = false)
{
    qt_sendShortcutOverrideEvent(window->windowHandle(), 0, key, Qt::ControlModifier, {}, repeated);
    pump();
}

// The bridge as a frame drives it: the pane in front is the stack's current
// page, rescanned when it changes (LegacyFrame's viewInFrontChanged).
class StackBridge : public ShortcutBridge {
public:
    StackBridge(QWidget* host, QStackedWidget* stack)
        : ShortcutBridge(host, [stack] { return qobject_cast<QQuickWidget*>(stack->currentWidget()); })
    {
        connect(stack, &QStackedWidget::currentChanged, this, &ShortcutBridge::rebindDeferred);
    }
};

// Panes as Legacy has them: docks, behind one another as tabs. Qt doesn't hide
// one that is behind, it puts it outside the window.
struct Docks {
    QMainWindow window;
    QQuickWidget* front = nullptr;
    ShortcutBridge bridge{&window, [this] { return front; }};

    QDockWidget* add(QQuickWidget* pane)
    {
        auto* dock = new QDockWidget(&window);
        dock->setWidget(pane);
        window.addDockWidget(Qt::TopDockWidgetArea, dock);
        return dock;
    }

    void raise(QQuickWidget* pane)
    {
        front = pane;
        pane->parentWidget()->raise();
        bridge.rebindDeferred();
        QTest::qWait(200);
    }

    void press(int modifier) { QTest::keyClick(window.windowHandle(), Qt::Key_S, Qt::KeyboardModifier(modifier)); }
};

} // namespace

class ShortcutBridgeTest : public QObject {
    Q_OBJECT

private slots:
    // -----------------------------------------------------------------
    // Basic wiring
    // -----------------------------------------------------------------

    void mirrorsAreCreatedForCurrentPane()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { objectName: \"sc\"; sequence: \"Ctrl+K\" }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        QCOMPARE(mirrorCount(&host), 1);
    }

    void multipleShortcutsAllMirrored()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { sequence: \"Ctrl+K\" }\n"
            "  Shortcut { sequence: \"Ctrl+F\" }\n"
            "  Shortcut { sequence: \"Ctrl+P\" }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        QCOMPARE(mirrorCount(&host), 3);
    }

    void mirrorIsNamedAfterItsQmlShortcut()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { objectName: \"sc\"; sequence: \"Ctrl+K\" }\n"
            "  Shortcut { sequence: \"Ctrl+F\" }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        auto* named = host.findChild<QShortcut*>(QStringLiteral("shortcutBridge.mirror.sc"));
        QVERIFY(named);
        QCOMPARE(named->key(), QKeySequence(QStringLiteral("Ctrl+K")));
        // An unnamed QML shortcut leaves its mirror unnamed.
        QCOMPARE(mirrorCount(&host), 2);
        int unnamed = 0;
        for (QShortcut* sc : host.findChildren<QShortcut*>())
            if (sc->objectName().isEmpty()) ++unnamed;
        QCOMPARE(unnamed, 1);
    }

    // A frame with no QML view in front (a plain widget page) gives none.
    void noPaneInFrontIsIgnored()
    {
        QWidget host;
        host.show();
        pump();

        ShortcutBridge bridge(&host, [] { return nullptr; });
        pump();

        QCOMPARE(mirrorCount(&host), 0);
    }

    // -----------------------------------------------------------------
    // Fire dispatch
    // -----------------------------------------------------------------

    void mirrorActivatedInvokesQmlHandler()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  id: root\n"
            "  property int hits: 0\n"
            "  Shortcut { objectName: \"sc\"; sequence: \"Ctrl+K\";\n"
            "             onActivated: root.hits = root.hits + 1 }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        auto* mirror = host.findChild<QShortcut*>();
        QVERIFY(mirror);
        emit mirror->activated();
        pump();

        QCOMPARE(pane->rootObject()->property("hits").toInt(), 1);
    }

    // The mirror fires on the HOST, so without this the QML handler runs
    // while the pane still has no Qt keyboard focus. A handler that focuses
    // something then leaves the two halves of focus split: the item has
    // activeFocus inside the offscreen QQuickWindow and draws a caret, while
    // key events keep going to whichever widget actually holds focus. ⌘K on
    // the welcome page looked ready and swallowed every keystroke.
    //
    // focusWidget() rather than hasFocus(): the latter also requires an active
    // window, which a test run offscreen cannot rely on.
    void mirrorActivatedGivesThePaneKeyboardFocus()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        // Something else holds focus first, so passing is not just the pane
        // happening to be the only candidate.
        auto* other = new QLineEdit(&host);
        layout->addWidget(other);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { objectName: \"sc\"; sequence: \"Ctrl+K\" }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        other->setFocus();
        pump();
        QCOMPARE(host.focusWidget(), other);

        StackBridge bridge(&host, stack);
        pump();

        auto* mirror = host.findChild<QShortcut*>();
        QVERIFY(mirror);
        emit mirror->activated();
        pump();

        QCOMPARE(host.focusWidget(), pane);
    }

    // A disabled QML shortcut is skipped entirely — including the focus hand-off
    // above, which must not fire for a handler that is never going to run.
    void disabledQmlShortcutDoesNotStealFocus()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* other = new QLineEdit(&host);
        layout->addWidget(other);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { objectName: \"sc\"; sequence: \"Ctrl+K\"; enabled: false }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        other->setFocus();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        auto* mirror = host.findChild<QShortcut*>();
        if (mirror) {
            emit mirror->activated();
            pump();
        }

        QCOMPARE(host.focusWidget(), other);
    }

    // macOS first-press case: Qt fires activatedAmbiguously on the QML
    // shortcut (registered first). Bridge must still run the handler.
    void qmlAmbiguityInvokesQmlHandler()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  id: root\n"
            "  property int hits: 0\n"
            "  Shortcut { objectName: \"sc\"; sequence: \"Ctrl+K\";\n"
            "             onActivated: root.hits = root.hits + 1 }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        QObject* qml = findShortcutByObjectName(pane, "sc");
        QVERIFY(qml);
        QMetaObject::invokeMethod(qml, "activatedAmbiguously");
        pump();

        QCOMPARE(pane->rootObject()->property("hits").toInt(), 1);
    }

    void disabledQmlShortcutIsNotFired()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  id: root\n"
            "  property int hits: 0\n"
            "  Shortcut { objectName: \"sc\"; sequence: \"Ctrl+K\";\n"
            "             enabled: false\n"
            "             onActivated: root.hits = root.hits + 1 }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        auto* mirror = host.findChild<QShortcut*>();
        QVERIFY(mirror);
        emit mirror->activated();
        pump();

        QCOMPARE(pane->rootObject()->property("hits").toInt(), 0);
    }

    // -----------------------------------------------------------------
    // Improvements #1-#4 from the design review
    // -----------------------------------------------------------------

    // Widget-scoped shortcuts stay item-local — must not be promoted
    // to pane-wide via a mirror.
    void widgetScopedShortcutsAreNotMirrored()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { sequence: \"Ctrl+A\"; context: Qt.WidgetShortcut }\n"
            "  Shortcut { sequence: \"Ctrl+B\"; context: Qt.WidgetWithChildrenShortcut }\n"
            "  Shortcut { sequence: \"Ctrl+K\"; context: Qt.WindowShortcut }\n"
            "  Shortcut { sequence: \"Ctrl+F\"; context: Qt.ApplicationShortcut }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        // Only the two pane-wide / app-wide ones get mirrors.
        QCOMPARE(mirrorCount(&host), 2);
    }

    // `Shortcut { sequences: [...] }` mirrors one QShortcut per alt.
    void multiSequenceShortcutIsFullyMirrored()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { sequences: [\"Ctrl+K\", \"Ctrl+L\"] }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        QCOMPARE(mirrorCount(&host), 2);
    }

    // -----------------------------------------------------------------
    // Pane switching
    // -----------------------------------------------------------------

    void paneSwitchReplacesMirrors()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* paneA = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { sequence: \"Ctrl+A\" }\n"
            "  Shortcut { sequence: \"Ctrl+B\" }\n"
            "}\n",
            stack);
        auto* paneB = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { sequence: \"Ctrl+X\" }\n"
            "}\n",
            stack);
        stack->addWidget(paneA);
        stack->addWidget(paneB);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();
        QCOMPARE(mirrorCount(&host), 2);

        stack->setCurrentWidget(paneB);
        pump();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(mirrorCount(&host), 1);

        stack->setCurrentWidget(paneA);
        pump();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(mirrorCount(&host), 2);
    }

    void hiddenPaneShortcutsAreNotMirrored()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* visiblePane = makePane(
            "import QtQuick 2.15\n"
            "Item { Shortcut { sequence: \"Ctrl+V\" } }\n",
            stack);
        auto* hiddenPane = makePane(
            "import QtQuick 2.15\n"
            "Item { Shortcut { sequence: \"Ctrl+K\" } }\n",
            stack);
        stack->addWidget(visiblePane);
        stack->addWidget(hiddenPane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        const auto mirrors = host.findChildren<QShortcut*>();
        QCOMPARE(mirrors.size(), 1);
        QCOMPARE(mirrors.first()->key(), QKeySequence("Ctrl+V"));
    }

    // -----------------------------------------------------------------
    // Explicit rebind
    // -----------------------------------------------------------------

    void rebindDeferredPicksUpLateShortcuts()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item { objectName: \"root\" }\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();
        QCOMPARE(mirrorCount(&host), 0);

        // Splice a Shortcut in the way a Loader/dynamic Component would.
        QQmlEngine* eng = pane->engine();
        QQmlComponent comp(eng);
        comp.setData(
            "import QtQuick 2.15\n"
            "Shortcut { sequence: \"Ctrl+K\" }\n",
            QUrl("data:new-shortcut"));
        QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));
        QObject* sc = comp.create(eng->rootContext());
        QVERIFY(sc);
        sc->setParent(pane->rootObject());

        bridge.rebindDeferred();
        pump();

        QCOMPARE(mirrorCount(&host), 1);
    }

    // -----------------------------------------------------------------
    // QML replaced without a pane switch (basecamp#581)
    // -----------------------------------------------------------------

    // A mirror that outlived its QML shortcut used to fall back to firing
    // itself, which called the bridge again until the stack overflowed: a
    // hot reload, or a Loader swapping its item, then ⌘K, crashed Basecamp.
    void aMirrorWhoseQmlShortcutIsGoneDoesNothing()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  Shortcut { objectName: \"sc\"; sequence: \"Ctrl+K\" }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();

        QPointer<QShortcut> mirror = host.findChild<QShortcut*>();
        QVERIFY(mirror);
        delete findShortcutByObjectName(pane, QStringLiteral("sc"));
        QVERIFY(mirror);   // still here until the event loop runs
        emit mirror->activated();
        pump();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        QVERIFY(!mirror);
        QCOMPARE(mirrorCount(&host), 0);
    }

    // The QML shortcut that replaced it is mirrored, and fires its own handler.
    void aReplacedShortcutIsMirroredAgain()
    {
        QWidget host;
        auto* layout = new QVBoxLayout(&host);
        auto* stack = new QStackedWidget(&host);
        layout->addWidget(stack);

        auto* pane = makePane(
            "import QtQuick 2.15\n"
            "Item {\n"
            "  id: root\n"
            "  property int hits: 0\n"
            "  property bool shown: true\n"
            "  Loader {\n"
            "    active: root.shown\n"
            "    sourceComponent: Item {\n"
            "      Shortcut { sequence: \"Ctrl+K\"; onActivated: root.hits = root.hits + 1 }\n"
            "    }\n"
            "  }\n"
            "}\n",
            stack);
        stack->addWidget(pane);
        host.show();
        pump();

        StackBridge bridge(&host, stack);
        pump();
        QPointer<QShortcut> first = host.findChild<QShortcut*>();
        QVERIFY(first);

        QObject* root = pane->rootObject();
        root->setProperty("shown", false);
        root->setProperty("shown", true);
        // The Loader's old item, then the mirror, go by deleteLater.
        for (int i = 0; i < 2; ++i) {
            pump();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        pump();

        QVERIFY(!first);
        QCOMPARE(mirrorCount(&host), 1);
        emit host.findChild<QShortcut*>()->activated();
        pump();
        QCOMPARE(root->property("hits").toInt(), 1);
    }

    // -----------------------------------------------------------------
    // Whose a key is: the pane in front, else the frame's, at every press.
    // Qt also matches the shortcuts of a hidden pane, and gives a key that
    // several have to each in turn.
    // -----------------------------------------------------------------

    void aPaneBehindHasNoKeys()
    {
        QMainWindow window;
        auto* stack = new QStackedWidget(&window);
        window.setCentralWidget(stack);
        auto* front = makePaneWithKeys({"Ctrl+K"}, stack);
        auto* behind = makePaneWithKeys({"Ctrl+K", "Ctrl+J"}, stack);
        // One never shown yet, as an app reopened at start.
        auto* neverShown = makePaneWithKeys({"Ctrl+K", "Ctrl+J"}, stack);
        for (QWidget* pane : {front, behind, neverShown}) stack->addWidget(pane);
        StackBridge bridge(stack, stack);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        stack->setCurrentWidget(behind);
        pump();
        press(&window, Qt::Key_J);
        QCOMPARE(hits(behind, "Ctrl+J"), 1);

        stack->setCurrentWidget(front);
        pump();
        for (int i = 0; i < 6; ++i) press(&window, Qt::Key_K);
        press(&window, Qt::Key_J);
        QCOMPARE(hits(front, "Ctrl+K"), 6);
        QCOMPARE(hits(behind, "Ctrl+K"), 0);
        QCOMPARE(hits(behind, "Ctrl+J"), 1);
        QCOMPARE(hits(neverShown, "Ctrl+K") + hits(neverShown, "Ctrl+J"), 0);
    }

    void aPanesKeyRunsOnceInFrontAndNotBehind_data() { addWaysToHaveAKey(); }
    void aPanesKeyRunsOnceInFrontAndNotBehind()
    {
        QFETCH(QString, body);
        QFETCH(int, modifier);
        if (modifier == Qt::AltModifier && !kButtonsHaveLetters) QSKIP("macOS: no Alt+letter for a button");
        QMainWindow window;
        auto* stack = new QStackedWidget(&window);
        window.setCentralWidget(stack);
        auto* pane = makeCountingPane(body, stack);
        auto* other = makeCountingPane({}, stack);
        for (QWidget* page : {pane, other}) stack->addWidget(page);
        StackBridge bridge(stack, stack);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTest::qWait(200);
        const auto pressed = [&] {
            for (int i = 0; i < 4; ++i) QTest::keyClick(window.windowHandle(), Qt::Key_S, Qt::KeyboardModifier(modifier));
            return hits(pane);
        };
        QCOMPARE(pressed(), 4);
        // However often it has been behind.
        for (int time = 1; time <= 3; ++time) {
            stack->setCurrentWidget(other);
            pump();
            QCOMPARE(pressed(), 4 * time);
            stack->setCurrentWidget(pane);
            pump();
            QCOMPARE(pressed(), 4 * time + 4);
        }
    }

    // Each press, whatever way each has the key; but a button's letter that two
    // panes have goes to each in turn.
    void aKeyThatAPaneBehindHasTooIsTheFronts_data() { addWaysToHaveAKey(); }
    void aKeyThatAPaneBehindHasTooIsTheFronts()
    {
        QFETCH(QString, body);
        QFETCH(int, modifier);
        if (modifier == Qt::AltModifier && !kButtonsHaveLetters) QSKIP("macOS: no Alt+letter for a button");
        QMainWindow window;
        auto* stack = new QStackedWidget(&window);
        window.setCentralWidget(stack);
        auto* front = makeCountingPane(body, stack);
        auto* behind = makeCountingPane(modifier == Qt::AltModifier ? QString() : body, stack);
        auto* sequence = makeCountingPane("Shortcut { sequence: \"Ctrl+S\"; onActivated: ++root.hits }", stack);
        for (QWidget* page : {behind, front, sequence}) stack->addWidget(page);
        stack->setCurrentWidget(front);
        StackBridge bridge(stack, stack);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        QTest::qWait(200);
        for (int i = 0; i < 6; ++i) QTest::keyClick(window.windowHandle(), Qt::Key_S, Qt::KeyboardModifier(modifier));
        QCOMPARE(hits(front), 6);
        QCOMPARE(hits(behind) + hits(sequence), 0);
    }

    void aPaneInADockBehindHasNoKeys_data() { addWaysToHaveAKey(); }
    void aPaneInADockBehindHasNoKeys()
    {
        QFETCH(QString, body);
        QFETCH(int, modifier);
        if (modifier == Qt::AltModifier && !kButtonsHaveLetters) QSKIP("macOS: no Alt+letter for a button");
        Docks docks;
        auto* pane = makeCountingPane(body, &docks.window);
        auto* same = makeCountingPane(modifier == Qt::AltModifier ? QString() : body, &docks.window);
        auto* other = makeCountingPane({}, &docks.window);
        docks.window.tabifyDockWidget(docks.add(pane), docks.add(same));
        docks.window.tabifyDockWidget(qobject_cast<QDockWidget*>(same->parentWidget()), docks.add(other));
        docks.window.show();
        QVERIFY(QTest::qWaitForWindowActive(&docks.window));
        docks.raise(pane);
        QVERIFY(same->isVisible());
        for (int i = 0; i < 6; ++i) docks.press(modifier);
        QCOMPARE(hits(pane), 6);
        QCOMPARE(hits(same), 0);
        docks.raise(other);
        for (int i = 0; i < 6; ++i) docks.press(modifier);
        QCOMPARE(hits(pane), 6);
        QCOMPARE(hits(same), 0);
    }

    // A key that only a pane behind has is typed in the one in front: Escape
    // closes its popup, and Return and Ctrl+Z are what its QML makes of them.
    void aPaneBehindKeepsNoKeyFromTheFront()
    {
        Docks docks;
        auto* front = makeCountingPane(
            "Popup { id: popup; focus: true; visible: true; width: 50; height: 50; onClosed: { ++root.hits; keys.forceActiveFocus() } }\n"
            "Item { id: keys; Keys.onPressed: event => {\n"
            "    if (event.key === Qt.Key_Return || (event.key === Qt.Key_Z && event.modifiers === Qt.ControlModifier)) ++root.hits } }",
            &docks.window);
        auto* behind = makeCountingPane("Shortcut { sequences: [\"Esc\", \"Return\", \"Ctrl+Z\"]; onActivated: ++root.hits }",
                                        &docks.window);
        docks.window.tabifyDockWidget(docks.add(front), docks.add(behind));
        docks.window.show();
        QVERIFY(QTest::qWaitForWindowActive(&docks.window));
        docks.raise(front);
        front->setFocus();
        QTest::keyClick(docks.window.windowHandle(), Qt::Key_Escape);
        QTRY_COMPARE(hits(front), 1);
        QTest::keyClick(docks.window.windowHandle(), Qt::Key_Return);
        QCOMPARE(hits(front), 2);
        QTest::keyClick(docks.window.windowHandle(), Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(hits(front), 3);
        QCOMPARE(hits(behind), 0);
    }

    // Both on screen: a key that both have is that of the one in front, each
    // time; one that only the other has still works.
    void ofTwoPanesSideBySideTheOneInFrontHasTheKey_data() { addWaysToHaveAKey(); }
    void ofTwoPanesSideBySideTheOneInFrontHasTheKey()
    {
        QFETCH(QString, body);
        QFETCH(int, modifier);
        if (modifier == Qt::AltModifier && !kButtonsHaveLetters) QSKIP("macOS: no Alt+letter for a button");
        Docks docks;
        auto* left = makeCountingPane(body, &docks.window);
        auto* right = makeCountingPane(body, &docks.window);
        auto* none = makeCountingPane({}, &docks.window);
        for (QQuickWidget* pane : {left, right, none}) docks.add(pane);
        docks.window.resize(900, 300);
        docks.window.show();
        QVERIFY(QTest::qWaitForWindowActive(&docks.window));
        docks.raise(left);
        if (modifier == Qt::AltModifier) {
            // A letter that two buttons have goes to each in turn.
            for (int i = 0; i < 6; ++i) docks.press(modifier);
            QCOMPARE(hits(left), 3);
            QCOMPARE(hits(right), 3);
            return;
        }
        for (int i = 0; i < 6; ++i) docks.press(modifier);
        QCOMPARE(hits(left), 6);
        QCOMPARE(hits(right), 0);
        docks.raise(right);
        for (int i = 0; i < 6; ++i) docks.press(modifier);
        QCOMPARE(hits(left), 6);
        QCOMPARE(hits(right), 6);
        delete left->parentWidget();
        docks.raise(none);
        for (int i = 0; i < 6; ++i) docks.press(modifier);
        QCOMPARE(hits(right), 12);
    }

    // Turned off in the one in front, the key is that of the one beside it,
    // also if one behind has it.
    void aKeyThatIsOffInFrontIsTheOneBesides()
    {
        Docks docks;
        auto* front = makePaneWithKeys({"Ctrl+S"}, &docks.window);
        auto* beside = makePaneWithKeys({"Ctrl+S"}, &docks.window);
        auto* behind = makePaneWithKeys({"Ctrl+S"}, &docks.window);
        docks.add(beside);
        docks.window.tabifyDockWidget(docks.add(behind), docks.add(front));
        docks.window.resize(900, 300);
        docks.window.show();
        QVERIFY(QTest::qWaitForWindowActive(&docks.window));
        docks.raise(front);
        QObject* own = front->rootObject()->findChildren<QObject*>().value(0);
        QVERIFY(own && own->setProperty("enabled", false));
        docks.press(Qt::ControlModifier);
        QCOMPARE(hits(front, "Ctrl+S"), 0);
        QCOMPARE(hits(beside, "Ctrl+S"), 1);
        QCOMPARE(hits(behind, "Ctrl+S"), 0);
    }

    // A standard key is a number in QML, not that digit.
    void aStandardKeyIsNotADigit()
    {
        QMainWindow window;
        auto* stack = new QStackedWidget(&window);
        window.setCentralWidget(stack);
        auto* pane = makeCountingPane("Shortcut { sequence: StandardKey.Close; onActivated: ++root.hits }", stack);
        stack->addWidget(pane);
        StackBridge bridge(stack, stack);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        pump();
        QTest::keyClick(window.windowHandle(), Qt::Key('0' + int(QKeySequence::Close)));
        QCOMPARE(hits(pane), 0);
    }

    // An app's own window has its keys, whichever pane is in front.
    void aPanesOwnWindowKeepsItsKeys()
    {
        QMainWindow window;
        auto* stack = new QStackedWidget(&window);
        window.setCentralWidget(stack);
        auto* pane = makeCountingPane(
            "property var own: Window { objectName: \"own\"; width: 200; height: 100; visible: true\n"
            "Shortcut { sequence: \"Ctrl+S\"; onActivated: ++root.hits } }", stack);
        for (QWidget* page : {pane, makeCountingPane({}, stack)}) stack->addWidget(page);
        StackBridge bridge(stack, stack);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QWindow* own = nullptr;
        for (QWindow* any : QGuiApplication::allWindows()) if (any->objectName() == "own") own = any;
        QVERIFY(own);
        for (const int page : {0, 1}) {
            stack->setCurrentIndex(page);
            pump();
            own->show();
            own->requestActivate();
            QTRY_COMPARE(QGuiApplication::focusWindow(), own);
            const int before = hits(pane);
            for (int i = 0; i < 3; ++i) QTest::keyClick(own, Qt::Key_S, Qt::ControlModifier);
            QCOMPARE(hits(pane), before + 3);
        }
    }

    // One the frame reserves is never a pane's, whatever way it has it.
    // The frame's keys are its window's: in an app's own one a field may claim
    // such a key over the app's shortcut.
    void aReservedKeyIsTheAppsInItsOwnWindow()
    {
        QMainWindow window;
        auto* host = new QWidget(&window);
        window.setCentralWidget(host);
        auto* pane = makeCountingPane(
            "property var own: Window { objectName: \"own\"; width: 200; height: 100; visible: true\n"
            "Shortcut { sequence: \"Ctrl+S\"; onActivated: root.hits += 10 }\n"
            "Item { focus: true; Keys.onShortcutOverride: event => { event.accepted = true }\n"
            "Keys.onPressed: event => { if (event.key === Qt.Key_S) ++root.hits } } }", host);
        auto* frames = new QShortcut(QKeySequence("Ctrl+S"), host);
        ShortcutBridge::reserve(frames);
        QSignalSpy runs(frames, &QShortcut::activated);
        ShortcutBridge bridge(host, [pane] { return pane; });
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        pump();
        QWindow* own = nullptr;
        for (QWindow* any : QGuiApplication::allWindows()) if (any->objectName() == "own") own = any;
        QVERIFY(own);
        own->show();
        own->requestActivate();
        QTRY_COMPARE(QGuiApplication::focusWindow(), own);
        QTest::keyClick(own, Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(hits(pane), 1);
        QCOMPARE(runs.size(), 0);
    }

    void aReservedKeyIsTheFramesAtEveryPress_data()
    {
        QTest::addColumn<QString>("body");
        for (const auto& [way, body] : std::initializer_list<std::pair<const char*, const char*>>{
                 {"no key", ""},
                 {"a sequence", "Shortcut { sequence: \"Ctrl+W\"; onActivated: ++root.hits }"},
                 {"a standard key", "Shortcut { sequences: [StandardKey.Close]; onActivated: ++root.hits }"},
                 {"an action", "Action { shortcut: \"Ctrl+W\"; onTriggered: ++root.hits }"},
                 {"a key press", "Item { focus: true; Keys.onPressed: event => { if (event.key === Qt.Key_W) ++root.hits } }"},
                 {"a key press kept from shortcuts", "Item { focus: true; Keys.onShortcutOverride: event => event.accepted = true\n"
                                                     "Keys.onPressed: event => { if (event.key === Qt.Key_W) ++root.hits } }"},
                 {"the first of two", "Shortcut { sequence: \"Ctrl+W, Ctrl+S\"; onActivated: ++root.hits }"}})
            QTest::newRow(way) << QString::fromLatin1(body);
    }
    void aReservedKeyIsTheFramesAtEveryPress()
    {
        QFETCH(QString, body);
        QMainWindow window;
        auto* stack = new QStackedWidget(&window);
        window.setCentralWidget(stack);
        auto* front = makeCountingPane(body, stack);
        auto* behind = makeCountingPane(body, stack);
        for (QWidget* page : {front, behind}) stack->addWidget(page);
        auto* reserved = new QShortcut(QKeySequence("Ctrl+W"), stack);
        reserved->setAutoRepeat(false);
        ShortcutBridge::reserve(reserved);
        int runs = 0;
        connect(reserved, &QShortcut::activated, stack, [&runs] { ++runs; });
        StackBridge bridge(stack, stack);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        front->setFocus();
        pump();
        for (int i = 1; i <= 6; ++i) {
            QTest::keyClick(window.windowHandle(), Qt::Key_W, Qt::ControlModifier);
            QCOMPARE(runs, i);
        }
        QCOMPARE(hits(front) + hits(behind), 0);
        press(&window, Qt::Key_W, true);
        QCOMPARE(runs, 6);
    }

    // What is over the frame has the keyboard: no pane's key works then, nor
    // the frame's; its own do, and the window's.
    void noKeyWorksUnderWhatIsOverTheFrame()
    {
        QMainWindow window;
        auto* host = new QWidget(&window);
        window.setCentralWidget(host);
        auto* stack = new QStackedWidget(host);
        auto* pane = makeCountingPane("Shortcut { sequence: \"Ctrl+S\"; onActivated: ++root.hits }\n"
                                      "Shortcut { sequence: \"Esc\"; onActivated: ++root.hits }\n"
                                      "Action { shortcut: \"Ctrl+D\"; onTriggered: ++root.hits }", stack);
        stack->addWidget(pane);
        auto* over = makeCountingPane("Shortcut { sequence: \"Ctrl+O\"; onActivated: ++root.hits }\n"
                                      "Item { focus: true; Keys.onEscapePressed: ++root.hits }", host);
        int frames = 0;
        for (const char* key : {"Ctrl+W", "Ctrl+K"}) {
            auto* own = new QShortcut(QKeySequence(key), stack);
            if (own->key() == QKeySequence("Ctrl+W")) ShortcutBridge::reserve(own);
            connect(own, &QShortcut::activated, stack, [&frames] { ++frames; });
        }
        int windows = 0;
        connect(new QShortcut(QKeySequence("Ctrl+Q"), &window), &QShortcut::activated, stack, [&windows] { ++windows; });
        bool shown = true;
        ShortcutBridge bridge(host, [pane] { return pane; }, [&] { return shown ? over : nullptr; });
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        const auto all = [&window] {
            for (const auto key : {Qt::Key_S, Qt::Key_D, Qt::Key_W, Qt::Key_K, Qt::Key_Q})
                QTest::keyClick(window.windowHandle(), key, Qt::ControlModifier);
        };
        // Whether or not it has the focus.
        for (QWidget* focus : {pane, over}) {
            focus->setFocus();
            pump();
            all();
        }
        QCOMPARE(hits(pane) + frames, 0);
        QCOMPARE(windows, 2);
        QTest::keyClick(window.windowHandle(), Qt::Key_Escape);
        QTest::keyClick(window.windowHandle(), Qt::Key_O, Qt::ControlModifier);
        QCOMPARE(hits(over), 2);
        QCOMPARE(hits(pane), 0);

        shown = false;
        pane->setFocus();
        all();
        QTest::keyClick(window.windowHandle(), Qt::Key_Escape);
        QCOMPARE(hits(pane), 3);
        QCOMPARE(frames, 2);
        QCOMPARE(windows, 3);
    }

    // An item that belongs to one and is drawn in another is found once.
    void anItemMovedIntoAnotherHasOneMirror()
    {
        QWidget host;
        auto* pane = makeCountingPane("Item { Item { parent: other; Shortcut { sequence: \"Ctrl+S\"; onActivated: ++root.hits } } }\nItem { id: other }", &host);
        QTRY_COMPARE(pane->status(), QQuickWidget::Ready);
        ShortcutBridge bridge(&host, [pane] { return pane; });
        bridge.rebindDeferred();
        pump();
        QCOMPARE(host.findChildren<QShortcut*>().size(), 1);
    }

    // However the pane has it: each press, not each other one.
    void aFramesKeyIsAnyPanesFirst_data() { addWaysToHaveAKey(); }
    void aFramesKeyIsAnyPanesFirst()
    {
        QFETCH(QString, body);
        QFETCH(int, modifier);
        if (modifier == Qt::AltModifier) return;   // no frame has a letter's key
        QMainWindow window;
        auto* stack = new QStackedWidget(&window);
        window.setCentralWidget(stack);
        auto* pane = makeCountingPane(body.toUtf8(), stack);
        stack->addWidget(pane);
        QShortcut frames(QKeySequence("Ctrl+S"), &window);
        QSignalSpy runs(&frames, &QShortcut::activated);
        StackBridge bridge(&window, stack);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        bridge.rebindDeferred();
        QTest::qWait(250);
        for (int i = 0; i < 4; ++i) press(&window, Qt::Key_S);
        QCOMPARE(hits(pane), 4);
        QCOMPARE(runs.size(), 0);
    }

    void aFramesKeyIsThePanesFirst()
    {
        QMainWindow window;
        auto* stack = new QStackedWidget(&window);
        window.setCentralWidget(stack);
        auto* with = makePaneWithKeys({"Ctrl+K"}, stack);
        auto* without = makePaneWithKeys({"Ctrl+J"}, stack);
        for (QWidget* pane : {with, without}) stack->addWidget(pane);
        auto* frames = new QShortcut(QKeySequence("Ctrl+K"), stack);
        frames->setAutoRepeat(false);
        int runs = 0;
        connect(frames, &QShortcut::activated, stack, [&runs] { ++runs; });
        StackBridge bridge(stack, stack);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        pump();
        for (int i = 0; i < 6; ++i) press(&window, Qt::Key_K);
        QCOMPARE(hits(with, "Ctrl+K"), 6);
        QCOMPARE(runs, 0);

        // Turned off, it is the frame's.
        QObject* own = with->rootObject()->findChildren<QObject*>().value(0);
        QVERIFY(own && own->setProperty("enabled", false));
        press(&window, Qt::Key_K);
        QCOMPARE(runs, 1);
        QVERIFY(own->setProperty("enabled", true));

        stack->setCurrentWidget(without);
        pump();
        for (int i = 0; i < 6; ++i) press(&window, Qt::Key_K);
        QCOMPARE(runs, 7);
        // Nor does one the frame turned off run.
        frames->setEnabled(false);
        press(&window, Qt::Key_K);
        QCOMPARE(runs, 7);
        frames->setEnabled(true);
        // Held down, it runs once, if the frame says so.
        for (int i = 0; i < 3; ++i) press(&window, Qt::Key_K, true);
        QCOMPARE(runs, 7);
        QCOMPARE(hits(with, "Ctrl+K"), 6);
    }
};

QTEST_MAIN(ShortcutBridgeTest)
#include "shortcut_bridge_test.moc"
