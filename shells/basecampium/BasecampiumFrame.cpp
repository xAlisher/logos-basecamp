#include "BasecampiumFrame.h"

#include "BasecampiumTabs.h"
#include "BasecampiumWindow.h"
#include "FrameClient.h"
#include "ShellDevQml.h"
#include "ShellPicture.h"
#include "ShellSections.h"
#include "ShellViews.h"
#include "ThemeColours.h"

#include <QAbstractItemModel>
#include <QDebug>
#include <QLabel>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWidget>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QtMath>

#include <utility>

namespace {
constexpr int kWorkspacePage = 0;
constexpr int kSettingsPage = 1;

// Qt's Ctrl is Command on macOS, where Command+Tab and F11 are the system's.
#ifdef Q_OS_MACOS
constexpr auto kTabModifier = Qt::MetaModifier;
constexpr QKeyCombination kFullScreenKey = Qt::ControlModifier | Qt::MetaModifier | Qt::Key_F;
#else
constexpr auto kTabModifier = Qt::ControlModifier;
constexpr QKeyCombination kFullScreenKey = Qt::Key_F11;
#endif
}

BasecampiumFrame::BasecampiumFrame(const ShellFrameParts& parts)
    : ShellFrame(parts)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_tabs = new BasecampiumTabs(this);
    // As tall as its tabs at the density in use.
    m_strip = makeView(QStringLiteral("basecampium.tabsView"), QStringLiteral("TabStrip.qml"),
                       [this](QQuickWidget* view, QQuickItem* strip) {
        const auto fit = [view, strip]() { view->setFixedHeight(qCeil(strip->implicitHeight())); };
        fit();
        connect(strip, &QQuickItem::implicitHeightChanged, view, fit);
        strip->setProperty("tabs", QVariant::fromValue(m_tabs));
        connect(strip, SIGNAL(tabClicked(QString)), this, SLOT(showTab(QString)));
        connect(strip, SIGNAL(closeRequested(QString)), this, SLOT(closeTab(QString)));
        connect(strip, SIGNAL(newTabRequested()), this, SLOT(showNewTab()));
        connect(strip, SIGNAL(moveRequested(QString,int)), this, SLOT(moveTab(QString,int)));
        connect(strip, SIGNAL(tooltipRequested(QString,double,double)),
                this, SLOT(showTabTip(QString,qreal,qreal)));
        connect(strip, SIGNAL(menuRequested(QString,double,double)),
                this, SLOT(openTabMenu(QString,qreal,qreal)));
        leaveRoom();
    });
    makeTitleRow();

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName(QStringLiteral("basecampium.pages"));
    m_workspace = new QStackedWidget(m_pages);
    m_workspace->setObjectName(QStringLiteral("basecampium.workspace"));
    m_newTab = makeView(QStringLiteral("basecampium.newTabView"), QStringLiteral("NewTab.qml"));
    m_workspace->addWidget(m_newTab);
    m_waitingApp = makeWaiting(QStringLiteral("basecampium.waitingApp"), m_workspace);
    m_pages->insertWidget(kWorkspacePage, m_workspace);
    QWidget* settings = views().settings();
    m_pages->insertWidget(kSettingsPage, settings ? settings : new QWidget(m_pages));
    m_waiting = makeWaiting(QStringLiteral("basecampium.waiting"), m_pages);

    layout->addWidget(m_strip);
    layout->addWidget(m_pages, 1);

    // What Basecamp's frame holds now, then each change.
    FrameClient* frame = api();
    if (const int rows = frame->count(); rows > 0) {
        placeApps(0, rows - 1);
        showStopped(0, rows - 1);
    }
    showSection();
    showFront();
    QAbstractItemModel* apps = frame->apps();
    connect(apps, &QAbstractItemModel::rowsInserted, this,
            [this](const QModelIndex&, int first, int last) { placeApps(first, last); });
    // Before the row goes, while its view is still the host's to delete.
    connect(apps, &QAbstractItemModel::rowsAboutToBeRemoved, this,
            [this](const QModelIndex&, int first, int last) { takeOutApps(first, last); });
    connect(apps, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex& from, const QModelIndex& to) { showStopped(from.row(), to.row()); });
    connect(frame, &FrameClient::frontChanged, this, &BasecampiumFrame::showFront);
    connect(frame, &FrameClient::sectionChanged, this, &BasecampiumFrame::showSection);
    connect(m_pages, &QStackedWidget::currentChanged, this, &ShellFrame::viewInFrontChanged);
    connect(m_workspace, &QStackedWidget::currentChanged, this, &ShellFrame::viewInFrontChanged);
    restoreTabs();
    addKeys();
}

