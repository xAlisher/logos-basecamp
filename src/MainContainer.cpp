#include "MainContainer.h"
#include "DefaultApps.h"
#include "ShellSections.h"
#include "ShellDevQml.h"
#include "ThemeColours.h"
#include "ShortcutBridge.h"
#include <ThemeManager.h>
#include "ShellPrefs.h"
#include "ActivityLog.h"
#include "HomeSearch.h"
#include "HomeLayoutStore.h"
#include "WorkspaceArea.h"
#include "TabArea.h"

#include <QQuickWidget>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <qqml.h>
#include <QVBoxLayout>
#include <QLabel>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVariantMap>
#include <QColor>
#include <QPalette>
#include <QEvent>
#include <QtMath>
#include <QTimer>
#include <QApplication>
#include <QHash>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSettings>
#include <QUrl>
#include <QWindow>

namespace {
constexpr int kAppsStackIndex     = 0;  // WorkspaceArea (QDockWidget-based)
constexpr int kContentStackIndex  = 1;  // ContentViews.qml (Settings)
// Then a page per section app (DefaultApps.h), from 2: the Package Manager's,
// then App Manager's.

// A section app's page before its widget arrives -- and again after it goes
// away. Built in two places, so it lives here: the stack keeps every page at
// all times, because every section switch below indexes into it.
QWidget* makeSectionPlaceholder(int section, QWidget* parent)
{
    QWidget* ph = new QWidget(parent);
    ph->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    QVBoxLayout* phLayout = new QVBoxLayout(ph);
    phLayout->setAlignment(Qt::AlignCenter);
    QLabel* loadingLabel = new QLabel(section == ShellSection::AppManager
                                          ? QStringLiteral("Loading App Manager…")
                                          : QStringLiteral("Loading Package Manager…"),
                                      ph);
    loadingLabel->setAlignment(Qt::AlignCenter);
    ThemeColours::bind(loadingLabel, [loadingLabel] {
        loadingLabel->setStyleSheet(QStringLiteral("color: %1; font-size: %2px;")
            .arg(ThemeColours::css("textSecondary"))
            .arg(ThemeColours::metric("typography.primaryText")));
    });
    phLayout->addWidget(loadingLabel);
    return ph;
}

} // namespace

MainContainer::MainContainer(IShellHost* host, QWidget* parent)
    : QWidget(parent)
    , m_host(host)
    , m_sidebarWidget(nullptr)
    , m_contentStack(nullptr)
    , m_workspaceArea(nullptr)
    , m_contentWidget(nullptr)
    , m_overlayWidget(nullptr)
{
    // Not a degraded mode — every host operation below goes through this
    // pointer, so a null one would surface as a null dereference in a click
    // handler rather than here.
    if (!m_host) {
        qFatal("MainContainer requires an IShellHost");
    }

    // Set QML style
    QQuickStyle::setStyle("Basic");

    // Before any QML loads, so the saved theme applies from the first frame.
    m_themeManager = new Logos::ThemeManager(m_host->themesDirectory(), this);
    m_shellPrefs = new ShellPrefs(this);

#ifdef BASECAMPIUM
    // Basecampium is this shell built with a tab frame instead of the sidebar.
    m_tabsLayout = true;
#endif
    setupUi();

    // Provider lets the bridge scan the front-most dock's shortcuts
    // when Workspace is the current section.
    m_shortcutBridge = new ShortcutBridge(this, m_contentStack, [this]() -> QQuickWidget* {
        if (m_tabArea) {
            QWidget* w = m_tabArea->contentFor(m_tabArea->currentKey());
            if (auto* qw = qobject_cast<QQuickWidget*>(w)) return qw;
            return w ? w->findChild<QQuickWidget*>() : nullptr;
        }
        if (!m_workspaceArea) return nullptr;
        if (QQuickWidget* dock = m_workspaceArea->activeDockWidget()) return dock;
        return m_workspaceArea->welcomePageWidget();
    });
    // Tab-switching inside the workspace changes the dock without
    // touching m_contentStack — force a rebind so the new dock's
    // shortcuts become live.
    if (m_workspaceArea) {
        connect(m_workspaceArea, &WorkspaceArea::activeAppChanged,
                m_shortcutBridge,
                [this](const QString&) { m_shortcutBridge->rebindDeferred(); });
    }

    // Subscribe to the host. These five arrive as IShellObserver virtual calls
    // rather than signals: a signal/slot connection would make both sides agree
    // on a metaobject, which is the coupling this boundary exists to avoid.
    // Detached again in detachFromHost().
    m_host->setObserver(this);

    // When user closes a plugin tab (× button), notify backend to unload.
    connect(m_workspaceArea, &WorkspaceArea::pluginClosed,
            this, [this](const QString& moduleName) {
        m_host->unloadUiModule(moduleName);
    });

    // Keep the sidebar's active-app highlight in sync with the front-most
    // dock — QDockWidget tab clicks bypass onAppLauncherClicked, so without
    // this the sidebar stays stuck on whichever app was last launched.
    connect(m_workspaceArea, &WorkspaceArea::activeAppChanged,
            this, [this](const QString& moduleName) {
        m_host->setCurrentVisibleApp(moduleName);
    });

    // WelcomePage's two navigation blocks → the views that own those flows.
    connect(m_workspaceArea, &WorkspaceArea::discoverApplicationsClicked, this, [this]() {
        m_host->setCurrentSectionIndex(ShellSection::AppManager);
    });
    connect(m_workspaceArea, &WorkspaceArea::managePackagesClicked, this, [this]() {
        m_host->setCurrentSectionIndex(ShellSection::PackageManager);
    });
    connect(m_workspaceArea, SIGNAL(reopenAppRequested(QString)),
            m_host->backendObject(), SLOT(onAppLauncherClicked(QString)),
            Qt::QueuedConnection);

    connect(m_workspaceArea, &WorkspaceArea::appActivated, this,
            [this](const QString& name, const QString& repositoryUrl) {
        invokeOpenApp(name, repositoryUrl);
    });
    connect(m_workspaceArea, &WorkspaceArea::packageActivated, this,
            [this](const QString& name) {
        QMetaObject::invokeMethod(m_host->backendObject(),
                                  "showPackageDetails",
                                  Q_ARG(QString, name));
    });
    connect(m_workspaceArea, &WorkspaceArea::packageInstallRequested, this,
            [this](const QString& name) {
        QMetaObject::invokeMethod(m_host->backendObject(),
                                  "requestPackageInstall",
                                  Q_ARG(QString, name));
    });
    connect(m_workspaceArea, &WorkspaceArea::showAllResultsRequested, this,
            [this](const QString& typeValue, const QString& query) {
        // Apps: App Manager, asked to search for them.
        if (typeValue != QStringLiteral("core")
            && QMetaObject::invokeMethod(m_host->backendObject(), "searchApps", Q_ARG(QString, query)))
            return;
        m_host->setCurrentSectionIndex(typeValue == QStringLiteral("core")
                                           ? ShellSection::PackageManager
                                           : ShellSection::AppManager);
    });

    qDebug() << "MainContainer created";
}

// Connects to SidebarPanel's signals; runs again after each shell hot reload.
void MainContainer::wireSidebar(QObject* sidebarRoot)
{
    connect(sidebarRoot, SIGNAL(launchUIModule(QString)),
            m_host->backendObject(), SLOT(onAppLauncherClicked(QString)),
            Qt::QueuedConnection);
    connect(sidebarRoot, SIGNAL(updateLauncherIndex(int)),
            m_host->backendObject(), SLOT(setCurrentActiveSectionIndex(int)));
    connect(sidebarRoot, SIGNAL(tooltipRequested(QString, qreal)),
            this, SLOT(onSidebarTooltipRequested(QString, qreal)));
}

void MainContainer::invokeOpenApp(const QString& name,
                                  const QString& repositoryUrl)
{
    if (!QMetaObject::invokeMethod(m_host->backendObject(), "openApp",
                                   Q_ARG(QString, name),
                                   Q_ARG(QString, repositoryUrl),
                                   // allowFastLaunch: launch when installed,
                                   // App Manager on it if not.
                                   Q_ARG(bool, true))) {
        qCritical() << "openApp(QString,QString,bool) not found on"
                    << "the backend — welcome-page app tiles will do nothing.";
    }
}

