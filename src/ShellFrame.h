#pragma once

#include <QStringList>
#include <QToolButton>
#include <QWidget>

// What MainContainer needs from the frame that holds the open apps of the
// Basecamp (tabs) shell. Two frames implement it: TabArea (the tabs layout)
// and DesktopFrame (the desktop layout: a window per app on a wallpaper, with
// a dock). A key names what is open: "sys:..." for the shell's own views, a
// module name for an app, "new:N" for home (see TabArea::isNewTabKey).
class ShellFrame : public QWidget
{
    Q_OBJECT
public:
    using QWidget::QWidget;

    // Opens (or focuses) content under `key`. `replaceKey` names the home it
    // was picked from: tabs turn that New tab into this content; the desktop
    // puts the home window away.
    virtual void openContent(const QString& key, const QString& title, const QString& iconPath,
                             QWidget* content, const QString& replaceKey = QString()) = 0;
    // Shows home (a New tab, the Home window) and returns its key.
    virtual QString addNewTab() = 0;
    virtual void activate(const QString& key) = 0;
    virtual bool hasKey(const QString& key) const = 0;
    // Takes `key` out without deleting its content; returns the content
    // (null for home, whose page stays with the frame).
    virtual QWidget* takeTab(const QString& key) = 0;
    virtual QString keyFor(QWidget* content) const = 0;
    virtual QWidget* contentFor(const QString& key) const = 0;
    virtual QString currentKey() const = 0;
    virtual QStringList keys() const = 0;
    virtual void nextTab(int delta) = 0;
    virtual void goToTab(int index) = 0;   // -1 = last

    // The Activity button: the badge counts what needs the person; held
    // down while the panel is open. The panel opens under its bar.
    virtual void setActivityCount(int count) = 0;
    virtual void setActivityOpen(bool on) = 0;
    virtual QWidget* activityButton() const = 0;
    // What (by key) has notifications not seen yet: a dot on it.
    virtual void setAttention(const QStringList& keys) = 0;

    // Phone width (tabs only): the one bar at the bottom.
    virtual bool isCompact() const { return false; }
    // Esc / phone Back; false when there was nothing to go back from.
    virtual bool handleBack() { return false; }

public slots:
    // Shows home, reusing an open one; on home, focuses its search.
    virtual void openHome() = 0;

signals:
    void closeRequested(const QString& key);
    void currentKeyChanged(const QString& key);
    void newTabShown();
    void compactChanged(bool compact);
    void activityClicked();
    // The one bar's search on home, and its Enter (tabs at phone width).
    void homeQueryChanged(const QString& text);
    void homeQueryAccepted();
};

// The Activity button of both frames: its glyph, and a badge with the count.
class ActivityButton : public QToolButton
{
public:
    // `glyph`: the icon's size, 0 = the theme's size.iconSmall.
    explicit ActivityButton(int glyph, QWidget* parent) : QToolButton(parent), m_glyph(glyph) {}
    void setCount(int n);

protected:
    void paintEvent(QPaintEvent* e) override;

private:
    int m_glyph = 0;
    int m_count = 0;
};
