#include "DesktopArea.h"

#include "TabArea.h"
#include "ThemeColours.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QIcon>
#include <QKeySequence>
#include <QLocale>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {

// Every token resolves: the theme store falls back to Dark's value itself.
QColor tok(const char* name)
{
    return ThemeColours::color(name);
}

// Window chrome over the lightly blurred wallpaper: nearly opaque, so the
// wallpaper only tints it, a little more opaque on the active window.
QColor glassTint(bool active)
{
    QColor c = active ? tok("backgroundSecondary") : tok("background");
    c.setAlphaF(active ? 0.92 : 0.88);
    return c;
}

QIcon iconFor(const QString& path)
{
    const QIcon icon(path.isEmpty() ? QStringLiteral(":/qt/qml/Basecamp/Icons/Basecamp/Icons/logos-lambda.svg")
                                    : path);
    return icon;
}

// A cheap, smooth blur: shrink hard, then scale back up twice.
QImage blurred(const QImage& src, int factor)
{
    if (src.isNull())
        return src;
    const QSize small(qMax(1, src.width() / factor), qMax(1, src.height() / factor));
    QImage s = src.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    s = s.scaled(small * 4, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return s.scaled(src.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

} // namespace

// ── Title bar ───────────────────────────────────────────────────────────────

// Icon and name on the left, minimise / maximise / close on the right. Drag
// to move the window, double-click to maximise.
class WindowTitleBar : public QWidget
{
public:
    static constexpr int kHeight = 36;
    enum Button { None = -1, Minimize = 0, Maximize = 1, Close = 2 };

    WindowTitleBar(AppWindow* window, const QString& title, const QString& iconPath)
        : QWidget(nullptr), m_window(window), m_title(title)
    {
        setFixedHeight(kHeight);
        setMouseTracking(true);
        const QIcon icon = iconFor(iconPath);
        if (!icon.isNull())
            m_icon = icon.pixmap(QSize(18, 18), devicePixelRatioF());
    }

    void setActive(bool active) { m_active = active; update(); }

protected:
    QRect buttonRect(int b) const
    {
        const int d = 14, gap = 10, right = 14;
        const int x = width() - right - d - (2 - b) * (d + gap);
        return QRect(x, (height() - d) / 2, d, d);
    }

    int buttonAt(const QPoint& p) const
    {
        for (int b = Minimize; b <= Close; ++b)
            if (buttonRect(b).adjusted(-4, -4, 4, 4).contains(p))
                return b;
        return None;
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        DesktopRoot::paintGlass(p, this, rect(), glassTint(m_active));

        int x = 12;
        if (!m_icon.isNull()) {
            p.drawPixmap(QRect(x, (height() - 18) / 2, 18, 18), m_icon);
            x += 26;
        }
        QFont f = font();
        f.setPixelSize(ThemeColours::metric("typography.secondaryText"));
        f.setWeight(QFont::Medium);
        p.setFont(f);
        p.setPen(m_active ? tok("text") : tok("textSecondary"));
        const QRect textRect(x, 0, buttonRect(Minimize).left() - x - 12, height());
        p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                   p.fontMetrics().elidedText(m_title, Qt::ElideRight, textRect.width()));

        for (int b = Minimize; b <= Close; ++b) {
            const QRectF r = buttonRect(b);
            const bool hot = m_hover == b;
            QColor fill = tok("surfaceRaised");
            QColor glyph = tok("textSecondary");
            if (hot) {
                fill = b == Close ? tok("error") : tok("primary");
                glyph = tok("primaryForeground");
            }
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawEllipse(r);
            p.setPen(QPen(glyph, 1.4, Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            const QPointF c = r.center();
            if (b == Minimize) {
                p.drawLine(QPointF(c.x() - 3.5, c.y()), QPointF(c.x() + 3.5, c.y()));
            } else if (b == Maximize) {
                p.drawRect(QRectF(c.x() - 3, c.y() - 3, 6, 6));
            } else {
                p.drawLine(QPointF(c.x() - 3, c.y() - 3), QPointF(c.x() + 3, c.y() + 3));
                p.drawLine(QPointF(c.x() + 3, c.y() - 3), QPointF(c.x() - 3, c.y() + 3));
            }
        }
    }

    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (m_dragging) {
            if (m_window->isMaximizedOnDesktop()) {
                // Pull a maximised window out under the cursor, keeping the
                // grab point in proportion.
                const qreal ratio = qreal(e->position().x()) / qMax(1, width());
                m_window->setMaximizedOnDesktop(false);
                m_grab = QPoint(int(ratio * m_window->width()), int(e->position().y()));
            }
            const QPoint parentPos = m_window->parentWidget()
                ? m_window->parentWidget()->mapFromGlobal(e->globalPosition().toPoint())
                : e->globalPosition().toPoint();
            QPoint to = parentPos - m_grab;
            to.setY(qMax(0, to.y()));
            m_window->move(to);
            return;
        }
        const int h = buttonAt(e->position().toPoint());
        if (h != m_hover) {
            m_hover = h;
            setCursor(h == None ? Qt::ArrowCursor : Qt::PointingHandCursor);
            update();
        }
    }

    void leaveEvent(QEvent*) override
    {
        m_hover = None;
        update();
    }

    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() != Qt::LeftButton)
            return;
        m_pressed = buttonAt(e->position().toPoint());
        if (m_pressed == None) {
            m_dragging = true;
            m_grab = e->position().toPoint();
        }
        if (QMdiArea* area = m_window->mdiArea())
            area->setActiveSubWindow(m_window);
        m_window->raise();
    }

    void mouseReleaseEvent(QMouseEvent* e) override
    {
        m_dragging = false;
        const int b = buttonAt(e->position().toPoint());
        if (b != None && b == m_pressed) {
            if (b == Minimize)
                emit m_window->minimizeRequested(m_window->key());
            else if (b == Maximize)
                m_window->toggleMaximized();
            else
                emit m_window->closeRequested(m_window->key());
        }
        m_pressed = None;
    }

    void mouseDoubleClickEvent(QMouseEvent* e) override
    {
        if (buttonAt(e->position().toPoint()) == None)
            m_window->toggleMaximized();
    }

private:
    AppWindow* m_window;
    QString m_title;
    QPixmap m_icon;
    bool m_active = false;
    bool m_dragging = false;
    QPoint m_grab;
    int m_hover = None;
    int m_pressed = None;
};