QQuickWidget* BasecampiumFrame::makeView(const QString& objectName, const QString& file, const Wire& wire,
                                         Backdrop backdrop)
{
    auto* view = new QQuickWidget(this);
    view->setObjectName(objectName);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->rootContext()->setContextProperty(QStringLiteral("frame"), api()->service());
    // For Home's service (`backend.home`) and the UI suites.
    view->rootContext()->setContextProperty("backend", backend());
    if (backdrop == Backdrop::None) {
        view->setAttribute(Qt::WA_AlwaysStackOnTop);
        view->setAttribute(Qt::WA_TranslucentBackground);
        view->setClearColor(Qt::transparent);
    } else {
        ThemeColours::clearToBackground(view);
        if (ShellPicture* picture = ShellPicture::current()) picture->show(view);
    }
    ShellDevQml::load(view,
        QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Basecampium/Basecamp/Basecampium/") + file),
        [this, view, wire](QObject* root) {
            follow(view);
            auto* item = qobject_cast<QQuickItem*>(root);
            if (item && wire) wire(view, item);
        });
    if (view->status() == QQuickWidget::Error)
        qWarning() << "Basecampium:" << file << "failed to load:" << view->errors();
    return view;
}

QWidget* BasecampiumFrame::makeWaiting(const QString& objectName, QStackedWidget* pages)
{
    auto* waiting = new QLabel(tr("Loading…"), pages);
    waiting->setObjectName(objectName);
    waiting->setAlignment(Qt::AlignCenter);
    ThemeColours::bind(waiting, [waiting] {
        waiting->setStyleSheet(QStringLiteral("color: %1; font-size: %2px;")
            .arg(ThemeColours::css("textSecondary"))
            .arg(ThemeColours::metric("typography.primaryText")));
    });
    pages->addWidget(waiting);
    return waiting;
}

void BasecampiumFrame::makeTitleRow()
{
    m_titleRow = new BasecampiumWindow(this, m_strip);
    connect(m_titleRow, &BasecampiumWindow::roomChanged, this, &BasecampiumFrame::leaveRoom);
    connect(m_titleRow, &BasecampiumWindow::closed, this, &ShellFrame::windowClosed);
    if (!BasecampiumWindow::kDrawsButtons) return;
    m_titleRow->setButtons(makeView(QStringLiteral("basecampium.windowButtonsView"),
                                    QStringLiteral("WindowButtons.qml"),
                                    [this](QQuickWidget*, QQuickItem* buttons) {
        // Queued: the click ends before the window goes.
        connect(buttons, SIGNAL(minimizeRequested()), m_titleRow, SLOT(minimize()), Qt::QueuedConnection);
        connect(buttons, SIGNAL(maximizeRequested()), m_titleRow, SLOT(toggleMaximized()), Qt::QueuedConnection);
        connect(buttons, SIGNAL(closeRequested()), m_titleRow, SLOT(close()), Qt::QueuedConnection);
        // Queued too: it changes as the view is resized, which ends first.
        connect(buttons, SIGNAL(buttonsWidthChanged()), m_titleRow, SLOT(layOut()), Qt::QueuedConnection);
        m_titleRow->layOut();
    }, Backdrop::None));
}

void BasecampiumFrame::leaveRoom()
{
    QObject* strip = m_strip ? m_strip->rootObject() : nullptr;
    if (!strip || !m_titleRow) return;
    const QMargins room = m_titleRow->room();
    strip->setProperty("roomLeft", room.left());
    strip->setProperty("roomAbove", room.top());
    strip->setProperty("roomRight", room.right());
}

QQuickWidget* BasecampiumFrame::viewInFront() const
{
    QWidget* page = m_pages->currentWidget();
    return quickViewOf(page == m_workspace ? m_workspace->currentWidget() : page);
}

QQuickWidget* BasecampiumFrame::viewOver() const
{
    return m_menu && !m_menu->isHidden() ? m_menu : nullptr;
}

QWidget* BasecampiumFrame::contentArea() const
{
    return m_pages;
}

QStackedWidget* BasecampiumFrame::stackFor(int section) const
{
    return section == ShellSection::Workspace ? m_workspace : m_pages;
}

QWidget* BasecampiumFrame::shownFor(const QString& name) const
{
    QWidget* panel = views().stoppedPanel(name);
    if (panel && (m_workspace->indexOf(panel) >= 0 || m_pages->indexOf(panel) >= 0)) return panel;
    return views().view(name);
}

