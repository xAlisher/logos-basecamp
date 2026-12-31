#pragma once

#include <QMargins>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QTimer>

#include <optional>

class QMouseEvent;
class QQuickWidget;
class QWidget;

// BasecampiumWindow — the window's title row. The tab bar is the top of
// Basecampium's window, so the system's title bar goes and this does what it
// did: the window's buttons, moving the window by the bar's empty part, a
// double click on it to maximise, and resizing from the edges the system no
// longer has. Basecamp's dialogs and onboarding cover the shell, but not the
// title row: the buttons stay on top, and what covers the tabs moves the
// window as their empty part does.
//
//   Linux     no frame; our buttons, every edge
//   Windows   its frame without the title row, so its shadow, corners,
//             snapping and other edges stay; our buttons, the top edge
//   macOS     nothing to take: Basecamp's window has no title bar there, and
//             Basecamp's own buttons over its top left, in a row that is as wide
//             as the window over a shell without a title row (`hasTitleRow`)
//
// It starts when the shell is placed straight in a window, before that shows.
// A shell inside something else has no title row. Basecamp has no say in it:
// the shell API has nothing about the window, and Legacy keeps its title bar.
class BasecampiumWindow : public QObject
{
    Q_OBJECT

public:
#ifdef Q_OS_MACOS
    static constexpr bool kDrawsButtons = false;
#else
    static constexpr bool kDrawsButtons = true;
#endif

    // `row`: the tab bar's view (TabStrip.qml), along the top of `frame`.
    BasecampiumWindow(QWidget* frame, QQuickWidget* row);
    ~BasecampiumWindow() override;

    // The window's, with kDrawsButtons: a view as wide as the row, masked to
    // what it draws.
    void setButtons(QQuickWidget* buttons);

    // What the row leaves free at its ends for the window's buttons and to
    // take the window by, and above the tabs, of what is past the screen.
    QMargins room() const;

public slots:
    void minimize();
    void toggleMaximized();
    void toggleFullScreen();
    void close();
    void layOut();

signals:
    void roomChanged();
    // By its button, the system's keys or the taskbar, also if to the tray.
    void closed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void placed();
    void take(QWidget* window);
    void release();
    // The window itself, or what covers the frame: Basecamp's dialogs and its
    // onboarding.
    bool isOurs(QWidget* widget) const;
    bool movesTheWindow(const QPoint& at) const;
    bool mouse(QMouseEvent* event);
    bool dragged(QMouseEvent* event);
    // What is there of the shell or of ours, also under Basecamp's row on macOS.
    QWidget* under(const QPoint& at) const;
    bool large() const;     // maximised or full screen
    void takeTitleRow(Qt::WindowStates state);  // Windows, before layOut()

    QWidget* m_frame;
    QWidget* m_shell;       // the frame's outermost widget until it is placed
    QQuickWidget* m_row;
    QMargins m_room;
    int m_past = 0;         // of the window's top, past the screen's: Windows
    QPointer<QQuickWidget> m_buttons;
    QPointer<QWidget> m_window;
    QList<QPointer<QWidget>> m_edges;
    std::optional<QPoint> m_pressed;
    QTimer m_doubleClicked;
    bool m_closing = false;
};