// ── Window frame ────────────────────────────────────────────────────────────

// A thin frame around the title bar and the app: the window's border, and the
// handle for resizing from any edge or corner.
class WindowFrame : public QWidget
{
public:
    static constexpr int kMargin = 4;      // frame thickness
    static constexpr int kCorner = 14;     // corner grab size along each edge

    explicit WindowFrame(AppWindow* window) : QWidget(nullptr), m_window(window)
    {
        setMouseTracking(true);
    }

    void setActive(bool active) { m_active = active; update(); }

protected:
    Qt::Edges edgesAt(const QPoint& p) const
    {
        const int m = kMargin + 2;
        const bool nearL = p.x() < m, nearR = p.x() >= width() - m;
        const bool nearT = p.y() < m, nearB = p.y() >= height() - m;
        // Near a corner, either edge band grabs both edges.
        const bool inL = p.x() < kCorner, inR = p.x() >= width() - kCorner;
        const bool inT = p.y() < kCorner, inB = p.y() >= height() - kCorner;
        Qt::Edges e;
        if (nearL || ((nearT || nearB) && inL)) e |= Qt::LeftEdge;
        if (nearR || ((nearT || nearB) && inR)) e |= Qt::RightEdge;
        if (nearT || ((nearL || nearR) && inT)) e |= Qt::TopEdge;
        if (nearB || ((nearL || nearR) && inB)) e |= Qt::BottomEdge;
        return e;
    }