MainContainer::~MainContainer()
{
    // Belt-and-braces: MainShellView::destroyShell() detaches before deleting,
    // but this covers the path where Qt's parent-child teardown destroys the
    // central widget first. Idempotent.
    detachFromHost();
    qDebug() << "MainContainer destroyed";
}

void MainContainer::detachFromHost()
{
    m_tabsFrozen = true;
    if (!m_host) {
        return;
    }
    m_host->setObserver(nullptr);
}

void MainContainer::setupUi()
{
    ThemeColours::fillWithBackground(this);

    // Create main horizontal layout
    m_mainLayout = new QHBoxLayout(this);
    m_mainLayout->setSpacing(0);
    // Even margin around the sidebar so it doesn't touch the title bar.
    m_mainLayout->setContentsMargins(8, 8, 4, 8);

    // === SIDEBAR (QML) ===
    m_sidebarWidget = new QQuickWidget(this);
    m_sidebarWidget->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_sidebarWidget->rootContext()->setContextProperty("backend", m_host->backendObject());
    ShellDevQml::load(m_sidebarWidget,
        QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Sidebar/Basecamp/Sidebar/SidebarPanel.qml")),
        [this](QObject* root) { wireSidebar(root); });
    m_sidebarWidget->setMinimumWidth(80);
    m_sidebarWidget->setMaximumWidth(80);
    // set clear color to sidebar so that rounded corners don't show white
    ThemeColours::clearToBackground(m_sidebarWidget);

    // === CONTENT AREA (vertical layout with stack + app launcher) ===
    QWidget* contentArea = new QWidget(this);
    QVBoxLayout* contentLayout = new QVBoxLayout(contentArea);
    contentLayout->setSpacing(0);
    // Top 1 + the main layout's 8 keeps the content where it was (9).
    contentLayout->setContentsMargins(4, 1, 4, 0);
    // Create content stack
    m_contentStack = new QStackedWidget(contentArea);
    m_contentStack->setObjectName(QStringLiteral("contentStack"));  // UI tests
    m_contentStack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    
    // Index 0: WorkspaceArea (QDockWidget-based)
    m_workspaceArea = new WorkspaceArea(m_host->backendObject(), m_contentStack);
    m_contentStack->addWidget(m_workspaceArea);
    
    // Index 1: QML content views (Dashboard, Modules, PackageManager, Settings)
    m_contentWidget = new QQuickWidget(m_contentStack);
    m_contentWidget->setResizeMode(QQuickWidget::SizeRootObjectToView);
    ThemeColours::clearToBackground(m_contentWidget);
    m_contentWidget->rootContext()->setContextProperty("backend", m_host->backendObject());
    m_contentWidget->rootContext()->setContextProperty("themeManager", m_themeManager);
    m_contentWidget->rootContext()->setContextProperty("shellPrefs", m_shellPrefs);
    ShellDevQml::load(m_contentWidget,
        QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Shell/Basecamp/Shell/ContentViews.qml")),
        [](QObject* root) {
            Logos::ThemeManager::followViewWidth(qobject_cast<QQuickItem*>(root));
        });
    m_contentStack->addWidget(m_contentWidget);

    // From index 2: a page per section app, a centered "Loading…" label
    // until its QQuickWidget arrives via the pluginWindowRequested intercept.
    for (const int section : {int(ShellSection::PackageManager), int(ShellSection::AppManager)}) {
        const auto* app = logos::defaultapps::appInSection(section);
        if (!app) continue;
        m_sectionPages.append({section, m_contentStack->count(), app->app, {}, {}});
        m_contentStack->addWidget(makeSectionPlaceholder(section, m_contentStack));
    }

    // === OFFLINE TOAST (QML) ===
    // Over the content, outside the layout so nothing moves; only its own
    // rectangle takes input.
    m_offlineToast = new QQuickWidget(this);
    m_offlineToast->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_offlineToast->setAttribute(Qt::WA_AlwaysStackOnTop);
    m_offlineToast->setAttribute(Qt::WA_TranslucentBackground);
    m_offlineToast->setClearColor(Qt::transparent);
    m_offlineToast->setVisible(false);
    ShellDevQml::load(m_offlineToast,
        QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Shell/Basecamp/Shell/OfflineToast.qml")),
        [this](QObject* root) {
            connect(root, SIGNAL(toastRectChanged()), this, SLOT(maskOfflineToast()));
            connect(root, SIGNAL(dismissed()), this, SLOT(closeOfflineToast()));
        });
    m_offlineToastReturn = new QTimer(this);
    m_offlineToastReturn->setSingleShot(true);
    m_offlineToastReturn->setInterval(5 * 60 * 1000);
    connect(m_offlineToastReturn, &QTimer::timeout, this, [this]() {
        m_offlineToastClosed = false;
        updateOfflineToast();
    });
    // A backend without `online` (shell-preview) never shows it.
    if (m_host->backendObject()->metaObject()->indexOfSignal("onlineChanged()") >= 0) {
        connect(m_host->backendObject(), SIGNAL(onlineChanged()),
                this, SLOT(onOnlineChanged()));
    }
    // It follows the content area, which the layout sizes after the window.
    m_contentStack->installEventFilter(this);
    updateOfflineToast();

    // Content stack fills the content area — the version footer that
    // used to live in a QML bottom toolbar is now inside SidebarPanel.qml.
    contentLayout->addWidget(m_contentStack, 1);

    // Add widgets to main layout
    m_mainLayout->addWidget(m_sidebarWidget);
    m_mainLayout->addWidget(contentArea, 1);

    if (m_tabsLayout) {
        // Basecampium: the sidebar and content stack stay built (their wiring
        // is shared) but hidden; the tab frame takes the window.
        m_mainLayout->setContentsMargins(0, 0, 0, 0);
        m_sidebarWidget->hide();
        contentArea->hide();
        m_newTabWidget = new QQuickWidget(this);
        m_newTabWidget->setResizeMode(QQuickWidget::SizeRootObjectToView);
        ThemeColours::clearToBackground(m_newTabWidget);
        m_newTabWidget->rootContext()->setContextProperty("backend", m_host->backendObject());
        // Activity, kept by the shell from what the host reports. Home reads
        // it for Recent apps; the Activity panel shows it.
        m_activityLog = new ActivityLog(m_host->backendObject(), this);
        m_newTabWidget->rootContext()->setContextProperty("activityLog", m_activityLog);
        // Apps in home's search results (src/HomeSearch).
        m_newTabWidget->rootContext()->setContextProperty("homeSearch",
                                                          new HomeSearch(m_host->backendObject(), this));
        // Home's widget grid as it was left (src/HomeLayoutStore).
        m_newTabWidget->rootContext()->setContextProperty("homeStore", new HomeLayoutStore(this));
        ShellDevQml::load(m_newTabWidget,
            QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Shell/Basecamp/Shell/NewTabPage.qml")),
            [this](QObject* root) {
                connect(root, SIGNAL(openSystemApp(QString)), this, SLOT(tabOpenSystem(QString)));
                connect(root, SIGNAL(launchApp(QString)), this, SLOT(tabLaunchApp(QString)));
                connect(root, SIGNAL(installApp(QString,QString)), this, SLOT(tabInstallApp(QString,QString)));
                // The design system's phone sizes (Theme.touch) follow home's width.
                Logos::ThemeManager::followViewWidth(qobject_cast<QQuickItem*>(root));
                // A hot reload keeps the phone layout (set again in setupTabsUi).
                root->setProperty("searchInBar", m_tabArea && m_tabArea->isCompact());
            });
        m_tabArea = new TabArea(m_newTabWidget, this);
        m_mainLayout->addWidget(m_tabArea, 1);

        // The Activity panel floats over the tabs' content, outside the layout.
        m_activityWidget = new QQuickWidget(this);
        m_activityWidget->setObjectName(QStringLiteral("basecampium.activityPanel"));
        m_activityWidget->setResizeMode(QQuickWidget::SizeRootObjectToView);
        m_activityWidget->setAttribute(Qt::WA_AlwaysStackOnTop);
        ThemeColours::clearToBackground(m_activityWidget);
        m_activityWidget->rootContext()->setContextProperty("backend", m_host->backendObject());
        m_activityWidget->rootContext()->setContextProperty("activityLog", m_activityLog);
        ShellDevQml::load(m_activityWidget,
            QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Shell/Basecamp/Shell/ActivityPanel.qml")),
            [this](QObject* root) {
                connect(root, SIGNAL(closeRequested()), this, SLOT(closeActivity()));
            });
        m_activityWidget->hide();
    }

    // === OVERLAY DIALOGS (QML) ===
    // Child of `this` but deliberately NOT added to m_mainLayout — we
    // want it to float across the whole window, overlapping sidebar +
    // content. resizeEvent keeps its geometry in sync with the parent.
    m_overlayWidget = new QQuickWidget(this);
    m_overlayWidget->setResizeMode(QQuickWidget::SizeRootObjectToView);
    // Transparent clear so the sidebar + content stay visible through
    // the overlay. The dialog itself paints its own opaque background.
    m_overlayWidget->setAttribute(Qt::WA_AlwaysStackOnTop);
    m_overlayWidget->setAttribute(Qt::WA_TranslucentBackground);
    m_overlayWidget->setClearColor(Qt::transparent);
    // Start transparent-to-input so the user can interact with the
    // normal UI; flipped off in onOverlayActiveChanged while a dialog
    // is visible so the dialog itself can receive clicks.
    m_overlayWidget->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_overlayWidget->rootContext()->setContextProperty("backend", m_host->backendObject());
    ShellDevQml::load(m_overlayWidget,
        QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Shell/Basecamp/Shell/OverlayDialogs.qml")),
        [this](QObject* root) {
            Logos::ThemeManager::followViewWidth(qobject_cast<QQuickItem*>(root));
            connect(root, SIGNAL(overlayActiveChanged(bool)),
                    this, SLOT(onOverlayActiveChanged(bool)));
            sizeOverlay();
            connect(root, SIGNAL(toastRectChanged()), this, SLOT(syncOverlay()));
        });
    m_overlayWidget->setVisible(false);

    // === FIRST-RUN ONBOARDING (QML) ===
    // Until the user has chosen how apps download, the backend holds back the
    // downloader and with it the storage node. A backend without the property
    // (shell-preview) never shows it.
    if (m_host->backendObject()->property("onboardingRequired").toBool()) {
        m_onboardingWidget = new QQuickWidget(this);
        m_onboardingWidget->setResizeMode(QQuickWidget::SizeRootObjectToView);
        ThemeColours::clearToBackground(m_onboardingWidget);
        m_onboardingWidget->rootContext()->setContextProperty("backend", m_host->backendObject());
        ShellDevQml::load(m_onboardingWidget,
            QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Shell/Basecamp/Shell/OnboardingShell.qml")),
            [this](QObject* root) {
                Logos::ThemeManager::followViewWidth(qobject_cast<QQuickItem*>(root));
                connect(root, SIGNAL(finished()), this, SLOT(onOnboardingFinished()));
            });
        m_onboardingWidget->raise();
    }

    // Watch for the mouse leaving the sidebar so we can hide the tooltip
    // overlay.
    if (m_sidebarWidget) m_sidebarWidget->installEventFilter(this);

    // Set initial state — Apps section (workspace) visible by default.
    m_contentStack->setCurrentIndex(kAppsStackIndex);

    // As narrow as a phone, as Status's desktop window: the views follow
    // their width, down to the phone layouts of the design system.
    setMinimumSize(360, 480);

    if (m_tabsLayout)
        setupTabsUi();
}

