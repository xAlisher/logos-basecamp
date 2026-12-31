#include "BasecampiumWindow.h"

#include <QApplication>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWidget>
#include <QTouchEvent>
#include <QWidget>
#include <QWindow>
#include <QtMath>

#include <utility>

#ifdef Q_OS_WIN
#include <qpa/qplatformwindow_p.h>
#include <qpa/qwindowsysteminterface.h>
#include <qt_windows.h>
#endif

namespace {

constexpr int kEdge = 5;
constexpr int kCorner = 12;
// Left of the buttons however full the bar is, to take the window by. As narrow
// as a phone, a whole tab needs the room more.
constexpr int kGrip = 48;
constexpr int kNarrowGrip = 12;
constexpr int kNarrow = 600; // Theme.breakpoints.tablet
// What a click may move by and stay one. The system counts a move from where the
// pointer is at its start, so this stays behind: less than Qt's own distance.
constexpr int kUnsteady = 4;
#ifdef Q_OS_MACOS
constexpr int kSystemButtons = 66;  // Basecamp's (TrafficLightsTitleBar)
#endif

// An edge of a window the system draws none for.
class Edge : public QWidget
{
public:
    Edge(Qt::Edges edges, QWidget* window)
        : QWidget(window), m_edges(edges)
    {
        setObjectName(QStringLiteral("basecampium.windowEdge"));
        const bool sides = edges & (Qt::LeftEdge | Qt::RightEdge), ends = edges & (Qt::TopEdge | Qt::BottomEdge);
        const bool falling = edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge);
        setCursor(!ends ? Qt::SizeHorCursor : !sides ? Qt::SizeVerCursor
                  : falling ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
    }

    Qt::Edges edges() const { return m_edges; }

    void place(const QSize& window)
    {
        const bool left = m_edges & Qt::LeftEdge, right = m_edges & Qt::RightEdge;
        const bool top = m_edges & Qt::TopEdge, bottom = m_edges & Qt::BottomEdge;
        const bool corner = (left || right) && (top || bottom);
        const int w = corner ? kCorner : left || right ? kEdge : window.width();
        const int h = corner ? kCorner : top || bottom ? kEdge : window.height();
        setGeometry(right ? window.width() - w : 0, bottom ? window.height() - h : 0, w, h);
        // A corner is an angle along both edges, not a square over the page.
        if (corner) {
            setMask(QRegion(0, top ? 0 : h - kEdge, w, kEdge) + QRegion(left ? 0 : w - kEdge, 0, kEdge, h));
            raise();
        }
    }

private:
    const Qt::Edges m_edges;
};

QList<Qt::Edges> ourEdges()
{
#if defined(Q_OS_MACOS)
    return {};
#elif defined(Q_OS_WIN)
    return {Qt::TopEdge};
#else
    return {Qt::LeftEdge, Qt::RightEdge, Qt::TopEdge, Qt::BottomEdge,
            Qt::LeftEdge | Qt::TopEdge, Qt::RightEdge | Qt::TopEdge,
            Qt::LeftEdge | Qt::BottomEdge, Qt::RightEdge | Qt::BottomEdge};
#endif
}

} // namespace

BasecampiumWindow::BasecampiumWindow(QWidget* frame, QQuickWidget* row)
    : QObject(frame)
    , m_frame(frame)
    , m_shell(frame->window())
    , m_row(row)
{
    setObjectName(QStringLiteral("basecampium.window"));
    m_shell->installEventFilter(this);
    m_row->installEventFilter(this);
    m_doubleClicked.setSingleShot(true);
    connect(&m_doubleClicked, &QTimer::timeout, this, &BasecampiumWindow::toggleMaximized);
}

BasecampiumWindow::~BasecampiumWindow()
{
    for (const QPointer<QWidget>& edge : std::as_const(m_edges)) delete edge.data();
    delete m_buttons.data();
}

void BasecampiumWindow::setButtons(QQuickWidget* buttons)
{
    m_buttons = buttons;
    m_buttons->setFocusPolicy(Qt::NoFocus);
    m_buttons->hide();
}

QMargins BasecampiumWindow::room() const
{
    if (!m_window) return {};
    const int grip = m_window->width() < kNarrow ? kNarrowGrip : kGrip;
#if defined(Q_OS_MACOS)
    return {m_window->isFullScreen() ? 0 : kSystemButtons, 0, grip, 0};
#else
    const QQuickItem* root = m_buttons ? m_buttons->rootObject() : nullptr;
    const int buttons = root ? qCeil(root->property("buttonsWidth").toReal()) : 0;
    return {0, m_past, buttons + grip, 0};
#endif
}