    static Qt::CursorShape cursorFor(Qt::Edges e)
    {
        const bool l = e & Qt::LeftEdge, r = e & Qt::RightEdge, t = e & Qt::TopEdge, b = e & Qt::BottomEdge;
        if ((l && t) || (r && b)) return Qt::SizeFDiagCursor;
        if ((r && t) || (l && b)) return Qt::SizeBDiagCursor;
        if (l || r) return Qt::SizeHorCursor;
        if (t || b) return Qt::SizeVerCursor;
        return Qt::ArrowCursor;
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        DesktopRoot::paintGlass(p, this, rect(), glassTint(m_active));
        p.setPen(m_active ? tok("borderStrong") : tok("border"));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }

    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() != Qt::LeftButton)
            return;
        m_edges = edgesAt(e->position().toPoint());
        if (!m_edges)
            return;
        if (m_window->isMaximizedOnDesktop())
            m_window->setMaximizedOnDesktop(false);
        m_pressGlobal = e->globalPosition().toPoint();
        m_startGeometry = m_window->geometry();
        if (QMdiArea* area = m_window->mdiArea())
            area->setActiveSubWindow(m_window);
    }

    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (!m_edges) {
            setCursor(cursorFor(edgesAt(e->position().toPoint())));
            return;
        }
        const QPoint d = e->globalPosition().toPoint() - m_pressGlobal;
        QRect g = m_startGeometry;
        const int minW = 420, minH = 260;
        if (m_edges & Qt::LeftEdge)   g.setLeft(qMin(g.left() + d.x(), g.right() - minW));
        if (m_edges & Qt::RightEdge)  g.setRight(qMax(g.right() + d.x(), g.left() + minW));
        if (m_edges & Qt::TopEdge)    g.setTop(qMax(0, qMin(g.top() + d.y(), g.bottom() - minH)));
        if (m_edges & Qt::BottomEdge) g.setBottom(qMax(g.bottom() + d.y(), g.top() + minH));
        m_window->setGeometry(g);
    }

    void mouseReleaseEvent(QMouseEvent*) override { m_edges = {}; }

    void leaveEvent(QEvent*) override
    {
        if (!m_edges)
            unsetCursor();
    }

private:
    AppWindow* m_window;
    bool m_active = false;
    Qt::Edges m_edges;
    QPoint m_pressGlobal;
    QRect m_startGeometry;
};

// ── AppWindow ───────────────────────────────────────────────────────────────

AppWindow::AppWindow(const QString& key, const QString& title, const QString& iconPath,
                     QWidget* content, QWidget* parent)
    : QMdiSubWindow(parent, Qt::FramelessWindowHint)
    , m_key(key)
    , m_content(content)
{
    setObjectName(QStringLiteral("desktop.window.") + key);   // UI tests
    setAttribute(Qt::WA_DeleteOnClose, false);
    // Opaque: the glass shows the wallpaper, never the windows beneath, so
    // moving a window doesn't need everything under it repainted.
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAutoFillBackground(false);
    setWindowTitle(title);

    m_frame = new WindowFrame(this);
    auto* layout = new QVBoxLayout(m_frame);
    const int m = WindowFrame::kMargin;
    layout->setContentsMargins(m, m, m, m);
    layout->setSpacing(0);
    m_titleBar = new WindowTitleBar(this, title, iconPath);
    layout->addWidget(m_titleBar);
    if (content) {
        content->setParent(m_frame);
        content->show();
        layout->addWidget(content, 1);
    }
    setWidget(m_frame);

    connect(Logos::ThemeStore::instance(), &Logos::ThemeStore::paletteChanged,
            this, [this]() { m_frame->update(); m_titleBar->update(); });
}

void AppWindow::setActiveLook(bool active)
{
    m_titleBar->setActive(active);
    m_frame->setActive(active);
}

void AppWindow::setMaximizedOnDesktop(bool on)
{
    if (on == m_maximized)
        return;
    auto* area = qobject_cast<DesktopArea*>(mdiArea());
    if (on) {
        m_normalGeometry = geometry();
        m_maximized = true;
        if (area)
            setGeometry(area->maximizedRect());
    } else {
        m_maximized = false;
        if (m_normalGeometry.isValid())
            setGeometry(m_normalGeometry);
    }
}

QWidget* AppWindow::releaseContent()
{
    QWidget* c = m_content;
    if (c) {
        c->hide();
        c->setParent(nullptr);
    }
    m_content = nullptr;
    return c;
}

void AppWindow::closeEvent(QCloseEvent* event)
{
    // Ctrl+F4 and friends: the owner decides (an app unloads, a shell view hides).
    event->ignore();
    emit closeRequested(m_key);
}

void AppWindow::moveEvent(QMoveEvent* event)
{
    QMdiSubWindow::moveEvent(event);
    // The glass shows what is under it, which just changed.
    m_frame->update();
    m_titleBar->update();
}

