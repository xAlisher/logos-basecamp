#pragma once

#include <QHash>
#include <QStringList>
#include <QTabBar>
#include <QWidget>

class QStackedWidget;
class QLabel;
class QLineEdit;
class QToolButton;
class TabSwitchProbe;

// Basecamp's tab frame: one bar with the tabs, "+", a drag area, the Activity
// button and the window buttons, over a stack with one page per tab. A tab is
// identified by a key: "sys:..." for the shell's own views, a module name for
// an app, "new:N" for home (all home tabs share one page, the New tab widget).
class TabStrip : public QTabBar
{
    Q_OBJECT
public:
    explicit TabStrip(QWidget* parent = nullptr);
    void setAvailableWidth(int px);
    int tabWidth() const;

signals:
    // A tab was dragged well outside the strip: open it in its own window.
    void detachRequested(int index, const QPoint& globalPos);

protected:
    QSize tabSizeHint(int index) const override;
    QSize minimumTabSizeHint(int index) const override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    int m_available = 1000;
    bool m_dragging = false;
};

class TabArea : public QWidget
{
    Q_OBJECT
public:
    explicit TabArea(QWidget* newTabPage, QWidget* parent = nullptr);

    // Opens (or focuses) content under `key`. If `replaceKey` names an open
    // New tab, that tab becomes this content; otherwise a tab is appended.
    void openContent(const QString& key, const QString& title, const QString& iconPath,
                     QWidget* content, const QString& replaceKey = QString());
    QString addNewTab();
    void activate(const QString& key);
    bool hasKey(const QString& key) const;
    // Removes the tab without deleting its content; returns the content.
    QWidget* takeTab(const QString& key);
    QString keyFor(QWidget* content) const;
    QWidget* contentFor(const QString& key) const;
    QString currentKey() const;
    QStringList keys() const;
    void setTitle(const QString& key, const QString& title);

    static bool isNewTabKey(const QString& key) { return key.startsWith(QStringLiteral("new:")); }

    // The search keys (docs/experiments/OBJECTS.md "Search"): Ctrl+T opens a
    // New tab, its search focused (THE search shortcut); Ctrl+L focuses the
    // search of the New tab shown, and is nothing elsewhere.
    enum class SearchKey { None, NewTab, FocusSearch };
    static SearchKey searchKey(int key, Qt::KeyboardModifiers mods, bool onNewTab);

    // Moves a tab's content into its own window (drag out, or the tab menu).
    void detachTab(int index, const QPoint& globalPos);
    // Puts a torn-off window's app back as a tab ("Back to tabs").
    void attachTab(const QString& key);

    void nextTab(int delta);
    void goToTab(int index);  // -1 = last

    // The Activity button (tab bar; the one bar at phone width): its badge
    // counts the notifications that need the person (unread), nothing else;
    // held down while the Activity panel is open.
    void setActivityCount(int count);
    void setActivityOpen(bool on);
    QWidget* activityButton() const;   // the one on screen
    // Tabs (by key) whose app posted notifications not seen yet get a dot.
    void setAttention(const QStringList& keys);

    // Phone-width layout, one bar at the bottom (docs/experiments/MOBILE.md):
    // [ current app · search ] [ open apps ]. Basecamp's home (the New tab) is
    // the home page, not a tab: not counted, not listed, and it closes when
    // another tab is shown.
    static constexpr int kCompactWidth = 600;
    static constexpr int kBottomBarHeight = 60;
    bool isCompact() const { return m_compact; }
    Q_INVOKABLE void showSwitcher(bool on);
    // Shows home, reusing an open New tab; on home, focuses the bar's search.
    Q_INVOKABLE void openHome();
    // Esc / phone Back: closes the switcher, or leaves home for the last
    // app. False when there was nothing to go back from.
    Q_INVOKABLE bool handleBack();
    // Open tabs, not counting New tabs.
    int contentTabCount() const;
    void closeAllTabs();

signals:
    void closeRequested(const QString& key);
    void currentKeyChanged(const QString& key);
    void newTabShown();
    void compactChanged(bool compact);
    void activityClicked();
    // The one bar's search on home, and its Enter.
    void homeQueryChanged(const QString& text);
    void homeQueryAccepted();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    int indexOf(const QString& key) const;
    void applyTheme();
    void updateStripWidth();
    void showMenu(int index, const QPoint& globalPos);
    void showAppsMenu(QWidget* anchor);
    void onCurrentChanged(int index);
    void setCompact(bool on);
    void updateCompactBar();
    void rebuildSwitcher();
    void applyAttention();

    QWidget* m_bar = nullptr;
    QToolButton* m_plus = nullptr;
    TabStrip* m_tabs = nullptr;
    QWidget* m_drag = nullptr;
    QToolButton* m_activity = nullptr;
    QToolButton* m_compactActivity = nullptr;
    QStringList m_attention;                // keys with unread notifications
    QWidget* m_buttons = nullptr;
    QToolButton* m_maxButton = nullptr;
    QStackedWidget* m_stack = nullptr;
    TabSwitchProbe* m_probe = nullptr;      // BASECAMP_TAB_TIMING only
    QWidget* m_newTabPage = nullptr;
    int m_newCounter = 0;
    QHash<QString, QWidget*> m_detached;    // key -> its own window
    QHash<QString, QString> m_titles;       // key -> tab title
    QHash<QString, QString> m_icons;        // key -> icon path
    bool m_watchingWindow = false;
    bool m_compact = false;
    bool m_switcherOpen = false;
    // A tab is being taken out while the switcher is up (its × or Close all
    // apps): the current tab may move, and the switcher stays.
    bool m_holdSwitcher = false;
    QWidget* m_bottom = nullptr;            // compact: the one bar
    QWidget* m_pill = nullptr;              // the current app, or the search on home
    QLineEdit* m_pillSearch = nullptr;
    QToolButton* m_appsButton = nullptr;    // the open-app count
    QString m_prevKey;                      // the tab shown before the current one
    QString m_returnKey;                    // the last tab that was not home
    QWidget* m_switcher = nullptr;          // compact: open apps as cards
    QWidget* m_switcherGrid = nullptr;
    QLabel* m_switcherCount = nullptr;      // "N open apps"
    QLineEdit* m_switcherSearch = nullptr;  // shown with many apps
    QWidget* m_switcherFoot = nullptr;      // "Close all apps", pinned under the cards
    QToolButton* m_switcherCloseAll = nullptr;
};
