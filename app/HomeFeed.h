#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

// Home's feed (SHELL-OBJECTS-SPEC §7, docs/experiments/OBJECTS.md "Feed"):
// what apps told Basecamp, newest first, in one list. Two host stores feed it,
// and nothing else can:
//
//   * every object apps published (ObjectStore, basecamp.objects.publish);
//   * every notification apps posted (NotificationCenter,
//     basecamp.notifications.post), as October's #31 put them in the feed.
//     The bell still lists them; the feed only reads them, so dismissing one
//     in either place removes it from both.
//
// Basecamp's own events are not rows here: they are the shell's Activity
// (src/ActivityLog), and a view that shows both marks which is which.
//
// Every row names its app from the host fields only (`app`, `icon`), never from
// the app's text. Pure and QtCore-only: home_feed_test.cpp drives it with the
// real stores.
namespace HomeFeed {

// A results model holds at most 200 (spec §5); past that the view says
// "Showing N of M".
constexpr int kMaxRows = 200;

// One row:
//   id        unique in the feed ("o:<object id>" or "n:<notification id>")
//   source    "object" or "notification"
//   ref       the id in its store (to open, mark seen or dismiss it)
//   app       the app that published it, as the person knows it (a backend's
//             objects show as its app's)
//   type      the object type, or "notification"
//   title, subtitle (a notification's body), icon, iconFullBleed
//   time      ms since epoch, what the feed sorts by
//   unseen    not seen in a view yet (an object), or unread (a notification)
//   level     a notification's level ("" for an object)
//   progress  0..100, or -1 when the object has none
QVariantMap rowForObject(const QVariantMap& object, const QString& app);
QVariantMap rowForNotification(const QVariantMap& notification);

// `objects` (ObjectStore::list order or any) and `notifications`
// (NotificationCenter::items) as rows, newest `time` first, ties by id, at
// most `max` (1..kMaxRows). `appOf` maps a publisher to the app the person
// knows (identity when empty). Returns { rows, total }: `total` counts every
// row before the cap.
QVariantMap build(const QVariantList& objects, const QVariantList& notifications,
                  int max = kMaxRows,
                  const std::function<QString(const QString&)>& appOf = {});

} // namespace HomeFeed
