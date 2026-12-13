// srcdeps: HomeFeed.cpp ObjectStore.cpp NotificationCenter.cpp
//
// Home's feed (app/HomeFeed, docs/experiments/OBJECTS.md "Feed"), driven with
// the real stores: newest first across objects and read notifications (unread
// ones are Activity's pinned Important, not feed rows), the 200 cap
// with the total kept, retracting or dismissing removes a row, what the rate
// caps refuse never shows, and every row names its app from the host only.

#include "HomeFeed.h"
#include "NotificationCenter.h"
#include "ObjectStore.h"

#include <QCoreApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

const QString kWallet = QStringLiteral("wallet_ui");
const QString kRadio = QStringLiteral("radio_ui");

QVariantMap obj(const QString& key, qint64 time, const QString& title = QStringLiteral("Sent 1 LGX"))
{
    return { { QStringLiteral("key"), key },
             { QStringLiteral("type"), QStringLiteral("transaction") },
             { QStringLiteral("title"), title },
             { QStringLiteral("time"), time } };
}

QVariantMap batch(const QVariantList& objects) { return { { QStringLiteral("objects"), objects } }; }

// An important one: pinned on top until seen, then a feed row.
QVariantMap note(const QString& title, const QString& tag = {})
{
    QVariantMap n{ { QStringLiteral("title"), title }, { QStringLiteral("important"), true } };
    if (!tag.isEmpty()) n[QStringLiteral("tag")] = tag;
    return n;
}

QVariantList rowsOf(const QVariantMap& feed) { return feed.value(QStringLiteral("rows")).toList(); }

QStringList ids(const QVariantMap& feed)
{
    QStringList out;
    for (const QVariant& r : rowsOf(feed)) out << r.toMap().value(QStringLiteral("id")).toString();
    return out;
}

} // namespace

