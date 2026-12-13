#pragma once

#include <QVariant>
#include <QVariantMap>

// What a node module's answers make of a node on home's Logos Nodes widget
// (NodeStatus): its state, what to show beside it, whether it can be stopped.
// Each takes the call's outcome: an invalid QVariant when the module did not
// answer, kFailed when it answered that the call failed, else its value.
namespace NodeStates {

extern const QVariant kFailed;
bool isFailed(const QVariant& v);

// A LIDL `result` ({success, value, error}, or its JSON text) to its value:
// kFailed when it failed; JSON text inside parsed.
QVariant valueOf(const QVariant& result);

// blockchain_module get_cryptarchia_info: mode Online runs, another mode
// (Bootstrapping) is starting; failed: not running.
QVariantMap blockchainFrom(const QVariant& info);
// delivery_module getConnectionStatus + rlnState.
QVariantMap messagingFrom(const QVariant& connection, const QVariant& rln);
// storage_module isRunning + debug (peers: the routing table's nodes).
QVariantMap storageFrom(const QVariant& running, const QVariant& debug);

} // namespace NodeStates
