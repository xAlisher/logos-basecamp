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
};

QTEST_GUILESS_MAIN(NodeStatesTest)
#include "node_states_test.moc"