// Each app's view goes on its stack; the host gave it to the core. A section's
// app has its section's tab.
void BasecampiumFrame::placeApps(int first, int last)
{
    for (int row = first; row <= last; ++row) {
        const FrameClient::App app = api()->at(row);
        QWidget* view = views().view(app.name);
        if (!view) continue;
        stackFor(app.section)->addWidget(view);
        follow(view);
        if (app.section == ShellSection::Workspace) {
            m_tabs->add(app.name, app.title, app.iconPath);
        } else {
            m_sectionApps.insert(app.section, app.name);
            showSection();
        }
    }
}

// Out of its stack, its stopped panel too, before the host deletes them.
void BasecampiumFrame::takeOutApps(int first, int last)
{
    for (int row = first; row <= last; ++row) {
        const FrameClient::App app = api()->at(row);
        // One still in front may be on its way again, reopened or its view
        // replaced: its tab goes once Basecamp takes it from the front.
        if (api()->front() == app.name) m_back = app.name;
        else if (!api()->isComing(app.name)) dropTab(app.name);
        QStackedWidget* stack = stackFor(app.section);
        for (QWidget* widget : {views().view(app.name), views().stoppedPanel(app.name)}) {
            if (!widget) continue;
            // What showed goes: "Loading…" until the next is here, or the New
            // tab. First, or the stack shows the next widget, another app maybe.
            if (stack->currentWidget() == widget)
                stack->setCurrentWidget(stack == m_pages ? m_waiting
                                        : m_back == app.name ? m_waitingApp : m_newTab);
            stack->removeWidget(widget);
        }
        if (m_sectionApps.value(app.section) == app.name) m_sectionApps.remove(app.section);
    }
}

// A stopped app's panel, in its view's place.
void BasecampiumFrame::showStopped(int first, int last)
{
    for (int row = first; row <= last; ++row) {
        const FrameClient::App app = api()->at(row);
        QWidget* panel = app.stopped ? views().stoppedPanel(app.name) : nullptr;
        QWidget* view = views().view(app.name);
        QStackedWidget* stack = stackFor(app.section);
        if (!panel || !view || stack->indexOf(panel) >= 0 || stack->indexOf(view) < 0) continue;
        stack->insertWidget(stack->indexOf(view), panel);
        // The panel first, or the stack shows the next widget a moment.
        if (stack->currentWidget() == view) stack->setCurrentWidget(panel);
        stack->removeWidget(view);
    }
}

// The one beside it shows, if it did.
void BasecampiumFrame::dropTab(const QString& name)
{
    const QString next = m_tabs->current() == name ? m_tabs->beside(name) : QString();
    m_tabs->remove(name);
    if (!next.isEmpty()) showTab(next);
}

void BasecampiumFrame::showFront()
{
    const QString front = api()->front();
    if (!m_back.isEmpty() && m_back != front) {
        if (m_workspace->currentWidget() == m_waitingApp) m_workspace->setCurrentWidget(m_newTab);
        // One the person left while it restarts is one of those coming now.
        const QString left = std::exchange(m_back, {});
        if (!api()->isLoading(left)) dropTab(left);
        // Shown already, by the tab beside it.
        if (api()->front() != front) return;
    }
    if (api()->rowOf(m_back) >= 0) m_back.clear();
    QWidget* shown = front.isEmpty() ? m_newTab : shownFor(front);
    // One on its way has no view yet.
    if (!shown && m_tabs->contains(front)) shown = m_waitingApp;
    if (shown && m_workspace->indexOf(shown) >= 0) m_workspace->setCurrentWidget(shown);
    markShown();
}

void BasecampiumFrame::showTab(const QString& key)
{
    if (key == BasecampiumTabs::newTab()) return showNewTab();
    // Marked before Basecamp is asked: it was picked beside the New tab, which
    // stays then.
    m_tabs->mark(key);
    if (const int section = BasecampiumTabs::sectionOf(key); section >= 0) {
        api()->go(section);
    } else {
        // The app first, or the one behind Settings shows a moment.
        if (key == m_back) m_workspace->setCurrentWidget(m_waitingApp);
        // One coming back starts next.
        if (api()->rowOf(key) < 0 && key != m_back) api()->open(key);
        else api()->bringToFront(key);
        api()->go(ShellSection::Workspace);
    }
    markShown();
}

void BasecampiumFrame::moveTab(const QString& key, int row)
{
    m_tabs->move(key, row);
}

void BasecampiumFrame::closeTab(const QString& key)
{
    if (BasecampiumTabs::sectionOf(key) < 0) {
        api()->close(key);
        return;
    }
    const QString next = m_tabs->beside(key);
    // The New tab on its own stays.
    if (next == key) return;
    if (key == m_tabs->current()) showTab(next);
    m_tabs->remove(key);
}