// ── DesktopArea ─────────────────────────────────────────────────────────────

DesktopArea::DesktopArea(QWidget* parent)
    : QMdiArea(parent)
{
    setObjectName(QStringLiteral("desktop.area"));
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setActivationOrder(QMdiArea::ActivationHistoryOrder);
    connect(this, &QMdiArea::subWindowActivated, this, &DesktopArea::onActivated);
    // See-through: DesktopRoot paints the wallpaper behind us.
    setBackground(Qt::NoBrush);
    setAutoFillBackground(false);
    viewport()->setAutoFillBackground(false);
}

void DesktopArea::setTiling(bool on)
{
    if (on == m_tiling)
        return;
    m_tiling = on;
    if (on) {
        for (AppWindow* w : appWindows())
            w->setMaximizedOnDesktop(false);
        retile();
    }
    emit tilingChanged(on);
}

void DesktopArea::retileSoon()
{
    if (!m_tiling || m_retilePending)
        return;
    m_retilePending = true;
    QTimer::singleShot(0, this, [this]() {
        m_retilePending = false;
        retile();
    });
}

void DesktopArea::retile()
{
    if (!m_tiling)
        return;
    QList<AppWindow*> shown;
    for (const QString& key : std::as_const(m_order))
        if (AppWindow* w = window(key); w && w->isVisible())
            shown << w;
    if (shown.isEmpty())
        return;
    const int gap = 10;
    const QRect area = maximizedRect();
    const int n = int(shown.size());
    const int colW = (area.width() - (n + 1) * gap) / n;
    for (int i = 0; i < n; ++i) {
        shown[i]->setMaximizedOnDesktop(false);
        shown[i]->setGeometry(area.x() + gap + i * (colW + gap), area.y() + gap,
                              colW, area.height() - 2 * gap);
    }
}

void DesktopArea::setBottomReserve(int px)
{
    m_reserve = px;
    for (AppWindow* w : appWindows())
        if (w->isMaximizedOnDesktop())
            w->setGeometry(maximizedRect());
}

QRect DesktopArea::maximizedRect() const
{
    const QSize s = viewport()->size();
    return QRect(0, 0, s.width(), qMax(200, s.height() - m_reserve));
}

QList<AppWindow*> DesktopArea::appWindows() const
{
    QList<AppWindow*> out;
    for (QMdiSubWindow* w : subWindowList())
        if (auto* aw = qobject_cast<AppWindow*>(w))
            out << aw;
    return out;
}

AppWindow* DesktopArea::window(const QString& key) const
{
    for (AppWindow* w : appWindows())
        if (w->key() == key)
            return w;
    return nullptr;
}

AppWindow* DesktopArea::windowFor(const QWidget* content) const
{
    if (!content)
        return nullptr;
    for (AppWindow* w : appWindows())
        if (w->content() == content)
            return w;
    return nullptr;
}

AppWindow* DesktopArea::openWindow(const QString& key, const QString& title,
                                   const QString& iconPath, QWidget* content)
{
    if (AppWindow* existing = window(key)) {
        restoreAndRaise(existing);
        return existing;
    }
    auto* w = new AppWindow(key, title, iconPath, content);
    // Listed before it shows: activating it reports the open windows.
    m_order << key;
    addSubWindow(w);
    connect(w, &AppWindow::closeRequested, this, &DesktopArea::closeRequested);
    connect(w, &AppWindow::minimizeRequested, this, [this, w]() { minimize(w); });

    // About 70 % of the desktop, centred, each next one 32 px further on;
    // capped, so a very wide screen still gets a window-sized window.
    const QRect area = maximizedRect();
    const QSize size(qMin(int(area.width() * 0.7), 1280), qMin(int(area.height() * 0.78), 860));
    QPoint pos((area.width() - size.width()) / 2, (area.height() - size.height()) / 2);
    pos += QPoint(32, 32) * (m_cascade % 6) - QPoint(80, 60);
    pos.setX(qMax(0, pos.x()));
    pos.setY(qMax(0, pos.y()));
    ++m_cascade;
    w->setGeometry(QRect(pos, size));
    w->show();
    setActiveSubWindow(w);
    retileSoon();
    emit windowsChanged();
    return w;
}

