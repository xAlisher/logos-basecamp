// srcdeps: WidgetStore.cpp
//
// Home widgets that apps provide (docs/custom-shell/WIDGETS.md): the host's
// store. Covered here: what a declaration may hold (§1), the glance template's
// limits and every refusal (§2: not_declared, bad_request, failed), merging
// within a second and the 30-a-minute cap, memory only (an app stopping, an
// app or widget no longer declared), host-only fields, and a button's busy,
// answered, failed and timed-out states (§3). The rate's clock is injected.

#include "WidgetStore.h"

#include <QSignalSpy>
#include <QTest>

namespace {

const QString kReceiver = QStringLiteral("receiver_ui");
const QString kWallet = QStringLiteral("wallet_ui");

QVariantMap widget(const QString& id, const QString& title = QStringLiteral("Now playing"),
                   const QString& size = QString())
{
    QVariantMap m{ { QStringLiteral("id"), id }, { QStringLiteral("title"), title },
                   { QStringLiteral("description"), QStringLiteral("The station you're listening to.") } };
    if (!size.isEmpty()) m.insert(QStringLiteral("size"), size);
    return m;
}

WidgetStore::AppDeclaration receiver(bool takesActions = true)
{
    return { kReceiver, QVariantList{ widget(QStringLiteral("now-playing")) }, takesActions };
}

QVariantMap update(const QVariantMap& state, const QString& id = QStringLiteral("now-playing"))
{
    return { { QStringLiteral("widget"), id }, { QStringLiteral("state"), state } };
}

QVariantMap playing()
{
    return {
        { QStringLiteral("status"), QVariantMap{ { QStringLiteral("text"), QStringLiteral("Live") },
                                                 { QStringLiteral("tone"), QStringLiteral("good") } } },
        { QStringLiteral("headline"), QStringLiteral("Lo-fi Lagoon") },
        { QStringLiteral("detail"), QStringLiteral("Buffer 8 s") },
        { QStringLiteral("actions"), QVariantList{ QVariantMap{ { QStringLiteral("id"), QStringLiteral("stop") },
                                                                { QStringLiteral("label"), QStringLiteral("Stop") } } } },
    };
}

QVariantMap only(const QString& key, const QVariant& value)
{
    return { { key, value } };
}

QVariantMap row(const QString& title, const QString& subtitle = QString(), const QString& trailing = QString())
{
    QVariantMap r{ { QStringLiteral("title"), title } };
    if (!subtitle.isNull()) r.insert(QStringLiteral("subtitle"), subtitle);
    if (!trailing.isNull()) r.insert(QStringLiteral("trailing"), trailing);
    return r;
}

QVariantMap action(const QString& id, const QString& label)
{
    return { { QStringLiteral("id"), id }, { QStringLiteral("label"), label } };
}

QVariantMap status(const QString& text, const QString& tone)
{
    return { { QStringLiteral("text"), text }, { QStringLiteral("tone"), tone } };
}

QVariantMap card(const WidgetStore& store, const QString& app, const QString& id)
{
    for (const QVariant& v : store.widgets()) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("app")).toString() == app && m.value(QStringLiteral("id")).toString() == id)
            return m;
    }
    return {};
}

QString x(int n)
{
    return QString(n, QLatin1Char('x'));
}

} // namespace

class TestWidgetStore : public QObject {
    Q_OBJECT
private slots:
    void init()
    {
        m_now = 1000000;
    }

    // §1: what Add widget offers, from the installed metadata.
    void testDeclaredWidgetsAreOffered()
    {
        WidgetStore store;
        store.setDeclared({ receiver() });
        QCOMPARE(store.widgets().size(), 1);
        const QVariantMap w = card(store, kReceiver, QStringLiteral("now-playing"));
        QCOMPARE(w.value(QStringLiteral("title")).toString(), QStringLiteral("Now playing"));
        QCOMPARE(w.value(QStringLiteral("size")).toString(), QStringLiteral("third"));   // the default
        QCOMPARE(w.value(QStringLiteral("live")).toBool(), false);   // nothing sent yet
        QVERIFY(!w.contains(QStringLiteral("state")));
    }