void BasecampiumFrame::closeOtherTabs(const QString& key)
{
    closeTabs(m_tabs->others(key), key);
}

void BasecampiumFrame::closeTabsAfter(const QString& key)
{
    closeTabs(m_tabs->after(key), key);
}

// The one kept shows first, or the neighbours of those that go show in turn.
void BasecampiumFrame::closeTabs(const QStringList& keys, const QString& kept)
{
    if (keys.contains(m_tabs->current())) showTab(kept);
    for (const QString& key : keys) closeTab(key);
}

void BasecampiumFrame::restoreTabs()
{
    connect(api(), &FrameClient::comingAppsChanged, this, &BasecampiumFrame::showComingApps);
    // All at once; showComingApps then leaves out those whose app won't come.
    for (const QString& key : api()->lastOrder()) m_tabs->add(key);
    if (!api()->restoreApps()) showComingApps();
    const auto keep = [this] { api()->keepOrder(m_tabs->order()); };
    connect(m_tabs, &QAbstractItemModel::rowsInserted, this, keep);
    connect(m_tabs, &QAbstractItemModel::rowsRemoved, this, keep);
    connect(m_tabs, &QAbstractItemModel::rowsMoved, this, keep);
}

// An app has its tab before it is here; one that won't come loses it.
void BasecampiumFrame::showComingApps()
{
    QStringList coming;
    for (const FrameClient::App& app : api()->comingApps()) {
        coming << app.name;
        m_tabs->add(app.name, app.title, app.iconPath);
    }
    for (const QString& key : m_tabs->order()) {
        if (BasecampiumTabs::sectionOf(key) >= 0 || coming.contains(key) || key == m_back) continue;
        if (api()->rowOf(key) < 0) dropTab(key);
    }
}

void BasecampiumFrame::addKeys()
{
    enum Kind { Apps, Reserved };
    const auto add = [this](QKeyCombination key, Kind kind, auto act, bool repeats = false) {
        auto* shortcut = new QShortcut(key, this);
        shortcut->setAutoRepeat(repeats);
        if (kind == Reserved) reserve(shortcut);
        connect(shortcut, &QShortcut::activated, this, [this, act] {
            // A dialog over the frame has the keyboard.
            const QWidget* focus = window()->focusWidget();
            if (focus && !(isAncestorOf(focus) || focus->isAncestorOf(this))) return;
            act();
            // Onto what shows now, from the tab bar too.
            if (QQuickWidget* view = viewInFront()) view->setFocus(Qt::ShortcutFocusReason);
        });
    };
    add(Qt::CTRL | Qt::Key_T, Reserved, [this] { showNewTab(); });
    add(Qt::CTRL | Qt::Key_W, Reserved, [this] { closeTab(m_tabs->current()); });
    add(Qt::CTRL | Qt::SHIFT | Qt::Key_T, Reserved, [this] { reopenTab(); });
    add(kTabModifier | Qt::Key_Tab, Reserved, [this] { stepTabs(1); }, true);
    add(kTabModifier | Qt::ShiftModifier | Qt::Key_Tab, Reserved, [this] { stepTabs(-1); }, true);
    for (int row = 0; row < 8; ++row)
        add(Qt::CTRL | Qt::Key(Qt::Key_1 + row), Apps, [this, row] { showTabAt(row); });
    add(Qt::CTRL | Qt::Key_9, Apps, [this] { showTabAt(m_tabs->rowCount() - 1); });
    add(Qt::CTRL | Qt::Key_K, Apps, [this] { search(); });
    add(Qt::CTRL | Qt::Key_Comma, Apps, [this] { api()->go(ShellSection::Settings); });
    add(kFullScreenKey, Apps, [this] { m_titleRow->toggleFullScreen(); });
}

void BasecampiumFrame::showTabAt(int row)
{
    if (const QString key = m_tabs->keyAt(row); !key.isEmpty()) showTab(key);
}

void BasecampiumFrame::stepTabs(int by)
{
    // None, for a moment, as the last one goes.
    if (const int count = m_tabs->rowCount(); count > 0)
        showTabAt((m_tabs->rowOf(m_tabs->current()) + by + count) % count);
}

void BasecampiumFrame::reopenTab()
{
    for (QString key = m_tabs->takeLastRemoved(); !key.isEmpty(); key = m_tabs->takeLastRemoved()) {
        if (const int section = BasecampiumTabs::sectionOf(key); section >= 0) {
            api()->go(section);
            return;
        }
        if (!api()->isInstalled(key)) continue;
        api()->open(key);
        return;
    }
}

