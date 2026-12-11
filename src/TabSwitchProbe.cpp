#include "TabSwitchProbe.h"

#include <QEvent>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QTabBar>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#include <cstdio>

namespace {
constexpr int kQuietMs = 400;
constexpr int kCapMs = 3000;
// A press this recent started the switch (QTabBar switches on press).
constexpr int kPressWindowMs = 250;
}

TabSwitchProbe* TabSwitchProbe::create(QTabBar* strip, QObject* parent)
{
    if (qEnvironmentVariableIsEmpty("BASECAMP_TAB_TIMING"))
        return nullptr;
    return new TabSwitchProbe(strip, parent);
}

TabSwitchProbe::TabSwitchProbe(QTabBar* strip, QObject* parent)
    : QObject(parent)
{
    m_clock.start();
    strip->installEventFilter(this);
}

void TabSwitchProbe::begin(const QString& key, QWidget* content)
{
    if (m_pending)
        finish("interrupted");
    const qint64 now = m_clock.elapsed();
    m_t0 = (m_press >= 0 && now - m_press < kPressWindowMs) ? m_press : now;
    m_press = -1;
    m_stack = m_sync = m_frame = m_lastRender = m_settle = -1;
    m_renders = 0;
    m_key = key;
    m_firstVisit = !m_seen.contains(key);
    m_seen.insert(key);
    if (!content)
        return;
    m_pending = true;

    QList<QQuickWidget*> views = content->findChildren<QQuickWidget*>();
    if (auto* self = qobject_cast<QQuickWidget*>(content))
        views.prepend(self);
    for (QQuickWidget* v : std::as_const(views)) {
        if (!v->quickWindow())
            continue;
        // QQuickWidget renders on the GUI thread: a direct connection is safe.
        m_conns << connect(v->quickWindow(), &QQuickWindow::afterRendering, this, [this]() {
            if (!m_pending)
                return;
            ++m_renders;
            m_lastRender = m_clock.elapsed();
        }, Qt::DirectConnection);
    }
    // The widget repaint manager posts UpdateRequest to the top-level widget,
    // or (frame-callback throttled) to its QWindow: watch both.
    QWidget* top = content->window();
    if (top && top != m_top) {
        if (m_top)
            m_top->removeEventFilter(this);
        if (m_window)
            m_window->removeEventFilter(this);
        m_top = top;
        m_top->installEventFilter(this);
        m_window = top->windowHandle();
        if (m_window)
            m_window->installEventFilter(this);
    }
    QTimer::singleShot(kCapMs, this, [this, gen = ++m_quietGen]() {
        if (m_pending && gen == m_quietGen)
            finish("cap");
    });
}

void TabSwitchProbe::stackDone()
{
    if (m_pending)
        m_stack = m_clock.elapsed();
}

void TabSwitchProbe::handlersDone()
{
    if (m_pending)
        m_sync = m_clock.elapsed();
}

bool TabSwitchProbe::eventFilter(QObject* watched, QEvent* event)
{
    const bool top = watched == m_window || watched == m_top;
    if (event->type() == QEvent::MouseButtonPress && !top) {
        m_press = m_clock.elapsed();
        return false;
    }
    if (top && m_pending && event->type() == QEvent::UpdateRequest) {
        // The top level composes and presents in its UpdateRequest handler:
        // deliver it here, then the frame is on its way.
        const int rendersBefore = m_renders;
        watched->event(event);
        const qint64 now = m_clock.elapsed();
        if (m_frame < 0 && m_sync >= 0)
            m_frame = now;
        if (m_renders > rendersBefore || (m_settle < 0 && m_frame == now))
            m_settle = now;
        if (m_frame >= 0)
            armQuiet();
        return true;
    }
    return false;
}

void TabSwitchProbe::armQuiet()
{
    const int gen = ++m_quietGen;
    QTimer::singleShot(kQuietMs, this, [this, gen]() {
        if (m_pending && gen == m_quietGen)
            finish("quiet");
    });
}

void TabSwitchProbe::finish(const char* why)
{
    m_pending = false;
    ++m_quietGen;
    for (const auto& c : std::as_const(m_conns))
        disconnect(c);
    m_conns.clear();
    auto rel = [this](qint64 t) { return t < 0 ? -1 : t - m_t0; };
    // stderr, not qInfo: a release build may filter the log categories.
    std::fprintf(stderr,
                 "TABSWITCH key=%s visit=%s stack=%lld sync=%lld frame=%lld settle=%lld renders=%d end=%s\n",
                 qPrintable(m_key), m_firstVisit ? "first" : "again",
                 rel(m_stack), rel(m_sync), rel(m_frame), rel(m_settle), m_renders, why);
    std::fflush(stderr);
}
