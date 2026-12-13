// srcdeps-free: Qt Core only, so the unit tests build it.
#include "NodeStates.h"

#include <QJsonDocument>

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
    const QVariantMap m = info.toMap();
    const QString mode = m.value("mode").toString();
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


} // namespace NodeStates
