#include "FrameService.h"

#include "DefaultApps.h"

#include <QDebug>
#include <QMetaObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <algorithm>

// ── FrameApps ───────────────────────────────────────────────────────────────

int FrameApps::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(m_apps.size());
}

QVariant FrameApps::data(const QModelIndex& index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const App& app = m_apps.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole: return app.title;
    case NameRole: return app.name;
    case SectionRole: return ShellSection::nameOf(app.section);
    case StoppedRole: return app.stopped;
    case IconPathRole: return app.iconPath;
    }
    return {};
}

QHash<int, QByteArray> FrameApps::roleNames() const
{
    return {{NameRole, "name"}, {TitleRole, "title"},
            {SectionRole, "section"}, {StoppedRole, "stopped"}, {IconPathRole, "iconPath"}};
}

int FrameApps::rowOf(const QString& name) const
{
    for (int row = 0; row < m_apps.size(); ++row) {
        if (m_apps.at(row).name == name) return row;
    }
    return -1;
}

const FrameApps::App* FrameApps::find(const QString& name) const
{
    const int row = rowOf(name);
    return row < 0 ? nullptr : &m_apps.at(row);
}

QStringList FrameApps::stopped() const
{
    QStringList names;
    for (const App& app : m_apps) {
        if (app.stopped) names << app.name;
    }
    return names;
}

QStringList FrameApps::inWorkspace() const
{
    QStringList names;
    for (const App& app : m_apps)
        if (app.section == ShellSection::Workspace) names << app.name;
    return names;
}

QStringList FrameApps::names() const
{
    QStringList names;
    for (const App& app : m_apps) names << app.name;
    return names;
}

void FrameApps::add(const App& app, int row)
{
    if (row < 0 || row > m_apps.size()) row = int(m_apps.size());
    beginInsertRows({}, row, row);
    m_apps.insert(row, app);
    endInsertRows();
}

bool FrameApps::remove(const QString& name)
{
    const int row = rowOf(name);
    if (row < 0) return false;
    beginRemoveRows({}, row, row);
    m_apps.removeAt(row);
    endRemoveRows();
    return true;
}

bool FrameApps::setStopped(const QString& name)
{
    const int row = rowOf(name);
    if (row < 0 || m_apps.at(row).stopped) return false;
    m_apps[row].stopped = true;
    emit dataChanged(index(row), index(row), {StoppedRole});
    return true;
}

// ── FrameService ────────────────────────────────────────────────────────────

FrameService::FrameService(QList<int> sections, QVariantMap build,
                           std::unique_ptr<FrameHost> host, QObject* parent)
    : QObject(parent)
    , m_sections(std::move(sections))
    , m_build(std::move(build))
    , m_host(std::move(host))
    , m_apps(new FrameApps(this))
{
    // Kept as they change, for a shell that reopens them at the next start.
    connect(m_apps, &QAbstractItemModel::rowsInserted, this, &FrameService::keepOpenAppsNow);
    connect(m_apps, &QAbstractItemModel::rowsRemoved, this, &FrameService::keepOpenAppsNow);
    connect(this, &FrameService::frontChanged, this, &FrameService::keepOpenAppsNow);
    connect(this, &FrameService::sectionChanged, this, &FrameService::keepOpenAppsNow);

    // First, for whoever reads loadingApps as it hears this.
    connect(this, &FrameService::loadingAppsChanged, this, &FrameService::noteStarts);
    // The host's too: a load of its own came or didn't.
    connect(this, &FrameService::loadingAppsChanged, this, &FrameService::startNext, Qt::QueuedConnection);
    m_startLimit.setSingleShot(true);
    m_startLimit.setInterval(15000);
    connect(&m_startLimit, &QTimer::timeout, this, [this]() {
        m_slow = m_host->loadingApps();
        startNext();
        // One that never comes leaves the start a good one.
        if (m_asked.isEmpty() && !m_reopening.isEmpty()) settleReopening();
    });
    connect(this, &FrameService::launcherAppsChanged, this, [this]() {
        if (!m_reopening.isEmpty()) emit comingAppsChanged();
    });
}

FrameService::~FrameService() = default;