void DesktopArea::restoreAndRaise(AppWindow* w)
{
    if (!w)
        return;
    w->show();
    w->raise();
    setActiveSubWindow(w);
    retileSoon();
    emit windowsChanged();
}

void DesktopArea::minimize(AppWindow* w)
{
    if (!w)
        return;
    w->hide();
    // The next window in history becomes active, as on a desktop.
    for (QMdiSubWindow* other : subWindowList(QMdiArea::ActivationHistoryOrder))
        if (other != w && other->isVisible())
            setActiveSubWindow(other);
    retileSoon();
    emit windowsChanged();
}

void DesktopArea::removeWindow(AppWindow* w)
{
    if (!w)
        return;
    w->releaseContent();
    m_order.removeAll(w->key());
    removeSubWindow(w);
    w->deleteLater();
    retileSoon();
    emit windowsChanged();
}

QString DesktopArea::activeKey() const
{
    auto* w = qobject_cast<AppWindow*>(activeSubWindow());
    return w && w->isVisible() && m_order.contains(w->key()) ? w->key() : QString();
}

void DesktopArea::onActivated(QMdiSubWindow* active)
{
    for (AppWindow* w : appWindows())
        w->setActiveLook(w == active);
    emit windowsChanged();
}

void DesktopArea::resizeEvent(QResizeEvent* event)
{
    QMdiArea::resizeEvent(event);
    retileSoon();
    for (AppWindow* w : appWindows())
        if (w->isMaximizedOnDesktop())
            w->setGeometry(maximizedRect());
}

// ── DesktopStatusBar ────────────────────────────────────────────────────────

DesktopStatusBar::DesktopStatusBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("desktop.statusBar"));
    setFixedHeight(kHeight);
    setMouseTracking(true);
    auto* tick = new QTimer(this);
    tick->setInterval(1000);
    connect(tick, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    tick->start();

    m_activity = new ActivityButton(0, this);
    m_activity->setObjectName(QStringLiteral("desktop.activity"));
    m_activity->setToolTip(tr("Activity"));
    m_activity->setAccessibleName(tr("Activity"));
    m_activity->setCheckable(true);
    m_activity->setFixedSize(40, kHeight - 6);
    m_activity->setFocusPolicy(Qt::NoFocus);
    connect(m_activity, &QToolButton::clicked, this, [this]() {
        // The panel decides; the button follows it (setActivityOpen).
        m_activity->setChecked(!m_activity->isChecked());
        emit activityClicked();
    });
    ThemeColours::bind(this, [this]() {
        m_lambda = QPixmap();
        m_activity->setStyleSheet(QStringLiteral(
            "QToolButton { border: none; border-radius: 6px; background: transparent; }"
            "QToolButton:hover, QToolButton:checked { background: %1; }")
            .arg(ThemeColours::css("surfaceRaised")));
        update();
    });
}

QRect DesktopStatusBar::searchRect() const
{
    // Left of the clock, sized for "Search  Ctrl+T".
    return QRect(width() - 16 - 150 - 16 - 120, 4, 120, height() - 8);
}

QRect DesktopStatusBar::tileRect() const
{
    const QRect sr = searchRect();
    return QRect(sr.left() - 8 - 28, sr.top(), 28, sr.height());
}

void DesktopStatusBar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const QRect t = tileRect();
    m_activity->move(t.left() - 8 - m_activity->width(), (height() - m_activity->height()) / 2);
}

