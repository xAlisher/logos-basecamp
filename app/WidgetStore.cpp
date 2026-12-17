#include "WidgetStore.h"

#include <QDateTime>
#include <QDebug>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <memory>

namespace {

bool isString(const QVariant& v)
{
    return v.typeId() == QMetaType::QString;
}

// Plain, one-line text of at most `max` characters: no control characters
// and no line or paragraph separators, so it is drawn as it was sent.
bool plainText(const QVariant& v, int max, bool required)
{
    if (!isString(v)) return false;
    const QString s = v.toString();
    if (s.size() > max || (required && s.isEmpty())) return false;
    return std::none_of(s.cbegin(), s.cend(), [](QChar c) {
        const QChar::Category cat = c.category();
        return cat == QChar::Other_Control || cat == QChar::Separator_Line
            || cat == QChar::Separator_Paragraph;
    });
}

// An optional key of `m`: absent, or plain text within `max`.
bool optionalText(const QVariantMap& m, const QString& key, int max, QVariantMap* out, QString* why)
{
    if (!m.contains(key)) return true;
    if (!plainText(m.value(key), max, false)) {
        *why = QStringLiteral("`%1` is not plain text of at most %2 characters").arg(key).arg(max);
        return false;
    }
    out->insert(key, m.value(key).toString());
    return true;
}

bool isList(const QVariant& v)
{
    return v.typeId() == QMetaType::QVariantList;
}

bool isMap(const QVariant& v)
{
    return v.typeId() == QMetaType::QVariantMap;
}

const QStringList kTones = { QStringLiteral("neutral"), QStringLiteral("good"),
                             QStringLiteral("warning"), QStringLiteral("bad") };

// The glance template (§2) made safe: what it may hold, every key optional,
// unknown keys dropped. False, with `why`, for anything outside it: longer
// text or more items are refused, never cut.
bool glance(const QVariant& in, bool takesActions, QVariantMap* out, QString* why)
{
    if (!isMap(in)) {
        *why = QStringLiteral("`state` is not an object");
        return false;
    }
    const QVariantMap s = in.toMap();
    out->clear();

    if (s.contains(QStringLiteral("status"))) {
        const QVariant v = s.value(QStringLiteral("status"));
        const QVariantMap st = v.toMap();
        if (!isMap(v) || !plainText(st.value(QStringLiteral("text")), WidgetStore::kMaxStatusText, true)
            || !isString(st.value(QStringLiteral("tone")))
            || !kTones.contains(st.value(QStringLiteral("tone")).toString())) {
            *why = QStringLiteral("`status` needs `text` (1-%1 characters) and `tone` (%2)")
                       .arg(WidgetStore::kMaxStatusText).arg(kTones.join(QStringLiteral(", ")));
            return false;
        }
        out->insert(QStringLiteral("status"),
                    QVariantMap{ { QStringLiteral("text"), st.value(QStringLiteral("text")).toString() },
                                 { QStringLiteral("tone"), st.value(QStringLiteral("tone")).toString() } });
    }
    if (!optionalText(s, QStringLiteral("headline"), WidgetStore::kMaxHeadline, out, why)
        || !optionalText(s, QStringLiteral("detail"), WidgetStore::kMaxDetail, out, why))
        return false;

    if (s.contains(QStringLiteral("rows"))) {
        const QVariant v = s.value(QStringLiteral("rows"));
        if (!isList(v) || v.toList().size() > WidgetStore::kMaxRows) {
            *why = QStringLiteral("`rows` is not a list of at most %1").arg(WidgetStore::kMaxRows);
            return false;
        }
        QVariantList rows;
        for (const QVariant& r : v.toList()) {
            const QVariantMap row = r.toMap();
            QVariantMap clean;
            if (!isMap(r) || !plainText(row.value(QStringLiteral("title")), WidgetStore::kMaxRowTitle, true)) {
                *why = QStringLiteral("a row needs `title` (1-%1 characters)").arg(WidgetStore::kMaxRowTitle);
                return false;
            }
            clean.insert(QStringLiteral("title"), row.value(QStringLiteral("title")).toString());
            if (!optionalText(row, QStringLiteral("subtitle"), WidgetStore::kMaxRowSubtitle, &clean, why)
                || !optionalText(row, QStringLiteral("trailing"), WidgetStore::kMaxRowTrailing, &clean, why))
                return false;
            rows << clean;
        }
        out->insert(QStringLiteral("rows"), rows);
    }

    if (s.contains(QStringLiteral("actions"))) {
        const QVariant v = s.value(QStringLiteral("actions"));
        if (!isList(v) || v.toList().size() > WidgetStore::kMaxActions) {
            *why = QStringLiteral("`actions` is not a list of at most %1").arg(WidgetStore::kMaxActions);
            return false;
        }
        // A button sends home.widget.action, which the app must take.
        if (!v.toList().isEmpty() && !takesActions) {
            *why = QStringLiteral("buttons, but the app does not provide home.widget.action");
            return false;
        }
        QVariantList actions;
        QSet<QString> ids;
        for (const QVariant& a : v.toList()) {
            const QVariantMap action = a.toMap();
            if (!isMap(a) || !plainText(action.value(QStringLiteral("id")), WidgetStore::kMaxActionId, true)
                || !plainText(action.value(QStringLiteral("label")), WidgetStore::kMaxActionLabel, true)) {
                *why = QStringLiteral("an action needs `id` (1-%1 characters) and `label` (1-%2)")
                           .arg(WidgetStore::kMaxActionId).arg(WidgetStore::kMaxActionLabel);
                return false;
            }
            const QString id = action.value(QStringLiteral("id")).toString();
            if (ids.contains(id)) {
                *why = QStringLiteral("two actions are `%1`").arg(id);
                return false;
            }
            ids.insert(id);
            actions << QVariantMap{ { QStringLiteral("id"), id },
                                    { QStringLiteral("label"), action.value(QStringLiteral("label")).toString() } };
        }
        out->insert(QStringLiteral("actions"), actions);
    }
    return true;
}

const QRegularExpression& widgetIdPattern()
{
    static const QRegularExpression re(QStringLiteral("^[a-z0-9-]{1,%1}$").arg(WidgetStore::kMaxIdLength));
    return re;
}

} // namespace