QAbstractItemModel* FrameService::apps() const { return m_apps; }
QVariantList FrameService::launcherApps() const { return m_host->launcherApps(); }
QStringList FrameService::loadingApps() const
{
    // The one started last is the one that starts now, unless it was closed
    // meanwhile or is a section's.
    QStringList names, others;
    for (const QString& name : m_host->loadingApps())
        (m_unwanted.contains(name) || m_host->sectionOf(name) >= 0 ? others : names) << name;
    std::stable_sort(names.begin(), names.end(), [this](const QString& a, const QString& b) {
        return m_started.indexOf(a) > m_started.indexOf(b);
    });
    names += others;
    for (const QString& name : m_asked) {
        if (!names.contains(name)) names << name;
    }
    return names;
}

void FrameService::noteStarts()
{
    const QStringList loading = m_host->loadingApps();
    m_started.removeIf([&loading](const QString& name) { return !loading.contains(name); });
    for (const QString& name : loading)
        if (!m_started.contains(name)) m_started << name;
}
QStringList FrameService::stoppedApps() const { return m_apps->stopped(); }

QStringList FrameService::sections() const
{
    QStringList names;
    for (const int section : m_sections) names << ShellSection::nameOf(section);
    return names;
}

QString FrameService::sectionAppOf(int section) const
{
    const auto* app = logos::defaultapps::appInSection(section);
    return app && m_sections.contains(section) && m_host->sectionOf(app->app) == section
        ? app->app : QString();
}

QString FrameService::sectionApp(const QString& section) const
{
    return sectionAppOf(ShellSection::fromName(section));
}

bool FrameService::isOpen(const QString& name) const
{
    return m_apps->find(name) != nullptr;
}

bool FrameService::open(const QString& name)
{
    if (name.isEmpty()) return false;
    if (const int section = m_host->sectionOf(name); section >= 0) return goTo(section);
    if (isOpen(name)) {
        present(name);
        m_host->reopened(name);
        return true;
    }
    // On its way: in front once it arrives.
    m_opened = name;
    // Among those coming before it is in front, for a frame to show it.
    if (!m_opening.contains(name) && !m_reopening.contains(name)) {
        m_opening << name;
        emit comingAppsChanged();
    }
    waitFor(name);
    load(name);
    return true;
}

bool FrameService::close(const QString& name)
{
    // A section's app is part of Basecamp: reopened, never closed.
    if (m_host->sectionOf(name) >= 0) return false;
    if (isOpen(name)) {
        m_host->unload(name);
        return true;
    }
    if (!isOnItsWay(name)) return false;
    if (!m_asked.removeOne(name)) m_unwanted << name;
    emit loadingAppsChanged();
    comingEnded(name);
    if (m_front == name) setFront({});
    return true;
}

bool FrameService::reopen(const QString& name)
{
    if (!isOpen(name)) return false;
    if (!m_restarting.contains(name)) m_restarting << name;
    m_host->restart(name);
    return true;
}

bool FrameService::bringToFront(const QString& name)
{
    if (name.isEmpty()) {
        // The frame shows its home as another app goes, maybe a turn later;
        // an app on its way comes to the front once it arrives all the same,
        // and the home again if it doesn't. Not one the frame has to show
        // already: the home is the person's choice then.
        const bool shown = m_reopening.contains(m_front) || (m_showsComing && m_opening.contains(m_front));
        if (isOnItsWay(m_front) && !shown) {
            m_behind.clear();
            return false;
        }
    } else {
        const FrameApps::App* app = m_apps->find(name);
        if (!app || app->section != ShellSection::Workspace) return false;
    }
    setFront(name);
    return true;
}

bool FrameService::go(const QString& section)
{
    if (!goTo(ShellSection::fromName(section))) return false;
    m_opened.clear();
    return true;
}

bool FrameService::goTo(int section)
{
    if (!m_sections.contains(section)) return false;
    if (section != ShellSection::Workspace) m_opened.clear();
    // A section's app starts the first time it is shown, and again once it
    // closed or failed to.
    const QString app = sectionAppOf(section);
    if (!app.isEmpty() && !isOpen(app) && !isLoading(app)) load(app);
    if (section != m_section) {
        m_section = section;
        emit sectionChanged();
    }
    return true;
}

void FrameService::load(const QString& name)
{
    m_unwanted.removeAll(name);
    if (m_host->loadingApps().contains(name)) return;
    // Next, before those asked for earlier: it is the one in front, and a
    // request to it waits for one start at most, not for all of them.
    const bool asked = m_asked.removeOne(name);
    m_asked.prepend(name);
    if (!asked) emit loadingAppsChanged();
}

