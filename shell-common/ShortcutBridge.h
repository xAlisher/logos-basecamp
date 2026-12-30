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
// Only a view on screen has keys, a Shortcut's or an Action's: Qt would give a
// view behind it its own too.
class ShortcutBridge : public QObject {
    Q_OBJECT
public:
    // The pane in front (the shell frame's viewInFront()); null for none.
    using PaneProvider = std::function<QQuickWidget*()>;

    ShortcutBridge(QWidget* host, PaneProvider pane);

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
    // Runs what a view on screen has for the key, the pane in front first.
    bool runShown(const QKeySequence& key);
    // The last key, as typed, to what has the keyboard.
    void typePress();
    // The QML view that has the shortcut; null for a QShortcut.
    QQuickWidget* viewOf(const QObject* shortcut) const;
    // A pane's Shortcut or Action, giving the pane the keyboard.
    void run(QObject* qml, QQuickWidget* pane);

    QWidget*                             m_host;
    PaneProvider                         m_pane;
    std::unique_ptr<QKeyEvent>           m_press;   // the last key
    bool                                 m_typing = false;

    QList<QPointer<QShortcut>>           m_mirrors;
    QHash<QObject*, QPointer<QObject>>   m_mirrorToQml;
    QHash<QObject*, QPointer<QQuickWidget>> m_qmlToPane;
    QMultiHash<QObject*, QPointer<QShortcut>> m_qmlToMirrors;
    QList<QMetaObject::Connection>       m_transientConns;
};