WidgetStore::WidgetStore(QObject* parent)
    : QObject(parent)
    , m_flush(new QTimer(this))
{
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    m_clock = [clock]() { return clock->elapsed(); };
    m_flush->setSingleShot(true);
    connect(m_flush, &QTimer::timeout, this, &WidgetStore::flushDue);
}

void WidgetStore::setDeclared(const QList<AppDeclaration>& apps)
{
    QHash<QString, App> next;
    for (const AppDeclaration& d : apps) {
        if (d.app.isEmpty() || next.contains(d.app)) continue;
        App app;
        app.takesActions = d.takesActions;
        const App previous = m_apps.value(d.app);
        app.stamps = previous.stamps;
        const QVariantList list = d.widgets.toList();
        if (!isList(d.widgets)) {
            if (d.widgets.isValid())
                qWarning().noquote() << "WidgetStore:" << d.app << "`widgets` is not a list; none offered";
            continue;
        }
        for (int i = 0; i < list.size(); ++i) {
            if (app.widgets.size() == kMaxWidgetsPerApp) {
                qWarning().noquote() << "WidgetStore:" << d.app << "declares more than" << kMaxWidgetsPerApp
                                     << "widgets; the rest are not offered";
                break;
            }
            const QVariantMap m = list.at(i).toMap();
            const QString id = m.value(QStringLiteral("id")).toString();
            const QString size = m.value(QStringLiteral("size"), QStringLiteral("third")).toString();
            const bool ok = isMap(list.at(i)) && isString(m.value(QStringLiteral("id")))
                && widgetIdPattern().match(id).hasMatch()
                && plainText(m.value(QStringLiteral("title")), kMaxTitle, true)
                && (!m.contains(QStringLiteral("description"))
                    || plainText(m.value(QStringLiteral("description")), kMaxDescription, false))
                && (size == QLatin1String("third") || size == QLatin1String("twoThirds"))
                && std::none_of(app.widgets.cbegin(), app.widgets.cend(),
                                [&id](const Widget& w) { return w.id == id; });
            if (!ok) {
                qWarning().noquote() << "WidgetStore:" << d.app << "widget" << i
                                     << "breaks the declaration rules (id, title, description, size); skipped";
                continue;
            }
            Widget w;
            // What it showed survives a refresh of what is installed.
            for (const Widget& old : previous.widgets)
                if (old.id == id) w = old;
            w.id = id;
            w.title = m.value(QStringLiteral("title")).toString();
            w.description = m.value(QStringLiteral("description")).toString();
            w.size = size;
            app.widgets << w;
        }
        if (!app.widgets.isEmpty()) next.insert(d.app, app);
    }
    for (auto it = m_tokens.begin(); it != m_tokens.end();) {
        if (!next.contains(it->first)) it = m_tokens.erase(it);
        else ++it;
    }
    m_apps = next;
    emit changed();
}

