// srcdeps-free: Qt Core only, so the unit tests build it.
#include "NodeStates.h"

#include <QDateTime>
#include <QJsonDocument>

#include <algorithm>

namespace NodeStates {

namespace {
// JSON text to what it holds; anything else as it is.
QVariant parsed(const QVariant& v)
{
    if (v.typeId() != QMetaType::QString && v.typeId() != QMetaType::QByteArray) return v;
    const QByteArray text = v.toByteArray().trimmed();
    if (!text.startsWith('{') && !text.startsWith('[')) return v;
    QJsonParseError e;
    const QJsonDocument doc = QJsonDocument::fromJson(text, &e);
    if (e.error != QJsonParseError::NoError) return v;
    return doc.toVariant();
}

} // namespace

// A call's outcome as the read functions see it: the module did not answer
// (invalid), answered "failed" (a map with only "failed": true) or answered.
const QVariant kFailed = QVariantMap{ { QStringLiteral("failed"), true } };
bool isFailed(const QVariant& v) { return v.toMap().value(QStringLiteral("failed")).toBool()
                                                 && v.toMap().size() == 1; }

QVariant valueOf(const QVariant& result)
{
    const QVariant r = parsed(result);
    if (r.typeId() != QMetaType::QVariantMap) return r.isValid() ? r : QVariant();
    const QVariantMap m = r.toMap();
    if (!m.contains(QStringLiteral("success"))) return r;
    if (!m.value(QStringLiteral("success")).toBool()) return kFailed;
    return parsed(m.value(QStringLiteral("value")));
}

QVariantMap blockchainFrom(const QVariant& info)
{
    if (!info.isValid()) return { { "state", "unknown" }, { "detail", QVariantMap() }, { "canStop", false } };
    if (isFailed(info)) return { { "state", "off" }, { "detail", QVariantMap() }, { "canStop", false } };
    // The module's answer is flat with "mode"; the node's own (and later
    // modules') nests it under cryptarchia_info as "state".
    QVariantMap m = info.toMap();
    if (m.contains("cryptarchia_info")) m = m.value("cryptarchia_info").toMap();
    const QString mode = m.contains("mode") ? m.value("mode").toString() : m.value("state").toString();
    if (mode == QLatin1String("NotStarted"))
        return { { "state", "off" }, { "detail", QVariantMap() }, { "canStop", false } };
    QVariantMap detail;
    if (!mode.isEmpty()) detail.insert("mode", mode);
    if (m.contains("height")) detail.insert("height", m.value("height").toLongLong());
    const QString state = mode == QLatin1String("Online") ? "running"
                        : mode.isEmpty() ? "unknown" : "starting";
    return { { "state", state }, { "detail", detail }, { "canStop", state != "unknown" } };
}

QVariantMap messagingFrom(const QVariant& connection, const QVariant& rln)
{
    QVariantMap out;
    if (!connection.isValid()) out = { { "state", "unknown" }, { "detail", QVariantMap() } };
    else if (isFailed(connection)) out = { { "state", "off" }, { "detail", QVariantMap() } };
    else {
        const QString c = connection.toString();
        // Disconnected is also what a node not started says (the contract):
        // shown as off, so nothing claims it runs.
        const QString state = c == QLatin1String("Connected") ? "running"
                            : c == QLatin1String("PartiallyConnected") ? "starting"
                            : c == QLatin1String("Disconnected") ? "off" : "unknown";
        out = { { "state", state }, { "detail", QVariantMap{ { "connection", c } } } };
    }
    const QString state = out.value("state").toString();
    out.insert("canStop", state == "running" || state == "starting");
    const QVariantMap r = rln.toMap();
    out.insert("rln", rln.isValid() && !isFailed(rln) ? r.value("state").toString() : QString());
    out.insert("rlnMessage", r.value("message").toString());
    return out;
}

QVariantMap storageFrom(const QVariant& running, const QVariant& debug)
{
    if (!running.isValid()) return { { "state", "unknown" }, { "detail", QVariantMap() }, { "canStop", false } };
    if (isFailed(running) || !running.toBool())
        return { { "state", "off" }, { "detail", QVariantMap() }, { "canStop", false } };
    QVariantMap detail;
    const QVariantMap table = debug.toMap().value("table").toMap();
    if (table.contains("nodes")) detail.insert("peers", table.value("nodes").toList().size());
    return { { "state", "running" }, { "detail", detail }, { "canStop", true } };
}


namespace {
struct Era { qint64 first; qint64 slotMs; qint64 perEpoch; };
// era_timings (keyed by each era's first epoch), oldest first.
QList<Era> erasIn(const QVariantMap& m)
{
    QList<Era> out;
    const QVariantMap eras = m.value("era_timings").toMap();
    for (auto it = eras.cbegin(); it != eras.cend(); ++it) {
        bool ok = false;
        const qint64 first = it.key().toLongLong(&ok);
        if (!ok) continue;
        const QVariantMap e = it.value().toMap();
        out << Era{ first, e.value("slot_duration_ms").toLongLong(), e.value("slots_per_epoch").toLongLong() };
    }
    std::sort(out.begin(), out.end(), [](const Era& a, const Era& b) { return a.first < b.first; });
    return out;
}
} // namespace

qint64 slotsPerEpochIn(const QVariant& info)
{
    const QVariantMap m = info.toMap();
    if (m.contains("slots_per_epoch")) return m.value("slots_per_epoch").toLongLong();
    const qint64 epoch = m.value("current_epoch").toLongLong();
    qint64 out = 0;
    for (const Era& e : erasIn(m)) if (e.first <= epoch) out = e.perEpoch;
    return out;
}

QVariantMap timeFrom(const QVariant& info)
{
    if (!info.isValid() || isFailed(info) || info.typeId() != QMetaType::QVariantMap)
        return { { "known", false } };
    const QVariantMap m = info.toMap();
    if (!m.contains("current_slot") || !m.contains("current_epoch")) return { { "known", false } };
    const qint64 epoch = m.value("current_epoch").toLongLong();
    const QList<Era> eras = erasIn(m);
    qint64 slotMs = m.value("slot_duration_ms").toLongLong();
    if (slotMs <= 0)
        for (const Era& e : eras) if (e.first <= epoch) slotMs = e.slotMs;
    // The epoch's first slot: every earlier epoch's slots, era by era. -1
    // when the answer has no era table (then no progress is shown).
    qint64 epochStart = -1;
    if (!eras.isEmpty() && eras.first().first == 0) {
        epochStart = 0;
        for (int i = 0; i < eras.size(); ++i) {
            const qint64 end = i + 1 < eras.size() ? qMin(eras[i + 1].first, epoch) : epoch;
            if (end > eras[i].first) epochStart += (end - eras[i].first) * eras[i].perEpoch;
        }
    }
    qint64 genesisMs = m.value("genesis_time_unix_ms").toLongLong();
    if (genesisMs <= 0 && m.contains("genesis_time")) {
        const QDateTime g = QDateTime::fromString(m.value("genesis_time").toString(), Qt::ISODate);
        if (g.isValid()) genesisMs = g.toMSecsSinceEpoch();
    }
    return { { "known", true },
             { "epoch", epoch },
             { "slot", m.value("current_slot").toLongLong() },
             { "slotMs", slotMs },
             { "genesisMs", genesisMs },
             { "slotsPerEpoch", slotsPerEpochIn(info) },
             { "epochStartSlot", epochStart } };
}

QVariantMap miningFrom(const QVariant& status, const QVariant& claimable)
{
    if (!status.isValid() || isFailed(status) || status.typeId() != QMetaType::QVariantMap)
        return { { "known", false } };
    const QVariantMap s = status.toMap();
    const QVariantMap c = claimable.toMap();
    qint64 soonest = -1;
    for (const QVariant& v : c.value("slots_until_expiry").toList())
        if (soonest < 0 || v.toLongLong() < soonest) soonest = v.toLongLong();
    return { { "known", true },
             { "mining", s.value("is_mining").toBool() },
             { "rewardsEnabled", s.value("are_rewards_enabled").toBool() },
             { "autoClaim", s.value("auto_claim").toMap().value("is_armed").toBool() },
             { "claimable", c.contains("claimable_tickets") ? c.value("claimable_tickets").toLongLong() : -1 },
             { "expirySlots", soonest } };
}

QVariantList resourcesFrom(const QStringList& names, const QMap<QString, QVariantMap>& stats)
{
    QList<QVariantMap> rows;
    for (const QString& n : names) {
        if (!stats.contains(n)) continue;
        const QVariantMap s = stats.value(n);
        rows << QVariantMap{ { "name", n }, { "cpu", s.value("cpu").toDouble() },
                             { "memoryMb", s.value("memory").toDouble() } };
    }
    std::sort(rows.begin(), rows.end(), [](const QVariantMap& a, const QVariantMap& b) {
        const double ma = a.value("memoryMb").toDouble(), mb = b.value("memoryMb").toDouble();
        return ma != mb ? ma > mb : a.value("name").toString() < b.value("name").toString();
    });
    QVariantList out;
    for (const QVariantMap& r : rows) out << r;
    return out;
}

} // namespace NodeStates