void MainContainer::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_onboardingWidget) {
        m_onboardingWidget->setGeometry(0, 0, width(), height());
        m_onboardingWidget->raise();
    }
    if (m_offlineToast && !m_offlineToast->isHidden()) placeOfflineToast();
    if (m_activityWidget && m_activityWidget->isVisible())
        placeActivity();
    if (m_notifyPanel && m_notifyPanel->isVisible())
        placeNotifications();
    placeToasts();
    if (m_overlayWidget) {
        m_overlayWidget->setGeometry(0, 0, width(), height());
        sizeOverlay();
        // Qt re-stacks siblings on resize in some cases; keep the
        // overlay on top explicitly.
        m_overlayWidget->raise();
    }
}

// Hidden, the overlay gets its resize event only when it shows, which is once
// a dialog has opened: the dialog would lay out in a 0×0 root, which
// LogosDialog takes for a phone. So it is sized here as QQuickWidget sizes it
// (SizeRootObjectToView): its window, the window's content item and the root.
void MainContainer::sizeOverlay()
{
    const QSize size = m_overlayWidget->size();
    if (QQuickWindow* window = m_overlayWidget->quickWindow()) {
        window->resize(size);
        window->contentItem()->setSize(size);
    }
    if (auto* root = qobject_cast<QQuickItem*>(m_overlayWidget->rootObject()))
        root->setSize(size);
}

bool MainContainer::isOffline() const
{
    const QVariant online = m_host->backendObject()->property("online");
    return online.isValid() && !online.toBool();
}

void MainContainer::onOnlineChanged()
{
    // Each time the connection goes, the toast comes back.
    if (!isOffline()) {
        m_offlineToastClosed = false;
        m_offlineToastReturn->stop();
    }
    updateOfflineToast();
}

void MainContainer::closeOfflineToast()
{
    m_offlineToastClosed = true;
    m_offlineToastReturn->start();
    updateOfflineToast();
}

void MainContainer::updateOfflineToast()
{
    if (!m_offlineToast) return;
    const bool show = isOffline() && !m_offlineToastClosed;
    m_offlineToast->setVisible(show);
    // Once shown: while hidden, the widget does not pass a new size on.
    if (show) placeOfflineToast();
}

// Over the content area, under dialogs and onboarding.
void MainContainer::placeOfflineToast()
{
    if (!m_offlineToast || !m_contentStack) return;
    m_offlineToast->setGeometry(QRect(m_contentStack->mapTo(this, QPoint(0, 0)),
                                      m_contentStack->size()));
    maskOfflineToast();
    m_offlineToast->raise();
    if (m_overlayWidget && m_overlayWidget->isVisible()) m_overlayWidget->raise();
    if (m_onboardingWidget) m_onboardingWidget->raise();
}

// Only the notice draws and takes clicks; the content around it stays usable.
void MainContainer::maskOfflineToast()
{
    if (!m_offlineToast || !m_offlineToast->rootObject()) return;
    const QRectF r = m_offlineToast->rootObject()->property("toastRect").toRectF();
    if (r.isEmpty()) return;
    m_offlineToast->setMask(QRegion(r.toAlignedRect()));
}

void MainContainer::onOnboardingFinished()
{
    if (!m_onboardingWidget) return;
    m_onboardingWidget->hide();
    m_onboardingWidget->deleteLater();
}

void MainContainer::onOverlayActiveChanged(bool)
{
    syncOverlay();
}

void MainContainer::onSidebarTooltipRequested(const QString& text, qreal y)
{
    if (!m_overlayWidget) return;
    QObject* overlayRoot = m_overlayWidget->rootObject();
    if (!overlayRoot) return;
    overlayRoot->setProperty("sidebarTooltipText", text);
    overlayRoot->setProperty("sidebarTooltipY", y);
    syncOverlay();
}

// The overlay draws over the app views only while it has something to show.
// A dialog takes the whole window and its clicks; a sidebar tooltip shows the
// whole overlay, and every click passes through to what is under it; a toast
// alone shows only itself (masked, as the offline toast is) and takes the
// clicks on it, for its close button and link, and every other click passes.
void MainContainer::syncOverlay()
{
    if (!m_overlayWidget) return;
    QObject* overlayRoot = m_overlayWidget->rootObject();
    if (!overlayRoot) return;
    const bool dialogUp = overlayRoot->property("anyDialogOpen").toBool();
    const bool tipUp = !overlayRoot->property("sidebarTooltipText").toString().isEmpty();
    const QRect toast = overlayRoot->property("toastRect").toRectF().toAlignedRect();

    const bool toastAlone = !dialogUp && !tipUp && !toast.isEmpty();
    m_overlayWidget->setAttribute(Qt::WA_TransparentForMouseEvents, !dialogUp && !toastAlone);
    if (toastAlone) m_overlayWidget->setMask(QRegion(toast));
    else m_overlayWidget->clearMask();
    const bool show = dialogUp || tipUp || !toast.isEmpty();
    m_overlayWidget->setVisible(show);
    if (show) m_overlayWidget->raise();
}

