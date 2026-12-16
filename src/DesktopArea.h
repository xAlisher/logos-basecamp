#pragma once

#include "ShellFrame.h"

#include <QMdiArea>
#include <QMdiSubWindow>
#include <QPixmap>
#include <QPointer>

class QQuickWidget;
class WindowFrame;
class WindowTitleBar;

// The desktop layout of the Basecamp shell (October's "Basecamp OS", ported
// onto the tabs shell): every app in its own window on a wallpaper, a status
// bar on top and a dock at the bottom. DesktopFrame takes TabArea's place in
// MainContainer; home, search, Activity, toasts and the widgets are the tabs
// shell's own, shown in a Home window.

// The wallpaper, composed once per size and fit, and a blurred copy that the
// window chrome and the status bar paint under their tint, as glass. The
// status bar and the window area are its children, so the wallpaper runs
// behind both.
class DesktopRoot : public QWidget
{
    Q_OBJECT

public:
    explicit DesktopRoot(QWidget* parent = nullptr);

    // An image file or qrc path (empty = plain), and "fill", "fit" or "stretch".
    void setWallpaper(const QString& path, const QString& fit);

    // Paints the blurred backdrop under `w` (any descendant), then `tint`.
    static void paintGlass(QPainter& p, QWidget* w, const QRect& r, const QColor& tint);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void rebuild();

    QPixmap m_source;
    QString m_fit = QStringLiteral("fit");
    QPixmap m_composed;
    QPixmap m_blurred;
};

// One app on the desktop: a frameless QMdiSubWindow with a Basecamp title bar
// (icon, name, minimise / maximise / close) drawn from theme tokens.
class AppWindow : public QMdiSubWindow
{
    Q_OBJECT

public:
    AppWindow(const QString& key, const QString& title, const QString& iconPath,
              QWidget* content, QWidget* parent = nullptr);

    QString key() const { return m_key; }
    QWidget* content() const { return m_content; }

    bool isMaximizedOnDesktop() const { return m_maximized; }
    // Maximised fills the desktop above the dock, not the whole area, so it
    // is tracked here rather than with Qt's own window state.
    void setMaximizedOnDesktop(bool on);
    void toggleMaximized() { setMaximizedOnDesktop(!m_maximized); }
    void setActiveLook(bool active);

    // Gives the content back to its owner (the host deletes app widgets
    // itself), so deleting this window doesn't take the widget with it.
    QWidget* releaseContent();

signals:
    void closeRequested(const QString& key);
    void minimizeRequested(const QString& key);

protected:
    void closeEvent(QCloseEvent* event) override;
    void moveEvent(QMoveEvent* event) override;

private:
    QString m_key;
    QPointer<QWidget> m_content;
    WindowFrame* m_frame = nullptr;
    WindowTitleBar* m_titleBar = nullptr;
    bool m_maximized = false;
    QRect m_normalGeometry;
};

// The windows. `bottomReserve` keeps maximised and tiled windows clear of
// the dock.
class DesktopArea : public QMdiArea
{
    Q_OBJECT

public:
    explicit DesktopArea(QWidget* parent = nullptr);

    void setBottomReserve(int px);

    // Tiling: visible windows as equal-width columns with gaps, laid out
    // again whenever a window opens, closes, hides or the desktop resizes.
    bool tiling() const { return m_tiling; }
    void setTiling(bool on);
    QRect maximizedRect() const;

    AppWindow* window(const QString& key) const;
    AppWindow* windowFor(const QWidget* content) const;
    QList<AppWindow*> appWindows() const;

    // Opens a new window for `content`, or raises the one for `key`.
    AppWindow* openWindow(const QString& key, const QString& title,
                          const QString& iconPath, QWidget* content);
    void restoreAndRaise(AppWindow* w);
    void minimize(AppWindow* w);
    // Removes the window, detaching its content first (see releaseContent).
    void removeWindow(AppWindow* w);

    // In opening order.
    QStringList openKeys() const { return m_order; }
    // The front window, if it is shown.
    QString activeKey() const;

signals:
    void windowsChanged();
    void closeRequested(const QString& key);
    void tilingChanged(bool on);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void onActivated(QMdiSubWindow* w);
    void retileSoon();
    void retile();

    QStringList m_order;
    bool m_tiling = false;
    bool m_retilePending = false;
    int m_reserve = 0;
    int m_cascade = 0;
};

// The top bar: the λ and "Logos Basecamp" on the left; Activity, tiling, a
// search hint (opens Home) and the clock on the right.
class DesktopStatusBar : public QWidget
{
    Q_OBJECT

public:
    static constexpr int kHeight = 34;
    explicit DesktopStatusBar(QWidget* parent = nullptr);

    void setTiling(bool on) { m_tiling = on; update(); }
    ActivityButton* activityButton() const { return m_activity; }

signals:
    void searchClicked();
    void tileClicked();
    void activityClicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QRect searchRect() const;
    QRect tileRect() const;
    ActivityButton* m_activity = nullptr;
    QPixmap m_lambda;
    bool m_tiling = false;
    bool m_tileHover = false;
    bool m_searchHover = false;
};

// The desktop layout as the shell's frame. Home (the New tab page) is the
// window "new:1"; the dock (DockPanel.qml, loaded by MainContainer) floats at
// the bottom and is told what is open, in front and waiting to be seen.
class DesktopFrame : public ShellFrame
{
    Q_OBJECT

public:
    static constexpr int kDockGap = 12;
    DesktopFrame(QWidget* homePage, QQuickWidget* dock, QWidget* parent = nullptr);

    static QString homeKey() { return QStringLiteral("new:1"); }

    void setWallpaper(const QString& path, const QString& fit);
    DesktopArea* area() const { return m_area; }
    // Tells the dock what is open, in front and waiting (also after a reload).
    void refreshDock();

    void openContent(const QString& key, const QString& title, const QString& iconPath,
                     QWidget* content, const QString& replaceKey = QString()) override;
    QString addNewTab() override;
    void activate(const QString& key) override;
    bool hasKey(const QString& key) const override;
    QWidget* takeTab(const QString& key) override;
    QString keyFor(QWidget* content) const override;
    QWidget* contentFor(const QString& key) const override;
    QString currentKey() const override;
    QStringList keys() const override;
    void nextTab(int delta) override;
    void goToTab(int index) override;
    void setActivityCount(int count) override;
    void setActivityOpen(bool on) override;
    QWidget* activityButton() const override;
    void setAttention(const QStringList& keys) override;

public slots:
    void openHome() override;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void placeDock();

    QWidget* m_homePage;
    QQuickWidget* m_dock;
    DesktopRoot* m_root = nullptr;
    DesktopStatusBar* m_bar = nullptr;
    DesktopArea* m_area = nullptr;
    QString m_current;
    QStringList m_attention;
    bool m_wentFullScreen = false;
};
