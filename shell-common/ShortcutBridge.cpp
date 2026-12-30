#include "ShortcutBridge.h"

#include <QCoreApplication>
#include <QDebug>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QScopedValueRollback>
#include <QSet>
#include <QShortcut>
#include <QShortcutEvent>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QWidget>

namespace {
// Substring match — QQuickShortcut lives in QtQuick and its moc'd class
// name is stable across Qt 6.x variants.
constexpr auto kShortcutClass = "QQuickShortcut";
constexpr auto kReserved = "shortcutBridge.reserved";

bool isQmlShortcut(const QObject* object)
{
    return QLatin1String(object->metaObject()->className()).contains(QLatin1String(kShortcutClass));
}

// The window whose QML has this shortcut; null for a QShortcut.
const QWindow* windowOf(const QObject* shortcut)
{
    for (; shortcut; shortcut = shortcut->parent()) {
        const auto* item = qobject_cast<const QQuickItem*>(shortcut);
        if (item && item->window()) return item->window();
    }
    return nullptr;
}

// Not isVisible(): a dock behind another as a tab is, outside the window.
bool isOnScreen(const QQuickWidget* view)
{
    return !view->visibleRegion().isEmpty();
}

// The keys a pane's QML object has: a Shortcut's, for the whole pane, or an
// Action's. A standard key is a number.
QList<QKeySequence> keysOf(const QObject* object)
{
    QList<QKeySequence> keys;
    const auto add = [&keys](const QVariant& key) {
        const bool standard = key.metaType().id() == QMetaType::Int;
        const QKeySequence sequence = standard
            ? QKeySequence(static_cast<QKeySequence::StandardKey>(key.toInt())) : QKeySequence(key.toString());
        if (!sequence.isEmpty()) keys << sequence;
    };
    if (object->inherits("QQuickAction")) {
        add(object->property("shortcut"));
    } else if (isQmlShortcut(object)) {
        const int context = object->property("context").toInt();
        if (context == Qt::WidgetShortcut || context == Qt::WidgetWithChildrenShortcut) return keys;
        const QVariantList sequences = object->property("sequences").toList();
        for (const QVariant& key : sequences) {
            if (key.metaType().id() == QMetaType::Int)
                keys << QKeySequence::keyBindings(static_cast<QKeySequence::StandardKey>(key.toInt()));
            else add(key);
        }
        if (sequences.isEmpty()) add(object->property("sequence"));
    }
    return keys;
}
// What the QML holds. A Repeater's or a list's items are in it only as items
// drawn, not as objects.
QList<QObject*> objectsIn(QObject* top)
{
    QList<QObject*> found{top};
    QSet<QObject*> seen{top};   // an item can be in both
    for (qsizetype i = 0; i < found.size(); ++i) {
        QObjectList next = found.at(i)->children();
        if (const auto* item = qobject_cast<QQuickItem*>(found.at(i)))
            for (QQuickItem* child : item->childItems()) next << child;
        for (QObject* child : std::as_const(next)) {
            if (seen.contains(child)) continue;
            seen << child;
            found << child;
        }
    }
    return found;
}

} // namespace

ShortcutBridge::ShortcutBridge(QWidget* host, PaneProvider pane, PaneProvider over)
    : QObject(host)
    , m_host(host)
    , m_pane(std::move(pane))
    , m_over(std::move(over))
{
    qApp->installEventFilter(this);
    rebindDeferred();
}

void ShortcutBridge::reserve(QShortcut* frames)
{
    frames->setProperty(kReserved, true);
}

// Qt matches the shortcuts of every QML view in the window, hidden ones too,
// and gives a key that several have to each in turn.
bool ShortcutBridge::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride) {   // comes before each
        auto* press = static_cast<QKeyEvent*>(event);
        m_press.reset(press->clone());
        // Escape and the like are typed in what is over the frame.
        const QQuickWidget* over = m_over ? m_over() : nullptr;
        if (over && over->hasFocus() && !(press->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier))) {
            press->accept();
            return true;
        }
        // Whoever has the focus could keep the key from every shortcut.
        const int key = press->key() == Qt::Key_Backtab ? int(Qt::Key_Tab) : press->key();
        const QShortcut* frames = framesShortcut(QKeyCombination(press->modifiers(), Qt::Key(key)));
        if (!frames || !frames->property(kReserved).toBool()) return QObject::eventFilter(watched, event);
        press->ignore();
        return true;
    }
    if (event->type() != QEvent::Shortcut) return QObject::eventFilter(watched, event);
    if (isUnderSomething(watched)) return true;
    const auto* shortcut = static_cast<QShortcutEvent*>(event);
    QQuickWidget* front = m_over ? m_over() : nullptr;
    if (!front && m_pane) front = m_pane();
    // Beside the pane in front, which may have the key too, or behind it.
    const QQuickWidget* view = viewOf(watched);
    const bool beside = view && view != front;
    const bool behind = beside && !isOnScreen(view);
    if (!behind && !shortcut->isAmbiguous()) return QObject::eventFilter(watched, event);
    QShortcut* frames = framesShortcut(shortcut->key());
    const bool reserved = frames && frames->property(kReserved).toBool();
    if (beside || reserved || watched == frames) {
        const bool ran = !reserved && runShown(shortcut->key());
        if (!ran && frames && (frames->autoRepeat() || !m_press || !m_press->isAutoRepeat())) emit frames->activated();
        // A button's letter beside isn't among those runShown() knows.
        if (!ran && !frames && behind) typePress();
        if (ran || frames || behind) return true;
    }
    // One made since the last scan has no mirror, whose signal would run it.
    if (!isQmlShortcut(watched) || m_qmlToMirrors.contains(watched)) return QObject::eventFilter(watched, event);
    run(watched, front);
    return true;
}

