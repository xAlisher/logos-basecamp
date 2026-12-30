#pragma once

#include <QHash>
#include <QKeyEvent>
#include <QList>
#include <QMetaObject>
#include <QMultiHash>
#include <QObject>
#include <QPointer>

#include <functional>
#include <memory>

class QQuickWidget;
class QKeySequence;
class QShortcut;
class QWidget;

// Mirrors QML `Shortcut { }` blocks inside the current pane's QQuickWidget
// as real C++ QShortcuts on the host, so they fire despite the offscreen
// QQuickWindow limitation. Plugin authors write ordinary QML — the bridge
// does the rest automatically on pane switch.
//
// A key is the pane's in front if it has a Shortcut or an Action for it, else
// the frame's (a QShortcut under the host); a view behind has none. One the
// frame reserves is always the frame's. While something is over the frame, a
// dialog say, neither has any.
class ShortcutBridge : public QObject {
    Q_OBJECT
public:
    // The pane in front (the shell frame's viewInFront()); null for none.
    using PaneProvider = std::function<QQuickWidget*()>;

    // `over`: what is over the frame and has the keyboard; null for nothing.
    ShortcutBridge(QWidget* host, PaneProvider pane, PaneProvider over = {});

    // For a frame's own shortcut: no pane can have its key.
    static void reserve(QShortcut* frames);

    // Re-scan the pane in front. Call when it changes or new QML
    // materialises in it (plugin arrival, dock swap).
    void rebindDeferred();

    // On the application: sees each shortcut before its owner does.
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onWiredShortcut();
    void onQmlShortcutEnabledChanged();
    void onQmlShortcutDestroyed(QObject* qml);

private:
    void rebind();
    void clearMirrors();
    // Scan a pane's QML tree and mirror its Shortcuts. Returns false if
    // the QML wasn't Ready yet (a statusChanged hook was installed).
    bool scanPane(QQuickWidget* pane);
    void mirrorOneShortcut(QObject* qmlShortcut);
    // Runs what a view on screen has for the key, the pane in front first;
    // false if none does.
    bool runShown(const QKeySequence& key);
    // The last key, as typed, to what has the keyboard.
    void typePress();
    // The QML view that has the shortcut; null for a QShortcut.
    QQuickWidget* viewOf(const QObject* shortcut) const;
    // A pane's Shortcut or Action, giving the pane the keyboard.
    void run(QObject* qml, QQuickWidget* pane);
    // Of a pane or the frame, with something over them.
    bool isUnderSomething(const QObject* shortcut) const;
    // The frame's own for the key, while its window is in use; or null.
    QShortcut* framesShortcut(const QKeySequence& key) const;

    QWidget*                             m_host;
    PaneProvider                         m_pane;
    PaneProvider                         m_over;

    QList<QPointer<QShortcut>>           m_mirrors;
    QHash<QObject*, QPointer<QObject>>   m_mirrorToQml;
    QHash<QObject*, QPointer<QQuickWidget>> m_qmlToPane;
    QMultiHash<QObject*, QPointer<QShortcut>> m_qmlToMirrors;
    QList<QMetaObject::Connection>       m_transientConns;
    std::unique_ptr<QKeyEvent>           m_press;   // the last key
    bool                                 m_typing = false;
};