    void testDeclarationsThatBreakTheRulesAreSkipped()
    {
        WidgetStore store;
        store.setDeclared({ { kReceiver, QVariantList{
            widget(QStringLiteral("Now-Playing")),                    // upper case
            widget(x(33)),                                            // id over 32
            widget(QStringLiteral("a"), x(25)),                       // title over 24
            widget(QStringLiteral("b"), QString()),                   // no title
            widget(QStringLiteral("c"), QStringLiteral("C"), QStringLiteral("half")),   // unknown size
            QStringLiteral("now-playing"),                            // not an object
            widget(QStringLiteral("ok")),
            widget(QStringLiteral("ok"), QStringLiteral("Twice")),    // the same id again
            widget(QStringLiteral("wide"), QStringLiteral("Wide"), QStringLiteral("twoThirds")),
        }, false } });
        QCOMPARE(store.widgets().size(), 2);
        QCOMPARE(card(store, kReceiver, QStringLiteral("ok")).value(QStringLiteral("title")).toString(),
                 QStringLiteral("Now playing"));
        QCOMPARE(card(store, kReceiver, QStringLiteral("wide")).value(QStringLiteral("size")).toString(),
                 QStringLiteral("twoThirds"));
    }

    void testDescriptionOverItsLimitSkipsTheWidget()
    {
        WidgetStore store;
        QVariantMap w = widget(QStringLiteral("a"));
        w.insert(QStringLiteral("description"), x(81));
        store.setDeclared({ { kReceiver, QVariantList{ w }, false } });
        QCOMPARE(store.widgets().size(), 0);
    }

    void testAtMostFourWidgetsPerApp()
    {
        WidgetStore store;
        QVariantList five;
        for (const char* id : { "a", "b", "c", "d", "e" }) five << widget(QString::fromLatin1(id));
        store.setDeclared({ { kReceiver, five, false } });
        QCOMPARE(store.widgets().size(), WidgetStore::kMaxWidgetsPerApp);
        QVERIFY(card(store, kReceiver, QStringLiteral("e")).isEmpty());
    }

    void testWidgetsThatAreNotAListOfferNothing()
    {
        WidgetStore store;
        store.setDeclared({ { kReceiver, widget(QStringLiteral("a")), false }, { kWallet, QVariant(), false } });
        QCOMPARE(store.widgets().size(), 0);
    }

    // §2 refusals.
    void testAnAppThatDeclaresNoWidgetsIsNotDeclared()
    {
        WidgetStore store;
        store.setDeclared({ receiver() });
        QCOMPARE(store.update(kWallet, update(playing())), QStringLiteral("not_declared"));
    }

    void testAWidgetTheAppDidNotDeclareIsABadRequest()
    {
        WidgetStore store;
        store.setDeclared({ receiver() });
        QCOMPARE(store.update(kReceiver, update(playing(), QStringLiteral("mining"))), QStringLiteral("bad_request"));
        QCOMPARE(store.update(kReceiver, { { QStringLiteral("state"), playing() } }), QStringLiteral("bad_request"));
        QCOMPARE(store.update(kReceiver, { { QStringLiteral("widget"), 7 }, { QStringLiteral("state"), playing() } }),
                 QStringLiteral("bad_request"));
        QCOMPARE(card(store, kReceiver, QStringLiteral("now-playing")).value(QStringLiteral("live")).toBool(), false);
    }

