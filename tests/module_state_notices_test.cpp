// srcdeps: ModuleStateNotices.cpp NotificationCenter.cpp
//
// A core module's state shown as a notification (app/ModuleStateNotices,
// docs/experiments/NOTIFICATIONS.md "Module state"): read once loaded, so a
// state reached before anyone listened still shows; heard on change; one per
// module under one tag, replaced, cleared; the button's rule still applies.

#include "ModuleStateNotices.h"
#include "NotificationCenter.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

QString state(const QString& status, const QString& notify, const QString& intent = QStringLiteral("rln.membership.get"))
{
    const QJsonObject o{
        { QStringLiteral("status"), status },
        { QStringLiteral("reason"), QStringLiteral("r") },
        { QStringLiteral("notify"), notify },
        { QStringLiteral("title"), QStringLiteral("Messages can't be sent yet") },
        { QStringLiteral("body"), status },
        { QStringLiteral("intent"), intent },
        { QStringLiteral("label"), QStringLiteral("Get a membership") },
        { QStringLiteral("params"), QJsonObject{ { QStringLiteral("network"), QStringLiteral("logos.test") } } },
    };
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

} // namespace

class TestModuleStateNotices : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

    struct Fake {
        QString current;                                   // what a read returns
        QHash<QString, std::function<void(const QString&)>> heard;
        int reads = 0;
    };

    ModuleStateNotices* make(NotificationCenter* c, Fake* f)
    {
        return new ModuleStateNotices(c,
            [f](const QString&, const QString& method, std::function<void(const QString&)> done) {
                QCOMPARE(method, QStringLiteral("getMembershipState"));
                ++f->reads;
                done(f->current);
            },
            [f](const QString& module, const QString& event, std::function<void(const QString&)> heard) {
                if (event != QLatin1String("membershipStateChanged")) return false;
                f->heard.insert(module, std::move(heard));
                return true;
            }, c);
    }

    static void allowRln(NotificationCenter& c)
    {
        c.setActionIntentRule([](const QString&, const QString& intent) {
            return intent == QLatin1String("rln.membership.get") ? QString() : QStringLiteral("bad_request");
        });
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("basecamp-module-state-test"));
    }
    void init() { QSettings().clear(); }

    void specIsTwoNames()
    {
        QString m, e;
        QVERIFY(ModuleStateNotices::parseSpec({ { QStringLiteral("basecamp_state"),
            QVariantMap{ { QStringLiteral("method"), QStringLiteral("getMembershipState") },
                         { QStringLiteral("event"), QStringLiteral("membershipStateChanged") } } } }, &m, &e));
        QCOMPARE(m, QStringLiteral("getMembershipState"));
        QVERIFY(!ModuleStateNotices::parseSpec({}, &m, &e));
        QVERIFY(!ModuleStateNotices::parseSpec({ { QStringLiteral("basecamp_state"),
            QVariantMap{ { QStringLiteral("method"), QStringLiteral("get state()") },
                         { QStringLiteral("event"), QStringLiteral("x") } } } }, &m, &e));
    }

    // Failed before Basecamp listened: the read shows it.
    void aStateReachedBeforeListeningStillShows()
    {
        NotificationCenter c;
        allowRln(c);
        Fake f;
        f.current = state(QStringLiteral("failed"), QStringLiteral("important"));
        auto* s = make(&c, &f);
        s->setModules({ { QStringLiteral("rln_notify_stub"), { QStringLiteral("getMembershipState"), QStringLiteral("membershipStateChanged") } } });
        QCOMPARE(f.reads, 1);
        QCOMPARE(c.items().size(), 1);
        const QVariantMap n = c.items().first().toMap();
        QCOMPARE(n.value(QStringLiteral("app")).toString(), QStringLiteral("rln_notify_stub"));
        QCOMPARE(n.value(QStringLiteral("tag")).toString(), ModuleStateNotices::kTag);
        QVERIFY(n.value(QStringLiteral("important")).toBool());
        QCOMPARE(n.value(QStringLiteral("action")).toString(), QStringLiteral("Get a membership"));
        QCOMPARE(n.value(QStringLiteral("actionIntent")).toString(), QStringLiteral("rln.membership.get"));
        // Seen again (setModules again, or a read that crosses an event): no new one.
        s->setModules({ { QStringLiteral("rln_notify_stub"), { QStringLiteral("getMembershipState"), QStringLiteral("membershipStateChanged") } } });
        QCOMPARE(f.reads, 1);
        f.heard.value(QStringLiteral("rln_notify_stub"))(f.current);
        QCOMPARE(c.items().size(), 1);
    }

    void changesReplaceAndActiveClears()
    {
        NotificationCenter c;
        allowRln(c);
        Fake f;
        f.current = state(QStringLiteral("failed"), QStringLiteral("important"));
        auto* s = make(&c, &f);
        s->setModules({ { QStringLiteral("m"), { QStringLiteral("getMembershipState"), QStringLiteral("membershipStateChanged") } } });
        f.heard.value(QStringLiteral("m"))(state(QStringLiteral("waiting_chain"), QStringLiteral("activity")));
        QCOMPARE(c.items().size(), 1);
        QVERIFY(!c.items().first().toMap().value(QStringLiteral("important")).toBool());
        QCOMPARE(c.items().first().toMap().value(QStringLiteral("body")).toString(), QStringLiteral("waiting_chain"));
        f.heard.value(QStringLiteral("m"))(state(QStringLiteral("active"), QStringLiteral("none")));
        QVERIFY(c.items().isEmpty());
        // Failing again shows again.
        f.heard.value(QStringLiteral("m"))(state(QStringLiteral("failed"), QStringLiteral("important")));
        QCOMPARE(c.items().size(), 1);
    }

    // A state whose button asks for Basecamp's own intent shows nothing.
    void aRefusedButtonShowsNothing()
    {
        NotificationCenter c;
        allowRln(c);
        Fake f;
        f.current = state(QStringLiteral("failed"), QStringLiteral("important"));
        auto* s = make(&c, &f);
        s->setModules({ { QStringLiteral("m"), { QStringLiteral("getMembershipState"), QStringLiteral("membershipStateChanged") } } });
        QCOMPARE(c.items().size(), 1);
        f.heard.value(QStringLiteral("m"))(state(QStringLiteral("failed"), QStringLiteral("important"),
                                                 QStringLiteral("basecamp.packages.confirm_install")));
        QVERIFY(c.items().isEmpty());
    }

    void garbageIsIgnored()
    {
        NotificationCenter c;
        allowRln(c);
        Fake f;
        f.current = QStringLiteral("not json");
        auto* s = make(&c, &f);
        s->setModules({ { QStringLiteral("m"), { QStringLiteral("getMembershipState"), QStringLiteral("membershipStateChanged") } } });
        QVERIFY(c.items().isEmpty());
    }
};

QTEST_MAIN(TestModuleStateNotices)
#include "module_state_notices_test.moc"