void DesktopStatusBar::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QColor tint = tok("backgroundSecondary");
    tint.setAlphaF(0.85);
    DesktopRoot::paintGlass(p, this, rect(), tint);
    p.setPen(tok("borderHairline"));
    p.drawLine(0, height() - 1, width(), height() - 1);

    // The λ in the text colour (the asset is white).
    const QColor text = tok("text");
    if (m_lambda.isNull()) {
        QPixmap src = QIcon(QStringLiteral(":/qt/qml/Basecamp/Icons/Basecamp/Icons/logos-lambda.svg"))
                          .pixmap(QSize(12, 16), devicePixelRatioF());
        if (!src.isNull()) {
            QPainter tp(&src);
            tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tp.fillRect(src.rect(), text);
        }
        m_lambda = src;
    }
    int x = 16;
    if (!m_lambda.isNull()) {
        p.drawPixmap(QRect(x, (height() - 16) / 2, 12, 16), m_lambda);
        x += 22;
    }
    QFont f = font();
    f.setPixelSize(ThemeColours::metric("typography.secondaryText"));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(text);
    p.drawText(QRect(x, 0, 300, height()), Qt::AlignVCenter | Qt::AlignLeft, tr("Logos Basecamp"));

    // Search hint: opens Home with its search focused, as Ctrl+T does (the
    // tabs shell's search key).
    const QRect sr = searchRect();
    if (m_searchHover) {
        p.setPen(Qt::NoPen);
        p.setBrush(tok("surfaceRaised"));
        p.drawRoundedRect(sr, 6, 6);
    }
    f.setWeight(QFont::Normal);
    p.setFont(f);
    p.setPen(tok("textSecondary"));
    p.drawText(sr, Qt::AlignCenter, tr("Search   %1").arg(QKeySequence(QStringLiteral("Ctrl+T")).toString(QKeySequence::NativeText)));

    // Tiling toggle: three columns; accent while on.
    const QRect tr_ = tileRect();
    if (m_tileHover || m_tiling) {
        p.setPen(Qt::NoPen);
        p.setBrush(m_tiling ? tok("primary") : tok("surfaceRaised"));
        p.drawRoundedRect(tr_, 6, 6);
    }
    {
        const QColor ink = m_tiling ? tok("primaryForeground") : tok("textSecondary");
        p.setPen(QPen(ink, 1.2));
        p.setBrush(Qt::NoBrush);
        const QRectF g(tr_.center().x() - 7.5, tr_.center().y() - 5.5, 15, 11);
        p.drawRoundedRect(g, 1.5, 1.5);
        p.drawLine(QPointF(g.left() + 5, g.top()), QPointF(g.left() + 5, g.bottom()));
        p.drawLine(QPointF(g.left() + 10, g.top()), QPointF(g.left() + 10, g.bottom()));
    }

    // Clock.
    f.setWeight(QFont::Medium);
    p.setFont(f);
    p.setPen(text);
    p.drawText(QRect(width() - 16 - 150, 0, 150, height()), Qt::AlignVCenter | Qt::AlignRight,
               QLocale().toString(QDateTime::currentDateTime(), QStringLiteral("ddd d MMM  HH:mm")));
}