    void testEveryKeyAtItsLimitIsTaken()
    {
        WidgetStore store;
        store.setDeclared({ receiver() });
        const QVariantMap state{
            { QStringLiteral("status"), status(x(16), QStringLiteral("warning")) },
            { QStringLiteral("headline"), x(40) },
            { QStringLiteral("detail"), x(80) },
            { QStringLiteral("rows"), QVariantList{ row(x(40), x(60), x(16)), row(QStringLiteral("b")),
                                                    row(QStringLiteral("c")), row(QStringLiteral("d")) } },
            { QStringLiteral("actions"), QVariantList{ action(x(24), x(16)), action(QStringLiteral("stop"),
                                                                                  QStringLiteral("Stop")) } },
        };
        QCOMPARE(store.update(kReceiver, update(state)), QString());
        const QVariantMap shown = card(store, kReceiver, QStringLiteral("now-playing"));
        QVERIFY(shown.value(QStringLiteral("live")).toBool());
        QCOMPARE(shown.value(QStringLiteral("state")).toMap(), state);   // nothing cut
        QCOMPARE(store.update(kReceiver, update({})), QString());        // every key is optional
    }

    void testOverALimitIsABadRequestNeverCut_data()
    {
        QTest::addColumn<QVariantMap>("state");
        QTest::newRow("status text 17") << only(QStringLiteral("status"), status(x(17), QStringLiteral("good")));
        QTest::newRow("status no text") << only(QStringLiteral("status"), status(QString(), QStringLiteral("good")));
        QTest::newRow("status tone") << only(QStringLiteral("status"), status(QStringLiteral("Live"), QStringLiteral("red")));
        QTest::newRow("status no tone")
            << only(QStringLiteral("status"), QVariantMap{ { QStringLiteral("text"), QStringLiteral("Live") } });
        QTest::newRow("status a string") << only(QStringLiteral("status"), QStringLiteral("Live"));
        QTest::newRow("headline 41") << only(QStringLiteral("headline"), x(41));
        QTest::newRow("headline a number") << only(QStringLiteral("headline"), 42);
        QTest::newRow("headline two lines") << only(QStringLiteral("headline"), QStringLiteral("Lo-fi\nLagoon"));
        QTest::newRow("detail 81") << only(QStringLiteral("detail"), x(81));
        QTest::newRow("five rows") << only(QStringLiteral("rows"), QVariantList{ row(QStringLiteral("a")),
            row(QStringLiteral("b")), row(QStringLiteral("c")), row(QStringLiteral("d")), row(QStringLiteral("e")) });
        QTest::newRow("rows not a list") << only(QStringLiteral("rows"), row(QStringLiteral("a")));
        QTest::newRow("row title 41") << only(QStringLiteral("rows"), QVariantList{ row(x(41)) });
        QTest::newRow("row no title") << only(QStringLiteral("rows"), QVariantList{ row(QString(), QStringLiteral("Live")) });
        QTest::newRow("row subtitle 61") << only(QStringLiteral("rows"), QVariantList{ row(QStringLiteral("a"), x(61)) });
        QTest::newRow("row trailing 17")
            << only(QStringLiteral("rows"), QVariantList{ row(QStringLiteral("a"), QString(), x(17)) });
        QTest::newRow("three actions") << only(QStringLiteral("actions"), QVariantList{
            action(QStringLiteral("a"), QStringLiteral("A")), action(QStringLiteral("b"), QStringLiteral("B")),
            action(QStringLiteral("c"), QStringLiteral("C")) });
        QTest::newRow("action id 25") << only(QStringLiteral("actions"), QVariantList{ action(x(25), QStringLiteral("A")) });
        QTest::newRow("action label 17")
            << only(QStringLiteral("actions"), QVariantList{ action(QStringLiteral("a"), x(17)) });
        QTest::newRow("action no label")
            << only(QStringLiteral("actions"), QVariantList{ action(QStringLiteral("a"), QString()) });
        QTest::newRow("two actions one id") << only(QStringLiteral("actions"), QVariantList{
            action(QStringLiteral("play"), QStringLiteral("Play")), action(QStringLiteral("play"), QStringLiteral("Again")) });
    }
    void testOverALimitIsABadRequestNeverCut()
    {
        QFETCH(QVariantMap, state);
        WidgetStore store;
        store.setDeclared({ receiver() });
        QCOMPARE(store.update(kReceiver, update(state)), QStringLiteral("bad_request"));
        QCOMPARE(card(store, kReceiver, QStringLiteral("now-playing")).value(QStringLiteral("live")).toBool(), false);
    }