void FrameService::startNext()
{
    const QStringList loading = m_host->loadingApps();
    m_slow.removeIf([&loading](const QString& name) { return !loading.contains(name); });
    if (loading.isEmpty()) m_startLimit.stop();
    // Those a quit found waiting are kept for the next start.
    if (m_asked.isEmpty() || m_quitting) return;
    if (loading.size() > m_slow.size()) {
        // One the host started itself has a limit too.
        if (!m_startLimit.isActive()) m_startLimit.start();
        return;
    }
    if (m_host->closing()) return;
    const QString name = m_asked.takeFirst();
    m_startLimit.start();
    m_host->load(name);
    emit loadingAppsChanged();
}

bool FrameService::isLoading(const QString& name) const
{
    return m_asked.contains(name) || m_host->loadingApps().contains(name);
}

void FrameService::waitFor(const QString& name)
{
    if (!isOnItsWay(m_front) || m_reopening.contains(m_front)) m_behind = m_front;
    setFront(name);
}

void FrameService::setFront(const QString& name)
{
    if (name == m_front) return;
    m_front = name;
    emit frontChanged();
}

void FrameService::announceFront(const QString& name)
{
    m_front = name;
    emit frontChanged();
}

void FrameService::appOpened(const QString& name)
{
    if (name.isEmpty()) return;
    if (m_unwanted.removeOne(name)) {
        m_host->unload(name);
        return;
    }
    appGoing(name);
    const int section = m_host->sectionOf(name);
    const QString title = m_host->displayNameFor(name);
    // One back from the last quit takes its place among the others.
    const bool back = m_reopening.contains(name);
    const bool asked = back || m_opening.contains(name);
    // Started past the queue, it has had its turn.
    if (m_asked.removeOne(name)) emit loadingAppsChanged();
    m_apps->add({name, title.isEmpty() ? name : title,
                 section >= 0 ? section : int(ShellSection::Workspace), false, m_host->iconPathFor(name)},
                back ? keptPlace(m_apps->names(), name) : -1);
    if (section >= 0) return;
    // A new app shows, in the workspace, in front; one asked for unless the
    // person went elsewhere since. One in front already stays there, behind
    // the section shown.
    const bool shows = !asked || name == m_opened;
    if (shows) goTo(ShellSection::Workspace);
    if (shows || name == m_front) announceFront(name);
    comingEnded(name);
}

void FrameService::appGoing(const QString& name)
{
    const FrameApps::App* app = m_apps->find(name);
    if (!app) return;
    const bool wasStopped = app->stopped;
    m_apps->remove(name);
    if (wasStopped) emit stoppedAppsChanged();
}

void FrameService::appClosed(const QString& name)
{
    const bool restarts = m_restarting.removeOne(name);
    const bool comes = restarts && m_host->sectionOf(name) < 0;
    // Before it goes, so that a shell knows it comes back, and a quit
    // meanwhile keeps it.
    if (comes) {
        if (!m_opening.contains(name)) m_opening << name;
        m_restarted << name;
    }
    appGoing(name);
    if (!restarts) {
        if (m_front == name) setFront({});
        return;
    }
    // On its way again at once, as one opened, unless it only closed.
    if (m_front == name) m_behind.clear();
    if (comes) {
        if (m_front == name && m_section == ShellSection::Workspace) m_opened = name;
        emit comingAppsChanged();
    }
    QMetaObject::invokeMethod(this, [this, name] {
        if (isOpen(name) || isLoading(name)) return;
        if (m_front == name) setFront({});
        comingEnded(name);
    }, Qt::QueuedConnection);
}

void FrameService::appStopped(const QString& name)
{
    if (!isOpen(name)) {
        qWarning() << "FrameService: no open app" << name << "to show stopped";
        return;
    }
    if (m_apps->setStopped(name)) emit stoppedAppsChanged();
}

void FrameService::appFailed(const QString& name)
{
    m_unwanted.removeAll(name);
    // It came after all.
    if (name.isEmpty() || isOpen(name)) return;
    // The section shown waits for its app: the workspace instead, or its page
    // waits for nothing. Shown again, the section starts its app again.
    if (name == sectionAppOf(m_section) && !isLoading(name)) goTo(ShellSection::Workspace);
    // Unless the person moved on, what was in front before comes back.
    if (name == m_front) {
        setFront(isOpen(m_behind) || m_reopening.contains(m_behind) ? m_behind : QString());
    }
    // Before the reopen starts, one replaced at start is still to reopen.
    if (m_reopenStarted || !m_reopening.contains(name)) comingEnded(name);
}