// Qt took it for a shortcut, so nobody has got it.
void ShortcutBridge::typePress()
{
    const auto* focus = qobject_cast<QQuickWidget*>(m_host->window()->focusWidget());
    if (m_typing || !m_press || !focus) return;
    QKeyEvent typed(QEvent::KeyPress, m_press->key(), m_press->modifiers(), m_press->text(), m_press->isAutoRepeat());
    // Qt tries the shortcuts once more for a key that is sent.
    const QScopedValueRollback<bool> typing(m_typing, true);
    QCoreApplication::sendEvent(focus->quickWindow(), &typed);
}

QQuickWidget* ShortcutBridge::viewOf(const QObject* shortcut) const
{
    const QWindow* window = windowOf(shortcut);
    if (!window) return nullptr;
    for (QQuickWidget* view : m_host->findChildren<QQuickWidget*>())
        if (view->quickWindow() == window) return view;
    return nullptr;
}

bool ShortcutBridge::isUnderSomething(const QObject* shortcut) const
{
    const QQuickWidget* over = m_over ? m_over() : nullptr;
    if (!over) return false;
    // A QQuickWidget's window is never visible, an app's own is.
    if (const QWindow* window = windowOf(shortcut)) return window != over->quickWindow() && !window->isVisible();
    return m_host->isAncestorOf(qobject_cast<QWidget*>(shortcut->parent()));
}

QShortcut* ShortcutBridge::framesShortcut(const QKeySequence& key) const
{
    if (!m_host->isActiveWindow()) return nullptr;
    for (QShortcut* own : m_host->findChildren<QShortcut*>())
        if (!m_mirrorToQml.contains(own) && own->key() == key && own->isEnabled()) return own;
    return nullptr;
}

bool ShortcutBridge::runShown(const QKeySequence& key)
{
    QList<QQuickWidget*> views = m_host->findChildren<QQuickWidget*>();
    if (QQuickWidget* pane = m_pane ? m_pane() : nullptr) views.prepend(pane);
    for (QQuickWidget* view : std::as_const(views)) {
        if (!isOnScreen(view) || !view->rootObject()) continue;
        for (QObject* own : objectsIn(view->rootObject())) {
            if (!keysOf(own).contains(key) || !own->property("enabled").toBool()) continue;
            run(own, view);
            return true;
        }
    }
    return false;
}

void ShortcutBridge::run(QObject* qml, QQuickWidget* pane)
{
    if (pane) pane->setFocus(Qt::ShortcutFocusReason);
    QMetaObject::invokeMethod(qml, qml->inherits("QQuickAction") ? "trigger" : "activated", Qt::DirectConnection);
}

void ShortcutBridge::rebindDeferred()
{
    // Queued: currentChanged often fires mid-swap and the new pane's
    // QML may still be Loading — let the frame settle before scanning.
    QMetaObject::invokeMethod(this, &ShortcutBridge::rebind,
                              Qt::QueuedConnection);
}

void ShortcutBridge::rebind()
{
    clearMirrors();
    if (QQuickWidget* pane = m_pane ? m_pane() : nullptr)
        scanPane(pane);
}

bool ShortcutBridge::scanPane(QQuickWidget* pane)
{
    if (!pane) return false;

    // QML still loading — retry when Ready, otherwise findChildren would
    // return empty and we'd silently miss all its shortcuts.
    if (pane->status() != QQuickWidget::Ready) {
        m_transientConns.append(
            connect(pane, &QQuickWidget::statusChanged,
                    this, [this](QQuickWidget::Status s) {
                        if (s == QQuickWidget::Ready) rebindDeferred();
                    }));
        return false;
    }

    QQuickItem* root = pane->rootObject();
    if (!root) return false;

    for (QObject* obj : objectsIn(root)) {
        if (!isQmlShortcut(obj)) continue;
        mirrorOneShortcut(obj);
        m_qmlToPane.insert(obj, pane);
    }

    if (!m_mirrors.isEmpty()) {
        qDebug() << "ShortcutBridge: bound" << m_mirrors.size()
                 << "QML shortcut(s) on pane"
                 << pane->metaObject()->className();
    }
    return true;
}