bool BasecampiumWindow::eventFilter(QObject* watched, QEvent* event)
{
    switch (event->type()) {
    // Whoever gets these two: the bar's view takes them, and we hear nothing.
    case QEvent::MouseMove:
        return dragged(static_cast<QMouseEvent*>(event));
    case QEvent::MouseButtonRelease:
        m_pressed.reset();
        return false;
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
        // A new one, which the window itself gets first. The release of the last
        // can be lost, to a window manager that takes the pointer.
        if (m_window && watched == m_window->windowHandle()) m_pressed.reset();
        return m_window && watched->isWidgetType() && isOurs(static_cast<QWidget*>(watched))
            && mouse(static_cast<QMouseEvent*>(event));
    case QEvent::TouchBegin: {
        if (!m_window || !watched->isWidgetType()) return false;
        // The bar's view would take it, empty there or not. Refused, a touch
        // comes again as the mouse.
        auto* widget = static_cast<QWidget*>(watched);
        const auto* touch = static_cast<QTouchEvent*>(event);
        if ((widget != m_row && !isOurs(widget)) || touch->points().isEmpty()
            || !movesTheWindow(m_window->mapFromGlobal(touch->points().first().globalPosition().toPoint())))
            return false;
        event->ignore();
        return true;
    }
    case QEvent::ParentChange:
        // Its window too may go into another one.
        if (watched == m_shell || (m_window && watched == m_window)) placed();
        break;
    case QEvent::Resize:
        if (watched == m_row) layOut();
        break;
    default:
        break;
    }
    if (!m_window || watched != m_window) return false;
    switch (event->type()) {
    // Closed is hidden by a close: a close alone may leave it open, in full
    // screen on macOS, and Basecamp also hides a window to bring it back.
    case QEvent::Close:
        m_closing = true;
        QMetaObject::invokeMethod(this, [this] { m_closing = false; }, Qt::QueuedConnection);
        break;
    case QEvent::Hide:
        if (std::exchange(m_closing, false)) emit closed();
        break;
    case QEvent::WindowStateChange:
    case QEvent::DevicePixelRatioChange:
    case QEvent::WinIdChange:
        takeTitleRow(m_window->windowState());
        layOut();
        break;
    case QEvent::Resize:
        layOut();
        break;
    default:
        break;
    }
    return false;
}

void BasecampiumWindow::placed()
{
    release();
    QWidget* window = m_shell->parentWidget();
    if (window && window->isWindow()) take(window);
}

void BasecampiumWindow::take(QWidget* window)
{
    m_window = window;
    // Basecamp's own row on macOS then keeps to its buttons.
    m_shell->setProperty("hasTitleRow", true);
    // The mouse on Basecamp's covers, which come and go, and the window's own
    // events.
    qApp->installEventFilter(this);
#ifdef Q_OS_LINUX
    const bool shown = window->isVisible();
    window->setWindowFlag(Qt::FramelessWindowHint);
    if (shown) window->show();
#endif
    takeTitleRow(m_window->windowState());
    // Moving the window leaves the keyboard where it is, so a click takes it
    // only on a tab or the + (mouse()).
    m_row->setFocusPolicy(Qt::TabFocus);
    // The window's, not the shell's, whose dialogs and onboarding go over all
    // that is in it.
    if (m_buttons) {
        m_buttons->setParent(window);
        m_buttons->show();
    }
    for (const Qt::Edges edges : ourEdges()) m_edges.append(new Edge(edges, window));
    layOut();
}

void BasecampiumWindow::release()
{
    if (!m_window) return;
    qApp->removeEventFilter(this);
    m_window = nullptr;
    m_shell->setProperty("hasTitleRow", false);
    m_pressed.reset();
    m_row->setFocusPolicy(Qt::StrongFocus);
    for (const QPointer<QWidget>& edge : std::as_const(m_edges)) delete edge.data();
    m_edges.clear();
    if (m_buttons) {
        m_buttons->hide();
        m_buttons->setParent(m_frame);
    }
}

void BasecampiumWindow::layOut()
{
    if (!m_window) return;
    if (const QMargins now = room(); now != m_room) {
        m_room = now;
        emit roomChanged();
    }
    if (m_buttons && m_buttons->rootObject()) {
        QQuickItem* root = m_buttons->rootObject();
        root->setProperty("maximized", large());
        m_buttons->setGeometry(0, 0, m_window->width(), m_row->height());
        const int width = qCeil(root->property("buttonsWidth").toReal());
        m_buttons->setMask(QRegion(m_window->width() - width, 0, width, m_row->height()));
    }
    for (const QPointer<QWidget>& edge : std::as_const(m_edges)) {
        if (!edge) continue;
        edge->setVisible(!large());
        static_cast<Edge*>(edge.data())->place(m_window->size());
    }
}

bool BasecampiumWindow::large() const
{
    return m_window->isMaximized() || m_window->isFullScreen();
}

bool BasecampiumWindow::isOurs(QWidget* widget) const
{
    return widget == m_window
        || (m_shell->isAncestorOf(widget) && widget != m_frame && !m_frame->isAncestorOf(widget));
}

QWidget* BasecampiumWindow::under(const QPoint& at) const
{
    QWidget* there = m_window->childAt(at);
    if (!there || there == m_buttons || dynamic_cast<Edge*>(there) || m_shell->isAncestorOf(there)) return there;
    return m_shell->childAt(m_shell->mapFrom(m_window, at));
}