    void testStateThatIsNotAnObjectIsABadRequest()
    {
        WidgetStore store;
        store.setDeclared({ receiver() });
        QCOMPARE(store.update(kReceiver, { { QStringLiteral("widget"), QStringLiteral("now-playing") } }),
                 QStringLiteral("bad_request"));
        QCOMPARE(store.update(kReceiver, { { QStringLiteral("widget"), QStringLiteral("now-playing") },
                                           { QStringLiteral("state"), QStringLiteral("Live") } }),
                 QStringLiteral("bad_request"));
    }

    // A button sends home.widget.action, so an app that doesn't take it has none.
    void testButtonsFromAnAppThatTakesNoActionAreABadRequest()
    {
        WidgetStore store;
        store.setDeclared({ receiver(/*takesActions=*/false) });
        QCOMPARE(store.update(kReceiver, update(playing())), QStringLiteral("bad_request"));
        QVariantMap noButtons = playing();
        noButtons.remove(QStringLiteral("actions"));
        QCOMPARE(store.update(kReceiver, update(noButtons)), QString());
    }

    // Unknown keys are ignored; the host's own fields never come from a request.
    void testUnknownKeysAndHostFieldsAreDropped()
    {
        WidgetStore store;
        store.setDeclared({ receiver() });
        QVariantMap state = playing();
        state.insert(QStringLiteral("updated"), 1);
        state.insert(QStringLiteral("app"), QStringLiteral("wallet_ui"));
        state.insert(QStringLiteral("icon"), QStringLiteral("https://evil.test/i.png"));
        state.insert(QStringLiteral("color"), QStringLiteral("#ff0000"));
        QCOMPARE(store.update(kReceiver, update(state)), QString());
        const QVariantMap shown = card(store, kReceiver, QStringLiteral("now-playing"));
        QCOMPARE(shown.value(QStringLiteral("state")).toMap(), playing());
        QCOMPARE(shown.value(QStringLiteral("app")).toString(), kReceiver);
        QVERIFY(shown.value(QStringLiteral("updated")).toLongLong() > 1000000000000LL);   // the host's clock
    }

    // Rate: at most one a second per widget; faster ones merge, the newest wins, still ok.
    void testFasterUpdatesMergeAndTheNewestWins()
    {
        WidgetStore store;
        store.setClock([this]() { return m_now; });
        store.setDeclared({ receiver() });
        QSignalSpy changed(&store, &WidgetStore::changed);
        QCOMPARE(store.update(kReceiver, update(only(QStringLiteral("headline"), QStringLiteral("one")))), QString());
        QCOMPARE(changed.size(), 1);
        m_now += 200;
        QCOMPARE(store.update(kReceiver, update(only(QStringLiteral("headline"), QStringLiteral("two")))), QString());
        m_now += 200;
        QCOMPARE(store.update(kReceiver, update(only(QStringLiteral("headline"), QStringLiteral("three")))), QString());
        auto headline = [&store]() {
            return card(store, kReceiver, QStringLiteral("now-playing"))
                .value(QStringLiteral("state")).toMap().value(QStringLiteral("headline")).toString();
        };
        QCOMPARE(headline(), QStringLiteral("one"));   // not yet
        m_now += 600;                                  // its second is up
        QTRY_COMPARE_WITH_TIMEOUT(headline(), QStringLiteral("three"), 3000);
        QCOMPARE(changed.size(), 2);                   // "two" was never drawn
    }