bool MainContainer::eventFilter(QObject* watched, QEvent* event)
{
    // The Activity panel closes on a press anywhere else in the window (the
    // button itself toggles it). The press still goes where it was aimed.
    if (event->type() == QEvent::MouseButtonPress && m_activityWidget && m_activityWidget->isVisible()) {
        auto* w = qobject_cast<QWidget*>(watched);
        if (w && w->window() == window()) {
            const QPoint at = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
            const QRect panel(m_activityWidget->mapToGlobal(QPoint(0, 0)), m_activityWidget->size());
            QWidget* button = m_tabArea->activityButton();
            const QRect onButton(button->mapToGlobal(QPoint(0, 0)), button->size());
            if (!panel.contains(at) && !onButton.contains(at))
                setActivityOpen(false);
        }
    }
    // The same for the notifications panel and its bell.
    if (event->type() == QEvent::MouseButtonPress && m_notifyPanel && m_notifyPanel->isVisible()) {
        auto* w = qobject_cast<QWidget*>(watched);
        if (w && w->window() == window()) {
            const QPoint at = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
            const QRect panel(m_notifyPanel->mapToGlobal(QPoint(0, 0)), m_notifyPanel->size());
            QWidget* button = m_tabArea->notificationsButton();
            const QRect onButton(button->mapToGlobal(QPoint(0, 0)), button->size());
            if (!panel.contains(at) && !onButton.contains(at))
                setNotificationsOpen(false);
        }
    }
    if (m_tabsLayout && tabsEdgeResize(watched, event))
        return true;
    if (m_tabsLayout && event->type() == QEvent::KeyPress) {
        // Only keys meant for the main window: torn-off windows handle their own.
        auto* w = qobject_cast<QWidget*>(watched);
        QWidget* target = w ? w->window() : QApplication::activeWindow();
        if (target == window() && tabsKey(static_cast<QKeyEvent*>(event)))
            return true;
    }
    if (watched == m_contentStack && event->type() == QEvent::Resize
        && m_offlineToast && !m_offlineToast->isHidden()) {
        placeOfflineToast();
    }
    if (watched == m_sidebarWidget && event->type() == QEvent::Leave) {
        if (m_overlayWidget) {
            QObject* overlayRoot = m_overlayWidget->rootObject();
            if (overlayRoot) {
                overlayRoot->setProperty("sidebarTooltipText", QString());
                syncOverlay();
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

// A backend without availableSections (shell-preview) offers every section.
bool MainContainer::offersSection(int section) const
{
    if (QObject* backend = m_host->backendObject()) {
        const QVariant available = backend->property("availableSections");
        if (available.isValid())
            return available.toList().contains(QVariant(section));
    }
    return true;
}

void MainContainer::onSectionIndexChanged(int index)
{
    if (!offersSection(index)) {
        m_host->setCurrentSectionIndex(ShellSection::Workspace);
        return;
    }

    const int sectionIndex = index;

    qDebug() << "MainContainer: Active section index changed to" << sectionIndex;

    // Basecampium: a section is a tab. Open it, then park the section back on
    // Workspace so asking for the same one again re-opens it.
    if (m_tabsLayout) {
        const QString key = systemTabFor(sectionIndex);
        if (!key.isEmpty()) {
            openSystemTab(key);
            m_host->setCurrentSectionIndex(ShellSection::Workspace);
        }
        return;
    }

    //   0 (Workspace)        → WorkspaceArea (QDockWidget-based)
    //   1 (Applications)     → app_manager_ui, loaded on first visit
    //   2 (Package Manager)  → package_manager_ui, loaded on first visit
    //   3 (Settings)         → ContentViews.qml
    switch (sectionIndex) {
    case ShellSection::Workspace:
        m_contentStack->setCurrentIndex(kAppsStackIndex);
        break;
    case ShellSection::Settings:
        m_contentStack->setCurrentIndex(kContentStackIndex);
        break;
    default:
        if (SectionPage* page = pageForSection(sectionIndex)) {
            if (!page->widget) m_host->loadUiModule(page->app);
            m_contentStack->setCurrentIndex(page->stackIndex);
        }
        break;
    }
}

MainContainer::SectionPage* MainContainer::pageForSection(int section)
{
    for (SectionPage& page : m_sectionPages) {
        if (page.section == section) return &page;
    }
    return nullptr;
}

MainContainer::SectionPage* MainContainer::pageForApp(const QString& app)
{
    for (SectionPage& page : m_sectionPages) {
        if (page.app == app) return &page;
    }
    return nullptr;
}

MainContainer::SectionPage* MainContainer::pageForWidget(const QWidget* widget)
{
    for (SectionPage& page : m_sectionPages) {
        if (widget && page.widget == widget) return &page;
    }
    return nullptr;
}

void MainContainer::onNavigateToApps()
{
    // Suppressed exactly once after a section app is folded into the content
    // stack — that path installs the pane itself and must not also bounce the
    // user to the Apps view.
    if (m_suppressNextNavToApps) {
        m_suppressNextNavToApps = false;
        return;
    }

    // This is called when an app is loaded and we need to switch to Apps view.
    // Basecampium has no such view: the app's tab is already in front.
    if (m_tabsLayout)
        return;
    m_host->setCurrentSectionIndex(ShellSection::Workspace);
}

void MainContainer::onPluginWindowRequested(QWidget* widget, const QString& title)
{
    // A section app is not a dock: it becomes its section's page of the
    // content stack, replacing the placeholder that sits there at startup.
    // Only where that section exists — a host without it (standalone mode)
    // docks it like any other app.
    SectionPage* page = pageForApp(title);
    if (m_tabsLayout && widget) {
        if (page) {
            // A section app: kept for its system tab, opened if one waits for it.
            page->widget = widget;
            const QString key = systemTabFor(page->section);
            if (m_pendingSystemTab == key)
                openSystemTab(key);
            return;
        }
        openAppTab(title, widget);
        return;
    }
    if (page && !page->widget && offersSection(page->section)) {
        page->widget = widget;
        QWidget* placeholder = m_contentStack->widget(page->stackIndex);
        const bool showing = placeholder && m_contentStack->currentWidget() == placeholder;
        widget->setParent(m_contentStack);
        m_contentStack->insertWidget(page->stackIndex, widget);
        if (showing) m_contentStack->setCurrentWidget(widget);
        if (placeholder) {
            m_contentStack->removeWidget(placeholder);
            placeholder->deleteLater();
        }
        if (m_workspaceArea) m_workspaceArea->followAppViewWidth(widget);
        // A new pane's QML just materialised — ask the bridge to pick up any
        // Shortcut { } blocks inside it. Deferred, so the QML tree has time to
        // instantiate.
        if (m_shortcutBridge) m_shortcutBridge->rebindDeferred();
        m_suppressNextNavToApps = true;
        // Standalone mode opening it as the app under development: show it.
        if (QObject* backend = m_host->backendObject();
            backend && backend->property("currentVisibleApp").toString() == title)
            m_host->setCurrentSectionIndex(page->section);
        return;
    }

    if (m_workspaceArea && widget) {
        const QString resolved = m_host->displayNameFor(title);
        const QString label = resolved.isEmpty() ? title : resolved;
        m_workspaceArea->addPluginDock(widget, title, label);
        qDebug() << "MainContainer: Added plugin dock to WorkspaceArea:"
                 << label << "(module:" << title << ")";
    }
}

void MainContainer::onPluginWindowRemoveRequested(QWidget* widget)
{
    if (m_tabArea) {
        if (SectionPage* page = pageForWidget(widget)) {
            const QString key = systemTabFor(page->section);
            if (m_tabArea->contentFor(key) == widget)
                m_tabArea->takeTab(key);
            page->widget = nullptr;
        } else {
            const QString key = m_tabArea->keyFor(widget);
            if (!key.isEmpty())
                m_tabArea->takeTab(key);
        }
        saveTabs();
        return;
    }
    if (SectionPage* page = pageForWidget(widget)) {
        // Removing the page on screen lets the stack show whichever is next;
        // keep the section's page on screen across a reload (Reopen).
        QWidget* current = m_contentStack->currentWidget();
        const bool showing = current == widget
            || (page->stoppedPanel && current == page->stoppedPanel);
        if (page->stoppedPanel) {
            m_contentStack->removeWidget(page->stoppedPanel);
            page->stoppedPanel->deleteLater();
            page->stoppedPanel = nullptr;
        }
        // A section app is its section's PAGE, not a dock, so it must not
        // reach removePluginDock() -- but it cannot simply be left in the stack
        // either: the host deleteLater()s it the moment this returns. Taking a
        // page out without putting one back shifts every page after it, and
        // `setCurrentIndex(page->stackIndex)` then shows the wrong one or
        // indexes past the end: the section is dead for the rest of the session.
        m_contentStack->removeWidget(widget);
        QWidget* placeholder = makeSectionPlaceholder(page->section, m_contentStack);
        m_contentStack->insertWidget(page->stackIndex, placeholder);
        if (showing) m_contentStack->setCurrentWidget(placeholder);
        page->widget = nullptr;
        return;
    }
    if (m_workspaceArea && widget)
        m_workspaceArea->removePluginDock(widget);
}

QQuickWidget* MainContainer::makeAppStoppedPanel(const QString& name)
{
    auto* panel = new QQuickWidget;
    panel->setResizeMode(QQuickWidget::SizeRootObjectToView);
    ThemeColours::clearToBackground(panel);
    panel->setSource(QUrl(QStringLiteral(
        "qrc:/qt/qml/Basecamp/Shell/Basecamp/Shell/AppStoppedPanel.qml")));
    QObject* root = panel->rootObject();
    if (!root) {
        qWarning() << "MainContainer: AppStoppedPanel.qml failed to load:" << panel->errors();
        return panel;
    }
    const QString label = m_host->displayNameFor(name);
    root->setProperty("appId", name);
    root->setProperty("appName", label.isEmpty() ? name : label);
    // A section's page cannot be closed, only reloaded.
    root->setProperty("closable", !pageForApp(name));
    connect(root, SIGNAL(reopenRequested(QString)), this, SLOT(onStoppedAppReopenRequested(QString)));
    connect(root, SIGNAL(closeRequested(QString)), this, SLOT(onStoppedAppCloseRequested(QString)));
    return panel;
}

void MainContainer::onAppStopped(QWidget* widget, const QString& name)
{
    if (!widget) {
        qWarning() << "MainContainer: no widget for stopped app" << name;
        return;
    }
    QQuickWidget* panel = makeAppStoppedPanel(name);

    if (m_tabArea) {
        // The tab keeps its place and shows the stopped panel; a restarted
        // app's widget replaces it (openAppTab / openSystemTab).
        SectionPage* page = pageForWidget(widget);
        const QString key = page ? systemTabFor(page->section) : m_tabArea->keyFor(widget);
        if (key.isEmpty() || m_tabArea->contentFor(key) != widget) {
            panel->deleteLater();
            return;
        }
        const QString label = m_host->displayNameFor(name);
        const QString before = m_tabArea->currentKey();
        m_tabArea->takeTab(key);
        widget->hide();
        panel->setProperty("_stoppedPanel", true);
        m_tabArea->openContent(key, label.isEmpty() ? name : label, QString(), panel);
        if (before != key && m_tabArea->hasKey(before))
            m_tabArea->activate(before);
        return;
    }

    if (SectionPage* page = pageForWidget(widget)) {
        const int index = m_contentStack->indexOf(widget);
        if (index < 0 || page->stoppedPanel) {
            panel->deleteLater();
            return;
        }
        const bool showing = m_contentStack->currentWidget() == widget;
        panel->setParent(m_contentStack);
        m_contentStack->insertWidget(index, panel);
        m_contentStack->removeWidget(widget);
        if (showing) m_contentStack->setCurrentWidget(panel);
        page->stoppedPanel = panel;
        return;
    }

    if (!m_workspaceArea || !m_workspaceArea->showStoppedPanel(widget, panel)) {
        qWarning() << "MainContainer: no tab holds" << name << "- stopped panel not shown";
        panel->deleteLater();
        return;
    }
    qInfo() << "MainContainer: showing the stopped panel for" << name;
}

void MainContainer::onStoppedAppReopenRequested(const QString& name)
{
    m_host->restartUiModule(name);
}

void MainContainer::onStoppedAppCloseRequested(const QString& name)
{
    m_host->unloadUiModule(name);
}

void MainContainer::onPresentAppRequested(QWidget* widget)
{
    if (!widget) return;

    if (m_tabArea) {
        if (SectionPage* page = pageForWidget(widget)) {
            openSystemTab(systemTabFor(page->section));
        } else {
            const QString key = m_tabArea->keyFor(widget);
            if (!key.isEmpty()) {
                m_tabArea->activate(key);
                dropPendingNewTab();
            }
        }
        return;
    }

    // Hoisted into the content stack, not docked, so "to the front" means
    // selecting its section rather than raising a tab.
    if (SectionPage* page = pageForWidget(widget)) {
        m_host->setCurrentSectionIndex(page->section);
        return;
    }

    if (!m_workspaceArea) return;

    // Switch section before raising the tab, or the tab becomes current behind
    // whatever the user is actually looking at.
    onNavigateToApps();
    m_workspaceArea->activatePluginDock(widget);
}


// ── Basecampium: tabs ───────────────────────────────────────────────────────

bool MainContainer::event(QEvent* event)
{
#ifndef Q_OS_MAC
    // Basecampium draws its own bar (tabs + window buttons), so the window
    // loses its system title bar as soon as we are placed in it. macOS is
    // already frameless; Basecamp draws the traffic lights there.
    if (m_tabsLayout && event->type() == QEvent::ParentChange) {
        QWidget* top = window();
        if (top && top != this && !(top->windowFlags() & Qt::FramelessWindowHint))
            top->setWindowFlag(Qt::FramelessWindowHint, true);
    }
#endif
    return QWidget::event(event);
}

QString MainContainer::systemTabFor(int section) const
{
    switch (section) {
    case ShellSection::AppManager:     return QStringLiteral("sys:applications");
    case ShellSection::PackageManager: return QStringLiteral("sys:packages");
    case ShellSection::Settings:       return QStringLiteral("sys:settings");
    default:                           return QString();
    }
}

int MainContainer::sectionForSystemTab(const QString& key) const
{
    if (key == QStringLiteral("sys:applications")) return ShellSection::AppManager;
    if (key == QStringLiteral("sys:packages"))     return ShellSection::PackageManager;
    if (key == QStringLiteral("sys:settings"))     return ShellSection::Settings;
    return -1;
}

void MainContainer::setupTabsUi()
{
    setupNotifications();
    connect(m_tabArea, &TabArea::closeRequested, this, &MainContainer::closeTab);
    connect(m_tabArea, &TabArea::currentKeyChanged, this, [this](const QString& key) {
        if (m_toastWidget && m_toastWidget->rootObject())
            m_toastWidget->rootObject()->setProperty("currentApp", key);
        onNotificationsChanged();   // the tab now shown has been seen
        if (!key.isEmpty() && !key.startsWith(QStringLiteral("sys:")) && !TabArea::isNewTabKey(key))
            m_host->setCurrentVisibleApp(key);
        if (m_shortcutBridge)
            m_shortcutBridge->rebindDeferred();
        saveTabs();
        noteActivitySeen();
    });
    connect(m_tabArea, &TabArea::activityClicked, this, [this]() {
        setActivityOpen(!m_activityWidget->isVisible());
    });
    // Phone width: the one bar's field is home's search, and home shows
    // Activity (docs/experiments/MOBILE.md).
    auto searchInBar = [this](bool compact) {
        if (compact)
            setActivityOpen(false);
        if (m_notifyPanel && m_notifyPanel->isVisible())
            placeNotifications();
        if (m_toastWidget && m_toastWidget->rootObject())
            m_toastWidget->rootObject()->setProperty("compact", compact);
        placeToasts();
        if (m_newTabWidget && m_newTabWidget->rootObject())
            m_newTabWidget->rootObject()->setProperty("searchInBar", compact);
        noteActivitySeen();
    };
    searchInBar(m_tabArea->isCompact());
    connect(m_tabArea, &TabArea::compactChanged, this, searchInBar);
    connect(m_tabArea, &TabArea::homeQueryChanged, this, [this](const QString& text) {
        if (m_newTabWidget && m_newTabWidget->rootObject())
            m_newTabWidget->rootObject()->setProperty("barQuery", text);
    });
    connect(m_tabArea, &TabArea::homeQueryAccepted, this, [this]() {
        if (m_newTabWidget && m_newTabWidget->rootObject())
            QMetaObject::invokeMethod(m_newTabWidget->rootObject(), "openFirst");
    });
    connect(m_activityLog, &ActivityLog::unseenChanged, this, &MainContainer::noteActivitySeen);
    noteActivitySeen();
    connect(m_tabArea, &TabArea::newTabShown, this, [this]() {
        // The home role: a New tab opens the app the person picked as home,
        // while it is installed and still provides home.show
        // (docs/experiments/APP-ROLES.md). Otherwise Basecamp's own home.
        const QString home = m_shellPrefs ? m_shellPrefs->homeApp() : QString();
        if (!home.isEmpty()) {
            QVariantList candidates;
            QMetaObject::invokeMethod(m_host->backendObject(), "roleCandidates",
                                      Q_RETURN_ARG(QVariantList, candidates),
                                      Q_ARG(QString, QStringLiteral("home")));
            for (const QVariant& c : candidates) {
                if (c.toMap().value(QStringLiteral("name")).toString() == home) {
                    QTimer::singleShot(0, this, [this, home]() { tabLaunchApp(home); });
                    return;
                }
            }
        }
        if (m_newTabWidget && m_newTabWidget->rootObject()) {
            QMetaObject::invokeMethod(m_newTabWidget->rootObject(), "clearSearch");
            // Phone width: the search is the one bar's field (TabArea focuses it).
            if (m_tabArea->isCompact())
                return;
            m_newTabWidget->setFocus();
            QMetaObject::invokeMethod(m_newTabWidget->rootObject(), "focusSearch");
            // Again once the page is up: typing goes straight into the search.
            QTimer::singleShot(0, this, [this]() {
                if (!m_newTabWidget || !m_newTabWidget->isVisible() || m_tabArea->isCompact()) return;
                m_newTabWidget->setFocus(Qt::OtherFocusReason);
                if (m_newTabWidget->rootObject())
                    QMetaObject::invokeMethod(m_newTabWidget->rootObject(), "focusSearch");
            });
        }
    });

    // Keys are caught for the whole window in eventFilter (tabsKey): a focused
    // text field inside an app or Settings would otherwise take Ctrl+W / Ctrl+T
    // before a QShortcut sees them. The frameless window also resizes from its
    // edges there.
    qApp->installEventFilter(this);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { m_tabsFrozen = true; });

    QTimer::singleShot(0, this, &MainContainer::restoreTabs);
}

void MainContainer::openSystemTab(const QString& key)
{
    static const QHash<QString, std::pair<QString, QString>> meta = {
        { QStringLiteral("sys:applications"),
          { tr("Applications"), QStringLiteral(":/qt/qml/Basecamp/Icons/Basecamp/Icons/dashboard.svg") } },
        { QStringLiteral("sys:packages"),
          { tr("Package Manager"), QStringLiteral(":/qt/qml/Basecamp/Icons/Basecamp/Icons/module.svg") } },
        { QStringLiteral("sys:settings"),
          { tr("Settings"), QStringLiteral(":/qt/qml/Basecamp/Icons/Basecamp/Icons/settings.svg") } },
    };
    if (!meta.contains(key) || !m_tabArea)
        return;
    const int section = sectionForSystemTab(key);
    QWidget* content = nullptr;
    if (section == ShellSection::Settings) {
        content = m_contentWidget;
    } else if (SectionPage* page = pageForSection(section)) {
        content = page->widget;
        if (!content) {
            // The section's app arrives from the host; its tab opens then.
            m_pendingSystemTab = key;
            m_host->loadUiModule(page->app);
            return;
        }
    }
    if (!content)
        return;
    if (m_pendingSystemTab == key)
        m_pendingSystemTab.clear();
    QWidget* shown = m_tabArea->contentFor(key);
    if (shown == content) {
        m_tabArea->activate(key);
        dropPendingNewTab();
        return;
    }
    if (shown) {
        // A stopped panel stood in for the app: the restarted app replaces it.
        m_tabArea->takeTab(key);
        if (shown->property("_stoppedPanel").toBool())
            shown->deleteLater();
    }
    const auto& [title, icon] = meta.value(key);
    const QString replace = m_pendingNewTab;
    m_pendingNewTab.clear();
    m_tabArea->openContent(key, title, icon, content, replace);
    if (m_restoreWaiting == key)
        QTimer::singleShot(0, this, &MainContainer::restoreNext);
}

void MainContainer::openAppTab(const QString& module, QWidget* widget)
{
    QString label = m_host->displayNameFor(module);
    if (label.isEmpty())
        label = module;
    QString icon;
    const QVariantList apps = m_host->backendObject()->property("launcherApps").toList();
    for (const QVariant& v : apps) {
        const QVariantMap row = v.toMap();
        if (row.value(QStringLiteral("name")).toString() != module)
            continue;
        icon = row.value(QStringLiteral("iconPath")).toString();
        if (icon.startsWith(QStringLiteral("file:")))
            icon = QUrl(icon).toLocalFile();
        else if (icon.startsWith(QStringLiteral("qrc:")))
            icon = icon.mid(3);
        break;
    }
    if (QWidget* shown = m_tabArea->contentFor(module); shown && shown != widget) {
        // A stopped panel stood in for the app: the restarted app replaces it.
        m_tabArea->takeTab(module);
        if (shown->property("_stoppedPanel").toBool())
            shown->deleteLater();
    }
    const QString replace = m_tabArea->hasKey(m_pendingNewTab) ? m_pendingNewTab : QString();
    m_pendingNewTab.clear();
    m_tabArea->openContent(module, label, icon, widget, replace);
    if (m_shortcutBridge)
        m_shortcutBridge->rebindDeferred();
    if (m_restoreWaiting == module)
        QTimer::singleShot(0, this, &MainContainer::restoreNext);
}

void MainContainer::tabOpenSystem(const QString& key)
{
    const QString current = m_tabArea->currentKey();
    m_pendingNewTab = TabArea::isNewTabKey(current) ? current : QString();
    openSystemTab(key);
}

void MainContainer::tabLaunchApp(const QString& name)
{
    const QString current = m_tabArea->currentKey();
    m_pendingNewTab = TabArea::isNewTabKey(current) ? current : QString();
    if (m_tabArea->hasKey(name)) {
        m_tabArea->activate(name);
        dropPendingNewTab();
        return;
    }
    QMetaObject::invokeMethod(m_host->backendObject(), "onAppLauncherClicked",
                              Qt::QueuedConnection, Q_ARG(QString, name));
}

void MainContainer::dropPendingNewTab()
{
    // The app was already open in another tab: the New tab it was picked
    // from goes, as in a browser switching to an open tab.
    if (!m_pendingNewTab.isEmpty() && m_tabArea->hasKey(m_pendingNewTab)
        && m_tabArea->currentKey() != m_pendingNewTab)
        m_tabArea->takeTab(m_pendingNewTab);
    m_pendingNewTab.clear();
}

void MainContainer::closeTab(const QString& key)
{
    if (key.isEmpty())
        return;
    if (TabArea::isNewTabKey(key)) {
        m_tabArea->takeTab(key);
        return;
    }
    m_closedKeys.removeAll(key);
    m_closedKeys.append(key);
    if (key.startsWith(QStringLiteral("sys:"))) {
        // The shell's own views are kept for the next open.
        if (QWidget* content = m_tabArea->takeTab(key)) {
            content->setParent(this);
            content->hide();
        }
        saveTabs();
        return;
    }
    // An app's tab goes when the host unloads it (onPluginWindowRemoveRequested).
    m_host->unloadUiModule(key);
}

void MainContainer::reopenClosedTab()
{
    if (m_closedKeys.isEmpty())
        return;
    const QString key = m_closedKeys.takeLast();
    m_pendingNewTab.clear();
    if (key.startsWith(QStringLiteral("sys:")))
        openSystemTab(key);
    else
        QMetaObject::invokeMethod(m_host->backendObject(), "onAppLauncherClicked",
                                  Qt::QueuedConnection, Q_ARG(QString, key));
}

void MainContainer::saveTabs()
{
    if (!m_tabArea || m_restoringTabs || m_tabsFrozen || QCoreApplication::closingDown())
        return;
    QStringList keep;
    for (const QString& k : m_tabArea->keys())
        if (!TabArea::isNewTabKey(k))
            keep << k;
    QSettings().setValue(QStringLiteral("BasecampiumShell/tabs"), keep);
}

void MainContainer::restoreTabs()
{
    m_restoreQueue = QSettings().value(QStringLiteral("BasecampiumShell/tabs")).toStringList();
    // Nothing to restore: start on a New tab.
    if (m_restoreQueue.isEmpty()) {
        m_tabArea->addNewTab();
        return;
    }
    m_restoringTabs = true;
    restoreNext();
}

void MainContainer::restoreNext()
{
    const int gen = ++m_restoreGen;
    m_restoreWaiting.clear();
    while (!m_restoreQueue.isEmpty()) {
        const QString key = m_restoreQueue.takeFirst();
        if (m_tabArea->hasKey(key))
            continue;
        if (key.startsWith(QStringLiteral("sys:"))) {
            openSystemTab(key);
            if (m_tabArea->hasKey(key))
                continue;           // the shell's own view, or an app already loaded
        } else {
            QMetaObject::invokeMethod(m_host->backendObject(), "onAppLauncherClicked",
                                      Qt::QueuedConnection, Q_ARG(QString, key));
        }
        // Wait for this tab's widget (openAppTab / openSystemTab call back), or
        // give up on it after a while: an app may be gone or fail to load.
        m_restoreWaiting = key;
        QTimer::singleShot(8000, this, [this, gen]() {
            if (gen == m_restoreGen && !m_restoreWaiting.isEmpty())
                restoreNext();
        });
        return;
    }
    m_restoringTabs = false;
    if (m_tabArea->keys().isEmpty())
        m_tabArea->addNewTab();
    saveTabs();
}

bool MainContainer::tabsEdgeResize(QObject* watched, QEvent* event)
{
    const auto type = event->type();
    if (type != QEvent::MouseMove && type != QEvent::MouseButtonPress)
        return false;
    auto* w = qobject_cast<QWidget*>(watched);
    QWidget* top = window();
    if (!w || !top || w->window() != top || top == this)
        return false;
    if (top->isMaximized() || top->isFullScreen())
        return false;
    auto* me = static_cast<QMouseEvent*>(event);
    const QPoint p = top->mapFromGlobal(me->globalPosition().toPoint());
    constexpr int m = 6;
    Qt::Edges edges;
    if (p.x() <= m) edges |= Qt::LeftEdge;
    if (p.x() >= top->width() - m) edges |= Qt::RightEdge;
    if (p.y() <= m) edges |= Qt::TopEdge;
    if (p.y() >= top->height() - m) edges |= Qt::BottomEdge;

    if (type == QEvent::MouseMove && me->buttons() == Qt::NoButton) {
        const int code = int(edges);
        if (code != m_edgeCursor) {
            m_edgeCursor = code;
            if (!edges) {
                top->unsetCursor();
            } else if ((edges & (Qt::LeftEdge | Qt::TopEdge)) == (Qt::LeftEdge | Qt::TopEdge)
                       || (edges & (Qt::RightEdge | Qt::BottomEdge)) == (Qt::RightEdge | Qt::BottomEdge)) {
                top->setCursor(Qt::SizeFDiagCursor);
            } else if ((edges & (Qt::RightEdge | Qt::TopEdge)) == (Qt::RightEdge | Qt::TopEdge)
                       || (edges & (Qt::LeftEdge | Qt::BottomEdge)) == (Qt::LeftEdge | Qt::BottomEdge)) {
                top->setCursor(Qt::SizeBDiagCursor);
            } else if (edges & (Qt::LeftEdge | Qt::RightEdge)) {
                top->setCursor(Qt::SizeHorCursor);
            } else {
                top->setCursor(Qt::SizeVerCursor);
            }
        }
        return false;
    }
    if (type == QEvent::MouseButtonPress && me->button() == Qt::LeftButton && edges) {
        if (QWindow* handle = top->windowHandle()) {
            handle->startSystemResize(edges);
            return true;
        }
    }
    return false;
}

bool MainContainer::tabsKey(QKeyEvent* e)
{
    if (!m_tabArea || !isVisible())
        return false;
    const auto mods = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier);
    const int key = e->key();
    if (key == Qt::Key_Escape && mods == Qt::NoModifier && m_activityWidget->isVisible()) {
        setActivityOpen(false);
        return true;
    }
    if ((key == Qt::Key_Escape || key == Qt::Key_Back) && mods == Qt::NoModifier
        && m_notifyPanel && m_notifyPanel->isVisible()) {
        setNotificationsOpen(false);
        return true;
    }
    // Esc / phone Back at phone width: out of the app switcher, or from home
    // back to the last app. Otherwise the key goes on.
    if ((key == Qt::Key_Escape || key == Qt::Key_Back) && mods == Qt::NoModifier
        && !e->isAutoRepeat() && m_tabArea->handleBack())
        return true;
    if (key == Qt::Key_F11 && mods == Qt::NoModifier) {
        QWidget* top = window();
        if (top->isFullScreen()) top->showNormal(); else top->showFullScreen();
        return true;
    }
    const bool ctrl = mods == Qt::ControlModifier;
    const bool ctrlShift = mods == (Qt::ControlModifier | Qt::ShiftModifier);
    if (!ctrl && !ctrlShift)
        return false;
    if (e->isAutoRepeat() && (key == Qt::Key_W || key == Qt::Key_T))
        return true;
    if (ctrl && key == Qt::Key_T) { m_tabArea->addNewTab(); return true; }
    if (ctrl && key == Qt::Key_W) { closeTab(m_tabArea->currentKey()); return true; }
    if (ctrl && (key == Qt::Key_Tab || key == Qt::Key_PageDown)) { m_tabArea->nextTab(1); return true; }
    if ((ctrlShift && (key == Qt::Key_Backtab || key == Qt::Key_Tab)) || (ctrl && key == Qt::Key_PageUp)) {
        m_tabArea->nextTab(-1); return true;
    }
    if (ctrl && key >= Qt::Key_1 && key <= Qt::Key_8) { m_tabArea->goToTab(key - Qt::Key_1); return true; }
    if (ctrl && key == Qt::Key_9) { m_tabArea->goToTab(-1); return true; }
    if (ctrl && key == Qt::Key_K) {
        if (TabArea::isNewTabKey(m_tabArea->currentKey()) && m_newTabWidget->rootObject())
            QMetaObject::invokeMethod(m_newTabWidget->rootObject(), "focusSearch");
        else
            m_tabArea->addNewTab();
        return true;
    }
    if (ctrl && key == Qt::Key_Comma) { openSystemTab(QStringLiteral("sys:settings")); return true; }
    if (ctrlShift && key == Qt::Key_T) { reopenClosedTab(); return true; }
    return false;
}

// ── Activity panel ──────────────────────────────────────────────────────────

void MainContainer::setActivityOpen(bool on)
{
    if (!m_activityWidget)
        return;
    // At phone width Activity is on home; the tab bar and its button are gone.
    if (on && m_tabArea->isCompact())
        on = false;
    if (on) {
        setNotificationsOpen(false);   // one panel at a time
        placeActivity();
        m_activityWidget->show();
        m_activityWidget->raise();
        // Dialogs stay over the panel.
        if (m_overlayWidget && m_overlayWidget->isVisible())
            m_overlayWidget->raise();
    } else {
        m_activityWidget->hide();
    }
    m_tabArea->setActivityOpen(on);
    noteActivitySeen();
}

void MainContainer::tabInstallApp(const QString& name, const QString& repositoryUrl)
{
    // Not installed: the host shows its install dialog (installRequested).
    QMetaObject::invokeMethod(m_host->backendObject(), "openApp",
                              Q_ARG(QString, name), Q_ARG(QString, repositoryUrl), Q_ARG(bool, false));
}

void MainContainer::closeActivity()
{
    setActivityOpen(false);
}

void MainContainer::placeActivity()
{
    // Under the tab bar, on the window's right edge.
    const QWidget* bar = m_tabArea->activityButton()->parentWidget();
    const int top = bar->mapTo(this, QPoint(0, bar->height())).y();
    const int w = qMin(400, width());
    m_activityWidget->setGeometry(width() - w, top, w, height() - top);
}

void MainContainer::noteActivitySeen()
{
    if (!m_activityLog || !m_tabArea)
        return;
    // On screen: the panel, or home at phone width, which shows Activity.
    const bool onHome = m_tabArea->isCompact() && TabArea::isNewTabKey(m_tabArea->currentKey());
    if ((m_activityWidget && m_activityWidget->isVisible()) || onHome)
        m_activityLog->markSeen();
    m_tabArea->setActivityUnread(m_activityLog->unseen() > 0);
    // The feed's visit (docs/experiments/OBJECTS.md "Feed"): what home or the
    // panel shows while on screen is seen; a dot stays until it is left.
    if (m_activityWidget && m_activityWidget->rootObject())
        m_activityWidget->rootObject()->setProperty("looking", m_activityWidget->isVisible());
    if (m_newTabWidget && m_newTabWidget->rootObject())
        m_newTabWidget->rootObject()->setProperty("looking", TabArea::isNewTabKey(m_tabArea->currentKey()));
}

// ── Notifications ───────────────────────────────────────────────────────────
// What apps posted (the bell), as distinct from Activity (Basecamp's own
// events). The host keeps them (NotificationCenter); the shell only shows them.

void MainContainer::setupNotifications()
{
    m_notifications = m_host->backendObject()
        ? m_host->backendObject()->property("notifications").value<QObject*>()
        : nullptr;
    if (!m_notifications || !m_tabArea)
        return;   // a host without notifications: no bell content, no toasts

    m_notifyPanel = new QQuickWidget(this);
    m_notifyPanel->setObjectName(QStringLiteral("basecampium.notificationsPanel"));
    m_notifyPanel->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_notifyPanel->setAttribute(Qt::WA_AlwaysStackOnTop);
    ThemeColours::clearToBackground(m_notifyPanel);
    m_notifyPanel->rootContext()->setContextProperty("backend", m_host->backendObject());
    m_notifyPanel->rootContext()->setContextProperty("notifications", m_notifications);
    ShellDevQml::load(m_notifyPanel,
        QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Shell/Basecamp/Shell/NotificationsPanel.qml")),
        [this](QObject* root) {
            Logos::ThemeManager::followViewWidth(qobject_cast<QQuickItem*>(root));
            connect(root, SIGNAL(closeRequested()), this, SLOT(closeNotifications()));
        });
    m_notifyPanel->hide();

    // Toasts: a translucent view sized to its content. Never hidden and never
    // zero tall (a view that doesn't render does no layout, so the next toast
    // would never get its size); input passes through while it is empty.
    m_toastWidget = new QQuickWidget(this);
    m_toastWidget->setObjectName(QStringLiteral("basecampium.toasts"));
    m_toastWidget->setResizeMode(QQuickWidget::SizeViewToRootObject);
    m_toastWidget->setAttribute(Qt::WA_AlwaysStackOnTop);
    m_toastWidget->setAttribute(Qt::WA_TranslucentBackground);
    m_toastWidget->setClearColor(Qt::transparent);
    m_toastWidget->rootContext()->setContextProperty("backend", m_host->backendObject());
    m_toastWidget->rootContext()->setContextProperty("notifications", m_notifications);
    ShellDevQml::load(m_toastWidget,
        QUrl(QStringLiteral("qrc:/qt/qml/Basecamp/Shell/Basecamp/Shell/NotificationToasts.qml")),
        [this](QObject* root) {
            root->setProperty("compact", m_tabArea->isCompact());
            root->setProperty("currentApp", m_tabArea->currentKey());
            connect(root, SIGNAL(heightChanged()), this, SLOT(placeToasts()));
            connect(root, SIGNAL(widthChanged()), this, SLOT(placeToasts()));
        });
    placeToasts();

    connect(m_tabArea, &TabArea::notificationsClicked, this, [this]() {
        setNotificationsOpen(!m_notifyPanel->isVisible());
    });
    connect(m_notifications, SIGNAL(itemsChanged()), this, SLOT(onNotificationsChanged()));
    // Back in Basecamp: what the current tab's app posted meanwhile is seen now.
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState) {
        onNotificationsChanged();
    });
    onNotificationsChanged();
}