bool BasecampiumWindow::dragged(QMouseEvent* event)
{
    // Not on the press: a system move takes the pointer, and with it the second
    // click of a double one.
    if (!m_window || !m_pressed || !(event->buttons() & Qt::LeftButton)
        || (m_window->mapFromGlobal(event->globalPosition().toPoint()) - *m_pressed).manhattanLength() < kUnsteady)
        return false;
    m_pressed.reset();
    if (QWindow* window = m_window->windowHandle()) window->startSystemMove();
    return true;
}

bool BasecampiumWindow::mouse(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) return false;
    const QPoint at = m_window->mapFromGlobal(event->globalPosition().toPoint());

    QWidget* there = under(at);
    if (auto* edge = dynamic_cast<Edge*>(there)) {
        if (QWindow* window = m_window->windowHandle()) window->startSystemResize(edge->edges());
        return true;
    }
    if (!movesTheWindow(at)) {
        if (there == m_row) m_row->setFocus(Qt::MouseFocusReason);
        return false;
    }
    // One click comes more than once: what covers the row passes it on to its
    // parents, and Basecamp's row on macOS sends a copy. So once it is over.
    if (event->type() == QEvent::MouseButtonDblClick) m_doubleClicked.start();
    else m_pressed = at;
    // In a low window a dialog reaches up here, and gets its clicks.
    return there == m_row;
}

bool BasecampiumWindow::movesTheWindow(const QPoint& at) const
{
    if (at.y() >= m_row->height()) return false;
    const QWidget* there = under(at);
    if (there == m_buttons) return false;
    if (there != m_row) return true; // covered
    bool empty = false;
    if (QQuickItem* strip = m_row->rootObject()) {
        const QPointF in = m_row->mapFrom(m_window, at);
        QMetaObject::invokeMethod(strip, "isEmptyAt", Q_RETURN_ARG(bool, empty), Q_ARG(double, in.x()),
                                  Q_ARG(double, in.y()));
    }
    return empty;
}

void BasecampiumWindow::minimize()
{
    if (m_window) m_window->showMinimized();
}

void BasecampiumWindow::toggleMaximized()
{
    if (!m_window) return;
    if (m_window->isFullScreen()) m_window->setWindowState(m_window->windowState() & ~Qt::WindowFullScreen);
    else if (m_window->isMaximized()) m_window->showNormal();
    else m_window->showMaximized();
}

void BasecampiumWindow::toggleFullScreen()
{
    QWidget* window = m_frame->window();
    const Qt::WindowStates to = window->windowState() ^ Qt::WindowFullScreen;
#ifdef Q_OS_WIN
    // On the way in, the title row goes first. Changed in full screen, it has Qt
    // forget that the window was maximised, and show it above the screen when it
    // comes back from the tray. Nor may what Qt still has to say of the change
    // reach the window in full screen.
    if (m_window && (to & Qt::WindowFullScreen)) {
        takeTitleRow(to);
        QWindowSystemInterface::flushWindowSystemEvents(QEventLoop::ExcludeUserInputEvents);
    }
#endif
    window->setWindowState(to);
}

// As the title bar's: Basecamp decides, and hides in the tray where it can.
void BasecampiumWindow::close()
{
    if (m_window) m_window->close();
}

// Windows' frame stays, for its shadow, corners, snapping and edges; its title
// row becomes part of the window's content. All that follows from it goes by
// the window's state and scale and is worked out here, not by its place, which
// changes before Qt knows the monitor.
void BasecampiumWindow::takeTitleRow([[maybe_unused]] Qt::WindowStates state)
{
#ifdef Q_OS_WIN
    const HWND handle = reinterpret_cast<HWND>(m_window->winId());
    QWindow* window = m_window->windowHandle();
    auto* native = window ? window->nativeInterface<QNativeInterface::Private::QWindowsWindow>() : nullptr;
    if (!native) return;
    const UINT dpi = GetDpiForWindow(handle);
    const int edge = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    const int title = edge + GetSystemMetricsForDpi(SM_CYCAPTION, dpi);
    const bool maximized = state & Qt::WindowMaximized, fullScreen = state & Qt::WindowFullScreen;
    // Maximised, the window's edges are past the screen.
    m_past = maximized && !fullScreen ? qCeil(edge / m_window->devicePixelRatioF()) : 0;
    // Full screen has no title row to take: Qt would count it all the same, and
    // have the window begin above the screen.
    const QMargins margins(0, fullScreen ? 0 : -title, 0, 0);
    if (native->customMargins() == margins) return;
    // Qt keeps the content's size; the window's is what stays.
    RECT frame;
    GetWindowRect(handle, &frame);
    native->setCustomMargins(margins);
    SetWindowPos(handle, nullptr, frame.left, frame.top, frame.right - frame.left, frame.bottom - frame.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
#endif
}
