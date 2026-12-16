#include "ShellFrame.h"

#include "ThemeColours.h"

#include <QFontMetrics>
#include <QIcon>
#include <QPainter>

void ActivityButton::setCount(int n)
{
    if (n == m_count) return;
    m_count = n;
    setAccessibleName(n == 1 ? QObject::tr("Activity, 1 new important")
                      : n > 1 ? QObject::tr("Activity, %1 new important").arg(n)
                              : QObject::tr("Activity"));
    update();
}

void ActivityButton::paintEvent(QPaintEvent* e)
{
    QToolButton::paintEvent(e);   // hover and checked background from the style sheet
    const int g = m_glyph > 0 ? m_glyph : ThemeColours::metric("size.iconSmall");
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPixmap glyph = QIcon(QStringLiteral(":/qt/qml/Basecamp/Icons/Basecamp/Icons/activity.svg"))
                        .pixmap(QSize(g, g), devicePixelRatioF());
    if (!glyph.isNull()) {
        QPainter tp(&glyph);
        tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tp.fillRect(glyph.rect(), ThemeColours::color(underMouse() || isChecked() ? "text" : "textSecondary"));
    }
    const QRect r((width() - g) / 2, (height() - g) / 2, g, g);
    p.drawPixmap(r, glyph);
    if (m_count > 0) {
        const QString t = m_count > 9 ? QStringLiteral("9+") : QString::number(m_count);
        QFont f = font();
        f.setPixelSize(10);
        f.setBold(true);
        p.setFont(f);
        const int w = qMax(16, QFontMetrics(f).horizontalAdvance(t) + 8);
        const QRect badge(r.center().x() + 1, r.top() - 6, w, 16);
        p.setPen(QPen(ThemeColours::color("backgroundSecondary"), 1.5));
        p.setBrush(ThemeColours::color("primary"));
        p.drawRoundedRect(QRectF(badge), 8, 8);
        p.setPen(ThemeColours::color("background"));
        p.drawText(badge, Qt::AlignCenter, t);
    }
}