void FrameService::appUninstalled(const QString& name)
{
    if (!m_asked.removeOne(name)) return;
    emit loadingAppsChanged();
    appFailed(name);
}

void FrameService::present(const QString& name)
{
    const FrameApps::App* app = m_apps->find(name);
    if (!app) return;
    if (app->section != ShellSection::Workspace) {
        goTo(app->section);
        return;
    }
    m_opened.clear();
    // The workspace first, or the app comes to the front behind whatever the
    // person is looking at.
    goTo(ShellSection::Workspace);
    announceFront(name);
}

void FrameService::startWith(const QString& name)
{
    // A load refused at once (missing dependencies) said so already.
    if (name.isEmpty() || (!isOpen(name) && !isLoading(name))) return;
    if (const int section = m_host->sectionOf(name); section >= 0)
        goTo(section);
    else
        waitFor(name);
}

bool FrameService::isOnItsWay(const QString& name) const
{
    return !name.isEmpty() && !isOpen(name) && (isLoading(name) || m_reopening.contains(name));
}

bool FrameService::isOnScreen(const QString& name) const
{
    if (name.isEmpty()) return false;
    // A section's app is on screen with its section, whichever app is in front.
    if (const int section = m_host->sectionOf(name); section >= 0) return m_section == section;
    return m_front == name && m_section == ShellSection::Workspace;
}

// ── The apps open at the last quit ──────────────────────────────────────────

void FrameService::keepOpenApps(std::unique_ptr<OpenAppsStore> store)
{
    m_kept = std::move(store);
    if (!m_kept) return;
    m_lastQuit = m_kept->apps();
    // The last start reopened them and didn't get far, a crash most likely:
    // forgotten now, or a start whose shell doesn't ask clears the mark and
    // the next one reopens them again.
    if (m_kept->reopening()) {
        qWarning().noquote() << "FrameService: not reopening" << m_lastQuit.names.join(", ")
                             << "- the start that last reopened them didn't get"
                             << m_reopenSettleMs / 1000 << "s in";
        m_lastStartUnfinished = true;
        m_lastQuit = {};
        keepOpenAppsNow();
        m_kept->setReopening(false);
    }
    m_order = m_lastQuit.order;
    // Opened since the shell last kept one, or under a shell without.
    for (const QString& name : std::as_const(m_lastQuit.names))
        if (!m_lastQuit.order.contains(name)) m_lastQuit.order << name;
}

void FrameService::stopKeepingOpenApps()
{
    // What is open now, even if nothing changed this session.
    keepOpenAppsNow();
    m_quitting = true;
    // A quit isn't a crash, however soon.
    if (m_kept) m_kept->setReopening(false);
}

bool FrameService::restoreApps()
{
    // Refused or not: a shell that asks has comingApps to show.
    m_showsComing = true;
    if (!m_kept || m_restoreAsked || m_lastStartUnfinished) return false;
    m_restoreAsked = true;
    // Kept as they were until they come: a quit meanwhile leaves them to reopen.
    for (const QString& name : std::as_const(m_lastQuit.names))
        if (!isOpen(name) && m_host->sectionOf(name) < 0) m_reopening << name;
    emit comingAppsChanged();
    const QString front = m_reopening.contains(m_lastQuit.front) ? m_lastQuit.front : QString();
    if (m_front.isEmpty() && m_section == ShellSection::Workspace) {
        setFront(front);
        goTo(ShellSection::fromName(m_lastQuit.section));
    } else if (!m_front.isEmpty() && !isOpen(m_front) && m_behind.isEmpty()) {
        // A link's, on its way: this one if it doesn't come.
        m_behind = front;
    }
    keepOpenAppsNow();
    m_host->whenAppsKnown([self = QPointer<FrameService>(this)]() {
        if (self) QMetaObject::invokeMethod(self, &FrameService::reopenLastQuit, Qt::QueuedConnection);
    });
    return true;
}