void DesktopStatusBar::mouseMoveEvent(QMouseEvent* e)
{
    const bool hover = searchRect().contains(e->position().toPoint());
    const bool tileHover = tileRect().contains(e->position().toPoint());
    if (hover != m_searchHover || tileHover != m_tileHover) {
        m_searchHover = hover;
        m_tileHover = tileHover;
        setCursor(hover || tileHover ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void DesktopStatusBar::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton && searchRect().contains(e->position().toPoint()))
        emit searchClicked();
    else if (e->button() == Qt::LeftButton && tileRect().contains(e->position().toPoint()))
        emit tileClicked();
}

void DesktopStatusBar::leaveEvent(QEvent*)
{
    m_searchHover = false;
    m_tileHover = false;
    update();
}

// ── DesktopRoot ─────────────────────────────────────────────────────────────

DesktopRoot::DesktopRoot(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("desktop.root"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    connect(Logos::ThemeStore::instance(), &Logos::ThemeStore::paletteChanged,
            this, [this]() { rebuild(); });
}

void DesktopRoot::setWallpaper(const QString& path, const QString& fit)
{
    m_source = path.isEmpty() ? QPixmap() : QPixmap(path);
    m_fit = fit;
    rebuild();
}

void DesktopRoot::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    rebuild();
}

void DesktopRoot::rebuild()
{
    const qreal dpr = devicePixelRatioF();
    const QSize target = size() * dpr;
    if (target.isEmpty())
        return;
    QImage out(target, QImage::Format_ARGB32_Premultiplied);
    out.fill(tok("background"));
    if (!m_source.isNull()) {
        const QImage src = m_source.toImage();
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        auto cover = [&]() {
            const QImage big = src.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            return big.copy((big.width() - target.width()) / 2, (big.height() - target.height()) / 2,
                            target.width(), target.height());
        };
        if (m_fit == QLatin1String("stretch")) {
            p.drawImage(0, 0, src.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        } else if (m_fit == QLatin1String("fill")) {
            p.drawImage(0, 0, cover());
        } else {
            // Fit: the whole image, centred; the spare room is the same image
            // blurred and dimmed, so there are no bars.
            p.drawImage(0, 0, blurred(cover(), 24));
            p.fillRect(out.rect(), QColor(0, 0, 0, 90));
            const QImage fitted = src.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            p.drawImage((target.width() - fitted.width()) / 2, (target.height() - fitted.height()) / 2, fitted);
        }
    }
    m_composed = QPixmap::fromImage(out);
    m_composed.setDevicePixelRatio(dpr);
    m_blurred = QPixmap::fromImage(blurred(out, 6));
    m_blurred.setDevicePixelRatio(dpr);
    update();
    // Everything frosted shows the new backdrop.
    for (QWidget* w : findChildren<QWidget*>())
        w->update();
}

void DesktopRoot::paintEvent(QPaintEvent* event)
{
    QPainter p(this);
    if (m_composed.isNull())
        p.fillRect(event->rect(), tok("background"));
    else
        p.drawPixmap(event->rect(), m_composed,
                     QRectF(QPointF(event->rect().topLeft()) * m_composed.devicePixelRatio(),
                            QSizeF(event->rect().size()) * m_composed.devicePixelRatio()));
}

void DesktopRoot::paintGlass(QPainter& p, QWidget* w, const QRect& r, const QColor& tint)
{
    DesktopRoot* root = nullptr;
    for (QWidget* a = w; a; a = a->parentWidget())
        if ((root = qobject_cast<DesktopRoot*>(a)))
            break;
    if (root && !root->m_blurred.isNull()) {
        const QPoint at = w->mapTo(root, r.topLeft());
        const qreal dpr = root->m_blurred.devicePixelRatio();
        p.drawPixmap(r, root->m_blurred, QRectF(QPointF(at) * dpr, QSizeF(r.size()) * dpr));
    }
    p.fillRect(r, tint);
}

// ── DesktopFrame ────────────────────────────────────────────────────────────

DesktopFrame::DesktopFrame(QWidget* homePage, QQuickWidget* dock, QWidget* parent)
    : ShellFrame(parent)
    , m_homePage(homePage)
    , m_dock(dock)
{
    setObjectName(QStringLiteral("desktop.frame"));
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_root = new DesktopRoot(this);
    outer->addWidget(m_root);
    auto* column = new QVBoxLayout(m_root);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_bar = new DesktopStatusBar(m_root);
    column->addWidget(m_bar);
    m_area = new DesktopArea(m_root);
    column->addWidget(m_area, 1);

    if (m_homePage) {
        m_homePage->setParent(this);
        m_homePage->hide();
    }
    if (m_dock) {
        // Floats over the desktop, sized to its content, centred at the bottom.
        m_dock->setParent(this);
        m_dock->installEventFilter(this);
        m_dock->show();
        // The panel (72) + its gap from the edge + a little air: maximised
        // and tiled windows stop above it.
        m_area->setBottomReserve(72 + kDockGap + 8);
    }

    connect(m_area, &DesktopArea::windowsChanged, this, &DesktopFrame::refreshDock);
    connect(m_area, &DesktopArea::closeRequested, this, &ShellFrame::closeRequested);
    connect(m_area, &DesktopArea::tilingChanged, m_bar, &DesktopStatusBar::setTiling);
    connect(m_bar, &DesktopStatusBar::tileClicked, this, [this]() { m_area->setTiling(!m_area->tiling()); });
    connect(m_bar, &DesktopStatusBar::searchClicked, this, &DesktopFrame::openHome);
    connect(m_bar, &DesktopStatusBar::activityClicked, this, &ShellFrame::activityClicked);
}

void DesktopFrame::setWallpaper(const QString& path, const QString& fit)
{
    m_root->setWallpaper(path, fit);
}

void DesktopFrame::openContent(const QString& key, const QString& title, const QString& iconPath,
                               QWidget* content, const QString& replaceKey)
{
    if (AppWindow* w = m_area->window(key)) {
        m_area->restoreAndRaise(w);
    } else {
        m_area->openWindow(key, title, iconPath, content);
    }
    // Picked from Home: Home steps aside, as October's Spotlight closed.
    if (TabArea::isNewTabKey(replaceKey) && replaceKey != key)
        if (AppWindow* home = m_area->window(replaceKey))
            m_area->minimize(home);
}

QString DesktopFrame::addNewTab()
{
    const QString key = homeKey();
    if (AppWindow* w = m_area->window(key))
        m_area->restoreAndRaise(w);
    else
        m_area->openWindow(key, tr("Basecamp"), QString(), m_homePage);
    emit newTabShown();
    return key;
}

void DesktopFrame::openHome()
{
    addNewTab();
}

void DesktopFrame::activate(const QString& key)
{
    if (AppWindow* w = m_area->window(key))
        m_area->restoreAndRaise(w);
}

bool DesktopFrame::hasKey(const QString& key) const
{
    return m_area->window(key) != nullptr;
}

QWidget* DesktopFrame::takeTab(const QString& key)
{
    AppWindow* w = m_area->window(key);
    if (!w)
        return nullptr;
    QWidget* content = w->releaseContent();
    m_area->removeWindow(w);
    if (content && content == m_homePage) {
        // Home's page stays with the frame for the next Home window.
        m_homePage->setParent(this);
        m_homePage->hide();
        return nullptr;
    }
    return content;
}

QString DesktopFrame::keyFor(QWidget* content) const
{
    AppWindow* w = m_area->windowFor(content);
    return w ? w->key() : QString();
}

QWidget* DesktopFrame::contentFor(const QString& key) const
{
    AppWindow* w = m_area->window(key);
    return w ? w->content() : nullptr;
}

QString DesktopFrame::currentKey() const
{
    return m_area->activeKey();
}

QStringList DesktopFrame::keys() const
{
    return m_area->openKeys();
}

void DesktopFrame::nextTab(int delta)
{
    QStringList shown;
    for (const QString& k : m_area->openKeys())
        if (AppWindow* w = m_area->window(k); w && w->isVisible())
            shown << k;
    if (shown.size() < 2)
        return;
    const int n = int(shown.size());
    const int i = int(shown.indexOf(currentKey()));
    activate(shown.at(((i < 0 ? 0 : i) + delta + n) % n));
}

void DesktopFrame::goToTab(int index)
{
    const QStringList all = m_area->openKeys();
    if (all.isEmpty())
        return;
    activate(all.at(index < 0 || index >= all.size() ? all.size() - 1 : index));
}

void DesktopFrame::setActivityCount(int count)
{
    m_bar->activityButton()->setCount(count);
}

void DesktopFrame::setActivityOpen(bool on)
{
    m_bar->activityButton()->setChecked(on);
}

QWidget* DesktopFrame::activityButton() const
{
    return m_bar->activityButton();
}

void DesktopFrame::setAttention(const QStringList& keys)
{
    if (keys == m_attention)
        return;
    m_attention = keys;
    refreshDock();
}

void DesktopFrame::refreshDock()
{
    const QString current = m_area->activeKey();
    if (m_dock && m_dock->rootObject()) {
        QObject* root = m_dock->rootObject();
        root->setProperty("openKeys", QVariant(m_area->openKeys()));
        root->setProperty("activeKey", current);
        root->setProperty("attentionKeys", QVariant(m_attention));
    }
    if (current != m_current) {
        m_current = current;
        emit currentKeyChanged(current);
    }
}

void DesktopFrame::placeDock()
{
    if (!m_dock)
        return;
    m_dock->move((width() - m_dock->width()) / 2, height() - m_dock->height() - kDockGap);
    m_dock->raise();
}

void DesktopFrame::resizeEvent(QResizeEvent* event)
{
    ShellFrame::resizeEvent(event);
    placeDock();
}

void DesktopFrame::showEvent(QShowEvent* event)
{
    ShellFrame::showEvent(event);
    refreshDock();
    // Full screen is the desktop's natural state; F11 leaves and re-enters it.
    if (!m_wentFullScreen) {
        m_wentFullScreen = true;
        QTimer::singleShot(0, this, [this]() { window()->showFullScreen(); });
    }
}

bool DesktopFrame::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_dock && event->type() == QEvent::Resize)
        QTimer::singleShot(0, this, [this]() { placeDock(); });
    return ShellFrame::eventFilter(watched, event);
}
