#pragma once

#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class LogosAPI;
class CoreModuleManager;

// What home's Logos Nodes widget shows: the Blockchain, Messaging and Storage
// nodes, each read from its own core module and never guessed (G8).
//
// `nodes` is a list, in that order, of
//   { id, module, app, loaded, state, detail, rln, rlnMessage, canStop, busy }
// where
//   id       "blockchain" | "messaging" | "storage"
//   module   the core module it is read from (blockchain_module, ...)
//   app      the app that runs it (blockchain_ui, chat_ui, storage_ui)
//   loaded   the module is loaded in this Basecamp
//   state    "off"      not loaded, or the module says it is not running
//            "starting" running but not there yet (Bootstrapping,
//                       Disconnected, PartiallyConnected)
//            "running"  Online / Connected / running
//            "unknown"  loaded, but the module did not answer
//   detail   what the module said beside it ({ height } / { peers } ...)
//   rln      Messaging only: the module's rlnState ("Disabled",
//            "Initializing", "Ready", "Failed"), "" before it answered
//   canStop  the node runs and its module has a stop() with no arguments
//   busy     a stop is in flight
//
// Reads are async (invokeRemoteMethodAsync) so a slow node never holds the
// GUI thread, and only of modules already loaded (loadedModules, the check
// PackageCoordinator explains): reading never loads one. Polling runs only
// while `active` (the widget is on screen). Starting is the apps' own: each
// node needs its app's configuration first (a config path, createNode, init).
class NodeStatus : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList nodes READ nodes NOTIFY nodesChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    explicit NodeStatus(LogosAPI* api, CoreModuleManager* modules, QObject* parent = nullptr);

    QVariantList nodes() const { return m_nodes; }
    bool active() const { return m_timer.isActive(); }
    void setActive(bool on);

    Q_INVOKABLE void refresh();
    // Stops a node whose `canStop` is true; anything else is refused.
    Q_INVOKABLE bool stop(const QString& id);

signals:
    void nodesChanged();
    void activeChanged();

private:
    void call(const QString& module, const QString& method,
              std::function<void(const QVariant&)> done);
    void set(const QString& id, const QVariantMap& fields);
    bool loaded(const QString& module) const;
    void readBlockchain();
    void readMessaging();
    void readStorage();

    LogosAPI* m_api;
    CoreModuleManager* m_modules;
    QVariantList m_nodes;
    QSet<QString> m_busy;
    QTimer m_timer;
};
