// srcdeps: ObjectRanker.cpp
//
// The host's ranking of shell objects (ObjectRanker.h): match strength,
// recency, unseen, the empty query, ties, the cap. From the October line's
// object_search_test.cpp (the ranker half; the `search` role is not on 0.4.1).

#include "ObjectRanker.h"

#include <QTest>

namespace {

constexpr qint64 kNow = 1'700'000'000'000;
constexpr qint64 kHour = 60 * 60 * 1000;

// An envelope as the store hands it out.
QVariantMap env(const QString& id, const QString& title, qint64 time, bool seen,
                const QVariantMap& extra = {})
{
    QVariantMap o{ { QStringLiteral("id"), id }, { QStringLiteral("title"), title },
                   { QStringLiteral("time"), time }, { QStringLiteral("seen"), seen } };
    for (auto it = extra.cbegin(); it != extra.cend(); ++it)
        o.insert(it.key(), it.value());
    return o;
}

} // namespace

class TestObjectRanker : public QObject {
    Q_OBJECT
private slots:
    void testTokens();
    void testTitleBeatsKeywordsSubtitleFields();
    void testEveryTokenMustMatch();
    void testPrefixOfAWordOnly();
    void testRecencyOrdersEqualMatches();
    void testUnseenBoost();
    void testEmptyQuery();
    void testTiesById();
    void testNestedFieldStrings();
    void testCap();
};

void TestObjectRanker::testTokens()
{
    QCOMPARE(ObjectRanker::tokens(QStringLiteral("  Ada's  tx:0x91… ")),
             (QStringList{ "ada", "s", "tx", "0x91…" }));
    QVERIFY(ObjectRanker::tokens(QStringLiteral(" .,; ")).isEmpty());
}

void TestObjectRanker::testTitleBeatsKeywordsSubtitleFields()
{
    // Older, seen, but a title match: ahead of everything newer and unseen
    // that only matches lower down.
    const QVariantList objects{
        env("f", "Payment", kNow, false, { { "fields", QVariantMap{ { "text", "ada" } } } }),
        env("s", "Payment", kNow, false, { { "subtitle", "To Ada" } }),
        env("k", "Payment", kNow, false, { { "keywords", QStringList{ "ada" } } }),
        env("t", "Ada", kNow - 100 * kHour, true),
    };
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("ada"), kNow),
             (QStringList{ "t", "k", "s", "f" }));
    QCOMPARE(ObjectRanker::strength(objects.at(3).toMap(), "ada"), ObjectRanker::kTitleStrength);
    QCOMPARE(ObjectRanker::strength(objects.at(0).toMap(), "bob"), 0);
}

void TestObjectRanker::testEveryTokenMustMatch()
{
    const QVariantList objects{
        env("a", "Ada Lovelace", kNow, true),
        env("b", "Ada", kNow, true),
    };
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("ada love"), kNow), QStringList{ "a" });
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("ADA"), kNow).size(), 2);   // case-insensitive
}

void TestObjectRanker::testPrefixOfAWordOnly()
{
    const QVariantList objects{ env("a", "Canada trip", kNow, true) };
    QVERIFY(ObjectRanker::rank(objects, QStringLiteral("ada"), kNow).isEmpty());   // not a substring
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("tri"), kNow), QStringList{ "a" });
}

void TestObjectRanker::testRecencyOrdersEqualMatches()
{
    const QVariantList objects{
        env("old", "Ada", kNow - 48 * kHour, true),
        env("new", "Ada", kNow - kHour, true),
        env("mid", "Ada", kNow - 24 * kHour, true),
    };
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("ada"), kNow),
             (QStringList{ "new", "mid", "old" }));
    // Halves per day.
    QVERIFY(qAbs(ObjectRanker::score(objects.at(2).toMap(), { "ada" }, kNow)
                 - (40.0 + 2.5)) < 1e-9);
}

void TestObjectRanker::testUnseenBoost()
{
    const QVariantList objects{
        env("seen", "Ada", kNow, true),
        env("unseen", "Ada", kNow, false),
    };
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("ada"), kNow),
             (QStringList{ "unseen", "seen" }));
    // …but never past a better match.
    const QVariantList two{
        env("unseen-field", "x", kNow, false, { { "fields", QVariantMap{ { "text", "ada" } } } }),
        env("seen-subtitle", "x", kNow - 72 * kHour, true, { { "subtitle", "ada" } }),
    };
    QCOMPARE(ObjectRanker::rank(two, QStringLiteral("ada"), kNow),
             (QStringList{ "seen-subtitle", "unseen-field" }));
}

void TestObjectRanker::testEmptyQuery()
{
    const QVariantList objects{
        env("seen-new", "a", kNow, true),
        env("unseen-old", "b", kNow - 10 * kHour, false),
        env("unseen-new", "c", kNow - kHour, false),
        env("seen-old", "d", kNow - 5 * kHour, true),
    };
    const QStringList expected{ "unseen-new", "unseen-old", "seen-new", "seen-old" };
    QCOMPARE(ObjectRanker::rank(objects, QString(), kNow), expected);
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("  "), kNow), expected);
}

void TestObjectRanker::testTiesById()
{
    const QVariantList objects{ env("b", "Ada", kNow, true), env("a", "Ada", kNow, true),
                                env("c", "Ada", kNow, true) };
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("ada"), kNow), (QStringList{ "a", "b", "c" }));
    QCOMPARE(ObjectRanker::rank(objects, QString(), kNow), (QStringList{ "a", "b", "c" }));
}

void TestObjectRanker::testNestedFieldStrings()
{
    const QVariantList objects{
        env("acct", "Main", kNow, true,
            { { "fields", QVariantMap{ { "balance", QVariantMap{ { "amount", "1.2" }, { "unit", "ETH" } } } } } }),
        env("num", "Other", kNow, true, { { "fields", QVariantMap{ { "members", 1234 } } } }),
    };
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("eth"), kNow),
             ObjectRanker::kMatchContentFields ? QStringList{ "acct" } : QStringList{});
    QVERIFY(ObjectRanker::rank(objects, QStringLiteral("1234"), kNow).isEmpty());   // numbers aren't text
}

void TestObjectRanker::testCap()
{
    QVariantList objects;
    for (int i = 0; i < 250; ++i)
        objects << env(QStringLiteral("id%1").arg(i, 3, 10, QLatin1Char('0')), "Ada", kNow, true);
    QCOMPARE(ObjectRanker::rank(objects, QStringLiteral("ada"), kNow).size(), ObjectRanker::kMaxResults);
}

QTEST_GUILESS_MAIN(TestObjectRanker)
#include "object_ranker_test.moc"