void BasecampiumFrame::search()
{
    showNewTab();
    // The page's own Ctrl+K, which has the key while the page shows, unless
    // the page has no search.
    const QObject* page = m_newTab->rootObject();
    QObject* key = page ? page->findChild<QObject*>(QStringLiteral("welcomePage.searchShortcut")) : nullptr;
    if (key && key->property("enabled").toBool()) QMetaObject::invokeMethod(key, "activated");
}

void BasecampiumFrame::makeTabMenu()
{
    m_menu = makeView(QStringLiteral("basecampium.tabMenuView"), QStringLiteral("TabMenu.qml"),
                      [this](QQuickWidget* view, QQuickItem* menu) {
        // Reloaded while open too: the new one isn't.
        view->hide();
        connect(menu, SIGNAL(closeRequested(QString)), this, SLOT(closeTab(QString)));
        connect(menu, SIGNAL(closeOthersRequested(QString)), this, SLOT(closeOtherTabs(QString)));
        connect(menu, SIGNAL(closeAfterRequested(QString)), this, SLOT(closeTabsAfter(QString)));
        connect(menu, SIGNAL(dismissed()), this, SLOT(hideTabMenu()));
    }, Backdrop::None);
}

// `x`, `y`: in the tab bar's view.
void BasecampiumFrame::openTabMenu(const QString& key, qreal x, qreal y)
{
    if (!m_menu) makeTabMenu();
    QObject* menu = m_menu->rootObject();
    if (!menu || !m_tabs->contains(key)) return;
    menu->setProperty("key", key);
    menu->setProperty("closable", m_tabs->beside(key) != key);
    menu->setProperty("hasOthers", m_tabs->rowCount() > 1);
    menu->setProperty("hasTabsAfter", !m_tabs->after(key).isEmpty());
    m_menu->setGeometry(rect());
    m_menu->show();
    m_menu->raise();
    m_menu->setFocus(Qt::PopupFocusReason);
    const QPointF at = m_strip->mapTo(this, QPointF(x, y));
    QMetaObject::invokeMethod(menu, "open", Q_ARG(QVariant, at.x()), Q_ARG(QVariant, at.y()));
}

void BasecampiumFrame::hideTabMenu()
{
    // The press that opened it had put the focus there.
    if (m_menu->hasFocus()) m_strip->setFocus(Qt::PopupFocusReason);
    m_menu->hide();
}

void BasecampiumFrame::resizeEvent(QResizeEvent* event)
{
    ShellFrame::resizeEvent(event);
    if (m_menu) m_menu->setGeometry(rect());
}

// Whatever Basecamp answers: an app on its way keeps the front, and shows
// once it comes. The workspace's page changes before the section does, or the
// app behind Settings shows a moment.
void BasecampiumFrame::showNewTab()
{
    api()->bringToFront(QString());
    m_workspace->setCurrentWidget(m_newTab);
    api()->go(ShellSection::Workspace);
    markShown();
}

void BasecampiumFrame::showTabTip(const QString& text, qreal x, qreal y)
{
    emit tooltipRequested(text, m_strip->mapTo(this, QPointF(x, y)), Qt::BottomEdge);
}

void BasecampiumFrame::showSection()
{
    const int section = api()->section();
    if (section == ShellSection::Workspace) {
        m_pages->setCurrentIndex(kWorkspacePage);
    } else if (section == ShellSection::Settings) {
        m_pages->setCurrentIndex(kSettingsPage);
    } else {
        const QString app = m_sectionApps.value(section);
        QWidget* page = app.isEmpty() ? nullptr : shownFor(app);
        m_pages->setCurrentWidget(page && m_pages->indexOf(page) >= 0 ? page : m_waiting);
    }
    markShown();
}

// What the pages show, not what Basecamp has in front: the New tab can show
// while an app on its way is.
void BasecampiumFrame::markShown()
{
    QString key = BasecampiumTabs::sectionKey(api()->section());
    if (m_pages->currentWidget() == m_workspace) {
        QWidget* page = m_workspace->currentWidget();
        if (page == m_waitingApp) key = api()->front();
        for (int row = 0; page != m_newTab && row < api()->count(); ++row) {
            const QString name = api()->at(row).name;
            if (shownFor(name) == page) key = name;
        }
    }
    m_tabs->add(key);
    const bool overNewTab = m_tabs->current() == BasecampiumTabs::newTab();
    m_tabs->mark(key);
    // What opened over the New tab takes its place.
    if (overNewTab && key != BasecampiumTabs::newTab()) m_tabs->remove(BasecampiumTabs::newTab());
}