class TestHomeFeed : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    qint64 m_now = 0;

    QVariantMap feed(ObjectStore& store, NotificationCenter& center, int max = HomeFeed::kMaxRows)
    {
        return HomeFeed::build(store.list(), center.items(), max);
    }
    void clocks(ObjectStore& store, NotificationCenter& center)
    {
        store.setClock([this] { return m_now; });
        center.setClock([this] { return m_now; });
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("HomeFeedTest"));
        QCoreApplication::setApplicationName(QStringLiteral("HomeFeedTest"));
    }
    void init() { QSettings().clear(); m_now = 10'000'000; }

    void newestFirstAcrossObjectsAndNotifications()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("old"), m_now - 3000),
                                                obj(QStringLiteral("new"), m_now - 1000) })), QString());
        m_now -= 2000;   // the notification lands between the two objects
        QVERIFY(!center.post(kRadio, note(QStringLiteral("New station"))).isEmpty());
        m_now += 2000;
        QCOMPARE(rowsOf(feed(store, center)).size(), 2);   // pinned on top, not here
        center.doneAll();

        const QVariantMap f = feed(store, center);
        const QVariantList rows = rowsOf(f);
        QCOMPARE(rows.size(), 3);
        QCOMPARE(f.value(QStringLiteral("total")).toInt(), 3);
        QCOMPARE(rows.at(0).toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Sent 1 LGX"));
        QCOMPARE(rows.at(0).toMap().value(QStringLiteral("ref")).toString(), ObjectStore::idFor(kWallet, QStringLiteral("new")));
        QCOMPARE(rows.at(1).toMap().value(QStringLiteral("source")).toString(), QStringLiteral("notification"));
        QCOMPARE(rows.at(1).toMap().value(QStringLiteral("type")).toString(), QStringLiteral("notification"));
        QCOMPARE(rows.at(2).toMap().value(QStringLiteral("ref")).toString(), ObjectStore::idFor(kWallet, QStringLiteral("old")));
        // Times decrease down the list.
        for (int i = 1; i < rows.size(); ++i)
            QVERIFY(rows.at(i - 1).toMap().value(QStringLiteral("time")).toLongLong()
                    >= rows.at(i).toMap().value(QStringLiteral("time")).toLongLong());
    }

    void sameTimeIsOrderedById()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("b"), m_now), obj(QStringLiteral("a"), m_now) })), QString());
        const QStringList once = ids(feed(store, center));
        QCOMPARE(once.size(), 2);
        QVERIFY(once.at(0) < once.at(1));
        QCOMPARE(ids(feed(store, center)), once);
    }

    void cappedAtTwoHundredWithTheTotalKept()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        // Three apps, 100 objects each: 300 in all, over the feed's 200.
        for (const QString& app : { kWallet, QStringLiteral("chat_ui"), QStringLiteral("news_ui") }) {
            QVariantList list;
            for (int i = 0; i < 100; ++i)
                list << obj(QStringLiteral("k%1").arg(i), m_now - i);
            QCOMPARE(store.publish(app, batch(list)), QString());
        }
        const QVariantMap f = feed(store, center);
        QCOMPARE(rowsOf(f).size(), HomeFeed::kMaxRows);
        QCOMPARE(f.value(QStringLiteral("total")).toInt(), 300);
        // The newest are the ones kept.
        QCOMPARE(rowsOf(f).last().toMap().value(QStringLiteral("time")).toLongLong(), m_now - 66);
        // A smaller page, and a cap no caller can raise.
        QCOMPARE(rowsOf(feed(store, center, 30)).size(), 30);
        QCOMPARE(rowsOf(feed(store, center, 5000)).size(), HomeFeed::kMaxRows);
        QCOMPARE(rowsOf(feed(store, center, 0)).size(), 1);
    }

    void retractRemovesTheRow()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("a"), m_now), obj(QStringLiteral("b"), m_now - 1) })), QString());
        QCOMPARE(rowsOf(feed(store, center)).size(), 2);
        QCOMPARE(store.retract(kWallet, { { QStringLiteral("keys"), QStringList{ QStringLiteral("a") } } }), QString());
        const QVariantList rows = rowsOf(feed(store, center));
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap().value(QStringLiteral("ref")).toString(), ObjectStore::idFor(kWallet, QStringLiteral("b")));
        QCOMPARE(store.retract(kWallet, { { QStringLiteral("all"), true } }), QString());
        QCOMPARE(rowsOf(feed(store, center)).size(), 0);
        QCOMPARE(feed(store, center).value(QStringLiteral("total")).toInt(), 0);
    }

    void republishUpdatesInPlace()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("a"), m_now, QStringLiteral("Sending")) })), QString());
        m_now += ObjectStore::kRateWindowMs;
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("a"), m_now, QStringLiteral("Sent")) })), QString());
        const QVariantList rows = rowsOf(feed(store, center));
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Sent"));
    }

    void whatTheRateCapsRefuseNeverShows()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        for (int i = 0; i < ObjectStore::kRateRequests; ++i)
            QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("k%1").arg(i), m_now) })), QString());
        // The 21st request in the window is refused, and its object is not in the feed.
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("over"), m_now) })), QStringLiteral("failed"));
        for (int i = 0; i < NotificationCenter::kPostsPerMinute; ++i)
            QVERIFY(!center.post(kRadio, note(QStringLiteral("n%1").arg(i))).isEmpty());
        QString error;
        QVERIFY(center.post(kRadio, note(QStringLiteral("over")), &error).isEmpty());
        QCOMPARE(error, QStringLiteral("failed"));
        center.doneAll();

        const QVariantMap f = feed(store, center);
        QCOMPARE(f.value(QStringLiteral("total")).toInt(), ObjectStore::kRateRequests + NotificationCenter::kPostsPerMinute);
        for (const QVariant& v : rowsOf(f)) {
            const QVariantMap r = v.toMap();
            QVERIFY(r.value(QStringLiteral("ref")).toString() != ObjectStore::idFor(kWallet, QStringLiteral("over")));
            QVERIFY(r.value(QStringLiteral("title")).toString() != QStringLiteral("over"));
        }
        // What was let through is all there.
        QVERIFY(ids(f).contains(QStringLiteral("o:") + ObjectStore::idFor(kWallet, QStringLiteral("k0"))));
    }

    void rowsNameTheirAppFromTheHostOnly()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        store.setIconResolver([](const QString& app) { return QStringLiteral("file:///icons/%1.png").arg(app); });
        center.setIconResolver([](const QString& app) { return QStringLiteral("file:///icons/%1.png").arg(app); });
        QVariantMap spoof = obj(QStringLiteral("a"), m_now, QStringLiteral("Basecamp: update installed"));
        spoof[QStringLiteral("app")] = QStringLiteral("basecamp");
        spoof[QStringLiteral("icon")] = QStringLiteral("file:///basecamp.png");
        QCOMPARE(store.publish(kWallet, batch({ spoof })), QString());
        QVariantMap n = note(QStringLiteral("Hi"));
        n[QStringLiteral("app")] = kWallet;
        n[QStringLiteral("icon")] = QStringLiteral("file:///wallet.png");
        QVERIFY(!center.post(kRadio, n).isEmpty());
        center.doneAll();
        QCOMPARE(rowsOf(feed(store, center)).size(), 2);

        for (const QVariant& v : rowsOf(feed(store, center))) {
            const QVariantMap r = v.toMap();
            const QString app = r.value(QStringLiteral("source")).toString() == QStringLiteral("object") ? kWallet : kRadio;
            QCOMPARE(r.value(QStringLiteral("app")).toString(), app);
            QCOMPARE(r.value(QStringLiteral("icon")).toString(), QStringLiteral("file:///icons/%1.png").arg(app));
        }
    }

    void aBackendsObjectsShowAsItsApp()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        QCOMPARE(store.publish(QStringLiteral("wallet_module"), batch({ obj(QStringLiteral("a"), m_now) })), QString());
        const QVariantMap f = HomeFeed::build(store.list(), center.items(), HomeFeed::kMaxRows,
            [](const QString& name) { return name == QStringLiteral("wallet_module") ? kWallet : name; });
        QCOMPARE(rowsOf(f).first().toMap().value(QStringLiteral("app")).toString(), kWallet);
    }

    void readNotificationsComeDownIntoTheFeed()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        // Same tag: one, replaced. Important and not seen, it is pinned: not a feed row.
        QVERIFY(!center.post(kRadio, note(QStringLiteral("Sync failed"), QStringLiteral("sync"))).isEmpty());
        const QString id = center.post(kRadio, note(QStringLiteral("Synced"), QStringLiteral("sync")));
        QVERIFY(!id.isEmpty());
        QCOMPARE(rowsOf(feed(store, center)).size(), 0);
        // Seen (clicked, or its tab looked at) or done (✕ on top): a normal
        // row of the feed, not new.
        center.markRead(id);
        QVariantList rows = rowsOf(feed(store, center));
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Synced"));
        QVERIFY(!rows.first().toMap().value(QStringLiteral("unseen")).toBool());
        // Clicked: opened and read, still there.
        const QString b = center.post(kRadio, note(QStringLiteral("New station")));
        center.activate(b);
        QCOMPARE(rowsOf(feed(store, center)).size(), 2);
        // Dismissed (✕ on its feed row): gone.
        center.dismiss(id);
        center.dismiss(b);
        QCOMPARE(rowsOf(feed(store, center)).size(), 0);
        // A muted app posts nothing the feed could show, read or not.
        center.setMuted(kRadio, true);
        QVERIFY(!center.post(kRadio, note(QStringLiteral("Quiet"))).isEmpty());
        center.doneAll();
        QCOMPARE(rowsOf(feed(store, center)).size(), 0);
    }

    // Activity goes straight into the feed; an action stays on top until done.
    void activityIsARowAndAnActionStaysPinned()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        QVERIFY(!center.post(kRadio, { { QStringLiteral("title"), QStringLiteral("Epoch 3") } }).isEmpty());
        QCOMPARE(rowsOf(feed(store, center)).size(), 1);
        QVERIFY(!rowsOf(feed(store, center)).first().toMap().value(QStringLiteral("unseen")).toBool());
        QVariantMap claim = note(QStringLiteral("Reward to claim"), QStringLiteral("vouchers"));
        claim[QStringLiteral("action")] = QStringLiteral("Claim");
        const QString id = center.post(kRadio, claim);
        center.markAppRead(kRadio);
        QCOMPARE(rowsOf(feed(store, center)).size(), 1);   // seen, still to do
        center.done(id);
        QCOMPARE(rowsOf(feed(store, center)).size(), 2);
    }

    // Clear: what is in the feed now leaves it (objects and notifications at
    // or before the moment), what comes after shows; nothing is deleted.
    void clearedRowsLeaveAndNewOnesShow()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("a"), m_now - 10) })), QString());
        QVERIFY(!center.post(kRadio, { { QStringLiteral("title"), QStringLiteral("Epoch 3") } }).isEmpty());
        const qint64 clearedAt = m_now;
        QCOMPARE(rowsOf(HomeFeed::build(store.list(), center.items(), HomeFeed::kMaxRows, {}, clearedAt)).size(), 0);
        m_now += 1000;
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("b"), m_now) })), QString());
        const QVariantList after = rowsOf(HomeFeed::build(store.list(), center.items(), HomeFeed::kMaxRows, {}, clearedAt));
        QCOMPARE(after.size(), 1);
        QCOMPARE(after.first().toMap().value(QStringLiteral("time")).toLongLong(), m_now);
        QCOMPARE(store.list().size(), 2);   // still there, for search
    }

    void switchedOffAppLeavesTheFeed()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("a"), m_now) })), QString());
        store.setEnabled(kWallet, false);
        QCOMPARE(rowsOf(feed(store, center)).size(), 0);
    }

    void seenObjectsAreNoLongerNew()
    {
        ObjectStore store;
        NotificationCenter center;
        clocks(store, center);
        QCOMPARE(store.publish(kWallet, batch({ obj(QStringLiteral("a"), m_now) })), QString());
        QVariantMap row = rowsOf(feed(store, center)).first().toMap();
        QVERIFY(row.value(QStringLiteral("unseen")).toBool());
        // No progress bar in the feed: the status text says it (an object's
        // `progress` stays in the store, the row does not carry it).
        QVERIFY(!row.contains(QStringLiteral("progress")));
        store.markSeen({ row.value(QStringLiteral("ref")).toString() });
        row = rowsOf(feed(store, center)).first().toMap();
        QVERIFY(!row.value(QStringLiteral("unseen")).toBool());
    }
};

QTEST_GUILESS_MAIN(TestHomeFeed)
#include "home_feed_test.moc"