    void testThirtyAMinutePerAppThenFailed()
    {
        WidgetStore store;
        store.setClock([this]() { return m_now; });
        store.setDeclared({ { kReceiver, QVariantList{ widget(QStringLiteral("a")), widget(QStringLiteral("b")) },
                              false } });
        for (int i = 0; i < WidgetStore::kMaxPerMinute; ++i) {
            // Across both widgets: the cap is the app's, in all.
            QCOMPARE(store.update(kReceiver, update({}, i % 2 ? QStringLiteral("a") : QStringLiteral("b"))), QString());
            m_now += 100;
        }
        QCOMPARE(store.update(kReceiver, update({}, QStringLiteral("a"))), QStringLiteral("failed"));
        // Another app has its own.
        store.setDeclared({ { kReceiver, QVariantList{ widget(QStringLiteral("a")), widget(QStringLiteral("b")) }, false },
                            { kWallet, QVariantList{ widget(QStringLiteral("a")) }, false } });
        QCOMPARE(store.update(kWallet, update({}, QStringLiteral("a"))), QString());
        QCOMPARE(store.update(kReceiver, update({}, QStringLiteral("a"))), QStringLiteral("failed"));
        // A minute after the first, room again.
        m_now += WidgetStore::kWindowMs;
        QCOMPARE(store.update(kReceiver, update({}, QStringLiteral("a"))), QString());
    }

    // Memory only (G8): no state passed off as current once the app stops.
    void testAnAppStoppingLeavesThePlaceholder()
    {
        WidgetStore store;
        store.setDeclared({ receiver() });
        QCOMPARE(store.update(kReceiver, update(playing())), QString());
        QVERIFY(card(store, kReceiver, QStringLiteral("now-playing")).value(QStringLiteral("live")).toBool());
        store.appStopped(kReceiver);
        const QVariantMap shown = card(store, kReceiver, QStringLiteral("now-playing"));
        QCOMPARE(shown.value(QStringLiteral("live")).toBool(), false);
        QVERIFY(!shown.contains(QStringLiteral("state")));
        QCOMPARE(shown.value(QStringLiteral("title")).toString(), QStringLiteral("Now playing"));   // still offered
    }

    void testUninstalledOrUndeclaredWidgetsGo()
    {
        WidgetStore store;
        store.setDeclared({ { kReceiver, QVariantList{ widget(QStringLiteral("a")), widget(QStringLiteral("b")) }, false } });
        QCOMPARE(store.update(kReceiver, update({}, QStringLiteral("a"))), QString());
        // A refresh of what is installed keeps what a widget showed.
        store.setDeclared({ { kReceiver, QVariantList{ widget(QStringLiteral("a")), widget(QStringLiteral("b")) }, false } });
        QVERIFY(card(store, kReceiver, QStringLiteral("a")).value(QStringLiteral("live")).toBool());
        // `b` no longer declared: its card goes.
        store.setDeclared({ { kReceiver, QVariantList{ widget(QStringLiteral("a")) }, false } });
        QVERIFY(card(store, kReceiver, QStringLiteral("b")).isEmpty());
        QCOMPARE(store.update(kReceiver, update({}, QStringLiteral("b"))), QStringLiteral("bad_request"));
        // Uninstalled: everything of it goes.
        store.setDeclared({});
        QCOMPARE(store.widgets().size(), 0);
        QCOMPARE(store.update(kReceiver, update({}, QStringLiteral("a"))), QStringLiteral("not_declared"));
    }