void MainContainer::onNotificationsChanged()
{
    if (!m_notifications || !m_tabArea)
        return;
    // The app in the current tab, while Basecamp is in front, is being looked
    // at: its notifications count as read (no dot, no badge). In the
    // background they stay unread until the person comes back.
    const QString current = m_tabArea->currentKey();
    const QStringList unread = m_notifications->property("unreadApps").toStringList();
    if (QGuiApplication::applicationState() == Qt::ApplicationActive && unread.contains(current)) {
        QMetaObject::invokeMethod(m_notifications, "markAppRead", Q_ARG(QString, current));
        return;   // that changed the items: this runs again
    }
    m_tabArea->setNotificationCount(m_notifications->property("unreadCount").toInt());
    m_tabArea->setAttention(unread);
}

void MainContainer::setNotificationsOpen(bool on)
{
    if (!m_notifyPanel)
        return;
    if (on) {
        setActivityOpen(false);   // one panel at a time
        placeNotifications();
        m_notifyPanel->show();
        m_notifyPanel->raise();
        // Opening the list is looking at everything in it.
        QMetaObject::invokeMethod(m_notifications, "markAllRead");
        if (m_overlayWidget && m_overlayWidget->isVisible())
            m_overlayWidget->raise();
    } else {
        m_notifyPanel->hide();
    }
    m_tabArea->setNotificationsOpen(on);
    if (m_toastWidget && m_toastWidget->rootObject())
        m_toastWidget->rootObject()->setProperty("listOpen", on);
}