WidgetStore::Widget* WidgetStore::find(const QString& app, const QString& id)
{
    auto it = m_apps.find(app);
    if (it == m_apps.end()) return nullptr;
    for (Widget& w : it->widgets)
        if (w.id == id) return &w;
    return nullptr;
}

QString WidgetStore::update(const QString& app, const QVariantMap& params)
{
    auto it = m_apps.find(app);
    if (it == m_apps.end()) {
        qWarning().noquote() << "WidgetStore:" << app << "declares no widgets";
        return QStringLiteral("not_declared");
    }
    const QVariant widget = params.value(QStringLiteral("widget"));
    Widget* w = isString(widget) ? find(app, widget.toString()) : nullptr;
    if (!w) {
        qWarning().noquote() << "WidgetStore:" << app << "update refused: `widget` is not one it declared";
        return QStringLiteral("bad_request");
    }
    QVariantMap state;
    QString why;
    if (!glance(params.value(QStringLiteral("state")), it->takesActions, &state, &why)) {
        qWarning().noquote() << "WidgetStore:" << app << w->id << "update refused:" << why;
        return QStringLiteral("bad_request");
    }

    const qint64 t = now();
    QList<qint64>& stamps = it->stamps;
    while (!stamps.isEmpty() && t - stamps.first() >= kWindowMs) stamps.removeFirst();
    if (stamps.size() >= kMaxPerMinute) {
        qWarning().noquote() << "WidgetStore:" << app << "over" << kMaxPerMinute << "updates a minute";
        return QStringLiteral("failed");
    }
    stamps << t;

    if (w->appliedAt < 0 || t - w->appliedAt >= kMinIntervalMs) {
        w->pending = false;
        apply(*w, state);
        emit changed();
    } else {
        // The newest wins, once its second is up.
        w->pending = true;
        w->pendingState = state;
        scheduleFlush();
    }
    return {};
}

void WidgetStore::apply(Widget& w, const QVariantMap& state)
{
    w.live = true;
    w.state = state;
    w.appliedAt = now();
    w.updated = QDateTime::currentMSecsSinceEpoch();
}

void WidgetStore::scheduleFlush()
{
    qint64 due = -1;
    for (const App& app : std::as_const(m_apps))
        for (const Widget& w : app.widgets)
            if (w.pending) {
                const qint64 at = w.appliedAt + kMinIntervalMs;
                due = due < 0 ? at : std::min(due, at);
            }
    if (due < 0) {
        m_flush->stop();
        return;
    }
    m_flush->start(int(std::max<qint64>(0, due - now())));
}

