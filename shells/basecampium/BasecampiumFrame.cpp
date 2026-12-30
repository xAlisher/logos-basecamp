#include "BasecampiumFrame.h"

#include "BasecampiumTabs.h"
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
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QtMath>

#include <utility>

namespace {
constexpr int kWorkspacePage = 0;
constexpr int kSettingsPage = 1;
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
        connect(strip, SIGNAL(tooltipRequested(QString,double,double)),
                this, SLOT(showTabTip(QString,qreal,qreal)));
    });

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
}

QQuickWidget* BasecampiumFrame::makeView(const QString& objectName, const QString& file, const Wire& wire)
{
    auto* view = new QQuickWidget(this);
    view->setObjectName(objectName);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->rootContext()->setContextProperty(QStringLiteral("frame"), api()->service());
    // For Home's service (`backend.home`) and the UI suites.
    view->rootContext()->setContextProperty("backend", backend());
    ThemeColours::clearToBackground(view);
    if (ShellPicture* picture = ShellPicture::current()) picture->show(view);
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

QQuickWidget* BasecampiumFrame::viewInFront() const
{
    QWidget* page = m_pages->currentWidget();
    return quickViewOf(page == m_workspace ? m_workspace->currentWidget() : page);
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
        else dropTab(app.name);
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
        dropTab(std::exchange(m_back, {}));
        // Shown already, by the tab beside it.
        if (api()->front() != front) return;
    }
    if (api()->rowOf(m_back) >= 0) m_back.clear();
    QWidget* shown = front.isEmpty() ? m_newTab : shownFor(front);
    // One on its way has no view yet: what shows stays until it comes.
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
        api()->bringToFront(key);
        api()->go(ShellSection::Workspace);
    }
    markShown();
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

// What the pages show, not what Basecamp has in front: an app on its way is
// in front before it has a tab.
void BasecampiumFrame::markShown()
{
    QString key = BasecampiumTabs::sectionKey(api()->section());
    if (m_pages->currentWidget() == m_workspace) {
        QWidget* page = m_workspace->currentWidget();
        if (page == m_waitingApp) key = m_back;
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
