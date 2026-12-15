#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

class NotificationCenter;

// A core module's state, shown as a notification (docs/experiments/
// NOTIFICATIONS.md, "Module state"). STATE IS PRIMARY: a module that declares
//
//     "basecamp_state": { "method": "getMembershipState", "event": "membershipStateChanged" }
//
// in its metadata.json is read once it is loaded (so a state it reached before
// anyone listened still shows), and heard on every change after. Its state is
// JSON the module writes in its own words:
//
//     { status, reason?, notify: important|activity|none, title, body?,
//       intent?, label?, params? }
//
// `notify` none (or `active`-like states the module marks so) clears the
// notification; activity is a quiet row; important is a toast, with a button
// asking for `intent` when it names one. One notification per module, under
// one tag, replaced on change. Basecamp knows nothing about what the module
// does: `status` and `reason` are for the module's other readers (a chat
// app's backend); the notification takes only the words and the intent.
//
// Posted for the module through NotificationCenter, as the module (the
// attested sender is which module was read, never a field of the state), so
// the per-module switch, the rate and the button's rule all apply as to a post.
class ModuleStateNotices : public QObject {
    Q_OBJECT
public:
    // Call `method` on `module`; `done` gets its answer ("" on failure).
    using Reader = std::function<void(const QString& module, const QString& method,
                                      std::function<void(const QString& json)> done)>;
    // Hear `event` from `module`; `heard` gets its first argument. False when
    // it could not subscribe.
    using Subscriber = std::function<bool(const QString& module, const QString& event,
                                          std::function<void(const QString& json)> heard)>;

    static inline const QString kTag = QStringLiteral("basecamp-state");

    ModuleStateNotices(NotificationCenter* center, Reader reader, Subscriber subscriber,
                       QObject* parent = nullptr);

    // The loaded modules that declare a state: name -> { method, event }.
    // A new one is subscribed to, then read; one gone is forgotten (what it
    // showed stays until the person or a later state clears it).
    void setModules(const QHash<QString, QPair<QString, QString>>& modules);
    QStringList modules() const { return m_specs.keys(); }

    // A state read or heard from `module`.
    void apply(const QString& module, const QString& json);

    // `basecamp_state` from a module's metadata.json, when it is well formed:
    // two names of letters, digits and underscores.
    static bool parseSpec(const QVariantMap& metadata, QString* method, QString* event);

private:
    NotificationCenter* m_center = nullptr;
    Reader m_reader;
    Subscriber m_subscriber;
    QHash<QString, QPair<QString, QString>> m_specs;
    QHash<QString, QString> m_last;   // module -> what it last showed (the dedupe key)
};