void WidgetStore::flushDue()
{
    bool any = false;
    const qint64 t = now();
    for (App& app : m_apps)
        for (Widget& w : app.widgets)
            if (w.pending && t - w.appliedAt >= kMinIntervalMs) {
                w.pending = false;
                apply(w, w.pendingState);
                w.pendingState.clear();
                any = true;
            }
    scheduleFlush();
    if (any) emit changed();
}

void WidgetStore::appStopped(const QString& app)
{
    auto it = m_apps.find(app);
    if (it == m_apps.end()) return;
    bool any = false;
    for (Widget& w : it->widgets) {
        any = any || w.live || w.pending || !w.busy.isEmpty();
        m_tokens.remove(w.token);
        const QString id = w.id, title = w.title, description = w.description, size = w.size;
        w = Widget();
        w.id = id;
        w.title = title;
        w.description = description;
        w.size = size;
    }
    if (any) {
        scheduleFlush();
        emit changed();
    }
}

QVariantList WidgetStore::widgets() const
{
    QStringList apps = m_apps.keys();
    apps.sort();
    QVariantList out;
    for (const QString& name : std::as_const(apps)) {
        for (const Widget& w : m_apps.value(name).widgets) {
            QVariantMap m{
                { QStringLiteral("app"), name },
                { QStringLiteral("id"), w.id },
                { QStringLiteral("title"), w.title },
                { QStringLiteral("description"), w.description },
                { QStringLiteral("size"), w.size },
                { QStringLiteral("live"), w.live },
                { QStringLiteral("busy"), w.busy },
                { QStringLiteral("failed"), w.failed },
            };
            if (w.live) {
                m.insert(QStringLiteral("state"), w.state);
                m.insert(QStringLiteral("updated"), w.updated);
            }
            out << m;
        }
    }
    return out;
}

quint64 WidgetStore::beginAction(const QString& app, const QString& widget, const QString& action)
{
    Widget* w = find(app, widget);
    if (!w || !w->live || !w->busy.isEmpty()) return 0;
    const QVariantList actions = w->state.value(QStringLiteral("actions")).toList();
    const bool shown = std::any_of(actions.cbegin(), actions.cend(), [&action](const QVariant& a) {
        return a.toMap().value(QStringLiteral("id")).toString() == action;
    });
    if (!shown) return 0;
    const quint64 token = ++m_nextToken;
    w->busy = action;
    w->token = token;
    w->failed.clear();
    m_tokens.insert(token, { app, widget });
    QTimer::singleShot(m_actionTimeoutMs, this, [this, token]() { actionEnded(token, false); });
    emit changed();
    return token;
}

void WidgetStore::actionEnded(quint64 token, bool ok)
{
    const auto it = m_tokens.constFind(token);
    if (it == m_tokens.cend()) return;
    const QPair<QString, QString> where = it.value();
    m_tokens.erase(it);
    endAction(where.first, where.second, token, ok);
}

void WidgetStore::endAction(const QString& app, const QString& id, quint64 token, bool ok)
{
    Widget* w = find(app, id);
    if (!w || w->token != token) return;
    QString label = w->busy;
    for (const QVariant& a : w->state.value(QStringLiteral("actions")).toList())
        if (a.toMap().value(QStringLiteral("id")).toString() == w->busy)
            label = a.toMap().value(QStringLiteral("label")).toString();
    w->busy.clear();
    w->token = 0;
    if (!ok) {
        w->failed = label;
        const quint64 serial = ++w->failedSerial;
        QTimer::singleShot(m_failedShownMs, this, [this, app, id, serial]() {
            Widget* shown = find(app, id);
            if (!shown || shown->failedSerial != serial || shown->failed.isEmpty()) return;
            shown->failed.clear();
            emit changed();
        });
    }
    emit changed();
}
