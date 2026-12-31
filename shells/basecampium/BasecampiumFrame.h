#pragma once

#include "ShellFrame.h"

#include <QHash>

#include <functional>

class BasecampiumTabs;
class BasecampiumWindow;
class QQuickItem;
class QStackedWidget;

// Basecampium's layout: a tab bar (Basecamp/Basecampium/TabStrip.qml) over
// a page per section. The workspace page shows the app in front, or the New
// tab (Home's Welcome page) when none is; Settings is Settings; a section's
// app is its section's page, "Loading…" until it arrives. A stopped app's
// panel takes its view's place. Basecamp's frame service says what is open,
// in front and shown; this places the views and keeps the tabs.
//
// What shows always has a tab, marked. + shows the New tab, one at most, last;
// what opens over it takes its place. An app's tab goes once the app has, so
// one Basecamp doesn't close keeps it. A section's app is Basecamp's own: its
// tab goes and the app stays loaded. As a tab goes, the one beside it shows.
//
// Its keys (addKeys) work whatever has the focus, but for what is over the
// frame. Those that open, close, reopen and step through tabs are its own, as
// in a browser; another that the app in front uses itself is the app's
// (ShortcutBridge).
class BasecampiumFrame : public ShellFrame
{
    Q_OBJECT

public:
    explicit BasecampiumFrame(const ShellFrameParts& parts);

    QQuickWidget* viewInFront() const override;
    QQuickWidget* viewOver() const override;
    QWidget* contentArea() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    // What the tab bar asks for, by the tab's key (BasecampiumTabs).
    void showTab(const QString& key);
    void closeTab(const QString& key);
    void moveTab(const QString& key, int row);
    void closeOtherTabs(const QString& key);
    void closeTabsAfter(const QString& key);
    void openTabMenu(const QString& key, qreal x, qreal y);
    void hideTabMenu();
    void showNewTab();
    void showTabTip(const QString& text, qreal x, qreal y);
    // The bar's ends, clear of the window's buttons.
    void leaveRoom();

private:
    // What a view shows where its QML draws nothing: the theme's background,
    // or what lies under it.
    enum class Backdrop { Theme, None };
    // A view of this shell's QML, bound to Basecamp's services. `wire` gets
    // its root item, again after each hot reload.
    using Wire = std::function<void(QQuickWidget* view, QQuickItem* root)>;
    QQuickWidget* makeView(const QString& objectName, const QString& file, const Wire& wire = {},
                           Backdrop backdrop = Backdrop::Theme);
    // Those of the last quit; from then on Basecamp keeps their order.
    void restoreTabs();
    void showComingApps();
    void addKeys();
    void showTabAt(int row);
    // The next tab, or the one before (-1), round the ends.
    void stepTabs(int by);
    void reopenTab();
    // The New tab, ready to type in its search.
    void search();
    void makeTabMenu();
    void makeTitleRow();
    void closeTabs(const QStringList& keys, const QString& kept);
    // "Loading…", on one of the stacks.
    QWidget* makeWaiting(const QString& objectName, QStackedWidget* pages);

    void placeApps(int first, int last);
    void takeOutApps(int first, int last);
    void dropTab(const QString& name);
    void showStopped(int first, int last);
    void showFront();
    void showSection();
    // Marks the tab of what shows, which gets one if it has none.
    void markShown();
    // The workspace's stack for a workspace app, the pages for a section's.
    QStackedWidget* stackFor(int section) const;
    // The view, or its stopped panel in its place.
    QWidget* shownFor(const QString& name) const;

    BasecampiumTabs* m_tabs = nullptr;
    QQuickWidget* m_strip = nullptr;
    BasecampiumWindow* m_titleRow = nullptr; // what the bar is of the window
    QQuickWidget* m_menu = nullptr;          // a tab's menu, once one was asked for
    QStackedWidget* m_pages = nullptr;       // the workspace, Settings, then sections
    QStackedWidget* m_workspace = nullptr;   // the New tab, then the apps
    QQuickWidget* m_newTab = nullptr;
    QWidget* m_waiting = nullptr;            // "Loading…": a section whose app hasn't come,
    QWidget* m_waitingApp = nullptr;         // or the app in front, on its way again
    QHash<int, QString> m_sectionApps;       // section → its open app
    QString m_back;                          // the app in front whose row went; its tab hasn't
};
