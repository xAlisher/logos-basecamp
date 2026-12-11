#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

class QTabBar;
class QWidget;
class QWindow;

// Measures a tab switch, from the press on the tab (or the switch itself, for
// a shortcut) to the first frame the window shows with the new tab in it.
// Measurement only: off unless BASECAMP_TAB_TIMING is set, then one line a
// switch on stderr (docs/experiments/TAB-SWITCH.md):
//
//   TABSWITCH key=<key> visit=first|again stack=<ms> sync=<ms> frame=<ms>
//             settle=<ms> renders=<n> end=quiet|cap|interrupted
//
//   all times from the press on the tab (a shortcut: from the switch)
//
//   stack   current page swapped (the stack and its show/hide)
//   sync    every currentKeyChanged handler returned: nothing paints before
//   frame   the window's first composed frame after the switch
//   settle  the last frame in which the tab's own QML rendered, before
//           400 ms without one (capped at 3 s: a spinner never settles)
class TabSwitchProbe : public QObject
{
public:
    // Null unless BASECAMP_TAB_TIMING is set.
    static TabSwitchProbe* create(QTabBar* strip, QObject* parent);

    void begin(const QString& key, QWidget* content);
    void stackDone();
    void handlersDone();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    TabSwitchProbe(QTabBar* strip, QObject* parent);
    void finish(const char* why);
    void armQuiet();

    QElapsedTimer m_clock;
    qint64 m_press = -1;
    qint64 m_t0 = -1;
    qint64 m_stack = -1;
    qint64 m_sync = -1;
    qint64 m_frame = -1;
    qint64 m_lastRender = -1;
    qint64 m_settle = -1;
    int m_renders = 0;
    bool m_pending = false;
    bool m_firstVisit = false;
    QString m_key;
    QSet<QString> m_seen;
    QPointer<QWidget> m_top;
    QPointer<QWindow> m_window;
    QList<QMetaObject::Connection> m_conns;
    int m_quietGen = 0;
};