void FrameService::reopenLastQuit()
{
    if (m_quitting) return;
    QSet<QString> startable;
    for (const QVariant& row : m_host->launcherApps()) {
        const QVariantMap app = row.toMap();
        if (!app.value(QStringLiteral("hasMissingDeps")).toBool())
            startable << app.value(QStringLiteral("name")).toString();
    }
    // Uninstalled or unable to start meanwhile.
    const bool frontToCome = m_reopening.contains(m_front);
    m_reopening.removeIf([&](const QString& name) { return !startable.contains(name); });
    m_reopenStarted = true;
    const QStringList loading = m_host->loadingApps();
    m_unwanted.removeIf([&loading](const QString& name) { return !loading.contains(name); });
    // Without the mark, one that brings Basecamp down would come back at
    // every start; the app of the section shown too.
    const bool marks = !m_reopening.isEmpty() || m_section != ShellSection::Workspace;
    if (marks && !m_kept->setReopening(true)) {
        qWarning().noquote() << "FrameService: not reopening" << m_reopening.join(", ")
                             << "- couldn't mark the start reopening them";
        m_reopening.clear();
    }
    emit comingAppsChanged();
    if (frontToCome && !m_reopening.contains(m_front)) setFront({});
    keepOpenAppsNow();
    if (m_reopening.isEmpty()) {
        if (marks) settleReopening();
        return;
    }
    // In front first, then the one that was, then as the shell has them.
    QStringList names = m_reopening;
    const auto turn = [this](const QString& name) {
        return name == m_front ? -2 : name == m_lastQuit.front ? -1 : int(m_lastQuit.order.indexOf(name));
    };
    std::sort(names.begin(), names.end(), [&turn](const QString& a, const QString& b) { return turn(a) < turn(b); });
    for (const QString& name : std::as_const(names))
        if (!isLoading(name)) m_asked << name;
    emit loadingAppsChanged();
}

QVariantList FrameService::comingApps() const
{
    QStringList names = m_lastQuit.order;
    names.removeIf([this](const QString& name) { return !m_reopening.contains(name); });
    QVariantList rows;
    for (const QString& name : names + m_opening)
        rows << QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("title"), titleOf(name)},
                            {QStringLiteral("iconPath"), iconPathOf(name)}};
    return rows;
}

QString FrameService::titleOf(const QString& name) const
{
    const QString title = m_host->displayNameFor(name);
    if (!title.isEmpty() && title != name) return title;
    return m_reopenStarted ? name : m_lastQuit.titles.value(name, name);
}

QString FrameService::iconPathOf(const QString& name) const
{
    const QString icon = m_host->iconPathFor(name);
    return icon.isEmpty() && !m_reopenStarted ? m_lastQuit.icons.value(name) : icon;
}

void FrameService::comingEnded(const QString& name)
{
    if (m_restarted.removeOne(name)) keepOpenAppsNow();
    if (m_opening.removeOne(name)) emit comingAppsChanged();
    if (!m_reopening.removeOne(name)) return;
    emit comingAppsChanged();
    keepOpenAppsNow();
    if (m_reopening.isEmpty() && m_reopenStarted) settleReopening();
}

void FrameService::settleReopening()
{
    QTimer::singleShot(m_reopenSettleMs, this, [this]() {
        if (!m_quitting) m_kept->setReopening(false);
    });
}

bool FrameService::keepOrder(const QStringList& order)
{
    if (!m_kept || m_quitting) return false;
    m_order = order;
    keepOpenAppsNow();
    return true;
}

void FrameService::keepOpenAppsNow()
{
    if (!m_kept || m_quitting) return;
    OpenAppsStore::Apps apps;
    apps.names = m_apps->inWorkspace();
    for (const QString& name : m_reopening + m_restarted)
        if (!apps.names.contains(name)) apps.names.insert(keptPlace(apps.names, name), name);
    // One on its way isn't open yet: what it is in front of.
    const QString front = m_front.isEmpty() || apps.names.contains(m_front) ? m_front : m_behind;
    if (apps.names.contains(front)) apps.front = front;
    apps.section = section();
    apps.order = m_order;
    for (const QString& name : std::as_const(apps.names)) {
        if (const QString title = titleOf(name); title != name) apps.titles.insert(name, title);
        if (const QString icon = iconPathOf(name); !icon.isEmpty()) apps.icons.insert(name, icon);
    }
    m_kept->setApps(apps);
}

int FrameService::keptPlace(const QStringList& names, const QString& name) const
{
    // Before the first one kept after it.
    const qsizetype at = m_lastQuit.names.indexOf(name);
    for (int i = 0; i < names.size(); ++i)
        if (m_lastQuit.names.indexOf(names.at(i)) > at) return i;
    return int(names.size());
}