    // §3: a button goes only if the card shows it, one at a time.
    void testOnlyAShownActionMayBeSent()
    {
        WidgetStore store;
        store.setDeclared({ receiver() });
        QCOMPARE(store.beginAction(kReceiver, QStringLiteral("now-playing"), QStringLiteral("stop")), quint64(0));
        QCOMPARE(store.update(kReceiver, update(playing())), QString());
        QCOMPARE(store.beginAction(kReceiver, QStringLiteral("now-playing"), QStringLiteral("play")), quint64(0));
        QCOMPARE(store.beginAction(kWallet, QStringLiteral("now-playing"), QStringLiteral("stop")), quint64(0));
        const quint64 token = store.beginAction(kReceiver, QStringLiteral("now-playing"), QStringLiteral("stop"));
        QVERIFY(token != 0);
        QCOMPARE(card(store, kReceiver, QStringLiteral("now-playing")).value(QStringLiteral("busy")).toString(),
                 QStringLiteral("stop"));
        // Busy until the app answers: a second press sends nothing.
        QCOMPARE(store.beginAction(kReceiver, QStringLiteral("now-playing"), QStringLiteral("stop")), quint64(0));
        store.actionEnded(token, true);
        const QVariantMap shown = card(store, kReceiver, QStringLiteral("now-playing"));
        QCOMPARE(shown.value(QStringLiteral("busy")).toString(), QString());
        QCOMPARE(shown.value(QStringLiteral("failed")).toString(), QString());
        store.actionEnded(token, false);   // a second answer changes nothing
        QCOMPARE(card(store, kReceiver, QStringLiteral("now-playing")).value(QStringLiteral("failed")).toString(), QString());
    }

    void testAFailedActionSaysCouldntForAFewSeconds()
    {
        WidgetStore store;
        store.setActionTimings(10000, 200);
        store.setDeclared({ receiver() });
        QCOMPARE(store.update(kReceiver, update(playing())), QString());
        const quint64 token = store.beginAction(kReceiver, QStringLiteral("now-playing"), QStringLiteral("stop"));
        store.actionEnded(token, false);
        QCOMPARE(card(store, kReceiver, QStringLiteral("now-playing")).value(QStringLiteral("failed")).toString(),
                 QStringLiteral("Stop"));   // the label: "Couldn't Stop"
        QTRY_COMPARE_WITH_TIMEOUT(card(store, kReceiver, QStringLiteral("now-playing"))
                                      .value(QStringLiteral("failed")).toString(), QString(), 2000);
    }

    void testAnActionUnansweredInTimeFails()
    {
        WidgetStore store;
        store.setActionTimings(100, 5000);
        store.setDeclared({ receiver() });
        QCOMPARE(store.update(kReceiver, update(playing())), QString());
        const quint64 token = store.beginAction(kReceiver, QStringLiteral("now-playing"), QStringLiteral("stop"));
        QTRY_COMPARE_WITH_TIMEOUT(card(store, kReceiver, QStringLiteral("now-playing"))
                                      .value(QStringLiteral("failed")).toString(), QStringLiteral("Stop"), 2000);
        QCOMPARE(card(store, kReceiver, QStringLiteral("now-playing")).value(QStringLiteral("busy")).toString(), QString());
        store.actionEnded(token, true);   // too late: still failed
        QCOMPARE(card(store, kReceiver, QStringLiteral("now-playing")).value(QStringLiteral("failed")).toString(),
                 QStringLiteral("Stop"));
    }

    void testAnAppStoppingEndsItsBusyButton()
    {
        WidgetStore store;
        store.setDeclared({ receiver() });
        QCOMPARE(store.update(kReceiver, update(playing())), QString());
        const quint64 token = store.beginAction(kReceiver, QStringLiteral("now-playing"), QStringLiteral("stop"));
        store.appStopped(kReceiver);
        store.actionEnded(token, false);
        const QVariantMap shown = card(store, kReceiver, QStringLiteral("now-playing"));
        QCOMPARE(shown.value(QStringLiteral("busy")).toString(), QString());
        QCOMPARE(shown.value(QStringLiteral("failed")).toString(), QString());
        QCOMPARE(shown.value(QStringLiteral("live")).toBool(), false);
    }

private:
    qint64 m_now = 0;
};

QTEST_GUILESS_MAIN(TestWidgetStore)
#include "widget_store_test.moc"
