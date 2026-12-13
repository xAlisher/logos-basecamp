#include "NodeStatus.h"
#include "CoreModuleManager.h"
#include "NodeStates.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>

#include "logos_api.h"
#include "logos_api_client.h"
#include "logos_types.h"

namespace {

constexpr int kPollMs = 10 * 1000;
constexpr int kCallMs = 5 * 1000;

struct Node { const char* id; const char* module; const char* app; };
const Node kNodes[] = {
    { "blockchain", "blockchain_module", "blockchain_ui" },
    { "messaging",  "delivery_module",   "chat_ui" },
    { "storage",    "storage_module",    "storage_ui" },
};

} // namespace

// The SDK's LogosResult (a `result` method's answer) as the plain
// { success, value, error } map NodeStates reads; anything else as it is.
static QVariant plain(const QVariant& v)
{
    if (v.metaType() != QMetaType::fromType<LogosResult>()) return v;
    const LogosResult r = v.value<LogosResult>();
    return QVariantMap{ { QStringLiteral("success"), r.success },
                        { QStringLiteral("value"), plain(r.value) },
                        { QStringLiteral("error"), r.error } };
}

NodeStatus::NodeStatus(LogosAPI* api, CoreModuleManager* modules, QObject* parent)
    : QObject(parent), m_api(api), m_modules(modules)
{
    for (const Node& n : kNodes)
        m_nodes << QVariantMap{ { "id", n.id }, { "module", n.module }, { "app", n.app },
                                { "loaded", false }, { "state", "off" }, { "detail", QVariantMap() },
                                { "rln", QString() }, { "rlnMessage", QString() },
                                { "canStop", false }, { "busy", false } };
    m_timer.setInterval(kPollMs);
    connect(&m_timer, &QTimer::timeout, this, &NodeStatus::refresh);
}

void NodeStatus::setActive(bool on)
{
    if (on == m_timer.isActive()) return;
    if (on) { m_timer.start(); refresh(); }
    else m_timer.stop();
    emit activeChanged();
}

bool NodeStatus::loaded(const QString& module) const
{
    return m_modules && m_modules->loadedModules().contains(module);
}

void NodeStatus::call(const QString& module, const QString& method,
                      std::function<void(const QVariant&)> done)
{
    LogosAPIClient* client = m_api ? m_api->getClient(module) : nullptr;
    if (!client) { done(QVariant()); return; }
    QPointer<NodeStatus> self(this);
    client->invokeRemoteMethodAsync(module, method, QVariantList(),
        LogosAPIClient::AsyncResultErrorCallback(
            [self, done](QVariant result, const logos::CallError& err) {
                if (!self) return;
                done(err.ok() ? NodeStates::valueOf(plain(result)) : QVariant());
            }),
        Timeout(kCallMs));
}

void NodeStatus::set(const QString& id, const QVariantMap& fields)
{
    for (int i = 0; i < m_nodes.size(); ++i) {
        QVariantMap n = m_nodes[i].toMap();
        if (n.value("id").toString() != id) continue;
        QVariantMap next = n;
        for (auto it = fields.begin(); it != fields.end(); ++it) next.insert(it.key(), it.value());
        next.insert("busy", m_busy.contains(id));
        if (next == n) return;
        m_nodes[i] = next;
        emit nodesChanged();
        return;
    }
}

void NodeStatus::refresh()
{
    for (const Node& n : kNodes) {
        const bool on = loaded(n.module);
        if (!on) set(n.id, { { "loaded", false }, { "state", "off" }, { "detail", QVariantMap() },
                             { "rln", QString() }, { "rlnMessage", QString() }, { "canStop", false } });
        else set(n.id, { { "loaded", true } });
    }
    readBlockchain();
    readMessaging();
    readStorage();
}

void NodeStatus::readBlockchain()
{
    if (!loaded("blockchain_module")) return;
    call("blockchain_module", "get_cryptarchia_info", [this](const QVariant& info) {
        set("blockchain", NodeStates::blockchainFrom(info));
    });
}

void NodeStatus::readMessaging()
{
    if (!loaded("delivery_module")) return;
    call("delivery_module", "getConnectionStatus", [this](const QVariant& connection) {
        call("delivery_module", "rlnState", [this, connection](const QVariant& rln) {
            set("messaging", NodeStates::messagingFrom(connection, rln));
        });
    });
}

void NodeStatus::readStorage()
{
    if (!loaded("storage_module")) return;
    call("storage_module", "isRunning", [this](const QVariant& running) {
        if (!running.toBool()) { set("storage", NodeStates::storageFrom(running, QVariant())); return; }
        call("storage_module", "debug", [this, running](const QVariant& debug) {
            set("storage", NodeStates::storageFrom(running, debug));
        });
    });
}

bool NodeStatus::stop(const QString& id)
{
    for (const QVariant& v : std::as_const(m_nodes)) {
        const QVariantMap n = v.toMap();
        if (n.value("id").toString() != id) continue;
        if (!n.value("canStop").toBool() || m_busy.contains(id)) return false;
        const QString module = n.value("module").toString();
        if (!loaded(module)) return false;
        m_busy.insert(id);
        set(id, {});
        call(module, "stop", [this, id](const QVariant&) {
            m_busy.remove(id);
            set(id, {});
            refresh();
        });
        return true;
    }
    return false;
}
