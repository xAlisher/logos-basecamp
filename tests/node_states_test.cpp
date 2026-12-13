// srcdeps: NodeStates.cpp
//
// Home's Logos Nodes widget says only what a node's module answered (G8):
// each answer, a failed call and no answer at all map to one state.

#include <QtTest/QtTest>

#include "NodeStates.h"

using namespace NodeStates;

class NodeStatesTest : public QObject {
    Q_OBJECT
private slots:
    void result_envelopes_unwrap() {
        QCOMPARE(valueOf(QVariantMap{{"success", true}, {"value", "Connected"}}).toString(), QString("Connected"));
        QVERIFY(isFailed(valueOf(QVariantMap{{"success", false}, {"error", "no node"}})));
        // JSON text, and JSON text inside the value.
        const QVariant v = valueOf(QStringLiteral("{\"success\":true,\"value\":\"{\\\"mode\\\":\\\"Online\\\",\\\"height\\\":42}\"}"));
        QCOMPARE(v.toMap().value("height").toInt(), 42);
        QCOMPARE(valueOf(true).toBool(), true);
        QVERIFY(!valueOf(QVariant()).isValid());
    }
    void blockchain_runs_only_when_online() {
        QVariantMap on = blockchainFrom(QVariantMap{{"mode", "Online"}, {"height", 7}});
        QCOMPARE(on.value("state").toString(), QString("running"));
        QCOMPARE(on.value("detail").toMap().value("height").toInt(), 7);
        QVERIFY(on.value("canStop").toBool());
        QCOMPARE(blockchainFrom(QVariantMap{{"mode", "Bootstrapping"}}).value("state").toString(), QString("starting"));
        QCOMPARE(blockchainFrom(kFailed).value("state").toString(), QString("off"));
        QCOMPARE(blockchainFrom(QVariant()).value("state").toString(), QString("unknown"));
        QVERIFY(!blockchainFrom(QVariant()).value("canStop").toBool());
    }
    void messaging_carries_rln() {
        const QVariantMap m = messagingFrom("Connected", QVariantMap{{"state", "Failed"}, {"message", "no registry"}});
        QCOMPARE(m.value("state").toString(), QString("running"));
        QCOMPARE(m.value("rln").toString(), QString("Failed"));
        QCOMPARE(m.value("rlnMessage").toString(), QString("no registry"));
        // Disconnected is also what a node not started says: never "running".
        const QVariantMap d = messagingFrom("Disconnected", QVariantMap{{"state", "Disabled"}});
        QCOMPARE(d.value("state").toString(), QString("off"));
        QVERIFY(!d.value("canStop").toBool());
        QCOMPARE(messagingFrom(kFailed, kFailed).value("rln").toString(), QString());
        QCOMPARE(messagingFrom("Sideways", QVariant()).value("state").toString(), QString("unknown"));
    }
    void storage_counts_peers() {
        const QVariantMap debug{{"table", QVariantMap{{"nodes", QVariantList{1, 2, 3}}}}};
        const QVariantMap s = storageFrom(true, debug);
        QCOMPARE(s.value("state").toString(), QString("running"));
        QCOMPARE(s.value("detail").toMap().value("peers").toInt(), 3);
        QCOMPARE(storageFrom(false, QVariant()).value("state").toString(), QString("off"));
        QVERIFY(!storageFrom(true, QVariant()).value("detail").toMap().contains("peers"));
    }
    void blockchain_reads_the_nested_form_too() {
        const QVariantMap nested{{"cryptarchia_info", QVariantMap{{"height", 9}, {"state", "Bootstrapping"}}}};
        QCOMPARE(blockchainFrom(nested).value("state").toString(), QString("starting"));
        QCOMPARE(blockchainFrom(nested).value("detail").toMap().value("height").toInt(), 9);
        QCOMPARE(blockchainFrom(QVariantMap{{"mode", "NotStarted"}}).value("state").toString(), QString("off"));
    }
    void time_from_module_and_node() {
        const QVariantMap module{{"slot_duration_ms", 1000}, {"genesis_time_unix_ms", 5}, {"current_slot", 650000}, {"current_epoch", 2}};
        QVariantMap t = timeFrom(module);
        QVERIFY(t.value("known").toBool());
        QCOMPARE(t.value("slotMs").toLongLong(), 1000);
        QCOMPARE(t.value("slotsPerEpoch").toLongLong(), 0);
        QCOMPARE(t.value("epochStartSlot").toLongLong(), -1);
        // 0.4's answer: genesis as text.
        QCOMPARE(timeFrom(QVariantMap{{"current_slot", 1}, {"current_epoch", 0}, {"genesis_time", "2026-10-09T14:30:00Z"}})
                     .value("genesisMs").toLongLong(), Q_INT64_C(1791556200000));
        const QVariantMap node{{"current_slot", 5643785}, {"current_epoch", 18},
            {"era_timings", QVariantMap{{"0", QVariantMap{{"slot_duration_ms", 2000}, {"slots_per_epoch", 100}}},
                                        {"17", QVariantMap{{"slot_duration_ms", 1000}, {"slots_per_epoch", 300000}}}}}};
        t = timeFrom(node);
        QCOMPARE(t.value("slotsPerEpoch").toLongLong(), 300000);
        // Epochs 0-16 at 100 slots, 17 at 300000: epoch 18 starts at 1700 + 300000.
        QCOMPARE(t.value("epochStartSlot").toLongLong(), 1700 + 300000);
        QCOMPARE(t.value("slotMs").toLongLong(), 1000);
        QVERIFY(!timeFrom(kFailed).value("known").toBool());
    }
    void mining_status_and_rewards() {
        const QVariantMap status{{"is_mining", true}, {"are_rewards_enabled", true},
                                 {"auto_claim", QVariantMap{{"is_armed", false}}}};
        const QVariantMap rewards{{"claimable_tickets", 3}, {"slots_until_expiry", QVariantList{900, 120, 4000}}};
        const QVariantMap m = miningFrom(status, rewards);
        QVERIFY(m.value("mining").toBool());
        QVERIFY(!m.value("autoClaim").toBool());
        QCOMPARE(m.value("claimable").toLongLong(), 3);
        QCOMPARE(m.value("expirySlots").toLongLong(), 120);
        QCOMPARE(miningFrom(status, kFailed).value("claimable").toLongLong(), -1);
        QVERIFY(!miningFrom(kFailed, kFailed).value("known").toBool());
    }
    void resources_heaviest_first() {
        QMap<QString, QVariantMap> stats;
        stats["a"] = {{"cpu", "1.0"}, {"memory", "10.0"}};
        stats["b"] = {{"cpu", "5.5"}, {"memory", "300.0"}};
        const QVariantList r = resourcesFrom({"a", "b", "gone"}, stats);
        QCOMPARE(r.size(), 2);
        QCOMPARE(r[0].toMap().value("name").toString(), QString("b"));
        QCOMPARE(r[0].toMap().value("cpu").toDouble(), 5.5);
    }
};

QTEST_GUILESS_MAIN(NodeStatesTest)
#include "node_states_test.moc"