void ShortcutBridge::mirrorOneShortcut(QObject* obj)
{
    // Guards against a future Qt class whose name coincidentally
    // contains "QQuickShortcut" but isn't one.
    if (obj->metaObject()->indexOfSignal("activated()") < 0) return;

    // Widget-scoped shortcuts are deliberately item-local — don't
    // silently promote them to pane-wide via a mirror (keysOf has none).
    // `sequences` is a list of alternatives — mirror each so any of them fires.
    const QList<QKeySequence> keys = keysOf(obj);
    for (const QKeySequence& seq : keys) {
        // ApplicationShortcut: we've already scoped by "this pane is
        // current" via mirror lifetime, so widget/window scoping would
        // just re-introduce the offscreen-window problem.
        auto* mirror = new QShortcut(seq, m_host);
        mirror->setContext(Qt::ApplicationShortcut);
        // Named after its QML shortcut, so a UI test can find this one mirror.
        if (!obj->objectName().isEmpty())
            mirror->setObjectName(QStringLiteral("shortcutBridge.mirror.") + obj->objectName());
        mirror->setEnabled(obj->property("enabled").toBool());
        // UniqueConnection makes this loop safe on two axes:
        //   * a QML Shortcut can declare multiple sequences (each mirrored)
        //     — the enabledChanged→slot wire should still be one connection
        //     per QML shortcut, not one per sequence.
        //   * rebind() clears the C++ mirrors but leaves the QML shortcuts
        //     alive (they belong to the pane's QML tree). The next scan
        //     would re-connect the same signal, and without this flag
        //     onQmlShortcutEnabledChanged() would fire N times per change
        //     after N pane switches.
        connect(obj, SIGNAL(enabledChanged()),
                this, SLOT(onQmlShortcutEnabledChanged()),
                Qt::UniqueConnection);
        // A pane can replace its QML (a Loader, a hot reload) without the
        // stack switching: its mirrors must go with it.
        connect(obj, &QObject::destroyed,
                this, &ShortcutBridge::onQmlShortcutDestroyed,
                Qt::UniqueConnection);
        m_mirrorToQml.insert(mirror, obj);
        m_qmlToMirrors.insert(obj, QPointer<QShortcut>(mirror));

        // Three-way wiring covers Qt's ambiguity cycling: on platforms
        // where the QML shortcut also matches, Qt alternates
        // `activatedAmbiguously` between the two sides — hooking both
        // ends means the handler always runs on the first press.
        // String signals: QQuickShortcut has no public header.
        connect(mirror, SIGNAL(activated()),
                this,   SLOT(onWiredShortcut()));
        connect(mirror, SIGNAL(activatedAmbiguously()),
                this,   SLOT(onWiredShortcut()));
        connect(obj,    SIGNAL(activatedAmbiguously()),
                this,   SLOT(onWiredShortcut()), Qt::UniqueConnection);
        m_mirrors.append(mirror);
    }
}

void ShortcutBridge::onQmlShortcutEnabledChanged()
{
    QObject* qml = sender();
    if (!qml) return;
    const bool enabled = qml->property("enabled").toBool();
    for (auto it = m_qmlToMirrors.constFind(qml);
         it != m_qmlToMirrors.constEnd() && it.key() == qml; ++it) {
        if (QShortcut* m = it.value()) m->setEnabled(enabled);
    }
}

void ShortcutBridge::onQmlShortcutDestroyed(QObject* qml)
{
    // Called from its destructor: `qml` is only a key here.
    if (!m_qmlToMirrors.contains(qml)) return;
    for (const QPointer<QShortcut>& mirror : m_qmlToMirrors.values(qml)) {
        if (!mirror) continue;
        mirror->disconnect(this);
        m_mirrorToQml.remove(mirror.data());
        m_mirrors.removeAll(mirror);
        mirror->setEnabled(false);
        mirror->deleteLater();
    }
    m_qmlToMirrors.remove(qml);
    m_qmlToPane.remove(qml);
    // Whatever replaced it gets mirrored.
    rebindDeferred();
}

void ShortcutBridge::clearMirrors()
{
    for (QPointer<QShortcut> sc : m_mirrors) {
        if (!sc) continue;
        // No longer a mirror, nor one of the frame's shortcuts until it goes.
        sc->setEnabled(false);
        sc->deleteLater();
    }
    m_mirrors.clear();
    m_mirrorToQml.clear();
    m_qmlToMirrors.clear();
    m_qmlToPane.clear();

    // Drop pending statusChanged hooks so the old pane's late-Ready
    // signal doesn't retrigger a rebind after we've moved on.
    for (const QMetaObject::Connection& c : m_transientConns) disconnect(c);
    m_transientConns.clear();
}

void ShortcutBridge::onWiredShortcut()
{
    QObject* src = sender();
    if (!src) return;

    // Mirror → its QML target; QML shortcut itself → use directly. A mirror
    // whose QML shortcut is gone does nothing: firing the mirror itself
    // would call this again, until the stack overflows (basecamp#581).
    QPointer<QObject> qml = src;
    if (qobject_cast<QShortcut*>(src)) {
        qml = m_mirrorToQml.value(src);
        if (!qml) return;
    }

    // Check enabled at fire time so `enabled: someBinding` still works.
    if (!qml->property("enabled").toBool()) return;
    run(qml, m_qmlToPane.value(qml.data()));
}
