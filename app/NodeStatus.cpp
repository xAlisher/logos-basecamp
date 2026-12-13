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
    m_chain = { { "time", QVariantMap{ { "known", false } } }, { "mining", QVariantMap{ { "known", false } } },
                { "busy", QString() }, { "error", QString() } };
    m_timer.setInterval(kPollMs);
    connect(&m_timer, &QTimer::timeout, this, &NodeStatus::refresh);
    // Stats arrive every 2 s whether or not anything shows them; they are
    // only read into `resources` while home shows a widget (active).
    if (m_modules)
        connect(m_modules, &CoreModuleManager::coreModulesChanged, this, [this]() {
            if (active()) readResources();
        });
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
                      std::function<void(const QVariant&)> done, const QVariantList& args)
{
    LogosAPIClient* client = m_api ? m_api->getClient(module) : nullptr;
    if (!client) { done(QVariant()); return; }
    QPointer<NodeStatus> self(this);
    client->invokeRemoteMethodAsync(module, method, args,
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
    readChain();
    readResources();
}

void NodeStatus::setChain(const QString& key, const QVariant& value)
{
    if (m_chain.value(key) == value) return;
    m_chain.insert(key, value);
    emit chainChanged();
}

void NodeStatus::readChain()
{
    if (!loaded("blockchain_module")) {
        setChain("time", QVariantMap{ { "known", false } });
        setChain("mining", QVariantMap{ { "known", false } });
        return;
    }
    call("blockchain_module", "get_time_info", [this](const QVariant& info) {
        setChain("time", NodeStates::timeFrom(info));
    });
    call("blockchain_module", "pow_status", [this](const QVariant& status) {
        call("blockchain_module", "pow_claimable_rewards", [this, status](const QVariant& rewards) {
            setChain("mining", NodeStates::miningFrom(status, rewards));
        });
    });
}

void NodeStatus::readResources()
{
    if (!m_modules) return;
    const QStringList names = m_modules->loadedModules();
    QMap<QString, QVariantMap> stats;
    for (const QString& n : names) stats.insert(n, m_modules->moduleStats(n));
    const QVariantList next = NodeStates::resourcesFrom(names, stats);
    if (next == m_resources) return;
    m_resources = next;
    emit resourcesChanged();
}

bool NodeStatus::act(const QString& busy, const QString& method, const QVariantList& args)
{
    if (!loaded("blockchain_module") || !m_chain.value("busy").toString().isEmpty()) return false;
    LogosAPIClient* client = m_api ? m_api->getClient("blockchain_module") : nullptr;
    if (!client) return false;
    setChain("busy", busy);
    setChain("error", QString());
    QPointer<NodeStatus> self(this);
    client->invokeRemoteMethodAsync("blockchain_module", method, args,
        LogosAPIClient::AsyncResultErrorCallback(
            [self](QVariant result, const logos::CallError& err) {
                if (!self) return;
                // The module's own words when it refused (G8: not ours).
                QString error;
                if (!err.ok()) error = err.message.empty() ? tr("The node did not answer.") : QString::fromStdString(err.message);
                else {
                    const QVariantMap r = plain(result).toMap();
                    if (r.contains("success") && !r.value("success").toBool())
                        error = r.value("error").toString();
                }
                self->setChain("busy", QString());
                self->setChain("error", error);
                self->readChain();
            }),
        Timeout(kCallMs * 2));
    return true;
}

bool NodeStatus::setMining(bool on)
{
    return act("mining", on ? "pow_start_mining" : "pow_stop_mining", {});
}

bool NodeStatus::setAutoClaim(bool on)
{
    return act("autoClaim", on ? "pow_start_auto_claim" : "pow_stop_auto_claim", {});
}

bool NodeStatus::claim()
{
    return act("claim", "pow_claim", { QString() });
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
