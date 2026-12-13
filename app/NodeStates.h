#pragma once

#include <QVariant>
#include <QMap>
#include <QStringList>
#include <QVariantList>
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

// blockchain_module get_time_info (or the node's /time/info, which nests its
// timing per era): { known, epoch, slot, slotMs, genesisMs, slotsPerEpoch }.
// slotsPerEpoch is 0 when the answer does not carry it (then no epoch
// progress is shown: the module's 0.3 answer has no epoch length).
QVariantMap timeFrom(const QVariant& info);
// The epoch length in a node's /time/info: the latest era's slots_per_epoch.
qint64 slotsPerEpochIn(const QVariant& info);
// blockchain_module pow_status + pow_claimable_rewards:
// { known, mining, rewardsEnabled, autoClaim, claimable, expirySlots }
// (expirySlots: the soonest reward's slots left, -1 for none).
QVariantMap miningFrom(const QVariant& status, const QVariant& claimable);
// Loaded modules' CPU and memory (CoreModuleManager::moduleStats: 1-decimal
// strings), the heaviest first: [{ name, cpu, memoryMb }].
QVariantList resourcesFrom(const QStringList& names, const QMap<QString, QVariantMap>& stats);

} // namespace NodeStates
