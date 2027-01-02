#include "FrameClient.h"

#include "ShellSections.h"

#include <algorithm>
#include <QAbstractItemModel>
#include <QDebug>
#include <QMetaObject>
#include <QVariant>

FrameClient::FrameClient(QObject* service, QObject* parent)
    : QObject(parent)
    , m_service(service)
{
    if (!m_service) {
        qWarning() << "FrameClient: no frame service";
        return;
    }
    m_apps = qobject_cast<QAbstractItemModel*>(m_service->property("apps").value<QObject*>());
    if (m_apps) {
        const QHash<int, QByteArray> names = m_apps->roleNames();
        for (auto it = names.cbegin(); it != names.cend(); ++it) m_roles.insert(it.value(), it.key());
    } else {
        qWarning() << "FrameClient: the frame service has no apps";
    }
    connect(m_service, SIGNAL(frontChanged()), this, SIGNAL(frontChanged()));
    connect(m_service, SIGNAL(sectionChanged()), this, SIGNAL(sectionChanged()));
    connect(m_service, SIGNAL(comingAppsChanged()), this, SIGNAL(comingAppsChanged()));
}

void FrameClient::detach()
{
    if (m_service) m_service->disconnect(this);
    m_service = nullptr;
    m_apps = nullptr;
}

QVariant FrameClient::read(const char* property) const
{
    return m_service ? m_service->property(property) : QVariant();
}

int FrameClient::count() const
{
    return m_apps ? m_apps->rowCount() : 0;
}

FrameClient::App FrameClient::at(int row) const
{
    if (!m_apps || row < 0 || row >= m_apps->rowCount()) return {};
    const QModelIndex index = m_apps->index(row, 0);
    const int section = ShellSection::fromName(index.data(m_roles.value("section")).toString());
    return {index.data(m_roles.value("name")).toString(),
            index.data(m_roles.value("title")).toString(),
            section < 0 ? int(ShellSection::Workspace) : section,
            index.data(m_roles.value("stopped")).toBool(),
            index.data(m_roles.value("iconPath")).toString()};
}

int FrameClient::rowOf(const QString& name) const
{
    for (int row = 0; row < count(); ++row) {
        if (m_apps->index(row, 0).data(m_roles.value("name")).toString() == name) return row;
    }
    return -1;
}

QString FrameClient::front() const
{
    return read("front").toString();
}

int FrameClient::section() const
{
    const int section = ShellSection::fromName(read("section").toString());
    return section < 0 ? int(ShellSection::Workspace) : section;
}

bool FrameClient::isInstalled(const QString& name) const
{
    for (const QVariant& app : read("launcherApps").toList())
        if (app.toMap().value(QStringLiteral("name")).toString() == name) return true;
    return false;
}

QStringList FrameClient::lastOrder() const
{
    return read("lastOrder").toStringList();
}

QList<FrameClient::App> FrameClient::comingApps() const
{
    QList<App> apps;
    for (const QVariant& row : read("comingApps").toList()) {
        const QVariantMap app = row.toMap();
        apps << App{app.value(QStringLiteral("name")).toString(), app.value(QStringLiteral("title")).toString(),
                    ShellSection::Workspace, false, app.value(QStringLiteral("iconPath")).toString()};
    }
    return apps;
}

bool FrameClient::isComing(const QString& name) const
{
    const QList<App> apps = comingApps();
    return std::any_of(apps.cbegin(), apps.cend(), [&name](const App& app) { return app.name == name; });
}

bool FrameClient::isLoading(const QString& name) const
{
    return read("loadingApps").toStringList().contains(name);
}

template <typename... Arguments>
bool FrameClient::ask(const char* method, const Arguments&... arguments)
{
    bool taken = false;
    if (!m_service
        || !QMetaObject::invokeMethod(m_service, method, Qt::DirectConnection,
                                      qReturnArg(taken), arguments...)) {
        qWarning() << "FrameClient: the frame service can't" << method;
        return false;
    }
    return taken;
}

bool FrameClient::open(const QString& name) { return ask("open", name); }
bool FrameClient::close(const QString& name) { return ask("close", name); }
bool FrameClient::reopen(const QString& name) { return ask("reopen", name); }
bool FrameClient::bringToFront(const QString& name) { return ask("bringToFront", name); }
bool FrameClient::go(int section) { return ask("go", QString(ShellSection::nameOf(section))); }
bool FrameClient::restoreApps() { return ask("restoreApps"); }
bool FrameClient::keepOrder(const QStringList& order) { return ask("keepOrder", order); }