void MainContainer::closeNotifications()
{
    setNotificationsOpen(false);
}

void MainContainer::placeNotifications()
{
    if (m_tabArea->isCompact()) {
        // Phone width: the page above the one bar.
        const int bottom = height() - TabArea::kBottomBarHeight;
        m_notifyPanel->setGeometry(0, 0, width(), qMax(0, bottom));
        return;
    }
    // Under the tab bar, on the window's right edge, like Activity.
    const QWidget* bar = m_tabArea->activityButton()->parentWidget();
    const int top = bar->mapTo(this, QPoint(0, bar->height())).y();
    const int w = qMin(400, width());
    m_notifyPanel->setGeometry(width() - w, top, w, height() - top);
}

void MainContainer::placeToasts()
{
    if (!m_toastWidget || !m_toastWidget->rootObject() || !m_tabArea)
        return;
    QObject* root = m_toastWidget->rootObject();
    root->setProperty("availableWidth", width());
    // Set here rather than left to the root's own binding: the view sizes
    // itself to the root, and at the switch to phone width the binding was
    // seen keeping the tablet width (toasts wider than the window).
    const int w = qRound(root->property("cardWidth").toReal());
    root->setProperty("width", w);
    const int h = qMax(1, qRound(root->property("height").toReal()));
    const int gap = ThemeColours::metric("spacing.large");
    if (m_tabArea->isCompact()) {
        // Above the one bar, across the window.
        m_toastWidget->setGeometry((width() - w) / 2, height() - TabArea::kBottomBarHeight - gap - h, w, h);
    } else {
        const QWidget* bar = m_tabArea->activityButton()->parentWidget();
        const int top = bar->mapTo(this, QPoint(0, bar->height())).y() + gap / 2;
        m_toastWidget->setGeometry(width() - w - gap, top, w, h);
    }
    m_toastWidget->setAttribute(Qt::WA_TransparentForMouseEvents,
                                root->property("count").toInt() == 0);
    m_toastWidget->show();
    m_toastWidget->raise();
    if (m_overlayWidget && m_overlayWidget->isVisible())
        m_overlayWidget->raise();
}
